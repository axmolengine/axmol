/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/base/Controller.h"

#if (AX_TARGET_PLATFORM == AX_PLATFORM_WINRT)

#    include <algorithm>
#    include <array>
#    include <atomic>
#    include <cmath>
#    include <vector>
#    include <winrt/Windows.Foundation.h>
#    include <winrt/Windows.Foundation.Collections.h>
#    include <winrt/Windows.Gaming.Input.h>
#    include "axmol/base/Macros.h"
#    include "axmol/base/Director.h"
#    include "axmol/base/Scheduler.h"
#    include "axmol/base/ControllerEvent.h"
#    include "axmol/tlx/format.hpp"

namespace ax
{

namespace
{

using winrt::Windows::Gaming::Input::Gamepad;
using winrt::Windows::Gaming::Input::GamepadButtons;
using winrt::Windows::Gaming::Input::GamepadReading;
using winrt::Windows::Gaming::Input::GamepadVibration;
using winrt::Windows::Gaming::Input::RawGameController;

constexpr float kAxisEpsilon     = 0.001f;
constexpr float kTriggerDeadzone = 0.01f;

struct WinRTButtonMapping
{
    GamepadButtons flag;
    Controller::Key axKey;
};

constexpr std::array<WinRTButtonMapping, 14> kWinRTButtons = {{
    {GamepadButtons::A, Controller::Key::BUTTON_A},
    {GamepadButtons::B, Controller::Key::BUTTON_B},
    {GamepadButtons::X, Controller::Key::BUTTON_X},
    {GamepadButtons::Y, Controller::Key::BUTTON_Y},
    {GamepadButtons::DPadUp, Controller::Key::BUTTON_DPAD_UP},
    {GamepadButtons::DPadDown, Controller::Key::BUTTON_DPAD_DOWN},
    {GamepadButtons::DPadLeft, Controller::Key::BUTTON_DPAD_LEFT},
    {GamepadButtons::DPadRight, Controller::Key::BUTTON_DPAD_RIGHT},
    {GamepadButtons::LeftShoulder, Controller::Key::BUTTON_LEFT_SHOULDER},
    {GamepadButtons::RightShoulder, Controller::Key::BUTTON_RIGHT_SHOULDER},
    {GamepadButtons::LeftThumbstick, Controller::Key::BUTTON_LEFT_THUMBSTICK},
    {GamepadButtons::RightThumbstick, Controller::Key::BUTTON_RIGHT_THUMBSTICK},
    {GamepadButtons::Menu, Controller::Key::BUTTON_START},
    {GamepadButtons::View, Controller::Key::BUTTON_SELECT},
}};

void resolveGamepadIdentity(Gamepad const& gamepad, int deviceId, std::string& outName, std::string& outGuid)
{
    outName = fmt::format("Xbox Gamepad #{}", deviceId + 1);
    outGuid.clear();

    try
    {
        if (auto raw = RawGameController::FromGameController(gamepad))
        {
            auto displayName = raw.DisplayName();
            if (!displayName.empty())
                outName = winrt::to_string(displayName);

            const auto vid = raw.HardwareVendorId();
            const auto pid = raw.HardwareProductId();
            if (vid != 0 || pid != 0)
                outGuid = fmt::format("winrt:{:04x}:{:04x}", vid, pid);
        }
    }
    catch (...)
    {}
}

bool hasButton(GamepadButtons buttons, GamepadButtons flag)
{
    return (buttons & flag) == flag;
}

}  // namespace

class AX_DLL ControllerImpl
{
public:
    explicit ControllerImpl(Controller* controller) : _controller(controller) {}

    ~ControllerImpl()
    {
        if (_controller == nullptr)
        {
            if (_addedToken)
            {
                Gamepad::GamepadAdded(_addedToken);
                _addedToken = {};
            }
            if (_removedToken)
            {
                Gamepad::GamepadRemoved(_removedToken);
                _removedToken = {};
            }
            _discovering = false;

            auto controllers = std::move(Controller::s_allController);
            Controller::s_allController.clear();
            for (auto controller : controllers)
                delete controller;
        }
        else
        {
            if (_gamepad)
            {
                try
                {
                    _gamepad.Vibration(GamepadVibration{0.0, 0.0, 0.0, 0.0});
                }
                catch (...)
                {}
                _gamepad = nullptr;
            }
        }
    }

    static ControllerImpl& getManager()
    {
        static ControllerImpl manager(nullptr);
        return manager;
    }

    static std::vector<Controller*>::iterator findControllerByGamepad(Gamepad const& gamepad)
    {
        return std::find_if(Controller::s_allController.begin(), Controller::s_allController.end(),
                            [&gamepad](Controller* c) { return c->_impl && c->_impl->_gamepad == gamepad; });
    }

    static int allocateDeviceId()
    {
        for (int id = 0; id < 16; ++id)
        {
            if (Controller::getControllerByDeviceId(id) == nullptr)
                return id;
        }
        return static_cast<int>(Controller::s_allController.size());
    }

