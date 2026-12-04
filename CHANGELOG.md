# Changelog

## Unreleased

- Added a reproducible Windows x64 CMake build definition with pinned SDL2, Dear ImGui and ViGEmClient source revisions.
- Added a GitHub Actions workflow that builds Windows x64 and uploads a portable ZIP artifact for inspection; it does not publish a public release.
- Added Windows build instructions and runtime validation criteria.
- Applied reliability fixes directly to `src/main.cpp`: close duplicate SDL controller handles, handle installer/uninstaller wait timeouts and wait failures, recover hidden physical controllers after virtual-device startup failures, and clean up pending HidHide starts when stopping.
- Updated the Windows version resource to identify the produced binary as Pad2System.
- Added a per-controller battery status indicator (empty, low, medium, full, wired, or unavailable). SDL2 does not expose a universal exact battery percentage, so the UI does not fabricate percentages.
- Improved two-controller startup and hot-plug handling: each player slot is started independently, one slot's startup failure no longer blocks the other, and reconnecting either player can restore its virtual controller without restarting the working player's emulation.
- Kept each player's ViGEm feedback state separate so rumble and DualShock lightbar feedback remain associated with the corresponding virtual controller.
- The earlier `patches/reliability.patch` remains as historical draft material and is not the authoritative patch to apply; the fixes are now present in `src/main.cpp`.

## Validation

- A successful Windows x64 CI build was confirmed for the ViGEmClient callback compatibility fix (run 47338810961). The current battery / dual-controller changes are awaiting their own CI build.
- No runtime test has been performed on physical controllers or a clean Windows installation.
- No public binary release has been published.
