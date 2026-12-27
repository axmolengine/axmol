/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#if !defined(__EMSCRIPTEN__)  // no Controller backend for wasm
#    include "GameControllerTest.h"

using namespace ax;

GameControllerTests::GameControllerTests()
{
    ADD_TEST_CASE(GameControllerTest);
}

static constexpr std::pair<int, std::string_view> BUTTONS[] = {
    {Controller::BUTTON_A, "A"},
    {Controller::BUTTON_B, "B"},
    {Controller::BUTTON_X, "X"},
    {Controller::BUTTON_Y, "Y"},
    {Controller::BUTTON_DPAD_UP, "Up"},
    {Controller::BUTTON_DPAD_DOWN, "Down"},
    {Controller::BUTTON_DPAD_LEFT, "Left"},
    {Controller::BUTTON_DPAD_RIGHT, "Right"},
    {Controller::BUTTON_LEFT_SHOULDER, "LB"},
    {Controller::BUTTON_RIGHT_SHOULDER, "RB"},
    {Controller::BUTTON_LEFT_THUMBSTICK, "LS"},
    {Controller::BUTTON_RIGHT_THUMBSTICK, "RS"},
    {Controller::BUTTON_START, "Start"},
    {Controller::BUTTON_SELECT, "Select"},
};

bool GameControllerTest::init()
{
    if (!TestCase::init())
        return false;

    const auto& size = getContentSize();
    _statusLabel     = Label::createWithTTF("", "fonts/arial.ttf", 12);
    _statusLabel->setPosition(size.width * 0.5f, size.height * 0.45f);
    addChild(_statusLabel);

    _motionNode = DrawNode::create();
    _motionNode->setPosition(size.width * 0.85f, size.height * 0.45f);
    addChild(_motionNode);

    auto listener         = ControllerEventListener::create();
    listener->onConnected = [this](ControllerEvent* event) {
        event->getController()->setMotionEnabled(true);
        setLastEvent("connected", event);
    };
    listener->onMotionEvent  = [this](ControllerEvent* event) { onMotion(event->getController()); };
    listener->onDisconnected = [this](ControllerEvent* event) { setLastEvent("disconnected", event); };
    listener->onKeyDown      = [this](ControllerEvent* event) {
        ++_keyDownCount;
        setLastEvent("key down", event);
    };
    listener->onKeyUp = [this](ControllerEvent* event) {
        ++_keyUpCount;
        setLastEvent("key up", event);
    };
    listener->onKeyRepeat = [this](ControllerEvent*) { ++_keyRepeatCount; };
    listener->onAxisEvent = [](ControllerEvent* event) {
        const int key = event->getKeyCode();
        if (key != Controller::AXIS_LEFT_TRIGGER && key != Controller::AXIS_RIGHT_TRIGGER)
            return;
        // negative values of the triggers are ignored
        auto controller = event->getController();
        controller->setVibration(controller->getKeyStatus(Controller::AXIS_LEFT_TRIGGER).value,
                                 controller->getKeyStatus(Controller::AXIS_RIGHT_TRIGGER).value);
    };
    _eventDispatcher->addEventListenerWithSceneGraphPriority(listener, this);

    return true;
}

void GameControllerTest::onEnter()
{
    TestCase::onEnter();
    Controller::startDiscoveryController();
    scheduleUpdate();
}

void GameControllerTest::onExit()
{
    Controller::stopDiscoveryController();
    TestCase::onExit();
}

void GameControllerTest::setLastEvent(std::string_view name, ControllerEvent* event)
{
    std::string_view key;
    for (auto&& [code, label] : BUTTONS)
    {
        if (code == event->getKeyCode())
            key = label;
    }
    _lastEvent = fmt::format("{} {} (id {})", name, key, event->getController()->getDeviceId());
}

