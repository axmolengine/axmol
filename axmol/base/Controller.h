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
#    include <string>
#    include <vector>
#    include <unordered_map>

namespace ax
{

class ControllerImpl;
class ControllerEventListener;
class ControllerEvent;
class EventDispatcher;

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
     * Controllers' standard key.
     *
     * Cross-platform axis conventions:
     * - JOYSTICK_LEFT_X / JOYSTICK_RIGHT_X: [-1.0, 1.0] (-1.0 = left, +1.0 = right)
     * - JOYSTICK_LEFT_Y / JOYSTICK_RIGHT_Y: [-1.0, 1.0] (-1.0 = up,   +1.0 = down)
     * - AXIS_LEFT_TRIGGER / AXIS_RIGHT_TRIGGER: [0.0, 1.0] (0.0 = released, 1.0 = fully pressed)
     *
     * Controller receives only standard keys contained within enum Key by default.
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
     * @struct Vibration
     * @brief Rumble and impulse trigger motor intensities, each in [0.0, 1.0].
     */
    struct Vibration
    {
        /** Low-frequency (heavy) motor intensity in [0.0, 1.0]. */
        float leftMotor = 0.0f;
        /** High-frequency (light) motor intensity in [0.0, 1.0]. */
        float rightMotor = 0.0f;
        /** Left impulse trigger motor intensity in [0.0, 1.0] (when supported by the device and backend). */
        float leftTrigger = 0.0f;
        /** Right impulse trigger motor intensity in [0.0, 1.0] (when supported by the device and backend). */
        float rightTrigger = 0.0f;
    };

    static const int TAG_UNSET = -1;

    /**
     * Parses a GLFW gamepad mapping string (`gamecontrollerdb.txt` format) and updates internal gamepad mappings at
     * runtime.
     *
     * Supported on GLFW desktop backends (Win32 / Linux); returns false on platforms managed by OS frameworks.
     *
     * @param mappings Gamepad mapping entries in `gamecontrollerdb.txt` format.
     * @return True if mappings were parsed and applied successfully, false otherwise.
     */
    static bool updateGamepadMappings(std::string_view mappings);

    /**
     * Applies a symmetric deadzone to a normalized single-axis value in [-1.0, 1.0]
     * and linearly rescales the remaining range back to [-1.0, 1.0].
     */
    static float applyDeadzone(float value, float deadzone);

    /**
     * Applies a radial deadzone to a 2D thumbstick vector (x, y) in [-1.0, 1.0]
     * and smoothly rescales the magnitude outside the deadzone back to [0.0, 1.0].
     */
    static void applyRadialDeadzone(float& x, float& y, float deadzone);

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
     * Gets the platform/GLFW device GUID of this Controller object, if available.
     */
    std::string_view getDeviceGuid() const { return _deviceGuid; }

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

    /**
     * Sets the thumbstick deadzone in [0.0, 0.9]. Defaults to 0.1f.
     */
    void setDeadzone(float deadzone);

    /**
     * Gets the current thumbstick deadzone.
     */
    float getDeadzone() const { return _deadzone; }

    /**
     * Returns true if this controller supports rumble/vibration feedback on the current platform.
     */
    bool supportsVibration() const;

    /**
     * Sets rumble / impulse trigger motor intensities (values clamped to [0.0, 1.0]).
     *
     * @param vibration Motor intensities.
     * @return True if vibration was applied, false if unsupported.
     */
    bool setVibration(const Vibration& vibration);

    /**
     * Convenience overload to set rumble / impulse trigger motor intensities.
     */
    bool setVibration(float leftMotor, float rightMotor, float leftTrigger = 0.0f, float rightTrigger = 0.0f);

    /**
     * Stops all vibration motors on this controller.
     */
    void stopVibration();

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

    std::unordered_map<int, KeyStatus> _allKeyStatus;
    std::unordered_map<int, KeyStatus> _allKeyPrevStatus;

    std::string _deviceName;
    std::string _deviceGuid;
    int _deviceId;

    int _controllerTag;
    float _deadzone = 0.1f;

    ControllerImpl* _impl;

    EventDispatcher* _eventDispatcher;
    ControllerEvent* _connectEvent;
    ControllerEvent* _keyEvent;
    ControllerEvent* _axisEvent;

    friend class ControllerImpl;
    friend class ControllerEventListener;
};

// end group
/// @}

}  // namespace ax
#endif
