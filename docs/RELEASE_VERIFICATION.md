# Pad2System — Release Verification Plan

This plan separates automated CI checks from hardware-dependent validation. A green GitHub Actions run does not prove that physical USB/Bluetooth controllers, ViGEmBus, HidHide, or long-running input behavior work on every Windows machine.

## Test environment record

Record these values with every manual run:

| Field | Value |
|---|---|
| Pad2System version / commit | |
| Windows edition and build | |
| CPU / RAM | |
| ViGEmBus version | |
| Physical controller model and firmware | |
| Connection type (USB / Bluetooth) | |
| HidHide version and configuration | |
| Test date and duration | |

## Manual hardware test matrix

Mark a row **Pass** only after observing the expected result on the target Windows machine. Attach screenshots, logs, or a short recording when a failure occurs.

| ID | Test | Procedure | Expected result | Status / evidence |
|---|---|---|---|---|
| HW-01 | Two physical controllers | Connect two supported controllers before launch. | Both devices appear independently and can be assigned to different players. | Not run |
| HW-02 | Two virtual controllers | Start emulation with two physical devices assigned. | Two distinct virtual devices appear; each receives only its own slot's input. | Not run |
| HW-03 | DualSense USB | Connect DualSense over USB and test buttons, sticks, triggers, touchpad and additional mapped inputs. | Inputs are stable and mappings match the selected output mode. | Not run |
| HW-04 | DualSense Bluetooth | Repeat HW-03 over Bluetooth. | Input and reconnect behavior remain correct without USB. | Not run |
| HW-05 | DualShock 4 | Test DualShock 4 over USB and Bluetooth. | Standard controls and supported touchpad/rumble features work. | Not run |
| HW-06 | Hot-plug | Connect and disconnect a controller while Pad2System remains open. | Device list and player assignment refresh without restart or crash. | Not run |
| HW-07 | One-device removal | Run two players, then disconnect one physical controller. | The remaining player continues receiving input; the removed slot becomes neutral/unassigned. | Not run |
| HW-08 | HidHide normal lifecycle | Enable hiding, start emulation, stop emulation and inspect device visibility. | Physical device is hidden only when requested and restored on stop. | Not run |
| HW-09 | HidHide crash recovery | In a controlled test, terminate the app after hiding a device, then relaunch. | Startup recovery restores hidden devices; verify the cleanup command is available if recovery fails. | Not run |
| HW-10 | Settings and profiles | Change mappings/deadzones, save a profile, restart, load the profile; separately test a denied settings directory. | Values persist; failed writes are reported and retried without clearing the dirty state. | Not run |
| HW-11 | In-app update | Update from the previous release using the built-in updater. | Correct release is downloaded, validated, installed and relaunched; user settings remain intact. | Not run |
| HW-12 | Invalid update digest | In a disposable test build or mocked test fixture, provide a mismatching expected digest. | Installation is rejected before extraction/replacement; the current executable remains intact. Never modify production release assets for this test. | Not run |
| HW-13 | Long-run stability | Run two controllers and emulation continuously for 2–4 hours, exercising input and UI. | No crash, stuck input, growing memory trend, or loss of the second controller. Record RAM and CPU at start/end. | Not run |
| HW-14 | Polling and latency | Measure at 500, 1000 and 2000 Hz with UI focused and unfocused. Record loop/send average and maximum timings plus CPU usage. | No unexplained polling collapse, large periodic spikes, or sustained CPU saturation. Compare measured results rather than assuming the configured rate is achieved. | Not run |
| HW-15 | Portable on clean PC | Extract the portable ZIP on a second Windows PC with required drivers/components installed. | App starts without development tools or source tree; missing required driver is reported clearly. | Not run |

## Automated checks in CI

The Windows x64 workflow must:

1. Configure and build the Release application.
2. Run cppcheck and fail on configured diagnostics.
3. Build and run `Pad2SystemCoreTests` through CTest.
4. Build Setup.exe and the portable ZIP.
5. Validate package contents and the SHA-256 manifest.
6. Publish a GitHub Release only after the build job succeeds.

## Release acceptance

A release can be marked **CI verified** when all automated steps pass. It must not be marked **hardware verified** until HW-01 through HW-15 have been executed on real Windows hardware and the evidence has been reviewed.
