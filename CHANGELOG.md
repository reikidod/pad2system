# Changelog

## Unreleased

- Added a reproducible Windows x64 CMake build definition with pinned SDL2, Dear ImGui and ViGEmClient source revisions.
- Added a GitHub Actions workflow that builds Windows x64 and uploads a portable ZIP artifact for inspection; it does not publish a public release.
- Added Windows build instructions and runtime validation criteria.
- Applied reliability fixes directly to `src/main.cpp`: close duplicate SDL controller handles, handle installer/uninstaller wait timeouts and wait failures, recover hidden physical controllers after virtual-device startup failures, and clean up pending HidHide starts when stopping.
- Updated the Windows version resource to identify the produced binary as Pad2System.
- The earlier `patches/reliability.patch` remains as historical draft material and is not the authoritative patch to apply; the fixes are now present in `src/main.cpp`.

## Validation

- No successful Windows CI build has yet been confirmed.
- No runtime test has been performed on physical controllers or a clean Windows installation.
- No public binary release has been published.
