//========================================================================
// GLFW 3.5 Linux - www.glfw.org
//------------------------------------------------------------------------
// Copyright (c) 2002-2006 Marcus Geelnard
// Copyright (c) 2006-2017 Camilla Löwy <elmindreda@glfw.org>
//
// This software is provided 'as-is', without any express or implied
// warranty. In no event will the authors be held liable for any damages
// arising from the use of this software.
//
// Permission is granted to anyone to use this software for any purpose,
// including commercial applications, and to alter it and redistribute it
// freely, subject to the following restrictions:
//
// 1. The origin of this software must not be misrepresented; you must not
//    claim that you wrote the original software. If you use this software
//    in a product, an acknowledgment in the product documentation would
//    be appreciated but is not required.
//
// 2. Altered source versions must be plainly marked as such, and must not
//    be misrepresented as being the original software.
//
// 3. This notice may not be removed or altered from any source
//    distribution.
//
//========================================================================

#include "internal.h"

#if defined(GLFW_BUILD_LINUX_JOYSTICK)

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef SYN_DROPPED // < v2.6.39 kernel headers
// Workaround for CentOS-6, which is supported till 2020-11-30, but still on v2.6.32
#define SYN_DROPPED 3
#endif

// Apply an EV_KEY event to the specified joystick
//
static void handleKeyEvent(_GLFWjoystick* js, int code, int value)
{
    if (code < BTN_MISC || code >= KEY_CNT)
        return;

    const int button = js->linjs.keyMap[code - BTN_MISC];
    if (button < 0)
        return;

    _glfwInputJoystickButton(js, button, value ? GLFW_PRESS : GLFW_RELEASE);
}

// Apply an EV_ABS event to the specified joystick
//
static void handleAbsEvent(_GLFWjoystick* js, int code, int value)
{
    const int index = js->linjs.absMap[code];

    if (code >= ABS_HAT0X && code <= ABS_HAT3Y)
    {
        static const char stateMap[3][3] =
        {
            { GLFW_HAT_CENTERED, GLFW_HAT_UP,       GLFW_HAT_DOWN },
            { GLFW_HAT_LEFT,     GLFW_HAT_LEFT_UP,  GLFW_HAT_LEFT_DOWN },
            { GLFW_HAT_RIGHT,    GLFW_HAT_RIGHT_UP, GLFW_HAT_RIGHT_DOWN },
        };

        const int hat = (code - ABS_HAT0X) / 2;
        const int axis = (code - ABS_HAT0X) % 2;
        int* state = js->linjs.hats[hat];

        // NOTE: Looking at several input drivers, it seems all hat events use
        //       -1 for left / up, 0 for centered and 1 for right / down
        if (value == 0)
            state[axis] = 0;
        else if (value < 0)
            state[axis] = 1;
        else if (value > 0)
            state[axis] = 2;

        _glfwInputJoystickHat(js, index, stateMap[state[0]][state[1]]);
    }
    else
    {
        const struct input_absinfo* info = &js->linjs.absInfo[code];
        float normalized = value;

        const int range = info->maximum - info->minimum;
        if (range)
        {
            // Normalize to 0.0 -> 1.0
            normalized = (normalized - info->minimum) / range;
            // Normalize to -1.0 -> 1.0
            normalized = normalized * 2.0f - 1.0f;
        }

        _glfwInputJoystickAxis(js, index, normalized);
    }
}

// Poll state of absolute axes
//
static void pollAbsState(_GLFWjoystick* js)
{
    for (int code = 0;  code < ABS_CNT;  code++)
    {
        if (js->linjs.absMap[code] < 0)
            continue;

        struct input_absinfo* info = &js->linjs.absInfo[code];

        if (ioctl(js->linjs.fd, EVIOCGABS(code), info) < 0)
            continue;

        handleAbsEvent(js, code, info->value);
    }
}

#define isBitSet(bit, arr) (arr[(bit) / 8] & (1 << ((bit) % 8)))

