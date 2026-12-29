# Axmol Xbox (via UWP) & Gamepad Development / Verification Guide

Axmol targets Xbox consoles (Xbox One / Xbox Series X|S) through **Universal Windows Platform (WinUWP / WinRT, `x64`)** with D3D11 / D3D12 rendering and native `Windows::Gaming::Input::Gamepad` controller support.

---

## 1. Prerequisites

- **Windows 10/11** host with **Visual Studio 2022 (17.9+) / 2026**
  - Workloads: **Desktop development with C++**, **WinUI application development tools**
  - Individual component: **C++ Universal Windows Platform tools** (`x64`)
  - Windows 10/11 SDK (`>= 10.0.17763`)
- **Xbox Controller** connected to PC via USB, Xbox Wireless Adapter, or Bluetooth (for local Win32 & WinUWP testing)
- **(Optional, for console hardware testing)** Xbox One or Xbox Series X|S console switched to **Xbox Dev Mode**

---

## 2. Gamepad / `ax::Controller` Input Contract

Axmol normalizes gamepad input consistently across **Win32/Linux** (`Controller-glfw.cpp`, GLFW 3.5 Gamepad API), **WinUWP/Xbox** (`Controller-winrt.cpp`, `Windows::Gaming::Input::Gamepad`), **Apple** (`Controller-apple.mm`, `GCController`), and **Android**:

| Control | `ax::Controller::Key` | Value Range / Convention |
| --- | --- | --- |
| Face buttons | `BUTTON_A`, `BUTTON_B`, `BUTTON_X`, `BUTTON_Y` | Digital (`isPressed`, `0.0` / `1.0`) |
| D-Pad | `BUTTON_DPAD_UP`, `DOWN`, `LEFT`, `RIGHT` | Digital |
| Bumpers | `BUTTON_LEFT_SHOULDER`, `BUTTON_RIGHT_SHOULDER` | Digital |
| Thumbstick clicks | `BUTTON_LEFT_THUMBSTICK`, `BUTTON_RIGHT_THUMBSTICK` | Digital |
| Menu / View | `BUTTON_START` (Menu), `BUTTON_SELECT` (View) | Digital (*Xbox Guide/Home button is OS-reserved and not exposed by XInput or `Windows::Gaming::Input`*) |
| Left Stick | `JOYSTICK_LEFT_X`, `JOYSTICK_LEFT_Y` | `[-1.0, 1.0]`, X: `-1` Left / `+1` Right, Y: `-1` Up / `+1` Down (radial deadzone) |
| Right Stick | `JOYSTICK_RIGHT_X`, `JOYSTICK_RIGHT_Y` | `[-1.0, 1.0]`, X: `-1` Left / `+1` Right, Y: `-1` Up / `+1` Down (radial deadzone) |
| Analog Triggers | `AXIS_LEFT_TRIGGER`, `AXIS_RIGHT_TRIGGER` | `[0.0, 1.0]` (`0.0` released, `1.0` fully pressed) |

### Deadzone, Device GUID, Community Mapping & Vibration APIs

- `controller->setDeadzone(float)` / `getDeadzone()` — radial thumbstick deadzone with smooth rescaling (default `0.1f`).
- `controller->getDeviceGuid()` — returns the cached GLFW device GUID on Win32/Linux (or `winrt:vid:pid` on WinRT) so games can distinguish Xbox / PlayStation / Switch glyphs.
- `Controller::updateGamepadMappings(std::string_view)` — forwards a GLFW gamepad mapping string (`gamecontrollerdb.txt` format) to `glfwUpdateGamepadMappings()` at runtime on Win32/Linux so new controllers can be supported without rebuilding the engine.
- `controller->supportsVibration()` / `setVibration(leftMotor, rightMotor, leftTrigger, rightTrigger)` / `stopVibration()`:
  - **WinUWP / Xbox**: native `Windows::Gaming::Input::Gamepad::Vibration` (supports main heavy/light motors AND Xbox One / Series LT/RT impulse triggers).
  - **Win32**: native XInput dynamic shim (`XInputSetState`, heavy/light motors).
  - **Linux**: native `evdev` Force Feedback (`FF_RUMBLE` via `EVIOCSFF`, heavy/light motors).
  - **Apple (macOS / iOS / tvOS)**: native Core Haptics via `GCController.haptics` (main handles and optional trigger motors; macOS 15+ also provides opt-in wired Xbox USB HID rumble via `-DAX_ENABLE_XBOX_USB_RUMBLE=ON`).

