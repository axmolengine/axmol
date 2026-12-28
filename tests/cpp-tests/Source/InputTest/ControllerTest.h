/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#pragma once

#include "axmol/axmol.h"
#include "../BaseTest.h"

#if (AX_TARGET_PLATFORM == AX_PLATFORM_ANDROID || AX_TARGET_PLATFORM == AX_PLATFORM_IOS || \
     AX_TARGET_PLATFORM == AX_PLATFORM_MAC || AX_TARGET_PLATFORM == AX_PLATFORM_LINUX || defined(_WIN32))

#    define AX_HAS_CONTROLLER_TEST 1

DEFINE_TEST_SUITE(ControllerTests);

class GamepadInputTest : public TestCase
{
public:
    CREATE_FUNC(GamepadInputTest);
    GamepadInputTest();
    ~GamepadInputTest() override;

    std::string title() const override;
    std::string subtitle() const override;

    void onEnter() override;
    void onExit() override;
    void update(float dt) override;

private:
    void setActiveController(ax::Controller* controller);
    void onControllerConnected(ax::ControllerEvent* event);
    void onControllerDisconnected(ax::ControllerEvent* event);
    void onControllerKeyDown(ax::ControllerEvent* event);
    void onControllerKeyUp(ax::ControllerEvent* event);
    void onControllerKeyRepeat(ax::ControllerEvent* event);
    void onControllerAxis(ax::ControllerEvent* event);

    void triggerRumblePulse();
    void showRumbleStatus(std::string_view status = {});
    void stopRumble();
    void toggleTriggerRumble();
    void refreshHud();
    void redrawVisuals();

    ax::ControllerEventListener* _controllerListener = nullptr;
    ax::Controller* _activeController                = nullptr;

    ax::Label* _statusLabel               = nullptr;
    ax::Label* _guidLabel                 = nullptr;
    ax::Label* _eventLabel                = nullptr;
    ax::Label* _axesLabel                 = nullptr;
    ax::Label* _rumbleLabel               = nullptr;
    ax::MenuItemLabel* _triggerRumbleItem = nullptr;
    ax::DrawNode* _drawNode               = nullptr;

    float _rumbleRemaining = 0.0f;
    bool _comboRumbleArmed = true;
    bool _triggerRumble    = false;
    float _lastTriggerLT   = -1.0f;
    float _lastTriggerRT   = -1.0f;
    int _lastRepeatKey     = -1;
    uint32_t _repeatCount  = 0;
};

#endif
