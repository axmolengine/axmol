/****************************************************************************
  Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/base/HidGamepad.h"

#include "axmol/base/Logging.h"
#include "axmol/base/PlayStationPad.h"

#include <algorithm>
#include <mutex>
#include <vector>

#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.HumanInterfaceDevice.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Gaming.Input.h>
#include <winrt/Windows.Gaming.Input.Custom.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>

namespace ax
{

using namespace std::chrono_literals;
using namespace winrt::Windows::Devices::HumanInterfaceDevice;
using namespace winrt::Windows::Gaming::Input::Custom;
using winrt::Windows::Devices::Enumeration::DeviceInformation;
using winrt::Windows::Gaming::Input::IGameController;
using winrt::Windows::Storage::FileAccessMode;
using winrt::Windows::Storage::Streams::IBuffer;

namespace
{

std::span<const uint8_t> toSpan(const IBuffer& buffer)
{
    return {buffer.data(), buffer.Length()};
}

/**
 * Collects the providers of the PlayStation controllers, which can send output reports.
 * Windows itself has opened the controllers, so that HidDevice only gets read access.
 */
class ProviderFactory : public winrt::implements<ProviderFactory, ICustomGameControllerFactory>
{
    // Windows needs a controller object, but does not send any reports to it.
    struct InputSink : winrt::implements<InputSink, IGameControllerInputSink, IHidGameControllerInputSink>
    {
        void OnInputResumed(uint64_t) {}
        void OnInputSuspended(uint64_t) {}
        void OnInputReportReceived(uint64_t, uint8_t, winrt::array_view<const uint8_t>) {}
    };

public:
    static void registerFor(uint16_t vendorId, uint16_t productId)
    {
        {
            std::lock_guard lock(s_mutex);
            if (std::ranges::find(s_productIds, productId) != s_productIds.end())
                return;
            s_productIds.emplace_back(productId);
        }
        // not while holding the lock, this may already call CreateGameController on the same thread
        GameControllerFactoryManager::RegisterCustomFactoryForHardwareId(winrt::make<ProviderFactory>(), vendorId,
                                                                         productId);
    }

    /** Finds the provider by the calibration, which is different for each controller. */
    static HidGameControllerProvider find(uint16_t productId, std::span<const uint8_t> calibrationReport)
    {
        std::vector<HidGameControllerProvider> providers;
        {
            std::lock_guard lock(s_mutex);
            std::erase_if(s_providers, [](const auto& provider) { return !provider.IsConnected(); });
            providers = s_providers;
        }
        for (auto&& provider : providers)
        {
            if (provider.HardwareProductId() != productId || calibrationReport.empty())
                continue;
            try
            {
                // the provider handles the report ID separately
                std::vector<uint8_t> data(calibrationReport.size() - 1);
                provider.GetFeatureReport(calibrationReport[0], data);
                if (std::ranges::equal(data, calibrationReport.subspan(1)))
                    return provider;
            }
            catch (const winrt::hresult_error&)
            {
                // the controller was just removed
            }
        }
        return nullptr;
    }

    winrt::Windows::Foundation::IInspectable CreateGameController(const IGameControllerProvider& provider)
    {
        if (auto hidProvider = provider.try_as<HidGameControllerProvider>())
        {
            std::lock_guard lock(s_mutex);
            s_providers.emplace_back(hidProvider);
        }
        return winrt::make<InputSink>();
    }
    void OnGameControllerAdded(const IGameController&) {}
    void OnGameControllerRemoved(const IGameController&) {}

private:
    static inline std::mutex s_mutex;
    static inline std::vector<uint16_t> s_productIds;
    static inline std::vector<HidGameControllerProvider> s_providers;
};

class HidGamepadWinRT : public HidGamepad
{
    // Shared with the callbacks, which are called on system threads and may outlive the reader.
    struct State
    {
        explicit State(uint16_t id) : productId(id), parser(id) {}

        const uint16_t productId;

        std::mutex mutex;
        PlayStationPad::MotionParser parser;
        winrt::hstring deviceId;
        HidDevice device{nullptr};
        bool isClosed = false;

        // written before the device is set, then constant
        std::vector<uint8_t> calibrationReport;
        size_t outputSize = 0;

        HidGameControllerProvider provider{nullptr};  // only used while sending
        std::pair<uint8_t, uint8_t> wantedVibration;
        bool isVibrationRequested = false;
        bool isSending            = false;
    };

public:
    HidGamepadWinRT(uint16_t vendorId, uint16_t productId) : _state(std::make_shared<State>(productId))
    {
        openDevice(_state, vendorId, productId);
    }

    ~HidGamepadWinRT() override
    {
        {
            std::lock_guard lock(_state->mutex);
            _state->isClosed        = true;
            _state->wantedVibration = {uint8_t{0}, uint8_t{0}};
            _state->isVibrationRequested |= isVibrating();  // the last request may not have been sent yet
        }
        release(_state->deviceId);
        // stops the vibration and closes the device
        sendVibrations(_state);
    }