### Support Scope & Hardware Verification

- **Official regression baseline (verified on physical hardware)**: Standard Xbox / XInput controllers. Verified with an **Xbox Series X|S Wireless Controller** running `cpp-tests` -> `ControllerTest` across **Win32**, **WinUWP**, **Linux**, and **macOS**.
- **Other mainstream controllers (PS4 DualShock 4, PS5 DualSense / DualSense Edge, Nintendo Switch Pro, etc.)**: Standard buttons, thumbsticks, and triggers are supported through **GLFW 3.5** (built-in gamepad mappings + runtime `Controller::updateGamepadMappings()`) on Win32/Linux and **Apple `GCController`** on macOS/iOS/tvOS, with `getDeviceGuid()` / `getDeviceName()` exposed so games can switch button glyphs.
  - **Community-verified on Win32 (GLFW, USB)**: PlayStation 4, PlayStation 5, Nintendo Switch Pro, Xbox One, and Xbox Series X|S (*standard input verified; on Win32, vibration uses XInput and applies to XInput-compatible controllers, and WinUWP `Windows::Gaming::Input::Gamepad` natively enumerates Xbox-protocol controllers*).
  - Model-specific mapping fixes rely on community contributors with physical hardware.
- **Out of engine core scope**: Vendor-proprietary HID protocols and platform-fragmented features (adaptive triggers, lightbars, touchpads, HD rumble, or vendor-only IMU/motion packets) are intentionally kept out of `axmol/base` and should be implemented as optional extensions or game-side integrations.

---

## 3. Xbox-Specific UWP Runtime Behavior (Built into Axmol)

Axmol's WinRT runtime and `proj.winrt` templates configure the required Xbox behaviors automatically:

1. **Disable Xbox Mouse Mode**: `App::App()` sets `RequiresPointerMode(ApplicationRequiresPointerMode::WhenRequested)` so the left thumbstick and `A` button are delivered directly to the game instead of controlling a system cursor.
2. **Disable 200% TV Layout Scaling**: `App::App()` and `Application::boot()` call `ApplicationViewScaling::TrySetDisableLayoutScaling(true)` so Xbox renders at native `1920x1080` instead of `960x540` DIPs.
3. **Full-Bleed TV Bounds**: On `Windows.Xbox`, `Application::boot()` sets `ApplicationViewBoundsMode::UseCoreWindow` to opt out of forced overscan black margins.
4. **Intercept Xbox `B` Button (`BackRequested`)**: `RenderView-winrt` registers `SystemNavigationManager::BackRequested` and silently sets `args.Handled(true)` on `Windows.Xbox` so pressing `B` does not suspend/exit the app back to the Xbox dashboard (non-Xbox WinRT devices still forward back requests to `onBackButtonPressed`).
5. **Filter Gamepad `VirtualKey` Leakage**: `RenderView-winrt` swallows `VirtualKey::GamepadA..GamepadRightThumbstickLeft` on `CoreWindow::KeyDown`/`KeyUp` so XAML focus navigation and keyboard listeners do not conflict with `ax::Controller`.
6. **Manifest Target Version**: `Package.appxmanifest` targets `Windows.Universal` (`MinVersion="10.0.17763.0"`), matching `CMAKE_VS_WINDOWS_TARGET_PLATFORM_MIN_VERSION`.

---

## 4. Stage 1: Local PC Verification (Win32 & WinUWP with Xbox Controller)

From the Axmol engine root:

```pwsh
# 1. Build & run cpp-tests on Win32 (GLFW 3.5 Gamepad)
axmol -O0 -t cpp-tests
# Run build/bin/cpp-tests/Debug/cpp-tests.exe -> open "Controller" test

# 2. Build & run cpp-tests on WinRT/WinUWP x64 (Windows::Gaming::Input::Gamepad + D3D11/D3D12)
axmol -p winrt -t cpp-tests -O0
axmol run -p winrt -t cpp-tests -O0

# Optional: test explicit D3D11 vs D3D12 RHI backend on WinRT/WinUWP
axmol -p winrt -t cpp-tests -O0 -xc "-DAX_RENDER_API=d3d12"
axmol -p winrt -t cpp-tests -O0 -xc "-DAX_RENDER_API=d3d11"
```