// Determine from Linux evdev capability bitmaps and properties whether an
// event node is a joystick/gamepad rather than a keyboard, pointer, touch
// surface, digitizer, accelerometer, or consumer control exposing unrelated
// absolute axes such as ABS_VOLUME.
//
static GLFWbool isJoystickDevice(int fd,
                                 const unsigned char* evBits,
                                 const unsigned char* keyBits,
                                 const unsigned char* absBits)
{
    if (!isBitSet(EV_ABS, evBits))
        return GLFW_FALSE;

#if defined(EVIOCGPROP) && defined(INPUT_PROP_CNT)
    unsigned char propBits[(INPUT_PROP_CNT + 7) / 8] = {0};
    if (ioctl(fd, EVIOCGPROP(sizeof(propBits)), propBits) >= 0)
    {
#if defined(INPUT_PROP_DIRECT)
        if (isBitSet(INPUT_PROP_DIRECT, propBits))
            return GLFW_FALSE;
#endif
#if defined(INPUT_PROP_POINTER)
        if (isBitSet(INPUT_PROP_POINTER, propBits))
            return GLFW_FALSE;
#endif
#if defined(INPUT_PROP_ACCELEROMETER)
        if (isBitSet(INPUT_PROP_ACCELEROMETER, propBits))
            return GLFW_FALSE;
#endif
    }
#else
    (void) fd;
#endif

    // Exclude pointers, touchpads/touchscreens, and pen digitizers
    if (isBitSet(BTN_LEFT, keyBits) ||
        isBitSet(BTN_TOOL_PEN, keyBits) ||
        isBitSet(BTN_TOOL_FINGER, keyBits) ||
        isBitSet(BTN_TOUCH, keyBits) ||
        isBitSet(BTN_STYLUS, keyBits))
    {
        return GLFW_FALSE;
    }

#if defined(ABS_MT_POSITION_X)
    if (isBitSet(ABS_MT_POSITION_X, absBits))
        return GLFW_FALSE;
#endif

    // Exclude full keyboards while permitting gamepads that report media or
    // capture keys (such as KEY_RECORD for the Xbox Share button)
    if (isBitSet(KEY_A, keyBits) &&
        isBitSet(KEY_Z, keyBits) &&
        isBitSet(KEY_ENTER, keyBits))
    {
        return GLFW_FALSE;
    }

    // Require at least one stick, throttle, wheel, pedal, or hat axis so
    // devices exposing only ABS_VOLUME / ABS_MISC are not treated as joysticks
    static const int joystickAxes[] =
    {
        ABS_X, ABS_Y, ABS_Z,
        ABS_RX, ABS_RY, ABS_RZ,
        ABS_THROTTLE, ABS_RUDDER, ABS_WHEEL,
        ABS_GAS, ABS_BRAKE,
        ABS_HAT0X, ABS_HAT0Y,
        ABS_HAT1X, ABS_HAT1Y,
        ABS_HAT2X, ABS_HAT2Y,
        ABS_HAT3X, ABS_HAT3Y
    };

    for (size_t i = 0;  i < sizeof(joystickAxes) / sizeof(joystickAxes[0]);  i++)
    {
        if (isBitSet(joystickAxes[i], absBits))
            return GLFW_TRUE;
    }

    return GLFW_FALSE;
}

static void mapEvdevButton(_GLFWmapelement* e, const _GLFWjoystick* js, int code)
{
    if (code < BTN_MISC || code >= KEY_CNT)
        return;

    const int index = js->linjs.keyMap[code - BTN_MISC];
    if (index >= 0 && index <= 255)
    {
        e->type = _GLFW_JOYSTICK_BUTTON;
        e->index = (uint8_t) index;
    }
}