    static void emitButton(Controller* controller, int keyCode, bool isPressed)
    {
        // Held buttons are dispatched every frame so ControllerEventListener can emit onKeyRepeat.
        if (isPressed || controller->getKeyStatus(keyCode).isPressed)
        {
            controller->onButtonEvent(keyCode, isPressed, isPressed ? 1.0f : 0.0f, false);
        }
    }

    static void emitAxisIfChanged(Controller* controller, int axisCode, float value)
    {
        const auto& prev      = controller->getKeyStatus(axisCode);
        const bool snapToZero = (value == 0.0f && prev.value != 0.0f);
        if (snapToZero || std::fabs(value - prev.value) > kAxisEpsilon)
        {
            controller->onAxisEvent(axisCode, value, true);
        }
    }

    bool shouldContinuePolling() const { return _discovering && !_stopPending; }

    void attachGamepad(Gamepad const& gamepad)
    {
        if (!gamepad || findControllerByGamepad(gamepad) != Controller::s_allController.end())
            return;

        const int deviceId            = allocateDeviceId();
        auto controller               = new Controller();
        controller->_deviceId         = deviceId;
        resolveGamepadIdentity(gamepad, deviceId, controller->_deviceName, controller->_deviceGuid);
        controller->_impl->_gamepad   = gamepad;
        controller->_impl->_connected = true;

        Controller::s_allController.emplace_back(controller);
        controller->onConnected();
    }

    void refreshControllers()
    {
        std::vector<Gamepad> activeGamepads;
        try
        {
            auto gamepads = Gamepad::Gamepads();
            activeGamepads.reserve(gamepads.Size());
            for (auto const& gp : gamepads)
                activeGamepads.push_back(gp);
        }
        catch (...)
        {
            return;
        }

        // Detach controllers no longer present in the authoritative OS list first.
        std::vector<Controller*> removed;
        for (auto controller : Controller::s_allController)
        {
            if (!controller->_impl || !controller->_impl->_gamepad)
                continue;
            auto it = std::find(activeGamepads.begin(), activeGamepads.end(), controller->_impl->_gamepad);
            if (it == activeGamepads.end())
                removed.push_back(controller);
        }

        for (auto controller : removed)
        {
            if (!shouldContinuePolling())
                return;

            auto iter = std::find(Controller::s_allController.begin(), Controller::s_allController.end(), controller);
            if (iter == Controller::s_allController.end())
                continue;

            Controller::s_allController.erase(iter);
            controller->_impl->_connected = false;
            controller->onDisconnected();
        }

        // Attach newly discovered gamepads.
        for (auto const& gp : activeGamepads)
        {
            if (!shouldContinuePolling())
                return;
            attachGamepad(gp);
        }
    }

    void pollController(Controller* controller)
    {
        auto impl = controller->_impl;
        if (!impl || !impl->_gamepad)
            return;

        GamepadReading reading{};
        try
        {
            reading = impl->_gamepad.GetCurrentReading();
        }
        catch (...)
        {
            return;
        }

        for (const auto& mapping : kWinRTButtons)
        {
            if (!shouldContinuePolling())
                return;
            emitButton(controller, mapping.axKey, hasButton(reading.Buttons, mapping.flag));
        }

        if (!shouldContinuePolling())
            return;

        const float deadzone = controller->getDeadzone();
        // Windows::Gaming::Input reports +Y as up; negate Y to match Axmol's cross-platform convention (-1 = up, +1 = down).
        float lx = static_cast<float>(reading.LeftThumbstickX);
        float ly = static_cast<float>(-reading.LeftThumbstickY);
        float rx = static_cast<float>(reading.RightThumbstickX);
        float ry = static_cast<float>(-reading.RightThumbstickY);

        Controller::applyRadialDeadzone(lx, ly, deadzone);
        Controller::applyRadialDeadzone(rx, ry, deadzone);

        emitAxisIfChanged(controller, Controller::Key::JOYSTICK_LEFT_X, lx);
        if (!shouldContinuePolling())
            return;
        emitAxisIfChanged(controller, Controller::Key::JOYSTICK_LEFT_Y, ly);
        if (!shouldContinuePolling())
            return;
        emitAxisIfChanged(controller, Controller::Key::JOYSTICK_RIGHT_X, rx);
        if (!shouldContinuePolling())
            return;
        emitAxisIfChanged(controller, Controller::Key::JOYSTICK_RIGHT_Y, ry);
        if (!shouldContinuePolling())
            return;

        auto filterTrigger = [](double raw) -> float {
            float clamped = std::clamp(static_cast<float>(raw), 0.0f, 1.0f);
            return clamped < kTriggerDeadzone ? 0.0f : clamped;
        };

        emitAxisIfChanged(controller, Controller::Key::AXIS_LEFT_TRIGGER, filterTrigger(reading.LeftTrigger));
        if (!shouldContinuePolling())
            return;
        emitAxisIfChanged(controller, Controller::Key::AXIS_RIGHT_TRIGGER, filterTrigger(reading.RightTrigger));
    }