### Desktop Verification Checklist (Verified: Xbox Series X|S on Win32, WinUWP, Linux, macOS)

- [x] Controller is auto-detected on launch when already connected, and displays both device name and GUID
- [x] Hot-plug disconnect & reconnect updates `Controller::getAllController()` and fires `onDisconnected` / `onConnected` cleanly
- [x] All face buttons (`A`/`B`/`X`/`Y`), D-Pad, `LB`/`RB`, `L3`/`R3`, `View` (`SELECT`), `Menu` (`START`) highlight and report `KeyDown`/`KeyUp` once per edge (*the center Xbox Guide button is OS-reserved*)
- [x] Left & right sticks move smoothly in all 4 directions (`-Y` up, `+Y` down) with radial deadzone and settle cleanly at `(0.00, 0.00)` when released
- [x] `LT` / `RT` triggers smoothly read `[0.00, 1.00]`
- [x] Rumble works via `LB+RB` 0.5s pulse or `[LT/RT->Rumble]` live feedback mode (including LT/RT impulse triggers on WinUWP/Xbox)
- [x] Pressing `B` in WinUWP does not exit the app and does not emit unsupported `VirtualKey` warnings

---

## 5. Stage 2: Real Xbox Console Verification (Xbox Dev Mode)

### 5.1 Enable Xbox Dev Mode

1. Install **Xbox Dev Mode** from the Microsoft Store on the Xbox console and register the console in Partner Center.
2. Switch the console into **Dev Mode** (console restarts into Dev Home).
3. In **Dev Home**, note the console's **IP address** and enable **Xbox Device Portal** (note the port, typically `11443`, and credentials).

### 5.2 Option A — Deploy & Debug Directly from Visual Studio (Recommended)

1. Generate the WinRT/WinUWP solution:
   ```pwsh
   axmol -p winrt -O0 -c
   ```
2. Open `build_winrt_x64/axmol.sln` (or `.slnx`) in Visual Studio.
3. Set `cpp-tests` (or your game target) as Startup Project, platform **`x64`**, config **`Debug`** (or `RelWithDebInfo`).
4. In Project Properties -> **Debugging**:
   - **Debugger to launch**: `Remote Machine`
   - **Machine Name**: `<Xbox IP address>`
   - **Authentication Mode**: `Universal (Unencrypted Protocol)`
5. Press **F5** (or Deploy Solution). Enter the 6-character Visual Studio PIN displayed in Xbox Dev Home when prompted.

### 5.3 Option B — Sideload `.msix` / `.appx` via Xbox Device Portal

1. Build an AppX/MSIX package in Visual Studio (**Project -> Publish -> Create App Packages -> Sideloading -> x64**).
2. Open `https://<Xbox-IP>:11443` in a browser.
3. Go to **My games & apps -> Add -> Choose file**, upload the `.msix`/`.appx` along with its `Dependencies/x64/*.appx` (e.g., `Microsoft.VCLibs.x64.*.appx`), and install.
4. Set the app type to **Game** in Dev Home (so Xbox allocates the full Game RAM/CPU/GPU budget rather than the restricted App budget) and launch.

### 5.4 Xbox Console Hardware Checklist

- [ ] App launches full-screen at native `1920x1080` (no 200% scaling blur, no overscan black borders)
- [ ] Left stick does **not** spawn an Xbox virtual mouse cursor
- [ ] Pressing `B` does **not** minimize/exit the app back to Dev Home
- [ ] `ControllerTest` validates all buttons, sticks (radial deadzone), triggers, and GUID reporting
- [ ] Multi-controller test (2+ Xbox controllers connected simultaneously) reports distinct `deviceId`s and independent input
- [ ] D3D12 and D3D11 rendering both pass visual scenes (`SpriteTest`, `ShaderTest`, `Scene3DTest`, `ImGuiTest`) at stable 60 FPS
- [ ] `AudioEngineTest` plays audio cleanly over HDMI/headset (OpenAL Soft WASAPI backend)
- [ ] Suspend/resume (press Xbox Guide button -> return to app) resumes rendering and audio cleanly without device-lost crashes