    bool readMotion(Controller::MotionStatus& status) override
    {
        std::lock_guard lock(_state->mutex);
        return _state->parser.consume(status);
    }

protected:
    bool sendVibration(uint8_t left, uint8_t right) override
    {
        {
            std::lock_guard lock(_state->mutex);
            _state->wantedVibration      = {left, right};
            _state->isVibrationRequested = true;
        }
        sendVibrations(_state);
        return true;
    }

private:
    // Sends the last requested vibration. Only one report is sent at a time, so that they can't overtake each other.
    static winrt::fire_and_forget sendVibrations(std::shared_ptr<State> state)
    {
        HidDevice device{nullptr};
        {
            std::lock_guard lock(state->mutex);
            if (state->isSending || !state->device)
                co_return;
            state->isSending = true;
            device           = state->device;
        }
        co_await winrt::resume_background();  // sending blocks

        bool isClosing = false;
        while (true)
        {
            std::pair<uint8_t, uint8_t> vibration;
            {
                std::lock_guard lock(state->mutex);
                if (!state->isVibrationRequested)
                {
                    state->isSending = false;
                    isClosing        = state->isClosed;
                    if (isClosing)
                        state->device = nullptr;
                    break;
                }
                state->isVibrationRequested = false;
                vibration                   = state->wantedVibration;
            }

            try
            {
                if (!state->provider)
                    state->provider = ProviderFactory::find(state->productId, state->calibrationReport);
                auto report = PlayStationPad::makeVibrationReport(state->productId,
                                                                  state->outputSize > PlayStationPad::USB_REPORT_SIZE,
                                                                  vibration.first, vibration.second);
                if (state->provider && report.size() <= state->outputSize)
                {
                    report.resize(state->outputSize);
                    state->provider.SendOutputReport(
                        report[0], winrt::array_view<const uint8_t>(report.data() + 1, report.data() + report.size()));
                }
            }
            catch (const winrt::hresult_error& e)
            {
                state->provider = nullptr;
                AXLOGW("HidGamepad: Can't set the vibration: {}", winrt::to_string(e.message()));
            }
        }

        // not while holding the lock, a callback may be waiting for it
        if (isClosing)
            device.Close();
    }

    static bool acquire(const winrt::hstring& deviceId)
    {
        std::lock_guard lock(s_usedIdsMutex);
        if (std::ranges::find(s_usedIds, deviceId) != s_usedIds.end())
            return false;
        s_usedIds.emplace_back(deviceId);
        return true;
    }

    static void release(const winrt::hstring& deviceId)
    {
        std::lock_guard lock(s_usedIdsMutex);
        std::erase(s_usedIds, deviceId);
    }

    static winrt::fire_and_forget openDevice(std::shared_ptr<State> state, uint16_t vendorId, uint16_t productId)
    {
        try
        {
            ProviderFactory::registerFor(vendorId, productId);

            const auto selector = HidDevice::GetDeviceSelector(0x01, 0x05, vendorId, productId);  // gamepads
            const auto infos    = co_await DeviceInformation::FindAllAsync(selector);

            winrt::hstring deviceId;
            for (auto&& info : infos)
            {
                std::lock_guard lock(state->mutex);
                if (state->isClosed)
                    co_return;
                if (acquire(info.Id()))
                {
                    deviceId = state->deviceId = info.Id();
                    break;
                }
            }

            HidDevice device{nullptr};
            if (!deviceId.empty())
                device = co_await HidDevice::FromIdAsync(deviceId, FileAccessMode::Read);
            if (!device)
            {
                AXLOGW(
                    "HidGamepad: Can't open the controller, does the Package.appxmanifest have the "
                    "humaninterfacedevice capability?");
                co_return;
            }

            const auto [first, second] = PlayStationPad::MotionParser::getCalibrationReportIds(productId);
            bool isCalibrated          = false;
            for (auto reportId : {first, second})
            {
                if (reportId == 0 || isCalibrated)
                    continue;
                try
                {
                    const auto report = co_await device.GetFeatureReportAsync(reportId);
                    const auto data   = report.Data();
                    std::lock_guard lock(state->mutex);
                    isCalibrated = state->parser.setCalibration(toSpan(data));
                    state->calibrationReport.assign(toSpan(data).begin(), toSpan(data).end());
                }
                catch (const winrt::hresult_error&)
                {
                    // the controller does not have this report
                }
            }
            if (!isCalibrated)
                AXLOGW("HidGamepad: No calibration available, using nominal values");

            // Windows creates the providers asynchronously.
            state->outputSize = device.CreateOutputReport().Data().Length();
            for (int i = 0; i < 20 && !state->provider; ++i)
            {
                state->provider = ProviderFactory::find(productId, state->calibrationReport);
                if (!state->provider)
                    co_await winrt::resume_after(50ms);
            }

            bool isOpen;
            {
                std::lock_guard lock(state->mutex);
                isOpen = !state->isClosed;
                if (isOpen)
                {
                    device.InputReportReceived(
                        [weakState = std::weak_ptr(state)](auto&&, const HidInputReportReceivedEventArgs& args) {
                        if (auto state = weakState.lock())
                        {
                            const auto data = args.Report().Data();
                            std::lock_guard lock(state->mutex);
                            state->parser.addReport(toSpan(data));
                        }
                    });
                    state->device = device;
                }
            }
            if (isOpen)
                sendVibrations(state);  // it may have been requested while opening
            else
                device.Close();
        }
        catch (const winrt::hresult_error& e)
        {
            AXLOGW("HidGamepad: Can't read the controller: {}", winrt::to_string(e.message()));
        }
    }

    static inline std::mutex s_usedIdsMutex;
    static inline std::vector<winrt::hstring> s_usedIds;

    std::shared_ptr<State> _state;
};

}  // namespace

std::unique_ptr<HidGamepad> HidGamepad::open(uint16_t vendorId, uint16_t productId)
{
    return std::make_unique<HidGamepadWinRT>(vendorId, productId);
}

}  // namespace ax