static void mapEvdevAxis(_GLFWmapelement* e, const _GLFWjoystick* js, int code)
{
    if (code < 0 || code >= ABS_CNT)
        return;

    const int index = js->linjs.absMap[code];
    if (index >= 0 && index <= 255)
    {
        e->type = _GLFW_JOYSTICK_AXIS;
        e->index = (uint8_t) index;
        e->axisScale = 1;
        e->axisOffset = 0;
    }
}

// Build a fallback gamepad mapping from standard Linux evdev gamepad codes
// (Documentation/input/gamepad.rst) for controllers not matched in mappings.h.
//
static void buildEvdevFallbackMapping(_GLFWjoystick* js,
                                      const unsigned char* keyBits,
                                      const unsigned char* absBits)
{
    if (!isBitSet(BTN_A, keyBits) || !isBitSet(BTN_B, keyBits) ||
        !isBitSet(BTN_X, keyBits) || !isBitSet(BTN_Y, keyBits) ||
        !isBitSet(ABS_X, absBits) || !isBitSet(ABS_Y, absBits))
    {
        return;
    }

    _GLFWmapping* m = &js->fallbackMapping;
    memset(m, 0, sizeof(*m));
    strncpy(m->name, js->name, sizeof(m->name) - 1);
    strncpy(m->guid, js->guid, sizeof(m->guid) - 1);

    static const struct { int target; int code; } buttons[] =
    {
        { GLFW_GAMEPAD_BUTTON_A,            BTN_A      },
        { GLFW_GAMEPAD_BUTTON_B,            BTN_B      },
        { GLFW_GAMEPAD_BUTTON_X,            BTN_X      },
        { GLFW_GAMEPAD_BUTTON_Y,            BTN_Y      },
        { GLFW_GAMEPAD_BUTTON_LEFT_BUMPER,  BTN_TL     },
        { GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER, BTN_TR     },
        { GLFW_GAMEPAD_BUTTON_BACK,         BTN_SELECT },
        { GLFW_GAMEPAD_BUTTON_START,        BTN_START  },
        { GLFW_GAMEPAD_BUTTON_GUIDE,        BTN_MODE   },
        { GLFW_GAMEPAD_BUTTON_LEFT_THUMB,   BTN_THUMBL },
        { GLFW_GAMEPAD_BUTTON_RIGHT_THUMB,  BTN_THUMBR },
    };

    for (size_t i = 0;  i < sizeof(buttons) / sizeof(buttons[0]);  i++)
        mapEvdevButton(&m->buttons[buttons[i].target], js, buttons[i].code);

    if (isBitSet(ABS_HAT0X, absBits) && isBitSet(ABS_HAT0Y, absBits) &&
        js->linjs.absMap[ABS_HAT0X] >= 0 && js->linjs.absMap[ABS_HAT0X] < 16)
    {
        static const struct { int target; uint8_t bit; } hats[] =
        {
            { GLFW_GAMEPAD_BUTTON_DPAD_UP,    GLFW_HAT_UP    },
            { GLFW_GAMEPAD_BUTTON_DPAD_RIGHT, GLFW_HAT_RIGHT },
            { GLFW_GAMEPAD_BUTTON_DPAD_DOWN,  GLFW_HAT_DOWN  },
            { GLFW_GAMEPAD_BUTTON_DPAD_LEFT,  GLFW_HAT_LEFT  },
        };
        const uint8_t hat = (uint8_t) (js->linjs.absMap[ABS_HAT0X] << 4);
        for (size_t i = 0;  i < sizeof(hats) / sizeof(hats[0]);  i++)
        {
            m->buttons[hats[i].target].type  = _GLFW_JOYSTICK_HATBIT;
            m->buttons[hats[i].target].index = hat | hats[i].bit;
        }
    }
#if defined(BTN_DPAD_UP) && defined(BTN_DPAD_RIGHT) && defined(BTN_DPAD_DOWN) && defined(BTN_DPAD_LEFT)
    else
    {
        static const struct { int target; int code; } dpad[] =
        {
            { GLFW_GAMEPAD_BUTTON_DPAD_UP,    BTN_DPAD_UP    },
            { GLFW_GAMEPAD_BUTTON_DPAD_RIGHT, BTN_DPAD_RIGHT },
            { GLFW_GAMEPAD_BUTTON_DPAD_DOWN,  BTN_DPAD_DOWN  },
            { GLFW_GAMEPAD_BUTTON_DPAD_LEFT,  BTN_DPAD_LEFT  },
        };
        for (size_t i = 0;  i < sizeof(dpad) / sizeof(dpad[0]);  i++)
            mapEvdevButton(&m->buttons[dpad[i].target], js, dpad[i].code);
    }
#endif

    mapEvdevAxis(&m->axes[GLFW_GAMEPAD_AXIS_LEFT_X], js, ABS_X);
    mapEvdevAxis(&m->axes[GLFW_GAMEPAD_AXIS_LEFT_Y], js, ABS_Y);

    const GLFWbool hasGasBrake = isBitSet(ABS_BRAKE, absBits) && isBitSet(ABS_GAS, absBits);
    const GLFWbool hasRxRy = isBitSet(ABS_RX, absBits) && isBitSet(ABS_RY, absBits);
    const GLFWbool hasZRz = isBitSet(ABS_Z, absBits) && isBitSet(ABS_RZ, absBits);

    if (hasRxRy || hasZRz)
    {
        mapEvdevAxis(&m->axes[GLFW_GAMEPAD_AXIS_RIGHT_X], js, hasRxRy ? ABS_RX : ABS_Z);
        mapEvdevAxis(&m->axes[GLFW_GAMEPAD_AXIS_RIGHT_Y], js, hasRxRy ? ABS_RY : ABS_RZ);
    }

    if (hasGasBrake || (hasRxRy && hasZRz))
    {
        mapEvdevAxis(&m->axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER],  js, hasGasBrake ? ABS_BRAKE : ABS_Z);
        mapEvdevAxis(&m->axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER], js, hasGasBrake ? ABS_GAS   : ABS_RZ);
    }
    else
    {
        mapEvdevButton(&m->axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER],  js, BTN_TL2);
        mapEvdevButton(&m->axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER], js, BTN_TR2);
    }

    js->hasFallbackMapping = GLFW_TRUE;
}

