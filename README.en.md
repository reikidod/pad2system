# Pad2System

[Русский](README.md) · **English**

<p align="center">
  <img src="docs/images/app-icon.png" alt="Pad2System icon" width="132">
</p>

<p align="center"><strong>Universal gamepad mapping for Windows</strong><br>Turn a compatible controller into a virtual Xbox 360 or DualShock 4.</p>

<p align="center"><a href="https://github.com/reikidod/pad2system/releases/latest">Latest release</a> · <a href="https://github.com/reikidod/pad2system/issues">Support</a> · <a href="LICENSE">MIT License</a></p>

**Pad2System** is a Windows gamepad emulator that maps a compatible physical controller to a virtual Xbox 360 or DualShock 4 device.

[![Latest release](https://img.shields.io/github/v/release/reikidod/pad2system?display_name=tag)](https://github.com/reikidod/pad2system/releases/latest)
[![MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
![Windows x64](https://img.shields.io/badge/platform-Windows%2010%2F11%20x64-0078D6)
[![CI](https://github.com/reikidod/pad2system/actions/workflows/windows-build.yml/badge.svg)](https://github.com/reikidod/pad2system/actions/workflows/windows-build.yml)
[![Downloads](https://img.shields.io/github/downloads/reikidod/pad2system/total)](https://github.com/reikidod/pad2system/releases)
[![Stars](https://img.shields.io/github/stars/reikidod/pad2system)](https://github.com/reikidod/pad2system/stargazers)

## What it is

Pad2System is a small Windows application that creates a virtual game controller from a compatible physical gamepad. Choose Xbox 360 or DualShock 4 emulation and configure how buttons, sticks and triggers are forwarded. It is intended for games and Steam setups that work better with a virtual controller. A separate system driver, ViGEmBus, is required.

## Features

Confirmed by the current source code:

- Virtual Xbox 360 and DualShock 4 devices through ViGEmBus.
- Up to two controller slots with independent startup and reconnect handling.
- Physical-to-virtual button remapping.
- Stick dead zones, axis inversion and stick swapping.
- Compatible DualShock 4 / DualSense light bar modes: off, solid color, rainbow, battery level and game/Steam color.
- Compatible touchpad mouse movement, tap-to-click and two-finger scrolling.
- Profiles to save, load and delete emulation, stick, remapping, light and touchpad settings.
- Global hotkeys for controller pause and emulation start/stop.
- Controller and battery status, plus a copyable event log.
- Optional HidHide support to hide the physical controller from Steam and games.
- GitHub Releases update checks and executable-only updates that preserve user settings.

> Controller diagram display modes belong to the Pad2System window. A separate always-on-top overlay over games is not implemented.

## Screenshots

<p align="center">
  <img src="docs/images/gamepad-empty.png" alt="Pad2System gamepad page — no controller connected" width="48%">
  <img src="docs/images/management-low-latency.png" alt="Management and polling-rate settings" width="48%">
</p>
<p align="center">
  <img src="docs/images/system-components.png" alt="ViGEmBus and HidHide system components" width="80%">
</p>

These are real application screenshots showing the empty controller state, input management settings and installed system components.

## Installation

### Requirements

- Windows 10 or Windows 11, x64.
- For building: Visual Studio 2022 / Build Tools with Desktop development with C++, CMake 3.24+ and Git.
- ViGEmBus is required for virtual controllers. HidHide is optional and hides the physical device from Steam and games.

Official sources:
- [ViGEmBus releases](https://github.com/nefarius/ViGEmBus/releases) — the upstream repository is archived and the project is no longer maintained.
- [HidHide releases](https://github.com/nefarius/HidHide/releases).
- [Visual Studio 2022 / Build Tools](https://visualstudio.microsoft.com/vs/older-downloads/).
- [CMake](https://cmake.org/download/).
- [Git for Windows](https://git-scm.com/download/win).

The Pad2System Setup does not install system drivers. Install them separately with Windows confirmation.

### Setup installer

Releases built by the new tag-based workflow will contain Pad2System-X.Y.Z-Setup.exe and a portable ZIP.

1. Open [Releases](https://github.com/reikidod/pad2system/releases).
2. Download Setup.exe, run it and choose an installation folder.
3. Start Pad2System from the Start menu or desktop.
4. Install ViGEmBus if it is not already installed.

Release v0.1.44 predates the installer and contains only Pad2System-win-x64.zip.

### Portable ZIP

1. Download the ZIP from Releases and extract it to a permanent folder.
2. Keep portable.txt next to Pad2System.exe.
3. Run the EXE. Settings and profiles will be stored beside the application.

Without portable.txt, the application uses %APPDATA%\pad2steam.

## Quick start

1. Install ViGEmBus; restart if requested by the driver installer.
2. Install the application or extract the portable ZIP.
3. Connect a compatible controller over USB or Bluetooth.
4. Select Xbox 360 or DualShock 4.
5. Click **Start emulation**.
6. Verify the virtual controller in Steam controller settings.

If Steam sees two devices, configure HidHide: add Pad2System to its allow-list and enable hiding for the physical gamepad.

## Usage

- **Profiles:** save, load and delete configurations on the Profiles page.
- **Remapping:** choose the virtual button for each physical button.
- **Sticks:** configure dead zones, inversion and stick swapping.
- **Light bar and touchpad:** available only when the controller exposes the relevant capabilities.
- **Hotkeys:** configurable global shortcuts. Defaults: Ctrl+Alt+F10 pauses/resumes the controller; Ctrl+Alt+F11 starts/stops emulation.
- **Event log:** open Log and click Copy to include diagnostics in an Issue.

With portable.txt, data is stored beside the EXE (settings.ini, profiles/). Otherwise, Pad2System uses %APPDATA%\pad2steam.

## FAQ

**The controller is not detected.** Check USB/Bluetooth and Windows device status, close other controller tools and press Refresh list.

**ViGEmBus is missing.** Check the System page and install from [official releases](https://github.com/nefarius/ViGEmBus/releases). The upstream repository is archived and no longer maintained.

**Steam sees two controllers.** Install [HidHide](https://github.com/nefarius/HidHide/releases), add Pad2System to its allow-list and enable hiding for the physical device.

**The light bar or touchpad does not work.** Not every controller exposes these capabilities. Close other controller tools and check the corresponding page.

**Antivirus warns about the EXE.** Do not disable protection. Download only from official Releases, compare SHA-256 and submit suspicious files to the antivirus vendor.

**How do I report a bug?** Create a [Bug Report](https://github.com/reikidod/pad2system/issues/new?template=bug_report.yml), include app/Windows versions, controller model, mode, steps and expected/actual behavior. Copy the event log from the Log page. Remove personal data.

## Build from source

Requirements: Windows 10/11 x64, Visual Studio 2022 with Desktop development with C++, CMake 3.24+ and Git. Internet access is needed for the first CMake FetchContent configure.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```

Executable: build/out/Pad2System.exe. Version comes from the root VERSION file.

Build Setup.exe with [Inno Setup](https://jrsoftware.org/inno-setup/downloads) 6+:

```powershell
$version = (Get-Content VERSION -Raw).Trim()
ISCC.exe "/DAppVersion=$version" installer/Pad2System.iss
```

Build the portable ZIP:

```powershell
$version = (Get-Content VERSION -Raw).Trim()
$stage = "build/stage/Pad2System"
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item build/out/Pad2System.exe, portable.txt, README.md, LICENSE $stage
Compress-Archive -Path "$stage/*" -DestinationPath "build/release/Pad2System-$version-portable.zip" -Force
```

The release workflow also creates Pad2System-win-x64.zip for compatibility with the in-app updater, which looks for that exact name. CI runs cppcheck. There is no separate automated test project or test suite yet; physical controllers and drivers require manual Windows testing.

See [docs/BUILDING.md](docs/BUILDING.md).

## Project structure

```text
.
├── .github/ (workflows, issue templates, PR template)
├── docs/ (build instructions, repository setup, images)
├── installer/ (Inno Setup)
├── src/ (C++ application, UI, updater, version resource)
├── CMakeLists.txt
├── VERSION
├── CHANGELOG.md
├── LICENSE
└── README.md
```

## Contributing

Open an Issue before larger changes. See [CONTRIBUTING.md](CONTRIBUTING.md) for build instructions, code style and pull-request expectations.

## License

Pad2System is distributed under the [MIT License](LICENSE). Third-party components retain their own licenses. ViGEmBus is a separate system driver with its own licensing and distribution terms.

## Acknowledgements

[SDL](https://github.com/libsdl-org/SDL) · [Dear ImGui](https://github.com/ocornut/imgui) · [ViGEmClient](https://github.com/nefarius/ViGEmClient) · [ViGEmBus](https://github.com/nefarius/ViGEmBus) · [HidHide](https://github.com/nefarius/HidHide)

---

[Report a bug](https://github.com/reikidod/pad2system/issues/new?template=bug_report.yml) · [Request a feature](https://github.com/reikidod/pad2system/issues/new?template=feature_request.yml) · [Releases](https://github.com/reikidod/pad2system/releases)
