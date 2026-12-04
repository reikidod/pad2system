# Pad2System

Portable Windows x64 gamepad mapper (project source).

## Project naming

The GitHub repository and produced executable are named **Pad2System**. The supplied C++ implementation still contains internal UI and data identifiers named **pad2steam**; these are preserved to avoid a risky broad rename.

## Portable mode

Place `portable.txt` beside `Pad2System.exe`. Settings and profiles are then stored beside the executable rather than in `%APPDATA%\pad2steam`. Keep the executable and its companion files together when moving the folder or using a USB drive.

**Portable does not mean driver-free.** Virtual Xbox 360 / DualShock 4 emulation requires ViGEmBus installed in Windows. HidHide is optional and is used only when physical-controller hiding is enabled. Driver installation changes system state and requires administrator approval; these drivers cannot be made portable by copying files beside the application.

## Build

A Windows x64 CMake build definition and GitHub Actions workflow are now included. See [docs/BUILDING.md](docs/BUILDING.md) for the Visual Studio 2022 toolchain and build commands.

The build fetches pinned source revisions of SDL2, Dear ImGui and ViGEmClient. ViGEmClient is retired upstream; it is compiled statically as the application's client SDK. ViGEmBus remains a separate Windows driver requirement.

## Current validation status

The build configuration and CI workflow have been added, but no successful Windows CI result or runtime validation has yet been confirmed. Do not treat the repository source or a CI artifact as a tested release until controller detection, virtual-device creation, HidHide recovery, settings persistence and folder relocation have been tested on Windows 10/11 x64.

No application release is published yet.

## Licensing

No license was supplied for the original application source. Third-party dependency licenses remain with their respective upstream projects. A project-level license and redistribution review are required before publishing public binary releases.