// Attempt to open the specified joystick device
//
static GLFWbool openJoystickDevice(const char* path)
{
    for (int jid = 0;  jid <= GLFW_JOYSTICK_LAST;  jid++)
    {
        if (!_glfw.joysticks[jid].connected)
            continue;
        if (strcmp(_glfw.joysticks[jid].linjs.path, path) == 0)
            return GLFW_FALSE;
    }

    _GLFWjoystickLinux linjs = {0};
    linjs.fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (linjs.fd == -1)
        return GLFW_FALSE;

    unsigned char evBits[(EV_CNT + 7) / 8] = {0};
    unsigned char keyBits[(KEY_CNT + 7) / 8] = {0};
    unsigned char absBits[(ABS_CNT + 7) / 8] = {0};
    struct input_id id;

    if (ioctl(linjs.fd, EVIOCGBIT(0, sizeof(evBits)), evBits) < 0 ||
        ioctl(linjs.fd, EVIOCGBIT(EV_KEY, sizeof(keyBits)), keyBits) < 0 ||
        ioctl(linjs.fd, EVIOCGBIT(EV_ABS, sizeof(absBits)), absBits) < 0 ||
        ioctl(linjs.fd, EVIOCGID, &id) < 0)
    {
        _glfwInputError(GLFW_PLATFORM_ERROR,
                        "Linux: Failed to query input device: %s",
                        strerror(errno));
        close(linjs.fd);
        return GLFW_FALSE;
    }

    // Ensure this device supports the events expected of a joystick
    if (!isJoystickDevice(linjs.fd, evBits, keyBits, absBits))
    {
        close(linjs.fd);
        return GLFW_FALSE;
    }

    char name[256] = "";

    if (ioctl(linjs.fd, EVIOCGNAME(sizeof(name)), name) < 0)
        strncpy(name, "Unknown", sizeof(name));

    char guid[33] = "";

    // Generate a joystick GUID that matches the SDL 2.0.5+ one
    if (id.vendor && id.product && id.version)
    {
        sprintf(guid, "%02x%02x0000%02x%02x0000%02x%02x0000%02x%02x0000",
                id.bustype & 0xff, id.bustype >> 8,
                id.vendor & 0xff,  id.vendor >> 8,
                id.product & 0xff, id.product >> 8,
                id.version & 0xff, id.version >> 8);
    }
    else
    {
        sprintf(guid, "%02x%02x0000%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x00",
                id.bustype & 0xff, id.bustype >> 8,
                name[0], name[1], name[2], name[3],
                name[4], name[5], name[6], name[7],
                name[8], name[9], name[10]);
    }

    int axisCount = 0, buttonCount = 0, hatCount = 0;

    for (int code = BTN_MISC;  code < KEY_CNT;  code++)
    {
        linjs.keyMap[code - BTN_MISC] = -1;
        if (!isBitSet(code, keyBits))
            continue;

        linjs.keyMap[code - BTN_MISC] = buttonCount;
        buttonCount++;
    }

    for (int code = 0;  code < ABS_CNT;  code++)
    {
        linjs.absMap[code] = -1;
        if (!isBitSet(code, absBits))
            continue;

        if (code >= ABS_HAT0X && code <= ABS_HAT3Y)
        {
            linjs.absMap[code] = hatCount;
            hatCount++;
            // Skip the Y axis
            code++;
        }
        else
        {
            if (ioctl(linjs.fd, EVIOCGABS(code), &linjs.absInfo[code]) < 0)
                continue;

            linjs.absMap[code] = axisCount;
            axisCount++;
        }
    }

    _GLFWjoystick* js =
        _glfwAllocJoystick(name, guid, axisCount, buttonCount, hatCount);
    if (!js)
    {
        close(linjs.fd);
        return GLFW_FALSE;
    }

    strncpy(linjs.path, path, sizeof(linjs.path) - 1);
    memcpy(&js->linjs, &linjs, sizeof(linjs));
    buildEvdevFallbackMapping(js, keyBits, absBits);

    pollAbsState(js);

    _glfwInputJoystick(js, GLFW_CONNECTED);
    return GLFW_TRUE;
}

