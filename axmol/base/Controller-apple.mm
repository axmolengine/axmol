/****************************************************************************
 Copyright (c) 2014 cocos2d-x.org
 Copyright (c) 2014-2016 Chukong Technologies Inc.
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include "axmol/base/Controller.h"
#include "axmol/platform/PlatformConfig.h"
#if (AX_TARGET_PLATFORM == AX_PLATFORM_IOS || AX_TARGET_PLATFORM == AX_PLATFORM_MAC)

#    include "axmol/base/Macros.h"
#    include "axmol/base/ControllerEvent.h"
#    include <algorithm>

#    import <CoreHaptics/CoreHaptics.h>
#    import <GameController/GameController.h>
#    if AX_TARGET_PLATFORM == AX_PLATFORM_MAC
#        import <AppKit/NSApplication.h>
#    else
#        import <UIKit/UIApplication.h>
#    endif
#    if AX_TARGET_PLATFORM == AX_PLATFORM_MAC && defined(AX_ENABLE_XBOX_USB_RUMBLE)
#        import <IOKit/hid/IOHIDManager.h>
#        import <IOKit/hid/IOHIDKeys.h>
#        import <IOKit/hid/IOHIDUsageTables.h>
#        include <array>
#    endif

typedef void (^GCControllerConnectionBlock)(GCController* controller);
typedef void (^GCControllerDisconnectionBlock)(GCController* controller);

@interface GCControllerConnectionEventHandler : NSObject {
}

@property(copy) GCControllerConnectionBlock _connectionBlock;
@property(copy) GCControllerDisconnectionBlock _disconnectionBlock;

+ (GCControllerConnectionEventHandler*)getInstance;
+ (void)destroyInstance;
@end

@implementation GCControllerConnectionEventHandler

static GCControllerConnectionEventHandler* __instance = nil;

+ (GCControllerConnectionEventHandler*)getInstance
{

    if (__instance == nil)
    {
        __instance = [[GCControllerConnectionEventHandler alloc] init];
    }
    return __instance;
}

+ (void)destroyInstance
{
    if (__instance)
    {
        __instance = nil;
    }
}

- (void)observerConnection:(GCControllerConnectionBlock)connectBlock
             disconnection:(GCControllerDisconnectionBlock)disconnectBlock
{
    if (self._connectionBlock)
        return;

    self._connectionBlock    = connectBlock;
    self._disconnectionBlock = disconnectBlock;

    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(onControllerConnected:)
                                                 name:GCControllerDidConnectNotification
                                               object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(onControllerDisconnected:)
                                                 name:GCControllerDidDisconnectNotification
                                               object:nil];
#    if AX_TARGET_PLATFORM == AX_PLATFORM_MAC
    auto resignActive = NSApplicationWillResignActiveNotification;
#    else
    auto resignActive = UIApplicationWillResignActiveNotification;
#    endif
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(stopRumble:)
                                                 name:resignActive
                                               object:nil];
}

- (void)stopRumble:(NSNotification*)notification
{
    for (auto controller : ax::Controller::getAllController())
        controller->stopVibration();
}

- (void)dealloc
{
    [[NSNotificationCenter defaultCenter] removeObserver:self];

    // Break block ownership before the singleton goes away.
    self._connectionBlock    = nil;
    self._disconnectionBlock = nil;
}

- (void)onControllerConnected:(NSNotification*)connectedNotification
{
    GCController* controller = (GCController*)[connectedNotification object];

    self._connectionBlock(controller);
}

- (void)onControllerDisconnected:(NSNotification*)connectedNotification
{

    GCController* controller = (GCController*)[connectedNotification object];
    self._disconnectionBlock(controller);
}

@end

#    if AX_TARGET_PLATFORM == AX_PLATFORM_MAC && defined(AX_ENABLE_XBOX_USB_RUMBLE)
namespace
{
// Apple's wired Xbox driver can accept Core Haptics calls without moving the motors.
// Its HID output report 1 forwards a complete 13-byte Xbox GIP command, including
// the command byte (0x09, NOT the HID report ID). See libsdl-org/SDL@3122aba.
using XboxReport = std::array<uint8_t, 13>;

constexpr XboxReport makeXboxReport(const ax::Controller::Vibration& v)
{
    auto level = [](float value) -> uint8_t {
        return value > 0 ? static_cast<uint8_t>(std::clamp(value * 100.0f + 0.5f, 1.0f, 100.0f)) : 0;
    };
    XboxReport report{
        0x09, 0, 0, 9, 0, 0x0f, level(v.leftTrigger), level(v.rightTrigger), level(v.leftMotor), level(v.rightMotor),
        0,    0, 0};
    // Refresh while active, but time out after 150 x 10 ms if the process exits.
    if (report[6] || report[7] || report[8] || report[9])
        report[10] = 150;
    return report;
}

static_assert(makeXboxReport({0.75f, 1.5f, -1.0f, 0.25f}) == XboxReport{9, 0, 0, 9, 0, 15, 0, 25, 75, 100, 150, 0, 0});
static_assert(makeXboxReport({}) == XboxReport{9, 0, 0, 9, 0, 15});
}  // namespace

@interface AxmolXboxUSBRumble : NSObject
+ (instancetype)openForController:(GCController*)controller API_AVAILABLE(macos(15.0));
- (BOOL)setVibration:(const ax::Controller::Vibration&)vibration;
- (void)writeReport;
@end

@implementation AxmolXboxUSBRumble {
    IOHIDDeviceRef _device;
    dispatch_source_t _timer;
    XboxReport _report;
    BOOL _failed;
    BOOL _playing;
}

+ (instancetype)openForController:(GCController*)controller
{
    if (![controller.extendedGamepad isKindOfClass:GCXboxGamepad.class])
        return nil;

    // GCController has no public HID handle. Never pair by player index or
    // enumeration order, especially with a Bluetooth pad of the same name.
    for (GCController* other in GCController.controllers)
        if (other != controller && [other.vendorName isEqualToString:controller.vendorName])
            return nil;

    auto manager = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDManagerOptionIndependentDevices);
    if (!manager)
        return nil;
    IOHIDManagerSetDeviceMatching(manager, (__bridge CFDictionaryRef) @{
        @kIOHIDVendorIDKey : @0x045e,
        @kIOHIDTransportKey : @"USB",
        @kIOHIDDeviceUsagePageKey : @(kHIDPage_GenericDesktop),
        @kIOHIDDeviceUsageKey : @(kHIDUsage_GD_GamePad)
    });
    __attribute__((objc_precise_lifetime)) NSSet* devices = CFBridgingRelease(IOHIDManagerCopyDevices(manager));
    CFRelease(manager);

    IOHIDDeviceRef match = nullptr;
    for (id candidate in devices)
    {
        auto device   = (__bridge IOHIDDeviceRef)candidate;
        auto property = [device](CFStringRef key) { return (__bridge id)IOHIDDeviceGetProperty(device, key); };
        // Microsoft's wired One S, Elite 2 and Series X|S, not Xbox 360.
        int pid = [property(CFSTR(kIOHIDProductIDKey)) intValue];
        if ((pid != 0x02ea && pid != 0x0b00 && pid != 0x0b12) || [property(CFSTR("GCSyntheticDevice")) boolValue])
            continue;
        NSString* product = property(CFSTR(kIOHIDProductKey));
        int reportSize    = [property(CFSTR(kIOHIDMaxOutputReportSizeKey)) intValue];
        if (reportSize != 13 || ![controller.vendorName isEqualToString:product])
        {
            AXLOGW("Xbox USB rumble: unmatched HID {:04x} '{}' (output size {}) for '{}'", pid,
                   product.UTF8String ?: "-", reportSize, controller.vendorName.UTF8String ?: "-");
            continue;
        }
        if (match)
            return nil;
        match = device;
    }
    if (!match)
        return nil;

    auto result = IOHIDDeviceOpen(match, kIOHIDOptionsTypeNone);
    if (result != kIOReturnSuccess)
    {
        AXLOGW("Xbox USB rumble: HID open failed ({:#x})", static_cast<unsigned>(result));
        return nil;
    }
    auto output = [[AxmolXboxUSBRumble alloc] init];
    CFRetain(match);
    output->_device                       = match;
    output->_report                       = makeXboxReport({});
    auto queue                            = dispatch_queue_create("dev.axmol.xbox-rumble", DISPATCH_QUEUE_SERIAL);
    output->_timer                        = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, queue);
    __weak AxmolXboxUSBRumble* weakOutput = output;
    dispatch_source_set_event_handler(output->_timer, ^{
      [weakOutput writeReport];
    });
    dispatch_resume(output->_timer);
    return output;
}

- (BOOL)setVibration:(const ax::Controller::Vibration&)vibration
{
    const auto report = makeXboxReport(vibration);
    @synchronized(self)
    {
        if (_failed)
            return NO;
        if (_report != report)
        {
            _report = report;
            // Coalesce changing trigger levels. A stop fires just once.
            dispatch_source_set_timer(_timer, DISPATCH_TIME_NOW, report[10] ? NSEC_PER_SEC : DISPATCH_TIME_FOREVER, 0);
        }
    }
    return YES;
}

- (void)writeReport
{
    XboxReport report;
    @synchronized(self)
    {
        report = _report;
    }
    auto result = IOHIDDeviceSetReport(_device, kIOHIDReportTypeOutput, 1, report.data(), report.size());
    if (result == kIOReturnSuccess)
    {
        @synchronized(self)
        {
            _playing = report[10] != 0;
        }
    }
    else
    {
        @synchronized(self)
        {
            _failed = YES;
            dispatch_source_cancel(_timer);
        }
        AXLOGW("Xbox USB rumble: HID write failed ({:#x})", static_cast<unsigned>(result));
    }
}

- (void)dealloc
{
    dispatch_source_cancel(_timer);
    BOOL playing;
    @synchronized(self)
    {
        playing = _playing;
    }
    if (playing)
    {
        constexpr auto stop = makeXboxReport({});
        IOHIDDeviceSetReport(_device, kIOHIDReportTypeOutput, 1, stop.data(), stop.size());
    }
    IOHIDDeviceClose(_device, kIOHIDOptionsTypeNone);
    CFRelease(_device);
}
@end
#    endif

// A Core Haptics engine targets a single locality. Keep the player running while
// the motor is active and update its gain instead of restarting it every frame.
API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0))
@interface AXControllerMotor : NSObject
@property(atomic) BOOL invalidated;
- (instancetype)initWithEngine:(CHHapticEngine*)engine;
- (BOOL)setIntensity:(float)intensity;
@end

@implementation AXControllerMotor {
    CHHapticEngine* _engine;
    id<CHHapticPatternPlayer> _player;
}

- (instancetype)initWithEngine:(CHHapticEngine*)engine
{
    if ((self = [super init]))
    {
        _engine = engine;
        // Core Haptics delivers these callbacks off the input thread. Rebuild
        // the engine on the next request, never from a system callback.
        __weak AXControllerMotor* motor = self;
        _engine.resetHandler            = ^{
          motor.invalidated = YES;
        };
        _engine.stoppedHandler = ^(CHHapticEngineStoppedReason) {
          motor.invalidated = YES;
        };
    }
    return self;
}

- (void)dealloc
{
    [_player stopAtTime:CHHapticTimeImmediate error:nullptr];
    [_engine stopWithCompletionHandler:nil];
}

- (BOOL)setIntensity:(float)intensity
{
    if (intensity == 0.0f)
    {
        BOOL stopped = !_player || [_player stopAtTime:CHHapticTimeImmediate error:nullptr];
        _player      = nil;
        return stopped;
    }

    if (!_player)
    {
        if (![_engine startAndReturnError:nullptr])
            return NO;

        auto gain    = [[CHHapticEventParameter alloc] initWithParameterID:CHHapticEventParameterIDHapticIntensity
                                                                  value:1.0f];
        auto event   = [[CHHapticEvent alloc] initWithEventType:CHHapticEventTypeHapticContinuous
                                                   parameters:@[ gain ]
                                                 relativeTime:0
                                                     duration:GCHapticDurationInfinite];
        auto pattern = [[CHHapticPattern alloc] initWithEvents:@[ event ] parameters:@[] error:nullptr];
        if (!pattern)
            return NO;
        _player = [_engine createPlayerWithPattern:pattern error:nullptr];
        if (![_player startAtTime:CHHapticTimeImmediate error:nullptr])
            return NO;
    }

    auto gain = [[CHHapticDynamicParameter alloc] initWithParameterID:CHHapticDynamicParameterIDHapticIntensityControl
                                                                value:intensity
                                                         relativeTime:0];
    return [_player sendParameters:@[ gain ] atTime:CHHapticTimeImmediate error:nullptr];
}
@end

namespace ax
{

class ControllerImpl
{
public:
    GCController* _gcController = nil;
    void bindInputs(Controller* controller);
#    if AX_TARGET_PLATFORM == AX_PLATFORM_MAC && defined(AX_ENABLE_XBOX_USB_RUMBLE)
    AxmolXboxUSBRumble* _usbRumble = nil;
#    endif

    bool setVibration(const Controller::Vibration& vibration) API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0))
    {
#    if AX_TARGET_PLATFORM == AX_PLATFORM_MAC && defined(AX_ENABLE_XBOX_USB_RUMBLE)
        if (_usbRumble)
            return [_usbRumble setVibration:vibration];
#    endif
        auto haptics    = _gcController.haptics;
        auto localities = haptics.supportedLocalities;
        if (!localities.count)
            return false;

        auto apply = [&](int index, GCHapticsLocality locality, float intensity) {
            auto& motor = _motors[index];
            intensity   = std::clamp(intensity, 0.0f, 1.0f);
            if (motor.invalidated)
                motor = nil;
            if (!motor)
            {
                if (intensity == 0.0f)
                    return true;
                auto engine = [haptics createEngineWithLocality:locality];
                if (!engine)
                    return false;
                motor = [[AXControllerMotor alloc] initWithEngine:engine];
            }
            if ([motor setIntensity:intensity])
                return true;
            motor = nil;
            return false;
        };

        // Never short-circuit a motor update: a failed channel must not prevent
        // the others from stopping. Optional trigger motors are best effort.
        bool ok;
        if ([localities containsObject:GCHapticsLocalityLeftHandle] &&
            [localities containsObject:GCHapticsLocalityRightHandle])
        {
            ok = apply(0, GCHapticsLocalityLeftHandle, vibration.leftMotor);
            ok &= apply(1, GCHapticsLocalityRightHandle, vibration.rightMotor);
        }
        else
        {
            auto handles = [localities containsObject:GCHapticsLocalityHandles] ? GCHapticsLocalityHandles
                                                                                : GCHapticsLocalityDefault;
            ok           = apply(0, handles, std::max(vibration.leftMotor, vibration.rightMotor));
        }
        if ([localities containsObject:GCHapticsLocalityLeftTrigger])
            apply(2, GCHapticsLocalityLeftTrigger, vibration.leftTrigger);
        if ([localities containsObject:GCHapticsLocalityRightTrigger])
            apply(3, GCHapticsLocalityRightTrigger, vibration.rightTrigger);
        if (!ok)
            for (auto& motor : _motors)
                motor = nil;
        return ok;
    }

private:
    AXControllerMotor* _motors[4] API_AVAILABLE(macos(11.0), ios(14.0), tvos(14.0)) = {};
};

void Controller::startDiscoveryController()
{
    if (NSClassFromString(@"GCController") == nil)
    {
        return;
    }
    auto handler = [GCControllerConnectionEventHandler getInstance];
    [handler
        observerConnection:^(GCController* gcController) {
          for (auto existing : s_allController)
              if (existing->_impl->_gcController == gcController)
                  return;

          auto controller                  = new Controller();
          controller->_impl->_gcController = gcController;

          // get the player index
          GCControllerPlayerIndex playerIndex = gcController.playerIndex;
          if (playerIndex == GCControllerPlayerIndexUnset)
          {
              // apple support up to 4 players
              // ref: https://developer.apple.com/documentation/gamecontroller/gccontrollerplayerindex
              for (int i = 0; i < 4; ++i)
              {
                  bool indexInUse = false;

                  for (GCController* existingController in [GCController controllers])
                  {
                      if (existingController.playerIndex == i)
                      {
                          indexInUse = true;
                          break;
                      }
                  }

                  if (!indexInUse)
                  {
                      gcController.playerIndex = static_cast<GCControllerPlayerIndex>(i);
                      playerIndex              = static_cast<GCControllerPlayerIndex>(i);
                      break;
                  }
              }
          }

          controller->_deviceId   = static_cast<int>(playerIndex);
          controller->_deviceName = (gcController.vendorName ?: @"Controller").UTF8String;

          s_allController.push_back(controller);

          controller->registerListeners();
          controller->onConnected();
        }
        disconnection:^(GCController* gcController) {
          auto iter = std::find_if(s_allController.begin(), s_allController.end(),
                                   [gcController](Controller* c) { return c->_impl->_gcController == gcController; });

          if (iter == s_allController.end())
          {
              AXLOGW("disconnect:Could not find the controller");
              return;
          }

          auto controller = *iter;
          s_allController.erase(iter);
          controller->onDisconnected();
        }];

    for (GCController* controller in [GCController controllers])
        handler._connectionBlock(controller);
    [GCController startWirelessControllerDiscoveryWithCompletionHandler:nil];
}

void Controller::stopDiscoveryController()
{
    if (NSClassFromString(@"GCController") == nil)
    {
        return;
    }
    [GCController stopWirelessControllerDiscovery];
}

Controller::Controller()
    : _deviceId(0)
    , _controllerTag(TAG_UNSET)
    , _impl(new ControllerImpl())
    , _connectEvent(nullptr)
    , _keyEvent(nullptr)
    , _axisEvent(nullptr)
{
    init();
}

Controller::~Controller()
{
    _impl->bindInputs(nullptr);
    delete _impl;

    delete _connectEvent;
    delete _keyEvent;
    delete _axisEvent;
}

void Controller::registerListeners()
{
    _impl->bindInputs(this);
#    if AX_TARGET_PLATFORM == AX_PLATFORM_MAC && defined(AX_ENABLE_XBOX_USB_RUMBLE)
    if (@available(macOS 15.0, *))
    {
        _impl->_usbRumble = [AxmolXboxUSBRumble openForController:_impl->_gcController];
        AXLOGI("Controller #{} ({}): rumble via {}", _deviceId, _deviceName,
               _impl->_usbRumble ? "Xbox USB HID" : (supportsVibration() ? "Core Haptics" : "none"));
    }
#    endif
}

// Passing nullptr removes the same handlers before the C++ controller is destroyed.
void ControllerImpl::bindInputs(Controller* controller)
{
    using Key       = Controller::Key;
    auto bindButton = ^(GCControllerButtonInput* input, Key key) {
      if (!controller)
          input.valueChangedHandler = nil;
      else
          input.valueChangedHandler = ^(GCControllerButtonInput* button, float value, BOOL pressed) {
            if (key == Key::AXIS_LEFT_TRIGGER || key == Key::AXIS_RIGHT_TRIGGER)
                controller->onAxisEvent(key, value, button.isAnalog);
            else
                controller->onButtonEvent(key, pressed, value, button.isAnalog);
          };
    };
    auto bindDpad = ^(GCControllerDirectionPad* dpad) {
      bindButton(dpad.up, Key::BUTTON_DPAD_UP);
      bindButton(dpad.down, Key::BUTTON_DPAD_DOWN);
      bindButton(dpad.left, Key::BUTTON_DPAD_LEFT);
      bindButton(dpad.right, Key::BUTTON_DPAD_RIGHT);
    };
    auto bindAxis = ^(GCControllerAxisInput* input, Key key, float sign) {
      if (!controller)
          input.valueChangedHandler = nil;
      else
          input.valueChangedHandler = ^(GCControllerAxisInput* axis, float value) {
            controller->onAxisEvent(key, sign * value, axis.isAnalog);
          };
    };

    if (auto pad = _gcController.extendedGamepad)
    {
        bindDpad(pad.dpad);
        bindButton(pad.buttonA, Key::BUTTON_A);
        bindButton(pad.buttonB, Key::BUTTON_B);
        bindButton(pad.buttonX, Key::BUTTON_X);
        bindButton(pad.buttonY, Key::BUTTON_Y);
        bindButton(pad.leftShoulder, Key::BUTTON_LEFT_SHOULDER);
        bindButton(pad.rightShoulder, Key::BUTTON_RIGHT_SHOULDER);
        bindButton(pad.leftTrigger, Key::AXIS_LEFT_TRIGGER);
        bindButton(pad.rightTrigger, Key::AXIS_RIGHT_TRIGGER);
        bindAxis(pad.leftThumbstick.xAxis, Key::JOYSTICK_LEFT_X, 1.0f);
        bindAxis(pad.leftThumbstick.yAxis, Key::JOYSTICK_LEFT_Y, -1.0f);
        bindAxis(pad.rightThumbstick.xAxis, Key::JOYSTICK_RIGHT_X, 1.0f);
        bindAxis(pad.rightThumbstick.yAxis, Key::JOYSTICK_RIGHT_Y, -1.0f);

        if (@available(macOS 10.14.1, iOS 12.1, tvOS 12.1, *))
        {
            bindButton(pad.leftThumbstickButton, Key::BUTTON_LEFT_THUMBSTICK);
            bindButton(pad.rightThumbstickButton, Key::BUTTON_RIGHT_THUMBSTICK);
        }

        if (@available(macOS 10.15, iOS 13.0, tvOS 13.0, *))
        {
            // Xbox View is the optional secondary menu button on Apple platforms.
            bindButton(pad.buttonOptions, Key::BUTTON_SELECT);
            bindButton(pad.buttonMenu, Key::BUTTON_START);
            return;
        }
    }
#    if defined(AX_TARGET_OS_TVOS)
    else if (auto micro = _gcController.microGamepad)
    {
        bindDpad(micro.dpad);
        bindButton(micro.buttonA, Key::BUTTON_A);
        bindButton(micro.buttonX, Key::BUTTON_X);
    }
#    endif

    // Profiles without a Menu button only report an instantaneous pause.
    if (!controller)
        _gcController.controllerPausedHandler = nil;
    else
        _gcController.controllerPausedHandler = ^(GCController*) {
          controller->onButtonEvent(Key::BUTTON_PAUSE, true, 1.0f, false);
          controller->onButtonEvent(Key::BUTTON_PAUSE, false, 0.0f, false);
        };
}

bool Controller::supportsVibration() const
{
#    if AX_TARGET_PLATFORM == AX_PLATFORM_MAC && defined(AX_ENABLE_XBOX_USB_RUMBLE)
    if (_impl->_usbRumble)
        return true;
#    endif
    if (@available(macOS 11.0, iOS 14.0, tvOS 14.0, *))
        return _impl->_gcController.haptics.supportedLocalities.count > 0;
    return false;
}

bool Controller::setVibration(const Vibration& vibration)
{
    if (@available(macOS 11.0, iOS 14.0, tvOS 14.0, *))
        return _impl->setVibration(vibration);
    return false;
}

bool Controller::isConnected() const
{
    // isAttachedToDevice describes physical attachment, not wireless connectivity.
    return std::find(s_allController.begin(), s_allController.end(), this) != s_allController.end();
}

void Controller::receiveExternalKeyEvent(int externalKeyCode, bool receive) {}

}  // namespace ax

#endif  // AX_PLATFORM_IOS || AX_PLATFORM_MAC
