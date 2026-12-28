/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "ControllerTest.h"

#if defined(AX_HAS_CONTROLLER_TEST)

#    include "axmol/base/GameController.h"

using namespace ax;

namespace
{

const char* keyCodeToName(int keyCode)
{
    switch (keyCode)
    {
    case Controller::Key::JOYSTICK_LEFT_X:
        return "L_STICK_X";
    case Controller::Key::JOYSTICK_LEFT_Y:
        return "L_STICK_Y";
    case Controller::Key::JOYSTICK_RIGHT_X:
        return "R_STICK_X";
    case Controller::Key::JOYSTICK_RIGHT_Y:
        return "R_STICK_Y";
    case Controller::Key::BUTTON_A:
        return "A";
    case Controller::Key::BUTTON_B:
        return "B";
    case Controller::Key::BUTTON_X:
        return "X";
    case Controller::Key::BUTTON_Y:
        return "Y";
    case Controller::Key::BUTTON_DPAD_UP:
        return "DPAD_UP";
    case Controller::Key::BUTTON_DPAD_DOWN:
        return "DPAD_DOWN";
    case Controller::Key::BUTTON_DPAD_LEFT:
        return "DPAD_LEFT";
    case Controller::Key::BUTTON_DPAD_RIGHT:
        return "DPAD_RIGHT";
    case Controller::Key::BUTTON_LEFT_SHOULDER:
        return "LB";
    case Controller::Key::BUTTON_RIGHT_SHOULDER:
        return "RB";
    case Controller::Key::AXIS_LEFT_TRIGGER:
        return "LT";
    case Controller::Key::AXIS_RIGHT_TRIGGER:
        return "RT";
    case Controller::Key::BUTTON_LEFT_THUMBSTICK:
        return "L3";
    case Controller::Key::BUTTON_RIGHT_THUMBSTICK:
        return "R3";
    case Controller::Key::BUTTON_START:
        return "MENU/START";
    case Controller::Key::BUTTON_SELECT:
        return "VIEW/SELECT";
    case Controller::Key::BUTTON_PAUSE:
        return "GUIDE/PAUSE";
    default:
        return "RAW";
    }
}

}  // namespace

ControllerTests::ControllerTests()
{
    ADD_TEST_CASE(GamepadInputTest);
}