#undef isBitSet

// Frees all resources associated with the specified joystick
//
static void closeJoystick(_GLFWjoystick* js)
{
    _glfwInputJoystick(js, GLFW_DISCONNECTED);
    close(js->linjs.fd);
    _glfwFreeJoystick(js);
}

// Lexically compare joysticks by name; used by qsort
//
static int compareJoysticks(const void* fp, const void* sp)
{
    const _GLFWjoystick* fj = fp;
    const _GLFWjoystick* sj = sp;
    return strcmp(fj->linjs.path, sj->linjs.path);
}


//////////////////////////////////////////////////////////////////////////
//////                       GLFW internal API                      //////
//////////////////////////////////////////////////////////////////////////

void _glfwDetectJoystickConnectionLinux(void)
{
    if (_glfw.linjs.inotify <= 0)
        return;

    ssize_t offset = 0;
    char buffer[16384];
    const ssize_t size = read(_glfw.linjs.inotify, buffer, sizeof(buffer));

    while (size > offset)
    {
        regmatch_t match;
        const struct inotify_event* e = (struct inotify_event*) (buffer + offset);

        offset += sizeof(struct inotify_event) + e->len;

        if (regexec(&_glfw.linjs.regex, e->name, 1, &match, 0) != 0)
            continue;

        char path[PATH_MAX];
        snprintf(path, sizeof(path), "/dev/input/%s", e->name);

        if (e->mask & (IN_CREATE | IN_ATTRIB))
            openJoystickDevice(path);
        else if (e->mask & IN_DELETE)
        {
            for (int jid = 0;  jid <= GLFW_JOYSTICK_LAST;  jid++)
            {
                if (strcmp(_glfw.joysticks[jid].linjs.path, path) == 0)
                {
                    closeJoystick(_glfw.joysticks + jid);
                    break;
                }
            }
        }
    }
}


