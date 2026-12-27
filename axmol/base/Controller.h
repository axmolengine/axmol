/****************************************************************************
 Copyright (c) 2014-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.

 https://axmol.dev/

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in
 all copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 THE SOFTWARE.
 ****************************************************************************/

#pragma once

#if (AX_TARGET_PLATFORM == AX_PLATFORM_ANDROID || AX_TARGET_PLATFORM == AX_PLATFORM_IOS || \
     AX_TARGET_PLATFORM == AX_PLATFORM_MAC || AX_TARGET_PLATFORM == AX_PLATFORM_LINUX ||   \
     defined(_WIN32) /* win32 & winuwp */ || AX_TARGET_PLATFORM == AX_PLATFORM_WASM)

#    include "axmol/platform/PlatformMacros.h"
#    include "axmol/math/Vec3.h"
#    include <memory>
#    include <string>
#    include <vector>
#    include <unordered_map>

namespace ax
{

class ControllerImpl;
class ControllerEventListener;
class ControllerEvent;
class EventDispatcher;
class HidGamepad;

/**
 * @addtogroup base
 * @{
 */

/**
 * @class Controller
 * @brief A Controller object represents a connected physical game controller.
 */
class AX_DLL Controller
{
public:
    /**
     * Controllers' standard  key
     * Controller receives only standard key which contained within enum Key by default.
     */
    enum Key
    {
        KEY_NONE = 0,

        JOYSTICK_LEFT_X = 1000,
        JOYSTICK_LEFT_Y,
        JOYSTICK_RIGHT_X,
        JOYSTICK_RIGHT_Y,

        BUTTON_A,
        BUTTON_B,
        BUTTON_C,
        BUTTON_X,
        BUTTON_Y,
        BUTTON_Z,

        BUTTON_DPAD_UP,
        BUTTON_DPAD_DOWN,
        BUTTON_DPAD_LEFT,
        BUTTON_DPAD_RIGHT,
        BUTTON_DPAD_CENTER,

        BUTTON_LEFT_SHOULDER,
        BUTTON_RIGHT_SHOULDER,

        AXIS_LEFT_TRIGGER,
        AXIS_RIGHT_TRIGGER,

        BUTTON_LEFT_THUMBSTICK,
        BUTTON_RIGHT_THUMBSTICK,

        BUTTON_START,
        BUTTON_SELECT,

        BUTTON_PAUSE,
        KEY_MAX
    };

    /**
     * @struct KeyStatus
     *
     */
    typedef struct _keyStatus
    {
        /** A Boolean value that indicates whether the key is considered pressed. */
        bool isPressed;
        /** The value of key.This value is used in conjunction with the isPressed parameter. */
        float value;
        /** A Boolean value that indicates whether the value of key is analog.
         * If isAnalog is true, the key value might be a float from -1 to 1.
         * If isAnalog is false, the key value would be contain one number: 0 or 1.
         */
        bool isAnalog;
    } KeyStatus;

    /**
     * @struct MotionStatus
     * The motion sensor values of a controller. The axes are relative to the controller lying flat on a table: x points
     * to the right, y up and z towards the player.
     */
    struct MotionStatus
    {
        /** Rotation speed around each axis in degrees per second, counterclockwise when looking against the axis. */
        Vec3 gyro;
        /** Acceleration in g including gravity, so it is (0, 1, 0) for a controller lying on a table. */
        Vec3 acceleration;
    };

    static const int TAG_UNSET = -1;

    /**
     * Gets all Controller objects.
     */
    static const std::vector<Controller*>& getAllController() { return s_allController; }

    /**
     * Gets a Controller object with tag.
     *
     * @param tag   An identifier to find the controller.
     * @return A Controller object.
     */
    static Controller* getControllerByTag(int tag);

    /**
     * Gets a Controller object with device ID.
     *
     * @param deviceId   A unique identifier to find the controller.
     * @return A Controller object.
     */
    static Controller* getControllerByDeviceId(int deviceId);

    /**
     * Start discovering new controllers.
     *
     * @warning The API has an empty implementation on Android.
     */
    static void startDiscoveryController();

    /**
     * Stop the discovery process.
     *
     * @warning The API has an empty implementation on Android.
     */
    static void stopDiscoveryController();

    /**
     * Gets the name of this Controller object.
     */
    std::string_view getDeviceName() const { return _deviceName; }

    /**
     * Gets the Controller id.
     */
    int getDeviceId() const { return _deviceId; }

    /**
     * Indicates whether the Controller is connected.
     */
    bool isConnected() const;