GamepadInputTest::GamepadInputTest()
{
    auto visibleSize  = Director::getInstance()->getVisibleSize();
    auto origin       = Director::getInstance()->getVisibleOrigin();
    Vec2 center(origin.x + visibleSize.width * 0.5f, origin.y + visibleSize.height * 0.5f);
    const float diagY = center.y - 10.0f;

    _drawNode = DrawNode::create();
    addChild(_drawNode, 1);

    _statusLabel = Label::createWithTTF("Connect a gamepad (Xbox / PlayStation / Standard)...", "fonts/arial.ttf", 11);
    _statusLabel->setPosition(Vec2(center.x, origin.y + visibleSize.height - 78.0f));
    addChild(_statusLabel, 2);

    _guidLabel = Label::createWithTTF("GUID: -", "fonts/arial.ttf", 10);
    _guidLabel->setColor(Color32::yellow);
    _guidLabel->setPosition(Vec2(center.x, origin.y + visibleSize.height - 92.0f));
    addChild(_guidLabel, 2);

    _axesLabel = Label::createWithTTF("LStick: (0.00, 0.00)  RStick: (0.00, 0.00)  LT: 0.00  RT: 0.00",
                                      "fonts/arial.ttf", 11);
    _axesLabel->setPosition(Vec2(center.x, origin.y + 60.0f));
    addChild(_axesLabel, 2);

    _eventLabel = Label::createWithTTF("Last Event: none", "fonts/arial.ttf", 11);
    _eventLabel->setPosition(Vec2(center.x, origin.y + 44.0f));
    addChild(_eventLabel, 2);

    _rumbleLabel = Label::createWithTTF("", "fonts/arial.ttf", 10);
    _rumbleLabel->setColor(Color32::yellow);
    _rumbleLabel->setPosition(Vec2(center.x, origin.y + 28.0f));
    addChild(_rumbleLabel, 2);

    auto pulseLabel = Label::createWithTTF("[Pulse Rumble]", "fonts/arial.ttf", 12);
    auto pulseItem  = MenuItemLabel::create(pulseLabel, [this](Object*) { triggerRumblePulse(); });
    pulseItem->setPosition(Vec2(-80.0f, 0.0f));

    auto trigLabel     = Label::createWithTTF("[LT/RT->Rumble: OFF]", "fonts/arial.ttf", 12);
    _triggerRumbleItem = MenuItemLabel::create(trigLabel, [this](Object*) { toggleTriggerRumble(); });
    _triggerRumbleItem->setPosition(Vec2(75.0f, 0.0f));

    auto menu = Menu::create(pulseItem, _triggerRumbleItem, nullptr);
    menu->setPosition(Vec2(center.x, origin.y + 12.0f));
    addChild(menu, 3);

    // Static labels for button legend on diagram
    auto addBadge = [this](const char* text, const Vec2& pos, float fontSize = 11.0f) {
        auto label = Label::createWithTTF(text, "fonts/arial.ttf", fontSize);
        label->setPosition(pos);
        addChild(label, 3);
    };

    const Vec2 lStickCenter(center.x - 105.0f, diagY + 8.0f);
    const Vec2 rStickCenter(center.x + 55.0f, diagY - 24.0f);
    const Vec2 dpadCenter(center.x - 55.0f, diagY - 26.0f);
    const Vec2 abxyCenter(center.x + 110.0f, diagY + 8.0f);

    addBadge("LB", Vec2(center.x - 110.0f, diagY + 54.0f));
    addBadge("RB", Vec2(center.x + 110.0f, diagY + 54.0f));
    addBadge("LT", Vec2(center.x - 175.0f, diagY + 54.0f));
    addBadge("RT", Vec2(center.x + 175.0f, diagY + 54.0f));
    addBadge("VIEW", Vec2(center.x - 24.0f, diagY + 20.0f), 9.0f);
    addBadge("MENU", Vec2(center.x + 24.0f, diagY + 20.0f), 9.0f);
    addBadge("A", Vec2(abxyCenter.x, abxyCenter.y - 24.0f));
    addBadge("B", Vec2(abxyCenter.x + 24.0f, abxyCenter.y));
    addBadge("X", Vec2(abxyCenter.x - 24.0f, abxyCenter.y));
    addBadge("Y", Vec2(abxyCenter.x, abxyCenter.y + 24.0f));
    addBadge("L", Vec2(lStickCenter.x, lStickCenter.y - 34.0f), 10.0f);
    addBadge("R", Vec2(rStickCenter.x, rStickCenter.y - 34.0f), 10.0f);
    addBadge("D", Vec2(dpadCenter.x, dpadCenter.y - 30.0f), 10.0f);

    _controllerListener                 = ControllerEventListener::create();
    _controllerListener->onConnected    = AX_CALLBACK_1(GamepadInputTest::onControllerConnected, this);
    _controllerListener->onDisconnected = AX_CALLBACK_1(GamepadInputTest::onControllerDisconnected, this);
    _controllerListener->onKeyDown      = AX_CALLBACK_1(GamepadInputTest::onControllerKeyDown, this);
    _controllerListener->onKeyUp        = AX_CALLBACK_1(GamepadInputTest::onControllerKeyUp, this);
    _controllerListener->onKeyRepeat    = AX_CALLBACK_1(GamepadInputTest::onControllerKeyRepeat, this);
    _controllerListener->onAxisEvent    = AX_CALLBACK_1(GamepadInputTest::onControllerAxis, this);

    _eventDispatcher->addEventListenerWithSceneGraphPriority(_controllerListener, this);
}

GamepadInputTest::~GamepadInputTest()
{
    stopRumble();
    if (_controllerListener)
        _eventDispatcher->removeEventListener(_controllerListener);
}

