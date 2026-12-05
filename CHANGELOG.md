# Changelog

All notable changes are documented here. The project follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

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
- CI runs Windows x64 compilation and cppcheck; tag pushes are the only release trigger.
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
- Public releases are created only from vX.Y.Z tags. A push to main does not publish a release.
