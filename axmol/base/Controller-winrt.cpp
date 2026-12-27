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
#    include "axmol/base/PlayStationPad.h"
#    include "axmol/base/Scheduler.h"

namespace ax
{

using winrt::Windows::Gaming::Input::GameControllerSwitchPosition;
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
    ControllerImpl(const Gamepad& gamepad, const RawGameController& rawController)
        : _gamepad(gamepad), _rawController(rawController)
    {}

    static void start()
    {
        if (!s_listening)
        {
            // Raised on a system thread, so only flag the change and handle it on the axmol thread.
            auto onGamepadsChanged = [](auto&&, auto&&) { s_gamepadsChanged = true; };
            s_addedToken           = Gamepad::GamepadAdded(onGamepadsChanged);
            s_removedToken         = Gamepad::GamepadRemoved(onGamepadsChanged);
            s_rawAddedToken        = RawGameController::RawGameControllerAdded(onGamepadsChanged);
            s_rawRemovedToken      = RawGameController::RawGameControllerRemoved(onGamepadsChanged);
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
            RawGameController::RawGameControllerAdded(s_rawAddedToken);
            RawGameController::RawGameControllerRemoved(s_rawRemovedToken);
            s_listening = false;
        }

        for (auto&& controller : Controller::s_allController)
            delete controller;
        Controller::s_allController.clear();
    }

    static bool setVibration(const Controller* controller, float left, float right)
    {
        const auto& gamepad = controller->_impl->_gamepad;
        if (!gamepad)
            return false;
        auto vibration       = gamepad.Vibration();
        vibration.LeftMotor  = left;
        vibration.RightMotor = right;
        gamepad.Vibration(vibration);
        return true;
    }

private:
    static void update()
    {
        if (s_gamepadsChanged.exchange(false))
            refreshControllers();

        for (auto&& controller : Controller::s_allController)
        {
            if (controller->_impl->_gamepad)
                poll(controller);
            else
                pollPlayStationPad(controller);
            controller->pollHid();
        }
    }

    static void refreshControllers()
    {
        std::vector<Gamepad> gamepads;
        for (auto&& gamepad : Gamepad::Gamepads())
            gamepads.emplace_back(gamepad);

        // Windows does not provide PlayStation controllers as Gamepad.
        std::vector<RawGameController> playStationPads;
        for (auto&& rawController : RawGameController::RawGameControllers())
        {
            if (PlayStationPad::hasMotionSensors(rawController.HardwareVendorId(), rawController.HardwareProductId()) &&
                !Gamepad::FromGameController(rawController))
                playStationPads.emplace_back(rawController);
        }

        auto isPresent = [&](const ControllerImpl* impl) {
            if (impl->_gamepad)
                return std::find(gamepads.begin(), gamepads.end(), impl->_gamepad) != gamepads.end();
            return std::find(playStationPads.begin(), playStationPads.end(), impl->_rawController) !=
                   playStationPads.end();
        };

        auto& controllers = Controller::s_allController;
        for (auto iter = controllers.begin(); iter != controllers.end();)
        {
            if (!isPresent((*iter)->_impl))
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
                connect(gamepad, RawGameController::FromGameController(gamepad));
        }

        for (auto&& rawController : playStationPads)
        {
            if (std::none_of(controllers.begin(), controllers.end(), [&](Controller* controller) {
                return controller->_impl->_rawController == rawController;
            }))
                connect(nullptr, rawController);
        }
    }

    static void connect(const Gamepad& gamepad, const RawGameController& rawController)
    {
        int deviceId = 0;
        while (Controller::getControllerByDeviceId(deviceId))
            ++deviceId;

        auto controller         = new Controller();
        controller->_impl       = new ControllerImpl(gamepad, rawController);
        controller->_deviceId   = deviceId;
        controller->_deviceName = rawController ? winrt::to_string(rawController.DisplayName()) : "Gamepad";
        if (rawController)
        {
            controller->_vendorId  = rawController.HardwareVendorId();
            controller->_productId = rawController.HardwareProductId();
        }
        if (!gamepad)  // the system only has a generic name
            controller->_deviceName = PlayStationPad::isDualSense(controller->_vendorId, controller->_productId)
                                          ? "DualSense Wireless Controller"
                                          : "DualShock 4 Wireless Controller";
        Controller::s_allController.emplace_back(controller);

        AXLOGD("ControllerImpl: Gamepad connected: {}, id: {}", controller->_deviceName, deviceId);
        controller->onConnected();
    }