void GameControllerTest::onMotion(Controller* controller)
{
    for (auto&& other : Controller::getAllController())
    {
        if (other->isMotionEnabled())
        {
            if (other != controller)
                return;
            break;
        }
    }

    const auto& [gyro, accel] = controller->getMotionStatus();
    ++_motionCount;

    // integrate the rotation, the axes are relative to the controller
    const float speed = gyro.length();
    if (speed > 0.0f)
        _orientation *= Quat(gyro / speed, AX_DEGREES_TO_RADIANS(speed) * _director->getDeltaTime());

    // Gravity shows where up is, so slowly correct the drift with it.
    Vec3 up = _orientation * accel;
    if (std::abs(up.length() - 1.0f) < 0.1f)
    {
        up.normalize();
        Vec3 axis;
        Vec3::cross(up, Vec3::yAxis, &axis);
        const float sine = axis.length();
        if (sine > 0.0001f)
        {
            const float angle = std::atan2(sine, up.dot(Vec3::yAxis));
            _orientation      = Quat(axis / sine, angle * (_motionCount == 1 ? 1.0f : 0.02f)) * _orientation;
        }
    }
    _orientation.normalize();
    drawMotion();
}

void GameControllerTest::drawMotion()
{
    // a box with the proportions of a controller, seen from behind and above it
    const Quat view(Vec3::xAxis, AX_DEGREES_TO_RADIANS(35.0f));
    Vec2 corners[8];
    for (int i = 0; i < 8; ++i)
    {
        const Vec3 corner(i & 1 ? 40.0f : -40.0f, i & 2 ? 8.0f : -8.0f, i & 4 ? 25.0f : -25.0f);
        const Vec3 position = view * (_orientation * corner);
        corners[i].set(position.x, position.y);
    }

    _motionNode->clear();
    for (int i = 0; i < 8; ++i)
    {
        for (int bit : {1, 2, 4})
        {
            if (!(i & bit))  // the edges at the player's side are green
                _motionNode->drawLine(corners[i], corners[i | bit], (i & 4) ? Color::green : Color::white);
        }
    }
}

void GameControllerTest::update(float /*dt*/)
{
    std::string text =
        fmt::format("Controllers: {}\nLast event: {}\ndown: {}  up: {}  repeat: {}\n",
                    Controller::getAllController().size(), _lastEvent, _keyDownCount, _keyUpCount, _keyRepeatCount);

    for (auto&& controller : Controller::getAllController())
    {
        auto axis = [controller](int key) { return controller->getKeyStatus(key).value; };

        text += fmt::format(
            "\n[{}] {}\nLeft: {:.2f}, {:.2f}  Right: {:.2f}, {:.2f}  Triggers: {:.2f}, {:.2f}\nPressed:",
            controller->getDeviceId(), controller->getDeviceName(), axis(Controller::JOYSTICK_LEFT_X),
            axis(Controller::JOYSTICK_LEFT_Y), axis(Controller::JOYSTICK_RIGHT_X), axis(Controller::JOYSTICK_RIGHT_Y),
            axis(Controller::AXIS_LEFT_TRIGGER), axis(Controller::AXIS_RIGHT_TRIGGER));
        for (auto&& [code, label] : BUTTONS)
        {
            if (controller->getKeyStatus(code).isPressed)
                text += fmt::format(" {}", label);
        }
        if (controller->isMotionEnabled())
        {
            const auto& [gyro, accel] = controller->getMotionStatus();
            text += fmt::format("\nGyro: {:.0f}, {:.0f}, {:.0f} deg/s  Accel: {:.2f}, {:.2f}, {:.2f} g", gyro.x, gyro.y,
                                gyro.z, accel.x, accel.y, accel.z);
        }
        text += "\n";
    }

    _statusLabel->setString(text);
}

std::string GameControllerTest::title() const
{
    return "Game Controller";
}

std::string GameControllerTest::subtitle() const
{
    return "Connect a controller and press its buttons, the triggers make it vibrate";
}

#endif
