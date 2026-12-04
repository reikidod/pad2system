# Portable release plan

## Current source behavior

`resolveDataDir()` checks for `portable.txt` beside the executable. If the marker exists, settings and profiles are stored beside the executable. Otherwise the application falls back to `%APPDATA%\pad2steam`.

## Implementation status

- [x] Add a Windows x64 CMake build definition.
- [x] Pin SDL2, Dear ImGui and ViGEmClient source revisions.
- [x] Add a Windows GitHub Actions build workflow and portable ZIP artifact staging.
- [x] Include the portable marker in the staged artifact.
- [x] Apply reliability fixes for duplicate SDL handles, installer/uninstaller wait failures, and HidHide cleanup.
- [ ] Confirm a successful Windows CI build and inspect the resulting artifact.
- [ ] Test settings and profiles beside the EXE when portable mode is enabled.
- [ ] Test moving the entire folder between locations and running from a USB drive.
- [ ] Test read-only media behavior; provide a clear fallback or error instead of silently losing settings.
- [ ] Test controller detection and both Xbox 360 and DualShock 4 virtual-device creation.
- [ ] Test HidHide optional install, hide/unhide, startup failure recovery and application shutdown.
- [ ] Complete the project license and third-party redistribution review before publishing public binaries.
- [ ] Publish a ZIP release only after all release acceptance checks pass.

## Driver and dependency notes

- SDL2 and Dear ImGui are linked statically.
- ViGEmClient is compiled as a static client SDK. The upstream project is retired; the selected SDK revision is pinned in CMake.
- ViGEmBus remains a required Windows system driver for virtual Xbox 360 / DualShock 4 devices.
- HidHide is optional and is used only when physical-controller hiding is enabled.
- Never install drivers silently. Explain administrator requirements and provide recovery/uninstall guidance.

## Release acceptance criteria

- No application installer is needed.
- No separate SDL2/ImGui runtime download is needed by the end user.
- Settings and profiles remain with the portable folder.
- ViGEmBus absence is detected and explained.
- HidHide remains optional and recoverable.
- The ZIP is tested on a clean Windows 10/11 x64 machine.
- The release page does not claim successful validation until those tests have passed.
