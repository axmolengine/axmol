/****************************************************************************
  Copyright (c) 2019-present Simdsoft Limited.

https://axmol.dev/

SPDX-License-Identifier: MIT
 ****************************************************************************/

#pragma once

#include "axmol/base/Controller.h"

#include <chrono>
#include <stdint.h>
#include <memory>

namespace ax
{

/// @cond DO_NOT_SHOW

/** Accesses the features of a controller which the system APIs do not provide by its HID device. */
class HidGamepad
{
public:
    /**
     * Opens the first matching device which is not used by another instance.
     * @return nullptr if there is no such device.
     */
    static std::unique_ptr<HidGamepad> open(uint16_t vendorId, uint16_t productId);

    /** Stops the vibration. */
    virtual ~HidGamepad() = default;

    /** Has to be called regularly to keep the vibration going. */
    void update()
    {
        // The DualSense stops after 5 seconds.
        if (isVibrating() && std::chrono::steady_clock::now() - _vibrationTime > std::chrono::seconds(2))
            setVibration(_left, _right);
    }

    /** Sets the speed of the strong left and the weak right motor. */
    bool setVibration(uint8_t left, uint8_t right)
    {
        if (!sendVibration(left, right))
            return false;
        _left          = left;
        _right         = right;
        _vibrationTime = std::chrono::steady_clock::now();
        return true;
    }

    /**
     * Gets the average motion since the last call.
     * @return false if there is no new data.
     */
    virtual bool readMotion(Controller::MotionStatus& status) = 0;

protected:
    virtual bool sendVibration(uint8_t left, uint8_t right) = 0;

    bool isVibrating() const { return _left != 0 || _right != 0; }

private:
    uint8_t _left  = 0;
    uint8_t _right = 0;
    std::chrono::steady_clock::time_point _vibrationTime;
};

/// @endcond

}  // namespace ax