    static void poll(Controller* controller)
    {
        const auto reading = controller->_impl->_gamepad.GetCurrentReading();

        for (auto&& [button, key] : BUTTON_MAP)
        {
            pollButton(controller, key, (reading.Buttons & button) == button);
        }

        // Windows reports stick up as positive, the other axmol backends report it as negative.
        pollAxis(controller, Controller::JOYSTICK_LEFT_X, reading.LeftThumbstickX);
        pollAxis(controller, Controller::JOYSTICK_LEFT_Y, -reading.LeftThumbstickY);
        pollAxis(controller, Controller::JOYSTICK_RIGHT_X, reading.RightThumbstickX);
        pollAxis(controller, Controller::JOYSTICK_RIGHT_Y, -reading.RightThumbstickY);
        pollAxis(controller, Controller::AXIS_LEFT_TRIGGER, reading.LeftTrigger);
        pollAxis(controller, Controller::AXIS_RIGHT_TRIGGER, reading.RightTrigger);
    }

    static void pollPlayStationPad(Controller* controller)
    {
        const auto& rawController = controller->_impl->_rawController;

        bool buttons[32]                         = {};
        double axes[8]                           = {};
        GameControllerSwitchPosition switches[1] = {};

        const auto buttonCount = static_cast<uint32_t>(rawController.ButtonCount());
        const auto axisCount   = static_cast<uint32_t>(rawController.AxisCount());
        const auto switchCount = static_cast<uint32_t>(rawController.SwitchCount());
        if (buttonCount > std::size(buttons) || axisCount > std::size(axes) || switchCount > std::size(switches))
            return;

        // The timestamp is 0 until the first input was received, the axes are not centered then.
        if (rawController.GetCurrentReading(winrt::array_view<bool>(buttons, buttonCount),
                                            winrt::array_view<GameControllerSwitchPosition>(switches, switchCount),
                                            winrt::array_view<double>(axes, axisCount)) == 0)
            return;

        for (auto&& [index, key] : PlayStationPad::BUTTON_MAP)
            pollButton(controller, key, buttons[index]);

        using enum GameControllerSwitchPosition;
        const auto dpad = switches[0];
        pollButton(controller, Controller::BUTTON_DPAD_UP, dpad == Up || dpad == UpLeft || dpad == UpRight);
        pollButton(controller, Controller::BUTTON_DPAD_DOWN, dpad == Down || dpad == DownLeft || dpad == DownRight);
        pollButton(controller, Controller::BUTTON_DPAD_LEFT, dpad == Left || dpad == UpLeft || dpad == DownLeft);
        pollButton(controller, Controller::BUTTON_DPAD_RIGHT, dpad == Right || dpad == UpRight || dpad == DownRight);

        for (auto&& [index, key] : PlayStationPad::AXIS_MAP)
        {
            // All axes are 0..1, stick up is 0 and thus already negative after centering.
            const bool isTrigger = key == Controller::AXIS_LEFT_TRIGGER || key == Controller::AXIS_RIGHT_TRIGGER;
            pollAxis(controller, key, isTrigger ? axes[index] : axes[index] * 2.0 - 1.0);
        }
    }

    static void pollButton(Controller* controller, Controller::Key key, bool isPressed)
    {
        // Held buttons are dispatched every frame, ControllerEventListener turns them into onKeyRepeat.
        if (isPressed || controller->getKeyStatus(key).isPressed)
            controller->onButtonEvent(key, isPressed, isPressed ? 1.0f : 0.0f, false);
    }

    static void pollAxis(Controller* controller, Controller::Key key, double reading)
    {
        const auto value = static_cast<float>(reading);
        if (value != controller->getKeyStatus(key).value)
            controller->onAxisEvent(key, value, true);
    }

    Gamepad _gamepad;  // null for PlayStation controllers
    RawGameController _rawController;

    static inline std::atomic<bool> s_gamepadsChanged{false};
    static inline bool s_listening = false;
    static inline winrt::event_token s_addedToken;
    static inline winrt::event_token s_removedToken;
    static inline winrt::event_token s_rawAddedToken;
    static inline winrt::event_token s_rawRemovedToken;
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

bool Controller::setSystemVibration(float left, float right)
{
    return ControllerImpl::setVibration(this, left, right);
}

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
    if (!_hidGamepad)
        setVibration(0.0f, 0.0f);

    delete _impl;

    delete _connectEvent;
    delete _keyEvent;
    delete _axisEvent;
}

}  // namespace ax

#endif  // #if (AX_TARGET_PLATFORM == AX_PLATFORM_WINUWP)
