/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#pragma once

#include "axmol/axmol.h"
#include "../BaseTest.h"

DEFINE_TEST_SUITE(GameControllerTests);

class GameControllerTest : public TestCase
{
public:
    CREATE_FUNC(GameControllerTest);

    bool init() override;
    void onEnter() override;
    void onExit() override;
    void update(float dt) override;

    std::string title() const override;
    std::string subtitle() const override;

private:
    void onMotion(ax::Controller* controller);
    void drawMotion();
    void setLastEvent(std::string_view name, ax::ControllerEvent* event);

    ax::Label* _statusLabel = nullptr;
    std::string _lastEvent  = "none";
    int _keyDownCount       = 0;
    int _keyUpCount         = 0;
    int _keyRepeatCount     = 0;

    // shows the orientation of the first controller with motion sensors
    ax::DrawNode* _motionNode = nullptr;
    ax::Quat _orientation;
    int _motionCount = 0;
};
