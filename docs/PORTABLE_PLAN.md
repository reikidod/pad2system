# Portable release plan

## Current source behavior

`resolveDataDir()` checks for `portable.txt` beside the executable. If the marker exists, settings and profiles are stored beside the executable. Otherwise the application falls back to `%APPDATA%\\pad2steam`.

## Work required before a binary release

1. Restore and pin exact build inputs: SDL2, Dear ImGui plus SDL2 backends, ViGEmClient SDK/library, and Windows SDK.
2. Add a reproducible Windows x64 build definition (Visual Studio solution/project or CMake).
3. Link or deploy all required non-system runtime DLLs beside the executable.
4. Include `portable.txt` in the release folder.
5. Verify settings and profiles are created beside the EXE when portable mode is enabled.
6. Detect ViGEmBus as a required system driver; clearly mark HidHide as optional.
7. Never install drivers silently. Explain administrator requirements and provide recovery/uninstall guidance.
8. Test moving the entire folder between locations and running from a USB drive.
9. Test read-only media behavior; provide a clear fallback or error instead of silently losing settings.
10. Publish a ZIP containing the EXE, runtime DLLs, portable marker, documentation, and checksums. Include offline driver installers only where licensing permits.

## Release acceptance criteria

- No application installer is needed.
- No separate SDL2/ImGui runtime download is needed by the end user.
- Settings and profiles remain with the portable folder.
- ViGEmBus absence is detected and explained.
- HidHide remains optional and recoverable.
- The ZIP is tested on a clean Windows 10/11 x64 machine.
- The release page does not claim successful validation until those tests have passed.
