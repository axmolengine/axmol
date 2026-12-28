/****************************************************************************
  Copyright (c) 2014 cocos2d-x.org
  Copyright (c) 2014-2016 Chukong Technologies Inc.
  Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
  Copyright (c) 2017 Wilson E. Alvarez <wilson.e.alvarez1@gmail.com>
  Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/base/Controller.h"

#if (AX_TARGET_PLATFORM == AX_PLATFORM_LINUX || AX_TARGET_PLATFORM == AX_PLATFORM_WIN32)
#    include <algorithm>
#    include <array>
#    include <cmath>
#    include <string>
#    include <string_view>
#    include <tuple>
#    include "axmol/base/Macros.h"
#    include "axmol/base/Director.h"
#    include "axmol/base/Scheduler.h"
#    include "axmol/base/ControllerEvent.h"
#    include "glfw3.h"

#    if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
#        ifndef WIN32_LEAN_AND_MEAN
#            define WIN32_LEAN_AND_MEAN
#        endif
#        include <windows.h>
#        include <xinput.h>
#    elif AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
#        include <dirent.h>
#        include <fcntl.h>
#        include <linux/input.h>
#        include <stdint.h>
#        include <stdio.h>
#        include <string.h>
#        include <sys/ioctl.h>
#        include <unistd.h>
#    endif

namespace ax
{

namespace
{

constexpr float kAxisEpsilon     = 0.001f;
constexpr float kTriggerDeadzone = 0.01f;

struct GamepadButtonMapping
{
    int glfwButton;
    Controller::Key axKey;
};

constexpr std::array<GamepadButtonMapping, 15> kGamepadButtons = {{
    {GLFW_GAMEPAD_BUTTON_A, Controller::Key::BUTTON_A},
    {GLFW_GAMEPAD_BUTTON_B, Controller::Key::BUTTON_B},
    {GLFW_GAMEPAD_BUTTON_X, Controller::Key::BUTTON_X},
    {GLFW_GAMEPAD_BUTTON_Y, Controller::Key::BUTTON_Y},
    {GLFW_GAMEPAD_BUTTON_LEFT_BUMPER, Controller::Key::BUTTON_LEFT_SHOULDER},
    {GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER, Controller::Key::BUTTON_RIGHT_SHOULDER},
    {GLFW_GAMEPAD_BUTTON_BACK, Controller::Key::BUTTON_SELECT},
    {GLFW_GAMEPAD_BUTTON_START, Controller::Key::BUTTON_START},
    {GLFW_GAMEPAD_BUTTON_GUIDE, Controller::Key::BUTTON_PAUSE},
    {GLFW_GAMEPAD_BUTTON_LEFT_THUMB, Controller::Key::BUTTON_LEFT_THUMBSTICK},
    {GLFW_GAMEPAD_BUTTON_RIGHT_THUMB, Controller::Key::BUTTON_RIGHT_THUMBSTICK},
    {GLFW_GAMEPAD_BUTTON_DPAD_UP, Controller::Key::BUTTON_DPAD_UP},
    {GLFW_GAMEPAD_BUTTON_DPAD_RIGHT, Controller::Key::BUTTON_DPAD_RIGHT},
    {GLFW_GAMEPAD_BUTTON_DPAD_DOWN, Controller::Key::BUTTON_DPAD_DOWN},
    {GLFW_GAMEPAD_BUTTON_DPAD_LEFT, Controller::Key::BUTTON_DPAD_LEFT},
}};

#    if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
class XInputRumbleLoader
{
public:
    static XInputRumbleLoader& instance()
    {
        static XInputRumbleLoader loader;
        return loader;
    }

    bool isAvailable() const { return _getState != nullptr && _setState != nullptr; }

    bool isUserConnected(DWORD userIndex) const
    {
        if (!_getState || userIndex >= XUSER_MAX_COUNT)
            return false;
        XINPUT_STATE state{};
        return _getState(userIndex, &state) == ERROR_SUCCESS;
    }

    bool setVibration(DWORD userIndex, float leftMotor, float rightMotor) const
    {
        if (!_setState || userIndex >= XUSER_MAX_COUNT)
            return false;

        XINPUT_VIBRATION vib{};
        vib.wLeftMotorSpeed  = static_cast<WORD>(std::clamp(leftMotor, 0.0f, 1.0f) * 65535.0f);
        vib.wRightMotorSpeed = static_cast<WORD>(std::clamp(rightMotor, 0.0f, 1.0f) * 65535.0f);
        return _setState(userIndex, &vib) == ERROR_SUCCESS;
    }

private:
    using PFN_XInputGetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    using PFN_XInputSetState = DWORD(WINAPI*)(DWORD, XINPUT_VIBRATION*);

    XInputRumbleLoader()
    {
        constexpr const wchar_t* kDlls[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
        for (const auto* dll : kDlls)
        {
            _module = LoadLibraryW(dll);
            if (_module)
            {
                _getState = reinterpret_cast<PFN_XInputGetState>(GetProcAddress(_module, "XInputGetState"));
                _setState = reinterpret_cast<PFN_XInputSetState>(GetProcAddress(_module, "XInputSetState"));
                if (_getState && _setState)
                    break;
                FreeLibrary(_module);
                _module   = nullptr;
                _getState = nullptr;
                _setState = nullptr;
            }
        }
    }

    ~XInputRumbleLoader()
    {
        if (_module)
            FreeLibrary(_module);
    }

    HMODULE _module              = nullptr;
    PFN_XInputGetState _getState = nullptr;
    PFN_XInputSetState _setState = nullptr;
};
#    elif AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
bool isBitSet(unsigned long bit, const unsigned char* array)
{
    return (array[bit / 8] & (1u << (bit % 8))) != 0;
}

std::string buildLinuxEvdevGuid(const struct input_id& id, const char* name)
{
    char guid[33] = "";
    if (id.vendor && id.product && id.version)
    {
        snprintf(guid, sizeof(guid), "%02x%02x0000%02x%02x0000%02x%02x0000%02x%02x0000", id.bustype & 0xff,
                 id.bustype >> 8, id.vendor & 0xff, id.vendor >> 8, id.product & 0xff, id.product >> 8,
                 id.version & 0xff, id.version >> 8);
    }
    else
    {
        unsigned char padded[11] = {};
        if (name)
            strncpy(reinterpret_cast<char*>(padded), name, sizeof(padded));
        snprintf(guid, sizeof(guid), "%02x%02x0000%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x00", id.bustype & 0xff,
                 id.bustype >> 8, padded[0], padded[1], padded[2], padded[3], padded[4], padded[5], padded[6],
                 padded[7], padded[8], padded[9], padded[10]);
    }
    return guid;
}
#    endif

std::string resolveDeviceName(int deviceId, bool isGamepad)
{
    if (isGamepad)
    {
        if (const auto* gamepadName = glfwGetGamepadName(deviceId))
            return gamepadName;
    }

    if (const auto* joystickName = glfwGetJoystickName(deviceId))
        return joystickName;

    return "Unknown Controller";
}

std::string resolveDeviceGuid(int deviceId)
{
    if (const auto* guid = glfwGetJoystickGUID(deviceId))
        return guid;

    return {};
}

}  // namespace

class AX_DLL ControllerImpl
{
public:
    explicit ControllerImpl(Controller* controller) : _controller(controller) {}

    ~ControllerImpl()
    {
        // Only the manager instance (with _controller == nullptr) owns global cleanup on exit.
        if (_controller == nullptr)
        {
            if (_discovering)
            {
                _discovering = false;
                glfwSetJoystickCallback(nullptr);
            }

            auto controllers = std::move(Controller::s_allController);
            Controller::s_allController.clear();
            for (auto controller : controllers)
                delete controller;
        }
        else
        {
            shutdownRumble();
        }
    }

    static ControllerImpl& getManager()
    {
        static ControllerImpl manager(nullptr);
        return manager;
    }

    static std::vector<Controller*>::iterator findController(int deviceId)
    {
        return std::find_if(Controller::s_allController.begin(), Controller::s_allController.end(),
                            [deviceId](Controller* controller) { return deviceId == controller->_deviceId; });
    }

    static void initRumbleBackend(Controller* controller)
    {
        auto impl = controller->_impl;
#    if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
        impl->_xinputIndex = -1;

        auto& loader = XInputRumbleLoader::instance();
        if (!loader.isAvailable())
            return;

        if (controller->_deviceGuid.rfind("78696e707574", 0) != 0)
            return;

        // GLFW enumerates XInput slots 0..3 in ascending order using the "78696e707574" ("xinput") GUID prefix.
        std::array<bool, XUSER_MAX_COUNT> used{};
        for (auto existing : Controller::s_allController)
        {
            if (existing != controller && existing->_impl && existing->_impl->_xinputIndex >= 0 &&
                existing->_impl->_xinputIndex < XUSER_MAX_COUNT)
            {
                used[existing->_impl->_xinputIndex] = true;
            }
        }

        for (DWORD idx = 0; idx < XUSER_MAX_COUNT; ++idx)
        {
            if (!used[idx] && loader.isUserConnected(idx))
            {
                impl->_xinputIndex = static_cast<int>(idx);
                break;
            }
        }
#    elif AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
        impl->shutdownRumble();
        if (controller->_deviceGuid.empty())
            return;

        DIR* dir = opendir("/dev/input");
        if (!dir)
            return;

        while (auto entry = readdir(dir))
        {
            if (strncmp(entry->d_name, "event", 5) != 0)
                continue;

            std::string path = std::string("/dev/input/") + entry->d_name;

            bool alreadyClaimed = false;
            for (auto existing : Controller::s_allController)
            {
                if (existing != controller && existing->_impl && existing->_impl->_evdevPath == path)
                {
                    alreadyClaimed = true;
                    break;
                }
            }
            if (alreadyClaimed)
                continue;

            int fd = open(path.c_str(), O_RDWR | O_NONBLOCK);
            if (fd < 0)
                continue;

            unsigned char ffBits[(FF_CNT + 7) / 8] = {};
            struct input_id id{};
            char name[256] = "";
            bool matched   = false;

            if (ioctl(fd, EVIOCGBIT(EV_FF, sizeof(ffBits)), ffBits) >= 0 && isBitSet(FF_RUMBLE, ffBits) &&
                ioctl(fd, EVIOCGID, &id) >= 0)
            {
                if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) < 0)
                    strncpy(name, "Unknown", sizeof(name) - 1);

                if (buildLinuxEvdevGuid(id, name) == controller->_deviceGuid)
                    matched = true;
            }

            if (matched)
            {
                impl->_evdevFd    = fd;
                impl->_ffEffectId = -1;
                impl->_evdevPath  = std::move(path);
                break;
            }

            close(fd);
        }

        closedir(dir);
#    else
        (void)impl;
#    endif
    }

    void shutdownRumble()
    {
#    if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
        if (_xinputIndex >= 0)
        {
            XInputRumbleLoader::instance().setVibration(static_cast<DWORD>(_xinputIndex), 0.0f, 0.0f);
            _xinputIndex = -1;
        }
#    elif AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
        if (_evdevFd >= 0)
        {
            if (_ffEffectId >= 0)
            {
                struct input_event stop{};
                stop.type   = EV_FF;
                stop.code   = static_cast<uint16_t>(_ffEffectId);
                stop.value  = 0;
                std::ignore = write(_evdevFd, &stop, sizeof(stop));
                ioctl(_evdevFd, EVIOCRMFF, _ffEffectId);
                _ffEffectId = -1;
            }
            close(_evdevFd);
            _evdevFd = -1;
        }
        _evdevPath.clear();
#    endif
    }

    bool supportsVibration() const
    {
#    if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
        return _xinputIndex >= 0 && XInputRumbleLoader::instance().isAvailable();
#    elif AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
        return _evdevFd >= 0;
#    else
        return false;
#    endif
    }

    bool setVibration(const Controller::Vibration& vibration)
    {
#    if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
        if (_xinputIndex < 0)
            return false;
        return XInputRumbleLoader::instance().setVibration(static_cast<DWORD>(_xinputIndex), vibration.leftMotor,
                                                           vibration.rightMotor);
#    elif AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
        if (_evdevFd < 0)
            return false;

        const auto strong = static_cast<uint16_t>(std::clamp(vibration.leftMotor, 0.0f, 1.0f) * 65535.0f);
        const auto weak   = static_cast<uint16_t>(std::clamp(vibration.rightMotor, 0.0f, 1.0f) * 65535.0f);

        if (strong == 0 && weak == 0)
        {
            if (_ffEffectId >= 0)
            {
                struct input_event stop{};
                stop.type  = EV_FF;
                stop.code  = static_cast<uint16_t>(_ffEffectId);
                stop.value = 0;
                return write(_evdevFd, &stop, sizeof(stop)) == static_cast<ssize_t>(sizeof(stop));
            }
            return true;
        }

        struct ff_effect effect{};
        effect.type                      = FF_RUMBLE;
        effect.id                        = static_cast<int16_t>(_ffEffectId);
        effect.u.rumble.strong_magnitude = strong;
        effect.u.rumble.weak_magnitude   = weak;
        effect.replay.length             = 0xFFFF;
        effect.replay.delay              = 0;

        if (ioctl(_evdevFd, EVIOCSFF, &effect) < 0)
            return false;

        _ffEffectId = effect.id;

        struct input_event play{};
        play.type  = EV_FF;
        play.code  = static_cast<uint16_t>(_ffEffectId);
        play.value = 1;
        return write(_evdevFd, &play, sizeof(play)) == static_cast<ssize_t>(sizeof(play));
#    else
        (void)vibration;
        return false;
#    endif
    }

    static void onConnected(int deviceId)
    {
        if (findController(deviceId) != Controller::s_allController.end())
            return;

        const bool isGamepad          = glfwJoystickIsGamepad(deviceId) == GLFW_TRUE;
        auto controller               = new Controller();
        controller->_deviceId         = deviceId;
        controller->_deviceName       = resolveDeviceName(deviceId, isGamepad);
        controller->_deviceGuid       = resolveDeviceGuid(deviceId);
        controller->_impl->_isGamepad = isGamepad;
        initRumbleBackend(controller);

        Controller::s_allController.emplace_back(controller);
        controller->onConnected();
    }

    static void onDisconnected(int deviceId)
    {
        auto iter = findController(deviceId);
        if (iter == Controller::s_allController.end())
            return;

        auto controller = *iter;
        Controller::s_allController.erase(iter);
        controller->onDisconnected();
    }

    static void handleConnectionsAndDisconnections(int deviceId, int event)
    {
        if (event == GLFW_CONNECTED)
        {
            onConnected(deviceId);
        }
        else if (event == GLFW_DISCONNECTED)
        {
            onDisconnected(deviceId);
        }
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

    void pollGamepad(Controller* controller, int deviceId)
    {
        GLFWgamepadstate state{};
        if (glfwGetGamepadState(deviceId, &state) != GLFW_TRUE)
            return;

        for (const auto& mapping : kGamepadButtons)
        {
            if (!shouldContinuePolling())
                return;
            const bool pressed = state.buttons[mapping.glfwButton] == GLFW_PRESS;
            emitButton(controller, mapping.axKey, pressed);
        }

        if (!shouldContinuePolling())
            return;

        const float deadzone = controller->getDeadzone();
        float lx             = state.axes[GLFW_GAMEPAD_AXIS_LEFT_X];
        float ly             = state.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
        float rx             = state.axes[GLFW_GAMEPAD_AXIS_RIGHT_X];
        float ry             = state.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y];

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

        // Normalize GLFW triggers from [-1.0, 1.0] to [0.0, 1.0] to match WinRT/Apple/Android.
        auto normalizeTrigger = [](float raw) -> float {
            float normalized = std::clamp((raw + 1.0f) * 0.5f, 0.0f, 1.0f);
            return normalized < kTriggerDeadzone ? 0.0f : normalized;
        };

        emitAxisIfChanged(controller, Controller::Key::AXIS_LEFT_TRIGGER,
                          normalizeTrigger(state.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER]));
        if (!shouldContinuePolling())
            return;
        emitAxisIfChanged(controller, Controller::Key::AXIS_RIGHT_TRIGGER,
                          normalizeTrigger(state.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER]));
    }

    void pollRawJoystick(Controller* controller, int deviceId)
    {
        int buttonCount = 0;
        if (const auto* buttons = glfwGetJoystickButtons(deviceId, &buttonCount))
        {
            for (int i = 0; i < buttonCount; ++i)
            {
                if (!shouldContinuePolling())
                    return;
                emitButton(controller, i, buttons[i] == GLFW_PRESS);
            }
        }

        int axisCount = 0;
        if (const auto* axes = glfwGetJoystickAxes(deviceId, &axisCount))
        {
            const float deadzone = controller->getDeadzone();
            for (int i = 0; i < axisCount; ++i)
            {
                if (!shouldContinuePolling())
                    return;
                emitAxisIfChanged(controller, i, Controller::applyDeadzone(axes[i], deadzone));
            }
        }
    }

    void update(float /*dt*/)
    {
        _updating = true;

        // Copy active list so callbacks that stop discovery or disconnect controllers cannot invalidate iteration.
        auto snapshot = Controller::s_allController;
        for (auto controller : snapshot)
        {
            if (!shouldContinuePolling())
                break;

            if (std::find(Controller::s_allController.begin(), Controller::s_allController.end(), controller) ==
                Controller::s_allController.end())
            {
                continue;
            }

            const int deviceId = controller->_deviceId;
            if (controller->_impl && controller->_impl->_isGamepad)
                pollGamepad(controller, deviceId);
            else
                pollRawJoystick(controller, deviceId);
        }

        _updating = false;
        if (_stopPending)
        {
            _stopPending = false;
            stopDiscovery();
        }
    }

    void refreshMappedDevices()
    {
        for (auto controller : Controller::s_allController)
        {
            if (!controller || !controller->_impl)
                continue;

            const int deviceId            = controller->_deviceId;
            const bool isGamepad          = glfwJoystickIsGamepad(deviceId) == GLFW_TRUE;
            controller->_impl->_isGamepad = isGamepad;
            controller->_deviceName       = resolveDeviceName(deviceId, isGamepad);
            controller->_deviceGuid       = resolveDeviceGuid(deviceId);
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
        _updating    = true;

        for (int deviceId = GLFW_JOYSTICK_1; deviceId <= GLFW_JOYSTICK_LAST; ++deviceId)
        {
            if (!shouldContinuePolling())
                break;
            if (glfwJoystickPresent(deviceId) == GLFW_TRUE)
                onConnected(deviceId);
        }

        _updating = false;
        if (_stopPending)
        {
            _stopPending = false;
            stopDiscovery();
            return;
        }

        glfwSetJoystickCallback(ControllerImpl::handleConnectionsAndDisconnections);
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
        glfwSetJoystickCallback(nullptr);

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

private:
    Controller* _controller = nullptr;
    bool _isGamepad         = false;
    bool _discovering       = false;
    bool _updating          = false;
    bool _stopPending       = false;
#    if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
    int _xinputIndex = -1;
#    elif AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
    int _evdevFd    = -1;
    int _ffEffectId = -1;
    std::string _evdevPath;
#    endif
};

bool Controller::updateGamepadMappings(std::string_view mappings)
{
    if (mappings.empty())
        return false;

    std::string nullTerminated(mappings);
    if (glfwUpdateGamepadMappings(nullTerminated.c_str()) != GLFW_TRUE)
        return false;

    ControllerImpl::getManager().refreshMappedDevices();
    return true;
}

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
    return glfwJoystickPresent(_deviceId) == GLFW_TRUE;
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

#endif  // (AX_TARGET_PLATFORM == AX_PLATFORM_LINUX || AX_TARGET_PLATFORM == AX_PLATFORM_WIN32)
