pad2steam — reliability patch

Changed:
1. Close duplicate SDL_GameController handles in addDevice() to prevent a handle leak.
2. Cancel pending HidHide startup cleanly in stopEmu(); queue unhide after any in-flight hide operation.
3. Clear stale start-after-hide signals when stopping or completing startup.
4. If virtual controller creation fails after HidHide, queue restoration of physical controllers.
5. Handle installer/uninstaller wait timeouts explicitly instead of reporting STILL_ACTIVE as an exit code.

Files:
- main.cpp: patched
- ui_widgets.h: unchanged
- pad2steam.rc: unchanged

Validation:
- Structural brace check passed.
- Verified patch markers and both timeout branches.
- A Windows build/runtime test was not possible in this environment because the Windows SDK, SDL2, Dear ImGui, and ViGEm build dependencies are not present.