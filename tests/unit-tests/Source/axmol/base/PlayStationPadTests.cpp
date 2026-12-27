/****************************************************************************
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>
#include "axmol/base/PlayStationPad.h"

#include <initializer_list>
#include <vector>

using namespace ax;
using PlayStationPad::MotionParser;

namespace
{

constexpr uint16_t DUALSENSE  = 0x0ce6;
constexpr uint16_t DUALSHOCK4 = 0x09cc;

std::vector<uint8_t> makeReport(uint8_t id, size_t size, size_t offset, std::initializer_list<int> values)
{
    std::vector<uint8_t> report(size);
    report[0] = id;
    for (int value : values)
    {
        report[offset++] = static_cast<uint8_t>(value & 0xff);
        report[offset++] = static_cast<uint8_t>(value >> 8 & 0xff);
    }
    return report;
}

// bias, gyro + and - per axis, speed + and -, acceleration + and - per axis; from a real DualSense
const auto CALIBRATION =
    makeReport(0x05,
               64,
               1,
               {-3, -1, 7, 8751, -8766, 8791, -8789, 9020, -9005, 540, 540, 8162, -8209, 8448, -7962, 8244, -8145});

void checkVec3(const Vec3& value, float x, float y, float z)
{
    CHECK(value.x == doctest::Approx(x).epsilon(0.002));
    CHECK(value.y == doctest::Approx(y).epsilon(0.002));
    CHECK(value.z == doctest::Approx(z).epsilon(0.002));
}

}  // namespace

TEST_SUITE("base/PlayStationPad")
{
    TEST_CASE("supported_controllers")
    {
        CHECK(PlayStationPad::hasMotionSensors(0x054c, DUALSENSE));
        CHECK(PlayStationPad::hasMotionSensors(0x054c, DUALSHOCK4));
        CHECK_FALSE(PlayStationPad::hasMotionSensors(0x054c, 0x0268));  // DualShock 3
        CHECK_FALSE(PlayStationPad::hasMotionSensors(0x045e, DUALSENSE));
        CHECK_FALSE(PlayStationPad::hasMotionSensors(0, 0));
    }

    TEST_CASE("calibrated_values")
    {
        MotionParser parser(DUALSENSE);
        REQUIRE(parser.setCalibration(CALIBRATION));

        // The calibration references are 540 degrees per second and 1 g.
        REQUIRE(parser.addReport(makeReport(0x01, 64, 16, {8751, 8791, 9020, 8162, 8448, 8244})));
        Controller::MotionStatus status;
        REQUIRE(parser.consume(status));
        checkVec3(status.gyro, 540, 540, 540);
        checkVec3(status.acceleration, 1, 1, 1);

        REQUIRE(parser.addReport(makeReport(0x01, 64, 16, {-8766, -8789, -9005, -8209, -7962, -8145})));
        REQUIRE(parser.consume(status));
        checkVec3(status.gyro, -540, -540, -540);
        checkVec3(status.acceleration, -1, -1, -1);
    }

    TEST_CASE("grouped_calibration")
    {
        const auto grouped = makeReport(
            0x05, 41, 1,
            {-3, -1, 7, 8751, 8791, 9020, -8766, -8789, -9005, 540, 540, 8162, -8209, 8448, -7962, 8244, -8145});
        MotionParser parser(DUALSHOCK4);
        REQUIRE(parser.setCalibration(grouped));
        REQUIRE(parser.addReport(makeReport(0x01, 64, 13, {8751, 8791, 9020, 8162, 8448, 8244})));
        Controller::MotionStatus status;
        REQUIRE(parser.consume(status));
        checkVec3(status.gyro, 540, 540, 540);
        checkVec3(status.acceleration, 1, 1, 1);
    }

    TEST_CASE("nominal_values_without_calibration")
    {
        MotionParser parser(DUALSENSE);
        CHECK_FALSE(parser.setCalibration({}));
        CHECK_FALSE(parser.setCalibration(std::vector<uint8_t>(64)));

        REQUIRE(parser.addReport(makeReport(0x01, 64, 16, {16384, 0, -16384, 0, 8192, 0})));
        Controller::MotionStatus status;
        REQUIRE(parser.consume(status));
        checkVec3(status.gyro, 1000, 0, -1000);
        checkVec3(status.acceleration, 0, 1, 0);
    }

    TEST_CASE("average_of_all_reports")
    {
        MotionParser parser(DUALSENSE);
        Controller::MotionStatus status;
        CHECK_FALSE(parser.consume(status));

        for (int gyro : {0, 16384, 16384, 0})
            REQUIRE(parser.addReport(makeReport(0x01, 64, 16, {gyro, 0, 0, 0, 0, 0})));
        REQUIRE(parser.consume(status));
        checkVec3(status.gyro, 500, 0, 0);
        CHECK_FALSE(parser.consume(status));
    }

    TEST_CASE("bluetooth_reports")
    {
        Controller::MotionStatus status;

        MotionParser dualSense(DUALSENSE);
        REQUIRE(dualSense.addReport(makeReport(0x31, 78, 17, {0, 16384, 0, 0, 0, 8192})));
        REQUIRE(dualSense.consume(status));
        checkVec3(status.gyro, 0, 1000, 0);
        checkVec3(status.acceleration, 0, 0, 1);

        MotionParser dualShock4(DUALSHOCK4);
        REQUIRE(dualShock4.addReport(makeReport(0x11, 547, 15, {0, 16384, 0, 0, 0, 8192})));
        REQUIRE(dualShock4.consume(status));
        checkVec3(status.gyro, 0, 1000, 0);
        checkVec3(status.acceleration, 0, 0, 1);
    }

    TEST_CASE("vibration_reports")
    {
        // left motor 0x80, right motor 0x40
        const auto dualSense = PlayStationPad::makeVibrationReport(DUALSENSE, false, 0x80, 0x40);
        REQUIRE(dualSense.size() == 48);
        CHECK(std::vector(dualSense.begin(), dualSense.begin() + 6) ==
              std::vector<uint8_t>{0x02, 0x03, 0, 0x40, 0x80, 0});

        const auto dualShock4 = PlayStationPad::makeVibrationReport(DUALSHOCK4, false, 0x80, 0x40);
        REQUIRE(dualShock4.size() == 32);
        CHECK(std::vector(dualShock4.begin(), dualShock4.begin() + 6) ==
              std::vector<uint8_t>{0x05, 0x01, 0, 0, 0x40, 0x80});

        // the checksums are from zlib
        auto getChecksum = [](const std::vector<uint8_t>& report) {
            return report[74] | report[75] << 8 | report[76] << 16 | static_cast<uint32_t>(report[77]) << 24;
        };
        const auto dualSenseBt = PlayStationPad::makeVibrationReport(DUALSENSE, true, 0x80, 0x40);
        REQUIRE(dualSenseBt.size() == 78);
        CHECK(dualSenseBt[4] == 0x40);
        CHECK(dualSenseBt[5] == 0x80);
        CHECK(getChecksum(dualSenseBt) == 0xd954c0d5u);

        const auto dualShock4Bt = PlayStationPad::makeVibrationReport(DUALSHOCK4, true, 0x80, 0x40);
        REQUIRE(dualShock4Bt.size() == 78);
        CHECK(dualShock4Bt[6] == 0x40);
        CHECK(dualShock4Bt[7] == 0x80);
        CHECK(getChecksum(dualShock4Bt) == 0x0a31d934u);
    }

    TEST_CASE("reports_without_motion")
    {
        MotionParser parser(DUALSENSE);
        CHECK_FALSE(parser.addReport({}));
        CHECK_FALSE(parser.addReport(std::vector<uint8_t>(64)));              // unknown report
        CHECK_FALSE(parser.addReport(makeReport(0x01, 78, 16, {1, 2, 3})));   // short Bluetooth report
        CHECK_FALSE(parser.addReport(makeReport(0x31, 20, 17, {1})));         // truncated
        CHECK_FALSE(parser.addReport(makeReport(0x11, 547, 15, {1, 2, 3})));  // DualShock 4
    }
}
