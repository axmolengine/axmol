/****************************************************************************
  Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
 ****************************************************************************/

#pragma once

#include "axmol/base/Controller.h"

#include <stdint.h>
#include <span>
#include <vector>

namespace ax
{

/// @cond DO_NOT_SHOW

/** Knowledge about Sony's DualShock 4 and DualSense controllers which the system APIs do not provide. */
namespace PlayStationPad
{

inline constexpr uint16_t VENDOR_ID = 0x054c;

/** Size of a full input report including the report ID when connected with USB, it is longer with Bluetooth. */
inline constexpr size_t USB_REPORT_SIZE = 64;

/** The button order in the HID report is the same for all models. L2, R2, PS and touchpad have no Controller::Key. */
inline constexpr std::pair<int, Controller::Key> BUTTON_MAP[] = {
    {0, Controller::BUTTON_X},               // square
    {1, Controller::BUTTON_A},               // cross
    {2, Controller::BUTTON_B},               // circle
    {3, Controller::BUTTON_Y},               // triangle
    {4, Controller::BUTTON_LEFT_SHOULDER},   // L1
    {5, Controller::BUTTON_RIGHT_SHOULDER},  // R1
    {8, Controller::BUTTON_SELECT},          // share / create
    {9, Controller::BUTTON_START},           // options
    {10, Controller::BUTTON_LEFT_THUMBSTICK},
    {11, Controller::BUTTON_RIGHT_THUMBSTICK},
};

inline constexpr std::pair<int, Controller::Key> AXIS_MAP[] = {
    {0, Controller::JOYSTICK_LEFT_X},   {1, Controller::JOYSTICK_LEFT_Y},    {2, Controller::JOYSTICK_RIGHT_X},
    {3, Controller::AXIS_LEFT_TRIGGER}, {4, Controller::AXIS_RIGHT_TRIGGER}, {5, Controller::JOYSTICK_RIGHT_Y},
};

AX_DLL bool isDualShock4(uint16_t vendorId, uint16_t productId);
AX_DLL bool isDualSense(uint16_t vendorId, uint16_t productId);

/** Whether the controller has motion sensors which MotionParser can read. */
inline bool hasMotionSensors(uint16_t vendorId, uint16_t productId)
{
    return isDualShock4(vendorId, productId) || isDualSense(vendorId, productId);
}

/**
 * Creates the HID output report which sets the speed of the vibration motors, including the report ID.
 * @param left The strong, low-frequency motor.
 * @param right The weak, high-frequency motor.
 */
AX_DLL std::vector<uint8_t> makeVibrationReport(uint16_t productId, bool isBluetooth, uint8_t left, uint8_t right);

/** Converts HID input reports to calibrated motion values. */
class AX_DLL MotionParser
{
public:
    /** Feature reports which may contain the calibration, in the order to try them; 0 means none. */
    static std::pair<uint8_t, uint8_t> getCalibrationReportIds(uint16_t productId);

    explicit MotionParser(uint16_t productId);

    /**
     * Applies the factory calibration of the controller, nominal values are used without it.
     * @param report The feature report including the report ID.
     * @return false if the report is not usable.
     */
    bool setCalibration(std::span<const uint8_t> report);

    /**
     * Adds an input report including the report ID.
     * @return false if the report does not contain motion data.
     */
    bool addReport(std::span<const uint8_t> report);

    /**
     * Gets the average of all reports since the last call, so that no rotation gets lost when the controller
     * reports faster than the frame rate.
     * @return false if there was no new report.
     */
    bool consume(Controller::MotionStatus& status);

private:
    bool _isDualSense;
    float _gyroScale[3];
    float _accelScale[3];
    float _accelBias[3];

    double _gyroSum[3]  = {};
    double _accelSum[3] = {};
    int _reportCount    = 0;
};

}  // namespace PlayStationPad

/// @endcond

}  // namespace ax