    void update(float /*dt*/)
    {
        _updating = true;

        if (_gamepadsChanged.exchange(false, std::memory_order_acq_rel))
            refreshControllers();

        // Copy pointers in case a listener stops discovery or disconnects during dispatch.
        auto snapshot = Controller::s_allController;
        for (auto controller : snapshot)
        {
            if (!shouldContinuePolling())
                break;

            if (std::find(Controller::s_allController.begin(), Controller::s_allController.end(), controller) !=
                Controller::s_allController.end())
            {
                pollController(controller);
            }
        }

        _updating = false;
        if (_stopPending)
        {
            _stopPending = false;
            stopDiscovery();
        }
    }

    void startDiscovery()
    {
        if (_discovering)
        {
            _stopPending = false;
            if (auto director = Director::getInstance())
            {
                if (auto scheduler = director->getScheduler())
                    scheduler->scheduleUpdate(this, 0, false);
            }
            return;
        }

        _discovering = true;
        _stopPending = false;
        _gamepadsChanged.store(false, std::memory_order_release);

        _addedToken = Gamepad::GamepadAdded([this](winrt::Windows::Foundation::IInspectable const&, Gamepad const&) {
            _gamepadsChanged.store(true, std::memory_order_release);
        });

        _removedToken =
            Gamepad::GamepadRemoved([this](winrt::Windows::Foundation::IInspectable const&, Gamepad const&) {
            _gamepadsChanged.store(true, std::memory_order_release);
        });

        _updating = true;
        refreshControllers();
        _updating = false;
        if (_stopPending)
        {
            _stopPending = false;
            stopDiscovery();
            return;
        }

        Director::getInstance()->getScheduler()->scheduleUpdate(this, 0, false);
    }

    void stopDiscovery()
    {
        if (!_discovering)
            return;

        if (_updating)
        {
            _stopPending = true;
            return;
        }

        _discovering = false;
        _stopPending = false;
        _gamepadsChanged.store(false, std::memory_order_release);

        if (_addedToken)
        {
            Gamepad::GamepadAdded(_addedToken);
            _addedToken = {};
        }
        if (_removedToken)
        {
            Gamepad::GamepadRemoved(_removedToken);
            _removedToken = {};
        }

        if (auto director = Director::getInstance())
        {
            if (auto scheduler = director->getScheduler())
                scheduler->unscheduleUpdate(this);
        }

        auto controllers = std::move(Controller::s_allController);
        Controller::s_allController.clear();
        for (auto controller : controllers)
            delete controller;
    }

    bool isConnected() const { return _connected && _gamepad != nullptr; }

    bool supportsVibration() const { return _gamepad != nullptr; }

    bool setVibration(const Controller::Vibration& vibration)
    {
        if (!_gamepad)
            return false;

        try
        {
            GamepadVibration vib{};
            vib.LeftMotor    = std::clamp(vibration.leftMotor, 0.0f, 1.0f);
            vib.RightMotor   = std::clamp(vibration.rightMotor, 0.0f, 1.0f);
            vib.LeftTrigger  = std::clamp(vibration.leftTrigger, 0.0f, 1.0f);
            vib.RightTrigger = std::clamp(vibration.rightTrigger, 0.0f, 1.0f);
            _gamepad.Vibration(vib);
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

private:
    Controller* _controller = nullptr;
    Gamepad _gamepad{nullptr};
    bool _connected   = false;
    bool _discovering = false;
    bool _updating    = false;
    bool _stopPending = false;

    std::atomic<bool> _gamepadsChanged{false};
    winrt::event_token _addedToken{};
    winrt::event_token _removedToken{};
};

void Controller::startDiscoveryController()
{
    ControllerImpl::getManager().startDiscovery();
}

void Controller::stopDiscoveryController()
{
    ControllerImpl::getManager().stopDiscovery();
}

void Controller::registerListeners() {}

bool Controller::isConnected() const
{
    return _impl != nullptr && _impl->isConnected();
}

void Controller::receiveExternalKeyEvent(int /*externalKeyCode*/, bool /*receive*/) {}

bool Controller::supportsVibration() const
{
    return _impl != nullptr && _impl->supportsVibration();
}

bool Controller::setVibration(const Vibration& vibration)
{
    return _impl != nullptr && _impl->setVibration(vibration);
}

Controller::Controller()
    : _deviceId(-1)
    , _controllerTag(TAG_UNSET)
    , _impl(new ControllerImpl(this))
    , _eventDispatcher(nullptr)
    , _connectEvent(nullptr)
    , _keyEvent(nullptr)
    , _axisEvent(nullptr)
{
    init();
}

Controller::~Controller()
{
    delete _impl;
    delete _connectEvent;
    delete _keyEvent;
    delete _axisEvent;
}

}  // namespace ax

#endif  // (AX_TARGET_PLATFORM == AX_PLATFORM_WINRT)