//////////////////////////////////////////////////////////////////////////
//////                       GLFW platform API                      //////
//////////////////////////////////////////////////////////////////////////

GLFWbool _glfwInitJoysticksLinux(void)
{
    const char* dirname = "/dev/input";

    _glfw.linjs.inotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (_glfw.linjs.inotify > 0)
    {
        // HACK: Register for IN_ATTRIB to get notified when udev is done
        //       This works well in practice but the true way is libudev

        _glfw.linjs.watch = inotify_add_watch(_glfw.linjs.inotify,
                                              dirname,
                                              IN_CREATE | IN_ATTRIB | IN_DELETE);
    }

    // Continue without device connection notifications if inotify fails

    _glfw.linjs.regexCompiled = (regcomp(&_glfw.linjs.regex, "^event[0-9]\\+$", 0) == 0);
    if (!_glfw.linjs.regexCompiled)
    {
        _glfwInputError(GLFW_PLATFORM_ERROR, "Linux: Failed to compile regex");
        return GLFW_FALSE;
    }

    int count = 0;

    DIR* dir = opendir(dirname);
    if (dir)
    {
        struct dirent* entry;

        while ((entry = readdir(dir)))
        {
            regmatch_t match;

            if (regexec(&_glfw.linjs.regex, entry->d_name, 1, &match, 0) != 0)
                continue;

            char path[PATH_MAX];

            snprintf(path, sizeof(path), "%s/%s", dirname, entry->d_name);

            if (openJoystickDevice(path))
                count++;
        }

        closedir(dir);
    }

    // Continue with no joysticks if enumeration fails

    qsort(_glfw.joysticks, count, sizeof(_GLFWjoystick), compareJoysticks);
    return GLFW_TRUE;
}

void _glfwTerminateJoysticksLinux(void)
{
    for (int jid = 0;  jid <= GLFW_JOYSTICK_LAST;  jid++)
    {
        _GLFWjoystick* js = _glfw.joysticks + jid;
        if (js->connected)
            closeJoystick(js);
    }

    if (_glfw.linjs.inotify > 0)
    {
        if (_glfw.linjs.watch > 0)
            inotify_rm_watch(_glfw.linjs.inotify, _glfw.linjs.watch);

        close(_glfw.linjs.inotify);
    }

    if (_glfw.linjs.regexCompiled)
        regfree(&_glfw.linjs.regex);
}

GLFWbool _glfwPollJoystickLinux(_GLFWjoystick* js, int mode)
{
    // Read all queued events (non-blocking)
    for (;;)
    {
        struct input_event e;

        errno = 0;
        if (read(js->linjs.fd, &e, sizeof(e)) < 0)
        {
            // Reset the joystick slot if the device was disconnected
            if (errno == ENODEV)
                closeJoystick(js);

            break;
        }

        if (e.type == EV_SYN)
        {
            if (e.code == SYN_DROPPED)
                _glfw.linjs.dropped = GLFW_TRUE;
            else if (e.code == SYN_REPORT)
            {
                _glfw.linjs.dropped = GLFW_FALSE;
                pollAbsState(js);
            }
        }

        if (_glfw.linjs.dropped)
            continue;

        if (e.type == EV_KEY)
            handleKeyEvent(js, e.code, e.value);
        else if (e.type == EV_ABS)
            handleAbsEvent(js, e.code, e.value);
    }

    return js->connected;
}

const char* _glfwGetMappingNameLinux(void)
{
    return "Linux";
}

void _glfwUpdateGamepadGUIDLinux(char* guid)
{
}

#endif // GLFW_BUILD_LINUX_JOYSTICK

