/****************************************************************************
  Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/base/PlayStationPad.h"

#include <cstdlib>

namespace ax::PlayStationPad
{

static constexpr float NOMINAL_GYRO_SCALE  = 2000.0f / 32768.0f;  // degrees per second
static constexpr float NOMINAL_ACCEL_SCALE = 1.0f / 8192.0f;      // g

static constexpr size_t CALIBRATION_SIZE = 35;

static int readInt16(std::span<const uint8_t> data, size_t offset)
{
    return static_cast<int16_t>(data[offset] | data[offset + 1] << 8);
}

bool isDualShock4(uint16_t vendorId, uint16_t productId)
{
    // first and second generation, wireless adapter
    return vendorId == VENDOR_ID && (productId == 0x05c4 || productId == 0x09cc || productId == 0x0ba0);
}

bool isDualSense(uint16_t vendorId, uint16_t productId)
{
    // DualSense, DualSense Edge
    return vendorId == VENDOR_ID && (productId == 0x0ce6 || productId == 0x0df2);
}

static uint32_t crc32(std::span<const uint8_t> data, uint32_t crc)
{
    for (auto value : data)
    {
        crc ^= value;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (crc & 1 ? 0xedb88320 : 0);
    }
    return crc;
}

std::vector<uint8_t> makeVibrationReport(uint16_t productId, bool isBluetooth, uint8_t left, uint8_t right)
{
    const bool dualSense = isDualSense(VENDOR_ID, productId);

    std::vector<uint8_t> report(isBluetooth ? 78 : dualSense ? 48 : 32);
    size_t offset;  // of the flags which tell the controller what to change
    if (isBluetooth)
    {
        report[0] = dualSense ? 0x31 : 0x11;
        report[1] = dualSense ? 0x02 : 0xc0;  // has HID data, the DualShock 4 needs a flag for the checksum
        offset    = dualSense ? 2 : 3;
    }
    else
    {
        report[0] = dualSense ? 0x02 : 0x05;
        offset    = 1;
    }

    // The motors of the DualSense are emulated by its haptics.
    report[offset]     = dualSense ? 0x03 : 0x01;
    size_t motorOffset = offset + (dualSense ? 2 : 3);

    report[motorOffset]     = right;
    report[motorOffset + 1] = left;

    if (isBluetooth)
    {
        // The checksum includes the Bluetooth header, which is not part of the report.
        const uint8_t header[] = {0xa2};
        const size_t size      = report.size() - 4;
        const uint32_t crc     = ~crc32({report.data(), size}, crc32(header, 0xffffffff));
        for (int i = 0; i < 4; ++i)
            report[size + i] = static_cast<uint8_t>(crc >> (8 * i));
    }
    return report;
}

std::pair<uint8_t, uint8_t> MotionParser::getCalibrationReportIds(uint16_t productId)
{
    if (isDualSense(VENDOR_ID, productId))
        return {uint8_t{0x05}, uint8_t{0}};
    return {uint8_t{0x02}, uint8_t{0x05}};  // USB, Bluetooth
}

MotionParser::MotionParser(uint16_t productId) : _isDualSense(isDualSense(VENDOR_ID, productId))
{
    for (int i = 0; i < 3; ++i)
    {
        _gyroScale[i]  = NOMINAL_GYRO_SCALE;
        _accelScale[i] = NOMINAL_ACCEL_SCALE;
        _accelBias[i]  = 0.0f;
    }
}

bool MotionParser::setCalibration(std::span<const uint8_t> report)
{
    if (report.size() < CALIBRATION_SIZE)
        return false;

    // The gyro references are stored as x+ x- y+ y- z+ z- or as x+ y+ z+ x- y- z-, for a DualShock 4 this depends on
    // the connection. The signs tell which one it is.
    const bool interleaved = (readInt16(report, 7) < 0) != (readInt16(report, 9) < 0);
    const int speed        = readInt16(report, 19) + readInt16(report, 21);

    float gyroScale[3], accelScale[3], accelBias[3];
    for (int i = 0; i < 3; ++i)
    {
        const int bias  = readInt16(report, 1 + 2 * i);
        const int plus  = readInt16(report, interleaved ? 7 + 4 * i : 7 + 2 * i);
        const int minus = readInt16(report, interleaved ? 9 + 4 * i : 13 + 2 * i);
        const int range = std::abs(plus - bias) + std::abs(minus - bias);

        const int accelPlus  = readInt16(report, 23 + 4 * i);
        const int accelMinus = readInt16(report, 25 + 4 * i);
        const int accelRange = accelPlus - accelMinus;

        if (speed <= 0 || range == 0 || accelRange == 0)
            return false;

        gyroScale[i]  = static_cast<float>(speed) / range;
        accelScale[i] = 2.0f / accelRange;
        accelBias[i]  = (accelPlus + accelMinus) / 2.0f;
    }

    for (int i = 0; i < 3; ++i)
    {
        _gyroScale[i]  = gyroScale[i];
        _accelScale[i] = accelScale[i];
        _accelBias[i]  = accelBias[i];
    }
    return true;
}

bool MotionParser::addReport(std::span<const uint8_t> report)
{
    if (report.empty())
        return false;

    // Bluetooth has its own report with additional header bytes. It also sends short 0x01 reports without
    // motion data until the calibration was read.
    size_t offset;
    if (report[0] == 0x01 && report.size() == USB_REPORT_SIZE)
        offset = _isDualSense ? 16 : 13;
    else if (_isDualSense && report[0] == 0x31)
        offset = 17;
    else if (!_isDualSense && report[0] == 0x11)
        offset = 15;
    else
        return false;

    if (report.size() < offset + 12)
        return false;

    for (int i = 0; i < 3; ++i)
    {
        _gyroSum[i] += readInt16(report, offset + 2 * i) * _gyroScale[i];
        _accelSum[i] += (readInt16(report, offset + 6 + 2 * i) - _accelBias[i]) * _accelScale[i];
    }
    ++_reportCount;
    return true;
}

bool MotionParser::consume(Controller::MotionStatus& status)
{
    if (_reportCount == 0)
        return false;

    auto average = [this](double (&sum)[3]) {
        Vec3 result(static_cast<float>(sum[0] / _reportCount), static_cast<float>(sum[1] / _reportCount),
                    static_cast<float>(sum[2] / _reportCount));
        sum[0] = sum[1] = sum[2] = 0.0;
        return result;
    };
    status.gyro         = average(_gyroSum);
    status.acceleration = average(_accelSum);
    _reportCount        = 0;
    return true;
}

}  // namespace ax::PlayStationPad
