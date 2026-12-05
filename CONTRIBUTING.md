# Contributing to Pad2System

Thank you for considering a contribution. Keep changes focused and preserve existing profile compatibility.

## Before you start

- Search existing Issues and Pull Requests.
- For a larger feature or behavior change, open an Issue first.
- Do not change the INI profile format, input processing or emulation behavior without discussing compatibility first.
- Do not commit personal settings, profile files, driver installers or build outputs.

## Development environment

- Windows 10/11 x64.
- Visual Studio 2022 or Build Tools with Desktop development with C++.
- CMake 3.24+ and Git on PATH.
- Internet access for CMake FetchContent dependencies.

The project uses C++17, CMake, SDL2, Dear ImGui and ViGEmClient. ViGEmBus is a separate runtime driver, not a build dependency.

## Build

Run from Developer PowerShell:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```

The executable is written to build/out/Pad2System.exe. The canonical version is stored in VERSION.

## Static analysis and tests

Run cppcheck:

```powershell
choco install cppcheck --yes --no-progress
cppcheck --enable=warning --error-exitcode=1 --inline-suppr --suppress=missingIncludeSystem --suppress=missingInclude --std=c++17 -I src src/main.cpp src/ui_widgets.h
```

There is currently no separate automated test project and no configured CTest suite. Do not report a test run as successful when no tests were executed. For input, controller, driver and HidHide changes, include a manual Windows validation summary in the PR.

## Code style

- Use C++17 and keep existing naming and formatting conventions.
- Keep changes small and scoped; avoid broad refactors.
- Prefer clear names and explicit error handling.
- Preserve the current INI/profile format unless a migration is agreed and documented.
- Do not add runtime dependencies without explaining their purpose and maintenance status.
- Keep Russian UI text consistent with the application.
- Do not commit generated files, binaries, logs or user configuration.

## Commit messages

Use a short imperative summary with a type prefix:

- feat: add controller status indicator
- fix: recover controller after reconnect
- docs: clarify portable installation
- build: pin Windows release actions
- ci: validate version tag before release

## Pull requests

- Target main.
- Explain the problem and solution, list user-visible changes and compatibility impact.
- Link related Issues.
- Include real screenshots for UI changes when available; do not create mock screenshots.
- Include build and cppcheck results.
- State which runtime checks were performed and which were not.

### Checklist

- [ ] The change is focused and preserves existing behavior outside its scope.
- [ ] The project builds with the documented CMake commands.
- [ ] cppcheck completes without new errors.
- [ ] Manual controller/driver checks are described when relevant.
- [ ] No user data, profiles, logs, build outputs or binaries are committed.
- [ ] Documentation and changelog are updated when needed.
