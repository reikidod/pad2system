# Reliability changes

The reliability changes listed below were applied directly to `src/main.cpp` on the `main` branch.

1. **Duplicate SDL controller handle:** if SDL reports a controller already present, close the newly opened handle before returning.
2. **Installer timeout:** detect a 10-minute timeout and a failed wait operation; close the process handle and report a clear error instead of reading an exit code from a still-running process.
3. **Uninstaller timeout:** apply the same wait-result handling to dependency removal.
4. **Virtual-device startup failure:** if HidHide has hidden physical controllers and virtual-device creation fails, queue unhide and system refresh.
5. **Stop during pending HidHide operation:** clear pending-start state and queue cleanup after the worker's current serialized operation, even when emulation has not started yet.

The old `patches/reliability.patch` file is retained for historical reference only. Its context did not match the repository source and it must not be applied with `git apply`.