void GamepadInputTest::onEnter()
{
    TestCase::onEnter();

    Controller::startDiscoveryController();

    const auto& all   = Controller::getAllController();
    _activeController = all.empty() ? nullptr : all.front();

    refreshHud();
    redrawVisuals();
    scheduleUpdate();
}

void GamepadInputTest::onExit()
{
    unscheduleUpdate();
    stopRumble();
    _activeController = nullptr;
    _lastRepeatKey    = -1;
    _repeatCount      = 0;
    Controller::stopDiscoveryController();

    TestCase::onExit();
}

std::string GamepadInputTest::title() const
{
    return "Game Controller Test";
}

std::string GamepadInputTest::subtitle() const
{
    return "Buttons, sticks, triggers, hot-plug & rumble";
}

void GamepadInputTest::setActiveController(Controller* controller)
{
    if (_activeController == controller)
        return;

    stopRumble();
    _activeController = controller;
    _comboRumbleArmed = true;
    refreshHud();
}

void GamepadInputTest::onControllerConnected(ControllerEvent* event)
{
    auto controller = event->getController();
    setActiveController(controller);
    _eventLabel->setString(fmt::format("Last Event: CONNECTED #{} ({})", controller->getDeviceId(),
                                       controller->getDeviceName()));
}

void GamepadInputTest::onControllerDisconnected(ControllerEvent* event)
{
    auto controller = event->getController();
    _eventLabel->setString(fmt::format("Last Event: DISCONNECTED #{} ({})", controller->getDeviceId(),
                                       controller->getDeviceName()));

    if (_activeController == controller)
    {
        _activeController = nullptr;
        stopRumble();
        _comboRumbleArmed = true;
        const auto& all   = Controller::getAllController();
        _activeController = all.empty() ? nullptr : all.front();
        if (_activeController == controller)
            _activeController = nullptr;
    }
    refreshHud();
}

void GamepadInputTest::onControllerKeyDown(ControllerEvent* event)
{
    auto controller = event->getController();
    setActiveController(controller);
    const int key  = event->getKeyCode();
    _lastRepeatKey = key;
    _repeatCount   = 0;
    _eventLabel->setString(
        fmt::format("Last Event: KeyDown #{} {} (code={})", controller->getDeviceId(), keyCodeToName(key), key));
}

void GamepadInputTest::onControllerKeyUp(ControllerEvent* event)
{
    auto controller = event->getController();
    setActiveController(controller);
    const int key = event->getKeyCode();
    if (_lastRepeatKey == key)
    {
        _lastRepeatKey = -1;
        _repeatCount   = 0;
    }
    _eventLabel->setString(
        fmt::format("Last Event: KeyUp #{} {} (code={})", controller->getDeviceId(), keyCodeToName(key), key));
}

void GamepadInputTest::onControllerKeyRepeat(ControllerEvent* event)
{
    auto controller = event->getController();
    setActiveController(controller);
    const int key = event->getKeyCode();
    if (_lastRepeatKey != key)
    {
        _lastRepeatKey = key;
        _repeatCount   = 0;
    }
    ++_repeatCount;
    _eventLabel->setString(fmt::format("Last Event: KeyRepeat #{} {} (code={}, x{})", controller->getDeviceId(),
                                       keyCodeToName(key), key, _repeatCount));
}

void GamepadInputTest::onControllerAxis(ControllerEvent* event)
{
    auto controller = event->getController();
    setActiveController(controller);
    const int key     = event->getKeyCode();
    const float value = controller->getKeyStatus(key).value;
    _eventLabel->setString(
        fmt::format("Last Event: Axis #{} {} = {:.3f}", controller->getDeviceId(), keyCodeToName(key), value));
}

void GamepadInputTest::showRumbleStatus(std::string_view status)
{
    if (!_activeController)
        _rumbleLabel->setString("Rumble: - | No controller");
    else if (!_activeController->supportsVibration())
        _rumbleLabel->setString("Rumble: No | Unsupported");
    else
    {
        if (status.empty())
            status = _triggerRumble ? "LIVE - pull LT or RT" : "LB+RB for a 0.5s pulse";
        _rumbleLabel->setString(fmt::format("Rumble: Yes | {}", status));
    }
}

