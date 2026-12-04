# Pad2System

Portable Windows gamepad mapper (project source).

## Project naming

The GitHub repository is named **Pad2System**. The supplied C++ source identifies the application internally as **pad2steam**; this initial upload preserves the supplied source names and behavior rather than performing a broad rename.

## Portable mode

The application supports a portable data directory: when `portable.txt` is placed beside the executable, settings and profiles are stored beside the application rather than in the user's AppData directory. Keep the executable and its companion files together when moving the folder or using a USB drive.

**Portable does not mean driver-free.** Virtual Xbox 360 / DualShock 4 emulation requires ViGEmBus installed in Windows. HidHide is optional and is used only when physical-controller hiding is enabled. Driver installation changes system state and requires administrator approval; these drivers cannot be made portable by copying files beside the application.

## Repository status

This repository is being populated from the source files supplied for this project. The current commit contains source and packaging documentation; it is not yet a ready-to-run binary release.

A reproducible Windows x64 build still needs the exact dependency versions and build configuration for SDL2, Dear ImGui (including SDL2 backends), ViGEmClient, and the Windows SDK. Do not treat source files or the source ZIP as a compiled application.

## Build and release goals

- Build a Windows x64 executable reproducibly.
- Bundle non-system runtime DLLs next to the executable.
- Include `portable.txt` in the release directory.
- Store profiles/settings in the portable folder.
- Detect required ViGEmBus and optional HidHide, with clear setup/recovery messaging.
- Publish a ZIP release that runs without an application installer.
- Validate on a clean Windows 10/11 x64 system before calling a release tested.

## License

No license was supplied with the source files. Until a license is added by the project owner, this repository does not grant permission to redistribute or modify the code.