    /**
     *
     */
    const KeyStatus& getKeyStatus(int keyCode);

    /**
     * Whether the motion sensors of this controller can be used. Currently these are the PlayStation controllers
     * DualShock 4 and DualSense on Windows.
     */
    bool isMotionSupported() const;

    /**
     * Turns reading the motion sensors on or off, it is off by default.
     *
     * If it is on, ControllerEventListener::onMotionEvent is called in each frame with new values.
     *
     * @warning UWP apps need the device capability "humaninterfacedevice" in the Package.appxmanifest, see cpp-tests.
     *
     * @return True on success, false if the controller has no supported motion sensors or can't be opened. On UWP the
     * controller is opened in the background, errors are only logged there.
     */
    bool setMotionEnabled(bool enabled);

    bool isMotionEnabled() const { return _isMotionEnabled; }

    /**
     * Gets the last values of the motion sensors, which are zero until the first ones have been received.
     */
    const MotionStatus& getMotionStatus() const { return _motionStatus; }

    /**
     * Sets the speed of the vibration motors. They keep running until the speed is set to 0 or the controller is
     * removed.
     *
     * Currently this is supported on Windows by Xbox compatible controllers, DualShock 4 and DualSense. On UWP the
     * PlayStation controllers need the same device capability as the motion sensors.
     *
     * @param left  Speed of the left motor from 0 to 1, usually the strong one with a low frequency.
     * @param right Speed of the right motor from 0 to 1, usually the weak one with a high frequency.
     * @return True on success, false if the controller does not support it.
     */
    bool setVibration(float left, float right);

    /**
     * Activate receives key event from external key. e.g. back,menu.
     * Controller receives only standard key which contained within enum Key by default.
     *
     * @warning The API only work on the android platform for support diversified game controller.
     *
     * @param externalKeyCode   External key code.
     * @param receive   True if external key event on this controller should be receive, false otherwise.
     */
    void receiveExternalKeyEvent(int externalKeyCode, bool receive);

    /**
     * Changes the tag that is used to identify the controller easily.
     * @param tag   A integer that identifies the controller.
     */
    void setTag(int tag) { _controllerTag = tag; }

    /**
     * Returns a tag that is used to identify the controller easily.
     *
     * @return An integer that identifies the controller.
     */
    int getTag() const { return _controllerTag; }

private:
    static std::vector<Controller*> s_allController;

    Controller();
    virtual ~Controller();

    void init();

    void onConnected();
    void onDisconnected();
    void onButtonEvent(int keyCode, bool isPressed, float value, bool isAnalog);
    void onAxisEvent(int axisCode, float value, bool isAnalog);
    void registerListeners();
    void pollHid();
    bool openHid();
    bool setSystemVibration(float left, float right);

    std::unordered_map<int, KeyStatus> _allKeyStatus;
    std::unordered_map<int, KeyStatus> _allKeyPrevStatus;

    std::string _deviceName;
    int _deviceId;

    int _controllerTag;

    // USB IDs, 0 if unknown
    uint16_t _vendorId  = 0;
    uint16_t _productId = 0;

    bool _isMotionEnabled = false;
    MotionStatus _motionStatus;

    float _leftVibration  = 0.0f;
    float _rightVibration = 0.0f;

    std::shared_ptr<HidGamepad> _hidGamepad;

    ControllerImpl* _impl;

    EventDispatcher* _eventDispatcher;
    ControllerEvent* _connectEvent;
    ControllerEvent* _keyEvent;
    ControllerEvent* _axisEvent;

#    if (AX_TARGET_PLATFORM == AX_PLATFORM_LINUX || AX_TARGET_PLATFORM == AX_PLATFORM_WIN32)
    // FIXME: Once GLFW 3.3 is bundled with cocos2d-x, remove these unordered
    // maps. They won't be needed. We will only need to provide a mapping from
    // the GLFW gamepad key codes to the Controller::Key.

    // Attach the controller profiles from CCController-linux-win32.cpp to each
    // of the Controller variables in order to minimize profile lookup time.

    // Note: this increases memory usage unnecessarily since the same maps are
    // already stored on ControllerImpl within the static member variable
    // "s_controllerProfiles", but on these platforms the increase in memory
    // usage is negligible.  Peformance over memory optimization was
    // consciously chosen.

    std::unordered_map<int, int> _buttonInputMap;
    std::unordered_map<int, int> _axisInputMap;

    // XInput user index, -1 for other controllers
    int _xinputIndex = -1;
#    endif

    friend class ControllerImpl;
    friend class ControllerEventListener;
};

// end group
/// @}

}  // namespace ax
#endif