void GamepadInputTest::triggerRumblePulse()
{
    if (_activeController && _activeController->setVibration(0.75f, 0.75f, 0.6f, 0.6f))
    {
        _rumbleRemaining = 0.5f;
        showRumbleStatus("PULSE requested (0.5s)");
    }
    else
        showRumbleStatus("Playback failed");
}

void GamepadInputTest::stopRumble()
{
    _rumbleRemaining = 0.0f;
    _lastTriggerLT   = -1.0f;
    _lastTriggerRT   = -1.0f;
    if (_activeController)
        _activeController->stopVibration();
}

void GamepadInputTest::toggleTriggerRumble()
{
    _triggerRumble = !_triggerRumble;
    if (_triggerRumbleItem)
    {
        auto label = static_cast<Label*>(_triggerRumbleItem->getLabel());
        label->setString(_triggerRumble ? "[LT/RT->Rumble: ON]" : "[LT/RT->Rumble: OFF]");
    }
    stopRumble();
    showRumbleStatus();
}

void GamepadInputTest::refreshHud()
{
    showRumbleStatus();
    const auto& all = Controller::getAllController();
    if (all.empty())
    {
        _statusLabel->setString("Connected: 0  |  Connect an Xbox or standard gamepad to test");
        _guidLabel->setString("GUID: -");
        return;
    }

    std::string summary = fmt::format("Connected: {}  |  ", all.size());
    for (size_t i = 0; i < all.size(); ++i)
    {
        auto c = all[i];
        if (i > 0)
            summary += " ; ";
        summary += fmt::format("{}#{} {}", c == _activeController ? "*" : "", c->getDeviceId(), c->getDeviceName());
    }
    _statusLabel->setString(summary);

    if (_activeController)
    {
        auto guid = _activeController->getDeviceGuid();
        _guidLabel->setString(fmt::format("Active #{} GUID: {}", _activeController->getDeviceId(),
                                          guid.empty() ? "(none)"sv : guid));
    }
}

void GamepadInputTest::update(float dt)
{
    if (_rumbleRemaining > 0.0f)
    {
        _rumbleRemaining -= dt;
        if (_rumbleRemaining <= 0.0f)
        {
            stopRumble();
            showRumbleStatus();
        }
    }

    if (_activeController)
    {
        const bool lb = _activeController->getKeyStatus(Controller::Key::BUTTON_LEFT_SHOULDER).isPressed;
        const bool rb = _activeController->getKeyStatus(Controller::Key::BUTTON_RIGHT_SHOULDER).isPressed;
        if (lb && rb)
        {
            if (_comboRumbleArmed)
            {
                _comboRumbleArmed = false;
                triggerRumblePulse();
            }
        }
        else
        {
            _comboRumbleArmed = true;
        }

        if (_triggerRumble && _rumbleRemaining <= 0.0f)
        {
            const float lt = _activeController->getKeyStatus(Controller::Key::AXIS_LEFT_TRIGGER).value;
            const float rt = _activeController->getKeyStatus(Controller::Key::AXIS_RIGHT_TRIGGER).value;
            // Never filter out the last update that turns a motor off.
            auto changed = [](float value, float last) {
                return std::fabs(value - last) > 0.01f || (value == 0.0f && last != 0.0f);
            };
            if (changed(lt, _lastTriggerLT) || changed(rt, _lastTriggerRT))
            {
                _lastTriggerLT = lt;
                _lastTriggerRT = rt;
                if (_activeController->setVibration(lt, rt, lt, rt))
                    showRumbleStatus(fmt::format("LIVE  LT={:.2f}  RT={:.2f}", lt, rt));
                else
                    showRumbleStatus("Playback failed");
            }
        }
    }

    redrawVisuals();
}

