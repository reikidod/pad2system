# Windows x64 build

## Supported toolchain

- Windows 10/11 x64
- Visual Studio 2022 Build Tools or Visual Studio 2022 with the Desktop development with C++ workload
- CMake 3.24 or newer
- Git available on PATH (CMake FetchContent uses Git)

## Build

Run from the repository root in a Developer PowerShell:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```

The executable is written to `build/out/Pad2System.exe`.

CMake fetches pinned source revisions of SDL2, Dear ImGui and ViGEmClient. The first configure requires internet access. SDL2, Dear ImGui and ViGEmClient are linked statically; Windows system libraries remain external.

## Runtime requirements

- ViGEmBus must be installed in Windows for virtual Xbox 360 / DualShock 4 devices.
- HidHide is optional.
- `portable.txt` must be beside the executable to keep settings and profiles in the application folder.

## Validation status

The build definition is newly added and has not yet been validated by a successful Windows CI run. A successful compile alone will not count as a runtime test. Test controller detection, Xbox 360 and DualShock 4 emulation, HidHide hide/unhide recovery, settings persistence, and moving the portable folder before publishing a release.

The ViGEmClient upstream project is retired. Its pinned SDK is used only as a static client library; the ViGEmBus driver remains a separate Windows system dependency.
