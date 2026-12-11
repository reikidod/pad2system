# Changelog

## [Unreleased]

### Performance and architecture
- Reuse one physical button sample per controller poll for remapping and the controller-disconnect shortcut.
- Reduce the high-resolution timer spin tail from 300 µs to 50 µs and move deadline scheduling/loop metrics into independently tested modules.
- Separate controller state and XInput/DualShock report conversion from the UI orchestration file.
- Fix the ViGEm diagnostic logger declaration that previously prevented the Windows build from compiling.

### Fixed
- Check ViGEm report-update results, retain the last successful state after failures, retry on the next poll and rate-limit repeated error messages.
- Publish GitHub Releases only from explicit version-tag pushes; pushes to main now run validation and packaging CI without creating or replacing a release.

## [0.1.54] - 2026-12-12

### Fixed
- Run update check and installation work through the managed Worker so shutdown waits for active jobs instead of leaving detached threads accessing application state.
- Give the folder picker thread shared-owned result state so its completion cannot access destroyed global mutex/string objects during shutdown.


## [0.1.53] - 2026-12-12

### Added
- Add CTest regression coverage for controller axis normalization, radial deadzones, two-slot device assignment, numeric configuration parsing and updater SHA-256 hashing.

### Changed
- Validate numeric settings as finite floats and bounded integers before applying them.
- Save settings through a per-process temporary file and atomic replacement; retain dirty state and retry after write failures.
- Verify portable update archives against the SHA-256 digest published in GitHub Release metadata before extraction or replacement.
- Bound GitHub updater metadata responses and treat interrupted or failed reads as errors.
- Report background Worker exceptions in the application log.
- Handle ViGEm virtual-target allocation failure before calling the driver API.
- Bound system-command output and enforce timeouts even while a child process continuously writes.

### Fixed
- Correct the touchpad visualization to read touch state from the assigned player slot.
- Fix the DualSense touchpad visualization compile regression that blocked the previous v0.1.52 CI build.


All notable changes are documented here. The project follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [0.1.52] - 2026-12-11

### Added
- Show both player controllers simultaneously on the Gamepad page with independent live button highlights, stick and trigger states, battery status, connection status and per-player vibration/pause controls.
- Keep the two visualizations independently animated and allow shared button remapping from either controller diagram.

## [0.1.51] - 2026-12-11

### Fixed
- Give every physical controller its own ImGui identifier in the device selector, preventing ID conflicts when two identical controllers share the same SDL name.
- Distinguish duplicate controller entries by device number and show the player slot currently using each device.

## [0.1.50] - 2026-12-09

### Added
- Add physical DualSense extended-button input slots to the remapping table, including the microphone mute control and SDL's additional controller buttons.
- Support reading the DualSense touchpad click and additional Fn/Edge paddle inputs through SDL2 HIDAPI.
- Document physical DualSense support through SDL2 HIDAPI over USB and Bluetooth.

### Changed
- Show PlayStation-specific names for live button input when the virtual output mode is DualShock 4.

## [0.1.49] - 2026-12-06

### Changed
- Refine the shared interface shell, controller selector, sidebar navigation, typography and checkbox styling.
- Rename the controller visualization setting to «Отображение геймпада».

### Fixed
- Correct the controller selector's custom chevron color conversion so the Windows x64 build compiles.


## [0.1.48] - 2026-12-05

### Fixed
- Use the application icon committed in the GitHub repository consistently for the Windows executable and packaged application instead of generating a different icon during CMake configuration.

## [0.1.47] - 2026-12-05

### Changed
- Identify the application's ViGEmBus virtual controllers through Windows PnP parent devices instead of relying on a global four-second startup filter.

### Fixed
- Preserve detection of physical controllers connected immediately after emulation starts when Windows exposes their device interface path.
- Keep a short compatibility fallback only when SDL cannot resolve a Windows device interface.

## [0.1.46] - 2026-12-05

### Added
- Real application screenshot montage in both Russian and English project documentation.

### Changed
- Generate a multi-resolution Windows icon for 16, 24, 32, 48, 64, 128 and 256 px shell contexts.
- Restrict release uploads to the Setup installer, versioned portable ZIP, updater compatibility ZIP and SHA-256 manifest.

### Fixed
- Prevent static build libraries from being published as downloadable release assets.
- Align release documentation with automatic version-tag and GitHub Release creation on successful main pushes.

## [0.1.45] - 2026-12-05

### Added
- Bilingual Russian and English project documentation, community guidelines, security policy and issue/PR templates.
- MIT project license and screenshot collection guide.
- Inno Setup installer definition and repository Social Preview SVG template.
- A single VERSION file used by CMake and the Windows version resource.
- Hand-crafted Windows application icon embedded as a native executable resource.

### Changed
- Start only controller slots that have an assigned physical device, allowing the second slot to operate independently when the first is empty.
- Validate that at least one physical controller is assigned before starting emulation.
- Refined sidebar sizing, navigation spacing, group headings and footer alignment.
- Enabled keyboard navigation and improved focus styling.
- Improved controller-page layout and empty-state placement.
- CI runs Windows x64 compilation and cppcheck; successful main pushes publish the VERSION release and create its vX.Y.Z tag.
- Release packaging publishes Setup.exe, a versioned portable ZIP, a compatibility ZIP for the in-app updater and SHA-256 checksums.

### Fixed
- Prevented attempts to create a virtual controller for an empty player slot.
- Added a native Windows resource ID for the application icon to keep resource compilation consistent.

## [0.1.44] - 2026-12-05

### Added
- Improved controller empty state and added live stick-axis indicators.

### Changed
- Refined sidebar sizing, navigation spacing, group headings and footer alignment.
- Enabled keyboard navigation and improved focus styling.
- Improved controller-page layout and empty-state placement.

## [0.1.38] - 2026-12-05

### Added
- Added controller-page empty and interaction states with a refresh action.

## [0.1.37] - 2026-12-05

### Changed
- Tightened sidebar section headings and navigation hierarchy.

## [0.1.32] - 2026-12-05

### Changed
- Improved sidebar spacing and section hierarchy.

## [0.1.31] - 2026-12-04

### Changed
- Serialized CI and release publishing to avoid overlapping release runs.

## [0.1.30] - 2026-12-04

### Changed
- Documented portable in-app update behavior and preservation of user data.

## [0.1.29] - 2026-12-04

### Added
- Added versioned stable GitHub Releases for the in-app updater.

## Earlier development (before the available stable tag history)

- Reliability fixes cover duplicate SDL controller handles, installer/uninstaller wait failures, HidHide cleanup and recovery after virtual-device startup failures.
- Two-controller handling was improved so each player slot can start and reconnect independently; rumble and light-bar feedback are kept with the corresponding virtual controller.
- A battery-state indicator was added with qualitative states (empty, low, medium, full, wired or unavailable). SDL2 does not provide a universal exact battery percentage.
- The Windows x64 CMake build, pinned SDL2 / Dear ImGui / ViGEmClient revisions, portable ZIP workflow and in-app GitHub Releases updater were introduced.
- Historical notes remain in [docs/PORTABLE_PLAN.md](docs/PORTABLE_PLAN.md) and [docs/RELIABILITY_CHANGELOG.md](docs/RELIABILITY_CHANGELOG.md). The repository also contains the preview-18 tag; it is not a stable semantic-version release.

## Release notes

- The in-app updater currently expects the compatibility asset named Pad2System-win-x64.zip. New releases publish a versioned portable archive and this compatibility copy.
- Successful pushes to main publish the version from VERSION and create its vX.Y.Z tag. A direct tag push also runs the release build.