void GamepadInputTest::redrawVisuals()
{
    _drawNode->clear();

    auto visibleSize  = Director::getInstance()->getVisibleSize();
    auto origin       = Director::getInstance()->getVisibleOrigin();
    Vec2 center(origin.x + visibleSize.width * 0.5f, origin.y + visibleSize.height * 0.5f);
    const float diagY = center.y - 10.0f;

    auto isPressed = [this](Controller::Key key) -> bool {
        return _activeController && _activeController->getKeyStatus(key).isPressed;
    };
    auto getAxis = [this](Controller::Key key) -> float {
        return _activeController ? _activeController->getKeyStatus(key).value : 0.0f;
    };

    const float lx = getAxis(Controller::Key::JOYSTICK_LEFT_X);
    const float ly = getAxis(Controller::Key::JOYSTICK_LEFT_Y);
    const float rx = getAxis(Controller::Key::JOYSTICK_RIGHT_X);
    const float ry = getAxis(Controller::Key::JOYSTICK_RIGHT_Y);
    const float lt = getAxis(Controller::Key::AXIS_LEFT_TRIGGER);
    const float rt = getAxis(Controller::Key::AXIS_RIGHT_TRIGGER);

    _axesLabel->setString(fmt::format("LStick: ({:+.2f}, {:+.2f})   RStick: ({:+.2f}, {:+.2f})   LT: {:.2f}   RT: {:.2f}",
                                      lx, ly, rx, ry, lt, rt));

    const Color inactiveFill(0.22f, 0.24f, 0.28f, 0.9f);
    const Color borderColor(0.75f, 0.78f, 0.85f, 1.0f);
    const Color activeHighlight(0.25f, 0.85f, 0.35f, 1.0f);

    auto drawRectButton = [&](const Vec2& pos, const Size& size, bool pressed, const Color& activeColor) {
        Vec2 bl(pos.x - size.width * 0.5f, pos.y - size.height * 0.5f);
        Vec2 tr(pos.x + size.width * 0.5f, pos.y + size.height * 0.5f);
        _drawNode->drawSolidRect(bl, tr, pressed ? activeColor : inactiveFill);
        _drawNode->drawRect(bl, tr, borderColor);
    };

    auto drawCircleButton = [&](const Vec2& pos, float radius, bool pressed, const Color& activeColor) {
        _drawNode->drawSolidCircle(pos, radius, 0.0f, 24, pressed ? activeColor : inactiveFill);
        _drawNode->drawCircle(pos, radius, 0.0f, 24, false, borderColor);
    };

    // Bumpers LB / RB
    drawRectButton(Vec2(center.x - 110.0f, diagY + 54.0f), Size(54.0f, 18.0f),
                   isPressed(Controller::Key::BUTTON_LEFT_SHOULDER), activeHighlight);
    drawRectButton(Vec2(center.x + 110.0f, diagY + 54.0f), Size(54.0f, 18.0f),
                   isPressed(Controller::Key::BUTTON_RIGHT_SHOULDER), activeHighlight);

    // Analog Triggers LT / RT vertical gauges
    auto drawTriggerGauge = [&](const Vec2& topCenter, float value) {
        const float w = 24.0f;
        const float h = 50.0f;
        Vec2 bl(topCenter.x - w * 0.5f, topCenter.y - 14.0f - h);
        Vec2 tr(topCenter.x + w * 0.5f, topCenter.y - 14.0f);
        _drawNode->drawSolidRect(bl, tr, inactiveFill);
        if (value > 0.001f)
        {
            Vec2 fillTr(tr.x, bl.y + h * std::clamp(value, 0.0f, 1.0f));
            _drawNode->drawSolidRect(bl, fillTr, Color(0.95f, 0.55f, 0.15f, 1.0f));
        }
        _drawNode->drawRect(bl, tr, borderColor);
    };
    drawTriggerGauge(Vec2(center.x - 175.0f, diagY + 54.0f), lt);
    drawTriggerGauge(Vec2(center.x + 175.0f, diagY + 54.0f), rt);

    // View / Menu (Xbox Guide/Home and Share buttons are OS-reserved)
    drawCircleButton(Vec2(center.x - 24.0f, diagY + 20.0f), 11.0f,
                     isPressed(Controller::Key::BUTTON_SELECT), activeHighlight);
    drawCircleButton(Vec2(center.x + 24.0f, diagY + 20.0f), 11.0f,
                     isPressed(Controller::Key::BUTTON_START), activeHighlight);

    // Thumbsticks (Axmol screen +Y is up, Controller Y is -1 up -> invert Y for visual dot)
    auto drawStick = [&](const Vec2& pos, float axX, float axY, bool clicked) {
        constexpr float kRadius = 25.0f;
        _drawNode->drawSolidCircle(pos, kRadius, 0.0f, 32, clicked ? Color(0.25f, 0.55f, 0.85f, 0.9f) : inactiveFill);
        _drawNode->drawCircle(pos, kRadius, 0.0f, 32, false, borderColor);
        _drawNode->drawLine(Vec2(pos.x - kRadius, pos.y), Vec2(pos.x + kRadius, pos.y), Color(0.45f, 0.48f, 0.52f, 0.6f));
        _drawNode->drawLine(Vec2(pos.x, pos.y - kRadius), Vec2(pos.x, pos.y + kRadius), Color(0.45f, 0.48f, 0.52f, 0.6f));

        Vec2 dot(pos.x + axX * (kRadius - 6.0f), pos.y - axY * (kRadius - 6.0f));
        _drawNode->drawSolidCircle(dot, 6.0f, 0.0f, 16, Color(0.95f, 0.95f, 0.25f, 1.0f));
    };

    drawStick(Vec2(center.x - 105.0f, diagY + 8.0f), lx, ly,
              isPressed(Controller::Key::BUTTON_LEFT_THUMBSTICK));
    drawStick(Vec2(center.x + 55.0f, diagY - 24.0f), rx, ry,
              isPressed(Controller::Key::BUTTON_RIGHT_THUMBSTICK));

    // D-Pad
    const Vec2 dpadCenter(center.x - 55.0f, diagY - 26.0f);
    drawRectButton(Vec2(dpadCenter.x, dpadCenter.y + 14.0f), Size(14.0f, 14.0f),
                   isPressed(Controller::Key::BUTTON_DPAD_UP), activeHighlight);
    drawRectButton(Vec2(dpadCenter.x, dpadCenter.y - 14.0f), Size(14.0f, 14.0f),
                   isPressed(Controller::Key::BUTTON_DPAD_DOWN), activeHighlight);
    drawRectButton(Vec2(dpadCenter.x - 14.0f, dpadCenter.y), Size(14.0f, 14.0f),
                   isPressed(Controller::Key::BUTTON_DPAD_LEFT), activeHighlight);
    drawRectButton(Vec2(dpadCenter.x + 14.0f, dpadCenter.y), Size(14.0f, 14.0f),
                   isPressed(Controller::Key::BUTTON_DPAD_RIGHT), activeHighlight);

    // Face Buttons (Xbox colors: A=Green, B=Red, X=Blue, Y=Yellow)
    const Vec2 abxyCenter(center.x + 110.0f, diagY + 8.0f);
    drawCircleButton(Vec2(abxyCenter.x, abxyCenter.y - 24.0f), 11.0f, isPressed(Controller::Key::BUTTON_A),
                     Color(0.20f, 0.85f, 0.30f, 1.0f));
    drawCircleButton(Vec2(abxyCenter.x + 24.0f, abxyCenter.y), 11.0f, isPressed(Controller::Key::BUTTON_B),
                     Color(0.90f, 0.25f, 0.25f, 1.0f));
    drawCircleButton(Vec2(abxyCenter.x - 24.0f, abxyCenter.y), 11.0f, isPressed(Controller::Key::BUTTON_X),
                     Color(0.20f, 0.55f, 0.95f, 1.0f));
    drawCircleButton(Vec2(abxyCenter.x, abxyCenter.y + 24.0f), 11.0f, isPressed(Controller::Key::BUTTON_Y),
                     Color(0.95f, 0.80f, 0.15f, 1.0f));
}

#endif  // AX_HAS_CONTROLLER_TEST
