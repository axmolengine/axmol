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

    auto listener            = ControllerEventListener::create();
    listener->onConnected    = [this](ControllerEvent* event) { setLastEvent("connected", event); };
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
    return "Connect a controller and press its buttons";
}

#endif
