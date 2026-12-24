/****************************************************************************
  Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/base/Controller.h"

#if (AX_TARGET_PLATFORM == AX_PLATFORM_WINUWP)
#    include <algorithm>
#    include <atomic>
#    include <vector>

#    include <winrt/Windows.Foundation.h>
#    include <winrt/Windows.Foundation.Collections.h>
#    include <winrt/Windows.Gaming.Input.h>

#    include "axmol/base/ControllerEvent.h"
#    include "axmol/base/Director.h"
#    include "axmol/base/Logging.h"
#    include "axmol/base/Scheduler.h"

namespace ax
{

using winrt::Windows::Gaming::Input::Gamepad;
using winrt::Windows::Gaming::Input::GamepadButtons;
using winrt::Windows::Gaming::Input::RawGameController;

static constexpr std::string_view SCHEDULE_KEY = "ax_winrt_gamepad_poll";

static constexpr std::pair<GamepadButtons, Controller::Key> BUTTON_MAP[] = {
    {GamepadButtons::A, Controller::BUTTON_A},
    {GamepadButtons::B, Controller::BUTTON_B},
    {GamepadButtons::X, Controller::BUTTON_X},
    {GamepadButtons::Y, Controller::BUTTON_Y},
    {GamepadButtons::DPadUp, Controller::BUTTON_DPAD_UP},
    {GamepadButtons::DPadDown, Controller::BUTTON_DPAD_DOWN},
    {GamepadButtons::DPadLeft, Controller::BUTTON_DPAD_LEFT},
    {GamepadButtons::DPadRight, Controller::BUTTON_DPAD_RIGHT},
    {GamepadButtons::LeftShoulder, Controller::BUTTON_LEFT_SHOULDER},
    {GamepadButtons::RightShoulder, Controller::BUTTON_RIGHT_SHOULDER},
    {GamepadButtons::LeftThumbstick, Controller::BUTTON_LEFT_THUMBSTICK},
    {GamepadButtons::RightThumbstick, Controller::BUTTON_RIGHT_THUMBSTICK},
    {GamepadButtons::Menu, Controller::BUTTON_START},
    {GamepadButtons::View, Controller::BUTTON_SELECT},
};

class ControllerImpl
{
public:
    explicit ControllerImpl(const Gamepad& gamepad) : _gamepad(gamepad) {}

    static void start()
    {
        if (!s_listening)
        {
            // Raised on a system thread, so only flag the change and handle it on the axmol thread.
            auto onGamepadsChanged = [](auto&&, const Gamepad&) { s_gamepadsChanged = true; };
            s_addedToken           = Gamepad::GamepadAdded(onGamepadsChanged);
            s_removedToken         = Gamepad::GamepadRemoved(onGamepadsChanged);
            s_listening            = true;
        }

        refreshControllers();

        Director::getInstance()->getScheduler()->schedule([](float) { update(); }, &s_gamepadsChanged, 0, false,
                                                          SCHEDULE_KEY);
    }

    static void stop()
    {
        Director::getInstance()->getScheduler()->unschedule(SCHEDULE_KEY, &s_gamepadsChanged);

        if (s_listening)
        {
            Gamepad::GamepadAdded(s_addedToken);
            Gamepad::GamepadRemoved(s_removedToken);
            s_listening = false;
        }

        for (auto&& controller : Controller::s_allController)
            delete controller;
        Controller::s_allController.clear();
    }

private:
    static void update()
    {
        if (s_gamepadsChanged.exchange(false))
            refreshControllers();

        for (auto&& controller : Controller::s_allController)
            poll(controller);
    }

    static void refreshControllers()
    {
        std::vector<Gamepad> gamepads;
        for (auto&& gamepad : Gamepad::Gamepads())
            gamepads.emplace_back(gamepad);

        auto& controllers = Controller::s_allController;
        for (auto iter = controllers.begin(); iter != controllers.end();)
        {
            if (std::find(gamepads.begin(), gamepads.end(), (*iter)->_impl->_gamepad) == gamepads.end())
            {
                (*iter)->onDisconnected();
                iter = controllers.erase(iter);
            }
            else
                ++iter;
        }

        for (auto&& gamepad : gamepads)
        {
            if (std::none_of(controllers.begin(), controllers.end(),
                             [&](Controller* controller) { return controller->_impl->_gamepad == gamepad; }))
                connect(gamepad);
        }
    }

    static void connect(const Gamepad& gamepad)
    {
        int deviceId = 0;
        while (Controller::getControllerByDeviceId(deviceId))
            ++deviceId;

        auto rawController = RawGameController::FromGameController(gamepad);

        auto controller         = new Controller();
        controller->_impl       = new ControllerImpl(gamepad);
        controller->_deviceId   = deviceId;
        controller->_deviceName = rawController ? winrt::to_string(rawController.DisplayName()) : "Gamepad";
        Controller::s_allController.emplace_back(controller);

        AXLOGD("ControllerImpl: Gamepad connected: {}, id: {}", controller->_deviceName, deviceId);
        controller->onConnected();
    }

    static void poll(Controller* controller)
    {
        const auto reading = controller->_impl->_gamepad.GetCurrentReading();

        for (auto&& [button, key] : BUTTON_MAP)
        {
            const bool isPressed = (reading.Buttons & button) == button;
            // Held buttons are dispatched every frame, ControllerEventListener turns them into onKeyRepeat.
            if (isPressed || controller->getKeyStatus(key).isPressed)
                controller->onButtonEvent(key, isPressed, isPressed ? 1.0f : 0.0f, false);
        }

        // Windows reports stick up as positive, the other axmol backends report it as negative.
        pollAxis(controller, Controller::JOYSTICK_LEFT_X, reading.LeftThumbstickX);
        pollAxis(controller, Controller::JOYSTICK_LEFT_Y, -reading.LeftThumbstickY);
        pollAxis(controller, Controller::JOYSTICK_RIGHT_X, reading.RightThumbstickX);
        pollAxis(controller, Controller::JOYSTICK_RIGHT_Y, -reading.RightThumbstickY);
        pollAxis(controller, Controller::AXIS_LEFT_TRIGGER, reading.LeftTrigger);
        pollAxis(controller, Controller::AXIS_RIGHT_TRIGGER, reading.RightTrigger);
    }

    static void pollAxis(Controller* controller, Controller::Key key, double reading)
    {
        const auto value = static_cast<float>(reading);
        if (value != controller->getKeyStatus(key).value)
            controller->onAxisEvent(key, value, true);
    }

    Gamepad _gamepad;

    static inline std::atomic<bool> s_gamepadsChanged{false};
    static inline bool s_listening = false;
    static inline winrt::event_token s_addedToken;
    static inline winrt::event_token s_removedToken;
};

void Controller::startDiscoveryController()
{
    ControllerImpl::start();
}

void Controller::stopDiscoveryController()
{
    ControllerImpl::stop();
}

void Controller::registerListeners() {}

bool Controller::isConnected() const
{
    // Disconnected controllers are destroyed, so an existing instance is always connected.
    return true;
}

Controller::Controller()
    : _deviceId(0)
    , _controllerTag(TAG_UNSET)
    , _impl(nullptr)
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

#endif  // #if (AX_TARGET_PLATFORM == AX_PLATFORM_WINUWP)
