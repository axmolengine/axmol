/****************************************************************************
  Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/base/HidGamepad.h"

#include "axmol/base/Logging.h"
#include "axmol/base/PlayStationPad.h"

#include <algorithm>
#include <string>
#include <vector>

#include <Windows.h>
#include <cfgmgr32.h>
#include <hidsdi.h>

namespace ax
{

namespace
{

class HidGamepadWin32 : public HidGamepad
{
public:
    HidGamepadWin32(std::wstring path,
                    HANDLE device,
                    HANDLE readEvent,
                    HANDLE writeEvent,
                    const HIDP_CAPS& caps,
                    uint16_t productId)
        : _path(std::move(path))
        , _device(device)
        , _outputSize(caps.OutputReportByteLength)
        , _isBluetooth(caps.InputReportByteLength > PlayStationPad::USB_REPORT_SIZE)
        , _productId(productId)
        , _readBuffer(caps.InputReportByteLength)
        , _parser(productId)
    {
        _read.hEvent  = readEvent;
        _write.hEvent = writeEvent;
        s_usedPaths.emplace_back(_path);
    }

    ~HidGamepadWin32() override
    {
        if (isVibrating())
            sendVibration(0, 0);

        // the system may use the buffers until the operations have completed
        DWORD size = 0;
        finishWrite();
        if (_isReading)
        {
            CancelIoEx(_device, &_read);
            GetOverlappedResult(_device, &_read, &size, TRUE);
        }
        CloseHandle(_device);
        CloseHandle(_read.hEvent);
        CloseHandle(_write.hEvent);
        std::erase(s_usedPaths, _path);
    }

    static bool isUsed(const std::wstring& path) { return std::ranges::find(s_usedPaths, path) != s_usedPaths.end(); }

    void readCalibration(uint16_t productId, size_t featureSize)
    {
        const auto [first, second] = PlayStationPad::MotionParser::getCalibrationReportIds(productId);
        for (auto reportId : {first, second})
        {
            if (reportId == 0 || featureSize == 0)
                continue;
            std::vector<uint8_t> report(featureSize);
            report[0] = reportId;
            if (HidD_GetFeature(_device, report.data(), static_cast<ULONG>(report.size())) &&
                _parser.setCalibration(report))
                return;
        }
        AXLOGW("HidGamepad: No calibration available, using nominal values");
    }

    bool readMotion(Controller::MotionStatus& status) override
    {
        // The HID driver queues the reports, so take all which arrived since the last call. The limit only
        // prevents an endless loop.
        for (int i = 0; i < 2 * QUEUE_SIZE; ++i)
        {
            DWORD size = 0;
            if (!_isReading)
            {
                if (!ReadFile(_device, _readBuffer.data(), static_cast<DWORD>(_readBuffer.size()), nullptr, &_read) &&
                    GetLastError() != ERROR_IO_PENDING)
                    break;
                _isReading = true;
            }
            if (!GetOverlappedResult(_device, &_read, &size, FALSE))
            {
                _isReading = GetLastError() == ERROR_IO_INCOMPLETE;
                break;
            }
            _isReading = false;
            _parser.addReport({_readBuffer.data(), size});
        }
        return _parser.consume(status);
    }

    static constexpr int QUEUE_SIZE = 128;

protected:
    bool sendVibration(uint8_t left, uint8_t right) override
    {
        finishWrite();

        _writeBuffer = PlayStationPad::makeVibrationReport(_productId, _isBluetooth, left, right);
        if (_writeBuffer.size() > _outputSize)
            return false;
        _writeBuffer.resize(_outputSize);

        if (!WriteFile(_device, _writeBuffer.data(), static_cast<DWORD>(_writeBuffer.size()), nullptr, &_write) &&
            GetLastError() != ERROR_IO_PENDING)
            return false;
        _isWriting = true;
        return true;
    }

private:
    void finishWrite()
    {
        if (!_isWriting)
            return;
        // usually it has already completed, don't block the application if the controller does not respond
        DWORD size = 0;
        if (!GetOverlappedResultEx(_device, &_write, &size, 100, FALSE) &&
            (GetLastError() == WAIT_TIMEOUT || GetLastError() == ERROR_IO_INCOMPLETE))
        {
            CancelIoEx(_device, &_write);
            GetOverlappedResult(_device, &_write, &size, TRUE);
        }
        _isWriting = false;
    }

    static inline std::vector<std::wstring> s_usedPaths;

    std::wstring _path;
    HANDLE _device;
    size_t _outputSize;
    bool _isBluetooth;
    uint16_t _productId;

    OVERLAPPED _read = {};
    bool _isReading  = false;
    std::vector<uint8_t> _readBuffer;
    PlayStationPad::MotionParser _parser;

    OVERLAPPED _write = {};
    bool _isWriting   = false;
    std::vector<uint8_t> _writeBuffer;
};

std::vector<std::wstring> getHidPaths()
{
    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);

    std::vector<wchar_t> list;
    CONFIGRET result;
    do
    {
        ULONG size = 0;
        if (CM_Get_Device_Interface_List_SizeW(&size, &hidGuid, nullptr, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) !=
            CR_SUCCESS)
            return {};
        list.assign(size, L'\0');
        result =
            CM_Get_Device_Interface_ListW(&hidGuid, nullptr, list.data(), size, CM_GET_DEVICE_INTERFACE_LIST_PRESENT);
    } while (result == CR_BUFFER_SMALL);  // a device was added in between

    std::vector<std::wstring> paths;
    if (result == CR_SUCCESS)
    {
        for (const wchar_t* path = list.data(); *path; path += paths.back().size() + 1)
            paths.emplace_back(path);
    }
    return paths;
}

bool getGamepadCaps(HANDLE device, HIDP_CAPS& caps)
{
    PHIDP_PREPARSED_DATA preparsedData = nullptr;
    if (!HidD_GetPreparsedData(device, &preparsedData))
        return false;
    const bool success = HidP_GetCaps(preparsedData, &caps) == HIDP_STATUS_SUCCESS;
    HidD_FreePreparsedData(preparsedData);
    return success && caps.UsagePage == HID_USAGE_PAGE_GENERIC && caps.Usage == HID_USAGE_GENERIC_GAMEPAD;
}

}  // namespace

std::unique_ptr<HidGamepad> HidGamepad::open(uint16_t vendorId, uint16_t productId)
{
    for (auto&& path : getHidPaths())
    {
        if (HidGamepadWin32::isUsed(path))
            continue;

        HANDLE device = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (device == INVALID_HANDLE_VALUE)
            continue;  // e.g. keyboards and mice are locked by the system

        HIDD_ATTRIBUTES attributes = {sizeof(attributes)};
        HIDP_CAPS caps             = {};
        if (HidD_GetAttributes(device, &attributes) && attributes.VendorID == vendorId &&
            attributes.ProductID == productId && getGamepadCaps(device, caps))
        {
            HANDLE readEvent  = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            HANDLE writeEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            HidD_SetNumInputBuffers(device, HidGamepadWin32::QUEUE_SIZE);
            auto gamepad = std::make_unique<HidGamepadWin32>(path, device, readEvent, writeEvent, caps, productId);
            gamepad->readCalibration(productId, caps.FeatureReportByteLength);
            return gamepad;
        }
        CloseHandle(device);
    }
    return nullptr;
}

}  // namespace ax
