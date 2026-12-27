## Describe your changes

Adds gamepad support for WinUWP (Windows and Xbox), and motion sensors and vibration for controllers on Win32 and WinUWP.

### WinUWP
- New backend `Controller-winrt.cpp`, based on `Windows.Gaming.Input`: buttons, sticks, triggers, several controllers, connecting and disconnecting.
- Windows does not provide PlayStation controllers as `Gamepad`, so the DualShock 4 and DualSense are read as `RawGameController`.
- `EventDispatcher` never delivered controller events on WinUWP, because its `#if`s only covered Win32.
- Xbox: the B button also raises `BackRequested`, which leaves the app. It is now handled, and the press arrives as `Controller::BUTTON_B`.
- Gamepad buttons no longer arrive as keyboard events in addition.

### Motion sensors and vibration (Win32 and WinUWP)

```cpp
controller->setMotionEnabled(true);  // off by default
listener->onMotionEvent = [](ax::ControllerEvent* event) {
    auto& motion = event->getController()->getMotionStatus();
    // motion.gyro in degrees per second, motion.acceleration in g
};

controller->setVibration(0.8f, 0.3f);  // left (strong), right (weak) motor; 0, 0 stops
```

| | Motion sensors | Vibration |
|---|---|---|
| DualShock 4, DualSense | yes | yes |
| Xbox compatible controllers | no sensors | yes |

- On other platforms `isMotionSupported()`, `setMotionEnabled(true)` and `setVibration()` return `false`.
- The HID device is only opened when an app uses motion or vibration.
- Win32 also gets a default button mapping for the DualSense if there is no profile for it.

### Please note
- WinUWP apps need this in their `Package.appxmanifest` for motion and vibration of PlayStation controllers. It is already in cpp-tests:
  ```xml
  <DeviceCapability Name="humaninterfacedevice">
    <Device Id="any">
      <Function Type="usage:0001 0005" />
    </Device>
  </DeviceCapability>
  ```
- Win32 apps now also link `hid`, `cfgmgr32` and `xinput`.
- Known limit: with two identical PlayStation controllers, motion and vibration could be assigned to the wrong one of the two.

### Tests
- New cpp-test "GameController": shows all inputs and the motion values, the triggers control the vibration.
- New unit tests for the PlayStation reports (`PlayStationPadTests.cpp`).

Tested on Windows 11:
- DualSense over USB, Win32 and WinUWP: motion and vibration
- Simulated gamepads, WinUWP: buttons, sticks, triggers, connecting and disconnecting

Not tested yet: a real Xbox, vibration of Xbox controllers, DualShock 4, Bluetooth, and each single button of the DualSense.

## Issue ticket number and link
None

## Checklist before requesting a review
### For each PR
- [x] Add Copyright if it missed:   
      - `"Copyright (c) 2019-present Simdsoft Limited."`
- [x] Copyright notice guidance:
      - Axmol source files generally use the Simdsoft notice above.
      - Project-wide contributor attribution is maintained in `LICENSE` and `AUTHORS.md`.
      - Do not remove historical upstream or third-party copyright notices from files that already contain them.
- [ ] I have signed the Axmol Contributor Agreement (or am covered by an Enterprise CCA).
- [ ] I have performed a self-review of my code.
       
   Optional:
   - [ ] I have checked readme and add important infos to this PR.
   - [x] I have added/adapted some tests too.
          
### For core/new feature PR
- [ ] I have checked readme and add important infos to this PR.
- [ ] I have added thorough tests.

### Axmol 3.x   ------------------------------------------------------------
### For each 3.x PR 
- [ ] Check the '#include "axmol.h"' and replace it with the needed headers.

🤖 Generated with [Claude Code](https://claude.com/claude-code)
