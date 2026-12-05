# Changelog

All notable changes are documented here. The project follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

- No unreleased changes recorded yet.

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

## Earlier development

The initial source import and reliability work are recorded in repository history and the historical notes in [docs/PORTABLE_PLAN.md](docs/PORTABLE_PLAN.md) and [docs/RELIABILITY_CHANGELOG.md](docs/RELIABILITY_CHANGELOG.md). The repository also contains the historical preview-18 tag; it is not a stable semantic-version release.

## Release notes

- The in-app updater currently expects the compatibility asset named Pad2System-win-x64.zip. New releases publish a versioned portable archive and this compatibility copy.
- Public releases are created only from vX.Y.Z tags. A push to main does not publish a release.
