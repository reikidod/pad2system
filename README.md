# Pad2System

Portable Windows x64 gamepad mapper (project source).

## Download

Download the ready-to-use **Pad2System-win-x64.zip** from the repository's [GitHub Releases](https://github.com/reikidod/pad2system/releases).

- Every successful push to `main` publishes a versioned stable release (`v0.1.<build number>`).
- Pushing a version tag such as `v1.0.0` publishes that stable version.
- The executable embeds the matching release version so its built-in updater can compare versions correctly.
- Pull requests build and validate the application but do not publish releases.
- No need to download build artifacts from the Actions page.

Extract the ZIP to a folder and launch `Pad2System.exe`. Keep `portable.txt` beside the executable so settings and profiles remain in that folder.

## Project naming

The GitHub repository and produced executable are named **Pad2System**. The supplied C++ implementation still contains internal UI and data identifiers named **pad2steam**; these are preserved to avoid a risky broad rename.

## In-app updates

The application checks the latest stable GitHub Release at startup and from the **Обновление** page. When a newer version is available, choose **Обновить сейчас**. The updater downloads the release ZIP, waits for Pad2System to close, replaces only the executable, keeps the portable data folder intact, and starts the updated application.

## Portable mode and driver requirements

Place `portable.txt` beside `Pad2System.exe`. Settings and profiles are then stored beside the executable rather than in `%APPDATA%\\pad2steam`. Keep the executable and its companion files together when moving the folder or using a USB drive.

**Portable does not mean driver-free.** Virtual Xbox 360 / DualShock 4 emulation requires ViGEmBus installed in Windows. HidHide is optional and is used only when physical-controller hiding is enabled. Driver installation changes system state and requires administrator approval; these drivers cannot be made portable by copying files beside the application.

## Build and validation

A Windows x64 CMake build definition and GitHub Actions workflow are included. See [docs/BUILDING.md](docs/BUILDING.md) for the Visual Studio 2022 toolchain and build commands.

The build fetches pinned source revisions of SDL2, Dear ImGui and ViGEmClient. ViGEmClient is retired upstream; it is compiled statically as the application's client SDK. ViGEmBus remains a separate Windows driver requirement.

A successful CI build confirms compilation and packaging, not runtime behavior on every PC. Controller detection, virtual-device creation, HidHide recovery, settings persistence and folder relocation still need runtime validation on Windows 10/11 x64.

## Licensing

No project-level license was supplied with the original application source. Confirm redistribution rights and add an appropriate license before distributing public binary releases. Third-party dependency licenses remain with their respective upstream projects.
