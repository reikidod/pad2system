// pad2steam — GUI-приложение: превращает любой геймпад в виртуальный
// Xbox 360 / DualShock 4, который Steam определяет как родной контроллер.
// Окно: Dear ImGui (SDL2 renderer). Чтение геймпада: SDL2. Виртуальное устройство: ViGEmBus.

#define NOMINMAX
#include <windows.h>
#include <cfgmgr32.h>
#include <setupapi.h>
#include <bcrypt.h>
#include <bluetoothapis.h>
#include <shellapi.h>
#include <shlobj.h>
#include <urlmon.h>
#include <winhttp.h>
#include "updater.h"
#include <ViGEm/Client.h>
#include <SDL.h>

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"
#include "ui_widgets.h"
#include "controller_math.h"
#include "slot_assignment.h"
#include "config_values.h"
#include "controller_state.h"
#include "controller_reports.h"
#include "poll_scheduler.h"
#include "performance_metrics.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <cwchar>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#pragma comment(lib, "winmm.lib")

namespace fs = std::filesystem;

static_assert((int)SDL_CONTROLLER_BUTTON_MAX == (int)ui::PB_COUNT, "индексы кнопок в ui_widgets.h должны совпадать с SDL");

// =====================================================================
//  Таблица кнопок
// =====================================================================

struct BtnInfo {
    const char* key;               // имя в ini-файле
    SDL_GameControllerButton btn;  // кнопка SDL
    const char* xbox;              // нейтральное название для раскладки Xbox
    const char* ps;                // название для контроллеров PlayStation
    bool output = true;            // можно ли отправить эту кнопку виртуальному X360/DS4
};

static const BtnInfo kBtn[] = {
    {"a", SDL_CONTROLLER_BUTTON_A, "A", "Cross"},
    {"b", SDL_CONTROLLER_BUTTON_B, "B", "Circle"},
    {"x", SDL_CONTROLLER_BUTTON_X, "X", "Square"},
    {"y", SDL_CONTROLLER_BUTTON_Y, "Y", "Triangle"},
    {"back", SDL_CONTROLLER_BUTTON_BACK, "Back", "Create / Share"},
    {"guide", SDL_CONTROLLER_BUTTON_GUIDE, "Guide", "PS"},
    {"start", SDL_CONTROLLER_BUTTON_START, "Start", "Options"},
    {"leftstick", SDL_CONTROLLER_BUTTON_LEFTSTICK, "L3", "L3"},
    {"rightstick", SDL_CONTROLLER_BUTTON_RIGHTSTICK, "R3", "R3"},
    {"leftshoulder", SDL_CONTROLLER_BUTTON_LEFTSHOULDER, "LB", "L1"},
    {"rightshoulder", SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, "RB", "R1"},
    {"dpup", SDL_CONTROLLER_BUTTON_DPAD_UP, "D-pad вверх", "D-pad вверх"},
    {"dpdown", SDL_CONTROLLER_BUTTON_DPAD_DOWN, "D-pad вниз", "D-pad вниз"},
    {"dpleft", SDL_CONTROLLER_BUTTON_DPAD_LEFT, "D-pad влево", "D-pad влево"},
    {"dpright", SDL_CONTROLLER_BUTTON_DPAD_RIGHT, "D-pad вправо", "D-pad вправо"},
    // SDL HIDAPI PS5 exposes DualSense-specific controls through the extended
    // MISC1/PADDLE button slots. Keep them available as physical inputs.
    {"misc1", SDL_CONTROLLER_BUTTON_MISC1, "Доп. кнопка", "Mute", false},
    {"paddle1", SDL_CONTROLLER_BUTTON_PADDLE1, "Доп. 1", "Fn L", false},
    {"paddle2", SDL_CONTROLLER_BUTTON_PADDLE2, "Доп. 2", "Fn R", false},
    {"paddle3", SDL_CONTROLLER_BUTTON_PADDLE3, "Доп. 3", "Paddle L", false},
    {"paddle4", SDL_CONTROLLER_BUTTON_PADDLE4, "Доп. 4", "Paddle R", false},
    {"touchpad", SDL_CONTROLLER_BUTTON_TOUCHPAD, "Touchpad", "Touchpad click", false},
};
static const int kBtnCount = (int)(sizeof(kBtn) / sizeof(kBtn[0]));

static const char* btnName(int btn, bool ps) {
    for (const auto& b : kBtn)
        if (b.btn == btn) return ps ? b.ps : b.xbox;
    return "?";
}
static int btnByKey(const std::string& k) {
    for (const auto& b : kBtn)
        if (k == b.key) return b.btn;
    return -1;
}
static const char* keyByBtn(int btn) {
    for (const auto& b : kBtn)
        if (b.btn == btn) return b.key;
    return nullptr;
}

// =====================================================================
//  Настройки
// =====================================================================

struct Settings {
    int mode = 0;                 // 0 = Xbox 360, 1 = DualShock 4
    float dz[2] = {0.10f, 0.10f}; // мёртвая зона левого / правого стика
    float trigger = 0.0f;         // порог триггеров
    bool inv[4] = {false, false, false, false}; // LX LY RX RY
    bool swapSticks = false;
    bool autostart = false;       // запускать эмуляцию при старте программы
    bool hhAutoHide = true;       // скрывать настоящий геймпад через HidHide, пока работает эмуляция
    // глобальные горячие клавиши (работают поверх игр). Модификаторы: 1 Ctrl, 2 Alt, 4 Shift, 8 Win
    bool hkEnabled = true;
    bool hkSound = true;
    int hkPauseMods = 3, hkPauseVk = 0x79;  // Ctrl+Alt+F10 — отключить / включить геймпад
    int hkEmuMods = 3, hkEmuVk = 0x7A;      // Ctrl+Alt+F11 — запустить / остановить эмуляцию
    bool lowLatency = true;       // режим низкой задержки (приоритет, без троттлинга)
    int pollHz = 1000;            // сколько раз в секунду опрашивать геймпад; 0 — без ограничения
    // отключение геймпада комбинацией кнопок на нём самом (как в DS4Windows)
    bool padOffEnable = true;
    int padOffMask = (1 << SDL_CONTROLLER_BUTTON_GUIDE) | (1 << SDL_CONTROLLER_BUTTON_START);  // PS + Options
    int padOffHoldMs = 1500;      // сколько удерживать
    // вид страницы «Геймпад»
    int padView = 0;              // 0 — схема геймпада, 1 — простой вид (стики, триггеры, список нажатого), 2 — выключено
    bool padHideInactive = true;  // не показывать геймпад, пока окно не активно
    // компоненты
    bool depsCheckOnStart = true;   // проверять ViGEmBus / HidHide при запуске
    bool depsAutoInstall = false;   // сами ставить недостающие (Windows спросит разрешение)
    std::string depsDir;            // папка с готовыми установщиками (пусто — «deps» рядом с программой)
    std::string device;           // имя геймпада для игрока 1
    std::string device2;          // имя геймпада для игрока 2
    int padCount = 2;             // сколько геймпадов поддерживать (1 или 2)
    int map[SDL_CONTROLLER_BUTTON_MAX];

    // световая панель (DualShock 4 / DualSense)
    int ledMode = 1;              // 0 выкл, 1 один цвет, 2 радуга, 3 уровень заряда, 4 цвет от игры/Steam
    float ledColor[3] = {0.10f, 0.40f, 1.0f};
    float ledBright = 1.0f;
    float ledSpeed = 0.25f;       // скорость радуги, оборотов в секунду

    // тачпад
    bool touchMouse = false;      // тачпад управляет курсором мыши
    float touchSens = 1.5f;
    bool touchTap = true;         // тап = клик (два пальца = правый клик)
    bool touchScroll = true;      // два пальца = прокрутка
    float touchScrollSpeed = 1.0f;
    bool touchScrollInvert = false;
    bool touchClickMouse = true;  // нажатие на тачпад = левая кнопка мыши (в Steam не передаётся)

    Settings() { resetMap(); }
    void resetMap() {
        for (int i = 0; i < SDL_CONTROLLER_BUTTON_MAX; ++i) map[i] = i;
    }
};

static std::string trim(std::string s) {
    while (!s.empty() && std::isspace((unsigned char)s.front())) s.erase(s.begin());
    while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
    return s;
}
static std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
static float toF(const std::string& v, float def) {
    return pad2::config::parseFiniteFloat(v, def);
}
static bool toB(const std::string& v) { return v == "1" || v == "true" || v == "yes" || v == "on"; }

static bool loadSettings(Settings& out, const fs::path& path) {
    std::ifstream f(path);
    if (!f) return false;
    Settings s;
    std::string line, section;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') { section = lower(line.substr(1, line.size() - 2)); continue; }
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = lower(trim(line.substr(0, eq)));
        std::string v = trim(line.substr(eq + 1));
        std::string vl = lower(v);
        if (section == "general") {
            if (k == "mode") s.mode = (vl == "ds4" || vl == "dualshock" || vl == "dualshock4") ? 1 : 0;
            else if (k == "deadzone_left") s.dz[0] = toF(vl, s.dz[0]);
            else if (k == "deadzone_right") s.dz[1] = toF(vl, s.dz[1]);
            else if (k == "deadzone") s.dz[0] = s.dz[1] = toF(vl, s.dz[0]);
            else if (k == "trigger_threshold") s.trigger = toF(vl, s.trigger);
            else if (k == "invert_lx") s.inv[0] = toB(vl);
            else if (k == "invert_ly") s.inv[1] = toB(vl);
            else if (k == "invert_rx") s.inv[2] = toB(vl);
            else if (k == "invert_ry") s.inv[3] = toB(vl);
            else if (k == "swap_sticks") s.swapSticks = toB(vl);
            else if (k == "autostart") s.autostart = toB(vl);
            else if (k == "hidhide_autohide") s.hhAutoHide = toB(vl);
            else if (k == "hk_enabled") s.hkEnabled = toB(vl);
            else if (k == "hk_sound") s.hkSound = toB(vl);
            else if (k == "hk_pause_mods") s.hkPauseMods = pad2::config::parseInteger(vl, s.hkPauseMods);
            else if (k == "hk_pause_vk") s.hkPauseVk = pad2::config::parseInteger(vl, s.hkPauseVk);
            else if (k == "hk_emu_mods") s.hkEmuMods = pad2::config::parseInteger(vl, s.hkEmuMods);
            else if (k == "hk_emu_vk") s.hkEmuVk = pad2::config::parseInteger(vl, s.hkEmuVk);
            else if (k == "low_latency") s.lowLatency = toB(vl);
            else if (k == "pad_view") s.padView = pad2::config::parseInteger(vl, s.padView);
            else if (k == "pad_hide_inactive") s.padHideInactive = toB(vl);
            else if (k == "padoff_enable") s.padOffEnable = toB(vl);
            else if (k == "padoff_mask") s.padOffMask = pad2::config::parseInteger(vl, s.padOffMask);
            else if (k == "padoff_hold_ms") s.padOffHoldMs = pad2::config::parseInteger(vl, s.padOffHoldMs);
            else if (k == "poll_hz") s.pollHz = pad2::config::parseInteger(vl, s.pollHz);
            else if (k == "deps_check") s.depsCheckOnStart = toB(vl);
            else if (k == "deps_autoinstall") s.depsAutoInstall = toB(vl);
            else if (k == "deps_dir") s.depsDir = v;
            else if (k == "device") s.device = v;
            else if (k == "device2") s.device2 = v;
            else if (k == "pad_count") s.padCount = pad2::config::parseInteger(vl, s.padCount);
        } else if (section == "buttons") {
            int from = btnByKey(k), to = btnByKey(vl);
            if (from >= 0 && to >= 0) s.map[from] = to;
        } else if (section == "lightbar") {
            if (k == "mode") s.ledMode = std::clamp(pad2::config::parseInteger(vl, s.ledMode), 0, 4);
            else if (k == "red") s.ledColor[0] = toF(vl, s.ledColor[0]);
            else if (k == "green") s.ledColor[1] = toF(vl, s.ledColor[1]);
            else if (k == "blue") s.ledColor[2] = toF(vl, s.ledColor[2]);
            else if (k == "brightness") s.ledBright = toF(vl, s.ledBright);
            else if (k == "rainbow_speed") s.ledSpeed = toF(vl, s.ledSpeed);
        } else if (section == "touchpad") {
            if (k == "mouse") s.touchMouse = toB(vl);
            else if (k == "sensitivity") s.touchSens = toF(vl, s.touchSens);
            else if (k == "tap") s.touchTap = toB(vl);
            else if (k == "scroll") s.touchScroll = toB(vl);
            else if (k == "scroll_speed") s.touchScrollSpeed = toF(vl, s.touchScrollSpeed);
            else if (k == "scroll_invert") s.touchScrollInvert = toB(vl);
            else if (k == "click_is_mouse") s.touchClickMouse = toB(vl);
        }
    }
    if (s.pollHz != 0) s.pollHz = std::clamp(s.pollHz, 30, 8000);
    s.padOffHoldMs = std::clamp(s.padOffHoldMs, 300, 5000);
    s.padView = std::clamp(s.padView, 0, 2);
    s.padCount = std::clamp(s.padCount, 1, 2);
    s.padOffMask &= 0x7FFFFFFF;
    for (float& d : s.dz) d = std::clamp(d, 0.0f, 0.9f);
    s.trigger = std::clamp(s.trigger, 0.0f, 0.95f);
    for (float& c : s.ledColor) c = std::clamp(c, 0.0f, 1.0f);
    s.ledBright = std::clamp(s.ledBright, 0.0f, 1.0f);
    s.ledSpeed = std::clamp(s.ledSpeed, 0.02f, 2.0f);
    s.touchSens = std::clamp(s.touchSens, 0.2f, 5.0f);
    s.touchScrollSpeed = std::clamp(s.touchScrollSpeed, 0.2f, 5.0f);
    out = s;
    return true;
}

static bool saveSettings(const Settings& s, const fs::path& path) {
    fs::path tempPath = path;
    tempPath += L".tmp.";
    tempPath += std::to_wstring(GetCurrentProcessId());
    std::ofstream f(tempPath, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << "[general]\n";
    f << "mode=" << (s.mode == 1 ? "ds4" : "xbox360") << "\n";
    f << "deadzone_left=" << s.dz[0] << "\n";
    f << "deadzone_right=" << s.dz[1] << "\n";
    f << "trigger_threshold=" << s.trigger << "\n";
    f << "invert_lx=" << s.inv[0] << "\ninvert_ly=" << s.inv[1] << "\n";
    f << "invert_rx=" << s.inv[2] << "\ninvert_ry=" << s.inv[3] << "\n";
    f << "swap_sticks=" << s.swapSticks << "\n";
    f << "autostart=" << s.autostart << "\n";
    f << "hidhide_autohide=" << s.hhAutoHide << "\n";
    f << "hk_enabled=" << s.hkEnabled << "\nhk_sound=" << s.hkSound << "\n";
    f << "hk_pause_mods=" << s.hkPauseMods << "\nhk_pause_vk=" << s.hkPauseVk << "\n";
    f << "hk_emu_mods=" << s.hkEmuMods << "\nhk_emu_vk=" << s.hkEmuVk << "\n";
    f << "low_latency=" << s.lowLatency << "\n";
    f << "poll_hz=" << s.pollHz << "\n";
    f << "pad_view=" << s.padView << "\npad_hide_inactive=" << s.padHideInactive << "\n";
    f << "padoff_enable=" << s.padOffEnable << "\npadoff_mask=" << s.padOffMask << "\npadoff_hold_ms=" << s.padOffHoldMs << "\n";
    f << "deps_check=" << s.depsCheckOnStart << "\ndeps_autoinstall=" << s.depsAutoInstall << "\n";
    f << "deps_dir=" << s.depsDir << "\n";
    f << "device=" << s.device << "\ndevice2=" << s.device2 << "\npad_count=" << s.padCount << "\n";
    f << "\n[buttons]\n";
    for (const auto& b : kBtn) {
        const char* to = keyByBtn(s.map[b.btn]);
        if (to) f << b.key << "=" << to << "\n";
    }
    f << "\n[lightbar]\n";
    f << "mode=" << s.ledMode << "\n";
    f << "red=" << s.ledColor[0] << "\ngreen=" << s.ledColor[1] << "\nblue=" << s.ledColor[2] << "\n";
    f << "brightness=" << s.ledBright << "\n";
    f << "rainbow_speed=" << s.ledSpeed << "\n";
    f << "\n[touchpad]\n";
    f << "mouse=" << s.touchMouse << "\n";
    f << "sensitivity=" << s.touchSens << "\n";
    f << "tap=" << s.touchTap << "\n";
    f << "scroll=" << s.touchScroll << "\n";
    f << "scroll_speed=" << s.touchScrollSpeed << "\n";
    f << "scroll_invert=" << s.touchScrollInvert << "\n";
    f << "click_is_mouse=" << s.touchClickMouse << "\n";
    f.flush();
    if (!f.good()) {
        f.close();
        DeleteFileW(tempPath.c_str());
        return false;
    }
    f.close();
    if (f.fail() || !MoveFileExW(tempPath.c_str(), path.c_str(),
                                  MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tempPath.c_str());
        return false;
    }
    return true;
}

// =====================================================================
//  Состояние геймпада и его обработка
// =====================================================================



// SDL2 HIDAPI reports the DualSense-specific controls as raw joystick buttons
// 16..20, outside the standard GameController mapping. Normalize them to the
// public SDL button slots so remapping, live status and pad-off shortcuts work.
static bool physicalButtonDown(SDL_GameController* gc,SDL_GameControllerButton button,bool isPs5,SDL_Joystick* joystick,int rawButtonCount){
 if(isPs5){int rawButton=-1;switch(button){case SDL_CONTROLLER_BUTTON_TOUCHPAD:rawButton=16;break;case SDL_CONTROLLER_BUTTON_PADDLE1:rawButton=17;break;case SDL_CONTROLLER_BUTTON_PADDLE2:rawButton=18;break;case SDL_CONTROLLER_BUTTON_PADDLE3:rawButton=19;break;case SDL_CONTROLLER_BUTTON_PADDLE4:rawButton=20;break;default:break;}if(rawButton>=0)return rawButton<rawButtonCount&&SDL_JoystickGetButton(joystick,rawButton)!=0;}
 return SDL_GameControllerGetButton(gc,button)!=0;
}

static float norm(Sint16 v) { return pad2::input::normalizeAxis(v); }

// Радиальная мёртвая зона вынесена в чистую функцию для регрессионных тестов.
static void radial(float& x, float& y, float dz) {
    pad2::input::applyRadialDeadzone(x, y, dz);
}

static PadState readPad(SDL_GameController* gc,const Settings& s,bool readAxes=true){
    PadState st;
    SDL_Joystick* joystick=SDL_GameControllerGetJoystick(gc);
    const bool isPs5=SDL_GameControllerGetType(gc)==SDL_CONTROLLER_TYPE_PS5;
    const int rawButtonCount=isPs5?SDL_JoystickNumButtons(joystick):0;
    for(int i=0;i<SDL_CONTROLLER_BUTTON_MAX;++i)
        st.raw[i]=physicalButtonDown(gc,(SDL_GameControllerButton)i,isPs5,joystick,rawButtonCount);
    // если тачпад работает как мышь, его нажатие в Steam не передаём
    const bool tpAsMouse = s.touchMouse && s.touchClickMouse;
    for(int i=0;i<SDL_CONTROLLER_BUTTON_MAX;++i)
        if(st.raw[i]&&!(tpAsMouse&&i==SDL_CONTROLLER_BUTTON_TOUCHPAD))st.btn[s.map[i]]=true;
    if(!readAxes)return st;

    float lx=norm(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX));
    float ly = norm(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY));
    float rx = norm(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTX));
    float ry = norm(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTY));
    if (s.swapSticks) { std::swap(lx, rx); std::swap(ly, ry); }
    if (s.inv[0]) lx = -lx;
    if (s.inv[1]) ly = -ly;
    if (s.inv[2]) rx = -rx;
    if (s.inv[3]) ry = -ry;
    st.plx = lx; st.ply = ly; st.prx = rx; st.pry = ry;
    radial(lx, ly, s.dz[0]);
    radial(rx, ry, s.dz[1]);
    st.lx = lx; st.ly = ly; st.rx = rx; st.ry = ry;

    st.lt = norm(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT));
    st.rt = norm(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
    if (st.lt < s.trigger) st.lt = 0;
    if (st.rt < s.trigger) st.rt = 0;
    return st;
}

// =====================================================================
//  Виртуальный геймпад (ViGEm)
// =====================================================================

// Что виртуальный геймпад получает от игры / Steam: вибрация и цвет световой панели (у каждого геймпада свои)
struct PadFx {
    std::atomic<int> rumbleL{0}, rumbleS{0};
    std::atomic<int> ledR{0}, ledG{0}, ledB{0};
    std::atomic<bool> ledFromGame{false};
};

// ViGEmClient 1.16.x callbacks do not expose a user-data argument.
// Resolve the per-target state through this registry instead.
static std::mutex g_padFxMutex;
static std::unordered_map<PVIGEM_TARGET, PadFx*> g_padFxByTarget;

static PadFx* findPadFxLocked(PVIGEM_TARGET target) {
    const auto it = g_padFxByTarget.find(target);
    return it == g_padFxByTarget.end() ? nullptr : it->second;
}

static VOID CALLBACK onX360Notify(PVIGEM_CLIENT, PVIGEM_TARGET target, UCHAR largeMotor, UCHAR smallMotor, UCHAR) {
    std::lock_guard<std::mutex> lock(g_padFxMutex);
    PadFx* fx = findPadFxLocked(target);
    if (!fx) return;
    fx->rumbleL = largeMotor;
    fx->rumbleS = smallMotor;
}

static VOID CALLBACK onDs4Notify(PVIGEM_CLIENT, PVIGEM_TARGET target, UCHAR largeMotor, UCHAR smallMotor, DS4_LIGHTBAR_COLOR lightbar) {
    std::lock_guard<std::mutex> lock(g_padFxMutex);
    PadFx* fx = findPadFxLocked(target);
    if (!fx) return;
    fx->rumbleL = largeMotor;
    fx->rumbleS = smallMotor;
    fx->ledR = lightbar.Red;
    fx->ledG = lightbar.Green;
    fx->ledB = lightbar.Blue;
    fx->ledFromGame = true;
}

// ---- измерение задержки внутри программы
static const LONGLONG g_qpcFrequency=[] {LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return f.QuadPart;}();
static pad2::metrics::LoopMetrics g_perf;
static pad2::timing::PollScheduler g_pollScheduler;
static double qpcMs(LONGLONG ticks){return g_qpcFrequency>0?static_cast<double>(ticks)*1000.0/static_cast<double>(g_qpcFrequency):0.0;}
static void perfLoopTick(LONGLONG nowTicks){g_perf.onLoopTick(nowTicks,g_qpcFrequency);}
static void perfSend(double ms){g_perf.onSend(ms);}

static void logf(const char* fmt, ...);

struct Emu {
    PVIGEM_CLIENT client = nullptr;
    PVIGEM_TARGET target = nullptr;
    bool running = false;
    bool ds4 = false;
    PadFx fx;  // вибрация и цвет от игры для этого виртуального геймпада

    // возвращает текст ошибки или пустую строку
    std::string start(bool asDs4) {
        if (running) return "";
        client = vigem_alloc();
        if (!client) return "Не удалось инициализировать ViGEm.";
        VIGEM_ERROR err = vigem_connect(client);
        if (!VIGEM_SUCCESS(err)) {
            vigem_free(client);
            client = nullptr;
            if (err == VIGEM_ERROR_BUS_NOT_FOUND)
                return "Драйвер ViGEmBus не найден. Установите его: github.com/nefarius/ViGEmBus/releases";
            char buf[96];
            std::snprintf(buf, sizeof buf, "Ошибка подключения к ViGEmBus (код 0x%08X).", (unsigned)err);
            return buf;
        }
        target = asDs4 ? vigem_target_ds4_alloc() : vigem_target_x360_alloc();
        if (!target) {
            vigem_disconnect(client);
            vigem_free(client);
            client = nullptr;
            return "Не удалось выделить память для виртуального геймпада.";
        }
        err = vigem_target_add(client, target);
        if (!VIGEM_SUCCESS(err)) {
            vigem_target_free(target);
            target = nullptr;
            vigem_disconnect(client);
            vigem_free(client);
            client = nullptr;
            char buf[96];
            std::snprintf(buf, sizeof buf, "Не удалось создать виртуальный геймпад (код 0x%08X).", (unsigned)err);
            return buf;
        }
        {
            std::lock_guard<std::mutex> lock(g_padFxMutex);
            g_padFxByTarget[target] = &fx;
        }
        if (asDs4) vigem_target_ds4_register_notification(client, target, onDs4Notify);
        else vigem_target_x360_register_notification(client, target, onX360Notify);
        ds4 = asDs4;
        haveLast = false;
        running = true;
        return "";
    }

    void stop() {
        if (!running) return;
        if (ds4) vigem_target_ds4_unregister_notification(target);
        else vigem_target_x360_unregister_notification(target);
        {
            std::lock_guard<std::mutex> lock(g_padFxMutex);
            g_padFxByTarget.erase(target);
        }
        vigem_target_remove(client, target);
        vigem_target_free(target);
        vigem_disconnect(client);
        vigem_free(client);
        target = nullptr;
        client = nullptr;
        running = false;
        fx.rumbleL = 0;
        fx.rumbleS = 0;
        fx.ledFromGame = false;
    }

    // Отчёт уходит драйверу только если состояние изменилось (плюс «пульс» раз в 250 мс):
    // меньше системных вызовов — меньше нагрузка и разброс задержки.
    XUSB_REPORT lastX{};
    DS4_REPORT lastD{};
    bool haveLast = false;
    ULONGLONG lastSendAt = 0;
    VIGEM_ERROR lastSendError = VIGEM_ERROR_NONE;
    ULONGLONG lastSendErrorAt = 0;

    void send(const PadState& st) {
        if (!running) return;
        const ULONGLONG nowMs = GetTickCount64();
        const bool heartbeat = nowMs - lastSendAt > 250;
        LARGE_INTEGER t0, t1;
        VIGEM_ERROR updateResult = VIGEM_ERROR_NONE;
        if (ds4) {
            DS4_REPORT rep = pad2::controller::toDs4(st);
            if (haveLast && !heartbeat && std::memcmp(&rep, &lastD, sizeof rep) == 0) return;
            QueryPerformanceCounter(&t0);
            updateResult = vigem_target_ds4_update(client, target, rep);
            QueryPerformanceCounter(&t1);
            perfSend(qpcMs(t1.QuadPart - t0.QuadPart));
            if (!VIGEM_SUCCESS(updateResult)) {
                if (updateResult != lastSendError || nowMs - lastSendErrorAt >= 5000) {
                    logf("ViGEm не принял отчёт DualShock 4 (код 0x%08X); повтор отправки будет выполнен.", (unsigned)updateResult);
                    lastSendError = updateResult;
                    lastSendErrorAt = nowMs;
                }
                return;
            }
            lastD = rep;
        } else {
            XUSB_REPORT rep = pad2::controller::toX360(st);
            if (haveLast && !heartbeat && std::memcmp(&rep, &lastX, sizeof rep) == 0) return;
            QueryPerformanceCounter(&t0);
            updateResult = vigem_target_x360_update(client, target, rep);
            QueryPerformanceCounter(&t1);
            perfSend(qpcMs(t1.QuadPart - t0.QuadPart));
            if (!VIGEM_SUCCESS(updateResult)) {
                if (updateResult != lastSendError || nowMs - lastSendErrorAt >= 5000) {
                    logf("ViGEm не принял отчёт Xbox 360 (код 0x%08X); повтор отправки будет выполнен.", (unsigned)updateResult);
                    lastSendError = updateResult;
                    lastSendErrorAt = nowMs;
                }
                return;
            }
            lastX = rep;
        }
        lastSendError = VIGEM_ERROR_NONE;
        lastSendErrorAt = 0;
        haveLast = true;
        lastSendAt = nowMs;
    }
};

// =====================================================================
//  Глобальное состояние приложения
// =====================================================================

struct Dev {
    SDL_JoystickID id;
    std::string name;
    SDL_GameController* gc;
    bool hasLed = false;     // есть управляемая световая панель
    int touchpads = 0;       // количество тачпадов
    Uint8 led[3] = {0, 0, 0}; // последний отправленный цвет
    Uint64 ledAt = 0;        // когда отправлен
    bool ledSent = false;
    Uint16 vid = 0, pid = 0;  // для скрытия через HidHide
    std::string serial;       // у DualShock/DualSense — Bluetooth-адрес
    std::string instancePath; // PnP instance ID для адресного HidHide
    SDL_JoystickPowerLevel battery = SDL_JOYSTICK_POWER_UNKNOWN;
    Uint64 batteryAt = 0;
};

// Один «игрок»: назначенный физический геймпад и его виртуальный геймпад
struct Slot {
    SDL_JoystickID devId = -1;  // физический геймпад (-1 — не назначен)
    Emu emu;
    PadState st;
    bool paused = false;        // отключён горячей клавишей (виртуальный остаётся, но получает нейтральное состояние)
    bool sentNeutral = false;
    bool pending = false;       // идёт скрытие геймпада перед созданием виртуального
    Uint64 retryAt = 0;         // после ошибки не пытаться снова до этого момента
    // для интерфейса
    Uint8 curLed[3] = {0, 0, 0};      // текущий цвет световой панели
    bool tpDown[2] = {false, false};  // пальцы на тачпаде
    float tpX[2] = {0, 0}, tpY[2] = {0, 0};
};

struct App {
    Settings s;
    Slot slot[2];
    int view = 0;            // какой геймпад показывает интерфейс (0 — первый, 1 — второй)
    std::vector<Dev> devs;
    std::string lastError;
    std::vector<std::string> log;
    Uint64 emuStartedAt = 0;
    bool dirty = false;
    Uint64 dirtyAt = 0;
    float scale = 1.0f;
    fs::path baseDir, dataDir, settingsPath, profilesDir;
    bool starting = false;   // идёт подготовка к запуску эмуляции
    int hkRec = -1;          // идёт запись сочетания: 0 — пауза, 1 — старт/стоп эмуляции
    bool hkNeedMod = false;  // подсказка «нужен модификатор»
    bool winFocused = true;  // окно программы сейчас активно
    bool padRec = false;     // идёт запись комбинации кнопок на геймпаде
    int padRecPeak = 0;
};
static App g;

static void logf(const char* fmt, ...) {
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    Uint64 t = SDL_GetTicks64() / 1000;
    char line[560];
    std::snprintf(line, sizeof line, "[%02u:%02u] %s", (unsigned)(t / 60 % 100), (unsigned)(t % 60), msg);
    g.log.push_back(line);
    if (g.log.size() > 300) g.log.erase(g.log.begin());
}

static void markDirty() { g.dirty = true; g.dirtyAt = SDL_GetTicks64(); }

static Dev* devOf(int slot) {
    if (slot < 0 || slot > 1) return nullptr;
    for (auto& d : g.devs)
        if (d.id == g.slot[slot].devId) return &d;
    return nullptr;
}

static Slot& vs() { return g.slot[g.view]; }                 // слот, который сейчас показан в интерфейсе
static Dev* activeDev() { return devOf(g.view); }            // его физический геймпад
static int slotCount() { return g.s.padCount >= 2 ? 2 : 1; }
static bool emuRunning() { return g.slot[0].emu.running || g.slot[1].emu.running; }

// Свободные геймпады раздаём свободным слотам: сначала по запомненному имени, затем по порядку подключения
static void assignSlots() {
    const std::array<SDL_JoystickID, 2> current = {g.slot[0].devId, g.slot[1].devId};
    const std::array<std::string, 2> preferred = {g.s.device, g.s.device2};
    const auto assigned = pad2::assignAvailableDevices(
        g.devs, current, preferred, slotCount(), static_cast<SDL_JoystickID>(-1));
    g.slot[0].devId = assigned[0];
    g.slot[1].devId = assigned[1];
}

// Пользователь выбрал геймпад для игрока: если он уже занят другим игроком — меняем местами
static void assignDevice(int slot, SDL_JoystickID id) {
    for (int i = 0; i < 2; ++i)
        if (i != slot && g.slot[i].devId == id) g.slot[i].devId = g.slot[slot].devId;
    g.slot[slot].devId = id;
    for (auto& sl : g.slot) sl.sentNeutral = false;
    if (Dev* d0 = devOf(0)) g.s.device = d0->name;
    if (Dev* d1 = devOf(1)) g.s.device2 = d1->name;
    markDirty();
}

// Определяем виртуальные устройства именно по PnP-родителю ViGEmBus,
// а не по VID/PID: эмулируемый DualShock 4 намеренно совпадает с настоящим.
static std::wstring utf8PathToWide(const char* value) {
    if (!value || !*value) return {};
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, nullptr, 0);
    if (length <= 1) return {};
    std::wstring result((size_t)length, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, result.data(), length)) return {};
    result.pop_back();
    return result;
}

static std::string resolveDeviceInstanceId(const char* path) {
    const std::wstring devicePath = utf8PathToWide(path);
    if (devicePath.empty()) return {};

    HDEVINFO devices = SetupDiGetClassDevsW(nullptr, nullptr, nullptr,
        DIGCF_ALLCLASSES | DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) return {};

    SP_DEVICE_INTERFACE_DATA interfaceData{};
    interfaceData.cbSize = sizeof(interfaceData);
    if (!SetupDiOpenDeviceInterfaceW(devices, devicePath.c_str(), 0, &interfaceData)) {
        SetupDiDestroyDeviceInfoList(devices);
        return {};
    }

    DWORD required = 0;
    SetupDiGetDeviceInterfaceDetailW(devices, &interfaceData, nullptr, 0, &required, nullptr);
    if (!required) {
        SetupDiDestroyDeviceInfoList(devices);
        return {};
    }

    std::vector<BYTE> storage(required);
    auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(storage.data());
    detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
    SP_DEVINFO_DATA deviceInfo{};
    deviceInfo.cbSize = sizeof(deviceInfo);
    if (!SetupDiGetDeviceInterfaceDetailW(devices, &interfaceData, detail, required, nullptr, &deviceInfo)) {
        SetupDiDestroyDeviceInfoList(devices);
        return {};
    }

    wchar_t instanceId[MAX_DEVICE_ID_LEN]{};
    const CONFIGRET result = CM_Get_Device_IDW(deviceInfo.DevInst, instanceId, MAX_DEVICE_ID_LEN, 0);
    SetupDiDestroyDeviceInfoList(devices);
    if (result != CR_SUCCESS) return {};

    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, instanceId, -1, nullptr, 0, nullptr, nullptr);
    if (bytes <= 1) return {};
    std::string utf8(static_cast<size_t>(bytes), '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, instanceId, -1, utf8.data(), bytes, nullptr, nullptr))
        return {};
    utf8.pop_back(); // remove the terminating NUL included by the -1 source length
    return utf8;
}

static bool isVigemControllerPath(const char* path, bool& resolved) {
    resolved = false;
    const std::wstring devicePath = utf8PathToWide(path);
    if (devicePath.empty()) return false;

    HDEVINFO devices = SetupDiGetClassDevsW(nullptr, nullptr, nullptr,
        DIGCF_ALLCLASSES | DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) return false;

    SP_DEVICE_INTERFACE_DATA interfaceData{};
    interfaceData.cbSize = sizeof(interfaceData);
    if (!SetupDiOpenDeviceInterfaceW(devices, devicePath.c_str(), 0, &interfaceData)) {
        SetupDiDestroyDeviceInfoList(devices);
        return false;
    }

    DWORD required = 0;
    SetupDiGetDeviceInterfaceDetailW(devices, &interfaceData, nullptr, 0, &required, nullptr);
    if (required == 0) {
        SetupDiDestroyDeviceInfoList(devices);
        return false;
    }

    std::vector<BYTE> detailBuffer(required);
    auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(detailBuffer.data());
    detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
    SP_DEVINFO_DATA deviceInfo{};
    deviceInfo.cbSize = sizeof(deviceInfo);
    if (!SetupDiGetDeviceInterfaceDetailW(devices, &interfaceData, detail, required, nullptr, &deviceInfo)) {
        SetupDiDestroyDeviceInfoList(devices);
        return false;
    }
    resolved = true;

    DEVINST current = deviceInfo.DevInst;
    bool isVigem = false;
    for (int depth = 0; depth < 12; ++depth) {
        wchar_t instanceId[MAX_DEVICE_ID_LEN]{};
        if (CM_Get_Device_IDW(current, instanceId, MAX_DEVICE_ID_LEN, 0) != CR_SUCCESS) break;

        SP_DEVINFO_DATA ancestor{};
        ancestor.cbSize = sizeof(ancestor);
        if (SetupDiOpenDeviceInfoW(devices, instanceId, nullptr, 0, &ancestor)) {
            alignas(wchar_t) BYTE hardwareIds[4096]{};
            DWORD propertyType = 0;
            if (SetupDiGetDeviceRegistryPropertyW(devices, &ancestor, SPDRP_HARDWAREID,
                    &propertyType, hardwareIds, sizeof(hardwareIds), nullptr) && propertyType == REG_MULTI_SZ) {
                for (const wchar_t* id = reinterpret_cast<const wchar_t*>(hardwareIds); *id;
                     id += std::wcslen(id) + 1) {
                    std::wstring normalized(id);
                    std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                        [](wchar_t ch) { return (wchar_t)towupper(ch); });
                    if (normalized == L"NEFARIUS\\VIGEMBUS\\GEN1" || normalized == L"ROOT\\VIGEMBUS") {
                        isVigem = true;
                        break;
                    }
                }
            }
        }
        if (isVigem) break;

        DEVINST parent = 0;
        if (CM_Get_Parent(&parent, current, 0) != CR_SUCCESS) break;
        current = parent;
    }

    SetupDiDestroyDeviceInfoList(devices);
    return isVigem;
}

static void addDevice(int index) {
    SDL_GameController* gc = SDL_GameControllerOpen(index);
    if (!gc) return;
    SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(gc));
    for (auto& d : g.devs) {
        if (d.id == id) {
            SDL_GameControllerClose(gc);
            return; // уже есть — закрываем повторно открытый SDL handle
        }
    }
    // Игнорируем только собственные устройства ViGEmBus. Если SDL не смог
    // предоставить путь устройства, сохраняем короткий защитный fallback.
    const char* devicePath = SDL_JoystickPath(SDL_GameControllerGetJoystick(gc));
    bool pathResolved = false;
    const bool ownVirtualDevice = isVigemControllerPath(devicePath, pathResolved);
    if (ownVirtualDevice || (!pathResolved && emuRunning() && SDL_GetTicks64() - g.emuStartedAt < 4000)) {
        SDL_GameControllerClose(gc);
        return;
    }
    const char* nm = SDL_GameControllerName(gc);
    Dev nd{id, nm ? nm : "Gamepad", gc};
    nd.hasLed = SDL_GameControllerHasLED(gc) == SDL_TRUE;
    nd.touchpads = SDL_GameControllerGetNumTouchpads(gc);
    nd.vid = SDL_GameControllerGetVendor(gc);
    nd.pid = SDL_GameControllerGetProduct(gc);
    nd.instancePath = resolveDeviceInstanceId(devicePath);
    if (const char* sn = SDL_GameControllerGetSerial(gc)) nd.serial = sn;
    g.devs.push_back(nd);
    logf("Геймпад подключён: %s (световая панель: %s, тачпадов: %d)", nd.name.c_str(), nd.hasLed ? "да" : "нет", nd.touchpads);
    assignSlots();
}

static void removeDevice(SDL_JoystickID id) {
    for (size_t i = 0; i < g.devs.size(); ++i) {
        if (g.devs[i].id != id) continue;
        logf("Геймпад отключён: %s", g.devs[i].name.c_str());
        SDL_GameControllerClose(g.devs[i].gc);
        g.devs.erase(g.devs.begin() + i);
        break;
    }
    for (auto& sl : g.slot)
        if (sl.devId == id) { sl.devId = -1; sl.sentNeutral = false; }
    assignSlots();
}

// =====================================================================
//  Интеграция с системой: ViGEmBus, HidHide, фоновые задачи
// =====================================================================

static std::wstring widen(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

// ---- сообщения из фоновых потоков попадают в журнал через очередь
static std::mutex g_msgMx;
static std::vector<std::string> g_msgQueue;

static void logAsync(const char* fmt, ...) {
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    std::lock_guard<std::mutex> lk(g_msgMx);
    g_msgQueue.push_back(msg);
}

static void flushAsyncLog() {
    std::vector<std::string> q;
    {
        std::lock_guard<std::mutex> lk(g_msgMx);
        q.swap(g_msgQueue);
    }
    for (auto& m : q) logf("%s", m.c_str());
}

// ---- единый фоновый поток: задачи выполняются по очереди
struct Worker {
    std::mutex mx;
    std::condition_variable cv;
    std::deque<std::pair<std::string, std::function<void()>>> q;
    bool stop = false, busy = false, started = false;
    std::string title;
    std::thread th;

    void post(const char* t, std::function<void()> fn) {
        if (!fn) return;

        std::lock_guard<std::mutex> lk(mx);
        if (stop) return; // после shutdown новые задачи не принимаются

        if (!started) {
            try {
                // Запуск выполняется под тем же mutex, что и shutdown/post:
                // started не гоняется между потоками, а задача не теряется при старте.
                th = std::thread([this] {
                    for (;;) {
                        std::pair<std::string, std::function<void()>> job;
                        {
                            std::unique_lock<std::mutex> workerLock(mx);
                            cv.wait(workerLock, [&] { return stop || !q.empty(); });
                            if (q.empty()) return; // stop && очередь пуста
                            job = std::move(q.front());
                            q.pop_front();
                            busy = true;
                            title = job.first;
                        }
                        try {
                            job.second();
                        } catch (const std::exception& e) {
                            logAsync("Фоновая задача «%s» завершилась с ошибкой: %s", job.first.c_str(), e.what());
                        } catch (...) {
                            logAsync("Фоновая задача «%s» завершилась с неизвестной ошибкой", job.first.c_str());
                        }
                        {
                            std::lock_guard<std::mutex> workerLock(mx);
                            busy = false;
                            title.clear();
                        }
                    }
                });
                started = true;
            } catch (const std::exception& e) {
                logAsync("Не удалось запустить фоновый поток: %s", e.what());
                return;
            }
        }

        q.emplace_back(t ? t : "", std::move(fn));
        cv.notify_one();
    }

    bool isBusy() {
        std::lock_guard<std::mutex> lk(mx);
        return busy || !q.empty();
    }
    std::string current() {
        std::lock_guard<std::mutex> lk(mx);
        return title;
    }
    void shutdown() {
        {
            std::lock_guard<std::mutex> lk(mx);
            stop = true;
        }
        cv.notify_all();
        if (th.joinable() && th.get_id() != std::this_thread::get_id()) th.join();
    }
};
static Worker g_worker;

// ---- запуск консольной программы без окна с захватом вывода
static bool runCapture(const std::wstring& cmdline, std::string& out, DWORD& exitCode, DWORD timeoutMs = 20000) {
    out.clear();
    exitCode = (DWORD)-1;
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return false;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    // stdin = NUL: консольная утилита сразу увидит конец ввода и не будет ждать команд
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = nul;
    PROCESS_INFORMATION pi{};
    std::wstring cl = cmdline;
    BOOL ok = CreateProcessW(nullptr, cl.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) {
        CloseHandle(rd);
        return false;
    }
    const ULONGLONG t0 = GetTickCount64();
    constexpr size_t maxOutputBytes = 1024u * 1024u;
    char buf[4096];
    bool finished = false;
    bool outputLimit = false;
    for (;;) {
        if (GetTickCount64() - t0 > timeoutMs) {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 1000);
            break;
        }

        DWORD avail = 0;
        if (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail) {
            DWORD got = 0;
            const DWORD request = std::min<DWORD>(static_cast<DWORD>(sizeof buf), avail);
            if (ReadFile(rd, buf, request, &got, nullptr) && got) {
                if (static_cast<size_t>(got) > maxOutputBytes - out.size()) {
                    outputLimit = true;
                    TerminateProcess(pi.hProcess, 1);
                    WaitForSingleObject(pi.hProcess, 1000);
                    break;
                }
                out.append(buf, got);
                continue;
            }
        }

        if (WaitForSingleObject(pi.hProcess, 20) == WAIT_OBJECT_0) {
            // Дочитываем остаток, не превышая лимит памяти.
            while (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail) {
                DWORD got = 0;
                const DWORD request = std::min<DWORD>(static_cast<DWORD>(sizeof buf), avail);
                if (!ReadFile(rd, buf, request, &got, nullptr) || !got) break;
                if (static_cast<size_t>(got) > maxOutputBytes - out.size()) {
                    outputLimit = true;
                    break;
                }
                out.append(buf, got);
            }
            finished = !outputLimit;
            break;
        }
    }
    if (finished) GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(rd);
    return finished;
}

// ---- установлены ли компоненты
static bool regKeyExists(const wchar_t* path) {
    HKEY k = nullptr;
    LONG r = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_READ | KEY_WOW64_64KEY, &k);
    if (r == ERROR_SUCCESS) {
        RegCloseKey(k);
        return true;
    }
    return false;
}

static bool vigemInstalled() { return regKeyExists(L"SYSTEM\\CurrentControlSet\\Services\\ViGEmBus"); }

static std::wstring findHidHideCli() {
    const wchar_t* vars[] = {L"%ProgramW6432%", L"%ProgramFiles%"};
    const wchar_t* tails[] = {L"\\Nefarius Software Solutions\\HidHide\\x64\\HidHideCLI.exe",
                              L"\\Nefarius Software Solutions\\HidHide\\HidHideCLI.exe"};
    for (auto v : vars) {
        wchar_t base[MAX_PATH] = {};
        DWORD n = ExpandEnvironmentStringsW(v, base, MAX_PATH);
        if (n == 0 || n > MAX_PATH || wcschr(base, L'%')) continue;
        for (auto t : tails) {
            std::wstring p = std::wstring(base) + t;
            if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
        }
    }
    return L"";
}

static std::wstring selfPath() {
    wchar_t buf[MAX_PATH * 2] = {};
    GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    return buf;
}

static std::string lowerAscii(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// ---- HidHide через HidHideCLI
struct HhState {
    bool installed = false;
    bool cloak = false;
    bool appReg = false;
    int hidden = 0;
    std::wstring cli;
};

static bool hhRun(const std::wstring& cli, const std::wstring& args, std::string& out) {
    DWORD code = 0;
    bool ok = runCapture(L"\"" + cli + L"\" " + args, out, code);
    return ok && code == 0;
}

static HhState hhQuery() {
    HhState s;
    s.cli = findHidHideCli();
    s.installed = !s.cli.empty() && regKeyExists(L"SYSTEM\\CurrentControlSet\\Services\\HidHide");
    if (!s.installed) return s;
    std::string o;
    if (hhRun(s.cli, L"--cloak-state", o)) s.cloak = o.find("--cloak-on") != std::string::npos;
    if (hhRun(s.cli, L"--app-list", o)) {
        std::wstring me = selfPath();
        std::string meNarrow;
        for (wchar_t c : me) meNarrow += (c < 128) ? (char)std::tolower((int)c) : '?';
        s.appReg = lowerAscii(o).find(meNarrow) != std::string::npos;
    }
    if (hhRun(s.cli, L"--dev-list", o)) {
        size_t p = 0;
        while ((p = o.find("--dev-hide", p)) != std::string::npos) {
            ++s.hidden;
            p += 10;
        }
    }
    return s;
}

struct HhDev {
    std::string name, path;
    bool present = false;
};

static std::string jsonField(const std::string& s, const char* key) {
    std::string k = std::string("\"") + key + "\"";
    size_t p = s.find(k);
    if (p == std::string::npos) return "";
    p = s.find(':', p);
    if (p == std::string::npos) return "";
    p = s.find('"', p);
    if (p == std::string::npos) return "";
    ++p;
    std::string r;
    while (p < s.size() && s[p] != '"') {
        if (s[p] == '\\' && p + 1 < s.size()) {
            ++p;
            if (s[p] == 'u' && p + 4 < s.size()) { r += '?'; p += 4; }
            else if (s[p] == 'n') r += '\n';
            else r += s[p];
        } else {
            r += s[p];
        }
        ++p;
    }
    return r;
}

static std::vector<HhDev> parseDevices(const std::string& js) {
    std::vector<HhDev> v;
    size_t pos = 0;
    for (;;) {
        size_t p = js.find("\"present\"", pos);
        if (p == std::string::npos) break;
        size_t next = js.find("\"present\"", p + 9);
        size_t end = next == std::string::npos ? js.size() : next;
        std::string seg = js.substr(p, end - p);
        HhDev d;
        size_t colon = seg.find(':');
        d.present = colon != std::string::npos && seg.compare(colon + 1, 6, " true ") == 0;
        d.name = jsonField(seg, "product");
        if (d.name.empty()) d.name = jsonField(seg, "description");
        d.path = jsonField(seg, "deviceInstancePath");
        if (!d.path.empty()) v.push_back(d);
        pos = end;
    }
    return v;}

static std::string alnumLower(const std::string& s) {
    std::string r;
    for (char c : s)
        if (std::isalnum((unsigned char)c)) r += (char)std::tolower((unsigned char)c);
    return r;
}

// "VID_054C", "VID&0002054C" и т.п. -> ищем 4 hex-цифры после метки
static bool pathHasId(const std::string& np, const char* tag, unsigned id) {
    char h[8];
    std::snprintf(h, sizeof h, "%04x", id & 0xFFFF);
    size_t pos = 0;
    const size_t tl = std::strlen(tag);
    while ((pos = np.find(tag, pos)) != std::string::npos) {
        pos += tl;
        if (np.compare(pos, 4, h) == 0) return true;
        if (np.size() >= pos + 8 && np.compare(pos + 4, 4, h) == 0) return true;
    }
    return false;
}

static bool devMatches(const std::string& path, unsigned vid, unsigned pid) {
    std::string n = alnumLower(path);
    return pathHasId(n, "vid", vid) && pathHasId(n, "pid", pid);
}

// Скрытые нами устройства (хранятся в hidden.txt, чтобы вернуть их после сбоя или удаления программы)
static std::mutex g_hidMx;
static std::vector<std::string> g_hidden;
static std::atomic<int> g_hiddenCount{0};
static fs::path g_hiddenFile;

static void saveHiddenLocked() {
    g_hiddenCount = (int)g_hidden.size();
    std::error_code ec;
    if (g_hidden.empty()) {
        fs::remove(g_hiddenFile, ec);
        return;
    }
    fs::create_directories(g_hiddenFile.parent_path(), ec);
    std::ofstream f(g_hiddenFile);
    for (auto& p : g_hidden) f << p << "\n";
}

static void loadHidden(const fs::path& file) {
    g_hiddenFile = file;
    std::lock_guard<std::mutex> lk(g_hidMx);
    g_hidden.clear();
    std::ifstream f(file);
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (!line.empty()) g_hidden.push_back(line);
    }
    g_hiddenCount = (int)g_hidden.size();
}

struct HideTarget {
    unsigned vid = 0, pid = 0;
    std::string instancePath;
    std::string name;
};

// Добавляет pad2steam в белый список, скрывает устройство, включает фильтр. Возвращает true, если что-то скрыто.
static bool hhHide(const HideTarget& t, std::string& err) {
    std::wstring cli = findHidHideCli();
    if (cli.empty() || !regKeyExists(L"SYSTEM\\CurrentControlSet\\Services\\HidHide")) {
        err = "HidHide не установлен";
        return false;
    }
    if (!t.vid && !t.pid) {
        err = "не удалось определить VID/PID геймпада";
        return false;
    }
    std::string o;
    if (!hhRun(cli, L"--app-reg \"" + selfPath() + L"\"", o)) {
        err = "не удалось добавить pad2steam в белый список HidHide (нужны права администратора?)";
        return false;
    }
    std::vector<HhDev> devs;
    if (hhRun(cli, L"--dev-gaming", o)) devs = parseDevices(o);
    std::vector<std::string> targets;
    const std::string wantedInstance = alnumLower(t.instancePath);
    auto collectExact = [&] {
        if (wantedInstance.empty()) return;
        for (const auto& d : devs)
            if (d.present && alnumLower(d.path) == wantedInstance)
                targets.push_back(d.path);
    };
    collectExact();
    if (targets.empty() && hhRun(cli, L"--dev-all", o)) {
        devs = parseDevices(o);
        collectExact();
    }

    // Older SDL backends may not expose a resolvable PnP instance ID.
    // In that case hide by VID/PID only when the match is unambiguous.
    if (targets.empty()) {
        std::vector<std::string> fallback;
        auto collectFallback = [&] {
            for (const auto& d : devs)
                if (d.present && devMatches(d.path, t.vid, t.pid))
                    fallback.push_back(d.path);
        };
        collectFallback();
        if (fallback.empty() && hhRun(cli, L"--dev-all", o)) {
            devs = parseDevices(o);
            collectFallback();
        }
        if (fallback.size() > 1) {
            err = "найдено несколько устройств с одинаковыми VID/PID; уникальный путь устройства недоступен";
            return false;
        }
        targets = std::move(fallback);
    }
    if (targets.empty()) {
        err = "устройство не найдено в списке HidHide или не удалось сопоставить его PnP-путь";
        return false;
    }
    int done = 0;
    for (auto& p : targets) {
        if (hhRun(cli, L"--dev-hide \"" + widen(p) + L"\"", o)) {
            ++done;
            std::lock_guard<std::mutex> lk(g_hidMx);
            if (std::find(g_hidden.begin(), g_hidden.end(), p) == g_hidden.end()) g_hidden.push_back(p);
        }
    }
    {
        std::lock_guard<std::mutex> lk(g_hidMx);
        saveHiddenLocked();
    }
    hhRun(cli, L"--cloak-on", o);
    if (!done) {
        err = "не удалось скрыть устройство";
        return false;
    }
    return true;
}

static void hhUnhideAll() {
    std::wstring cli = findHidHideCli();
    std::vector<std::string> list;
    {
        std::lock_guard<std::mutex> lk(g_hidMx);
        list = g_hidden;
    }
    if (cli.empty() || list.empty()) return;
    std::string o;
    for (auto& p : list) hhRun(cli, L"--dev-unhide \"" + widen(p) + L"\"", o);
    std::lock_guard<std::mutex> lk(g_hidMx);
    g_hidden.clear();
    saveHiddenLocked();
}

// ---- состояние компонентов для окна «Система»
struct RegProduct {
    bool found = false;
    std::string version;
    std::wstring uninstall;
};

static std::wstring lowerW(std::wstring w) {
    for (auto& c : w) c = (wchar_t)std::towlower(c);
    return w;
}

static std::string toUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string r((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), r.data(), n, nullptr, nullptr);
    return r;
}

// Ищем программу в списке установленных (по любому из фрагментов названия)
static RegProduct findProduct(std::initializer_list<const wchar_t*> needles) {
    RegProduct r;
    const wchar_t* roots[] = {L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
                              L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall"};
    for (auto root : roots) {
        HKEY hk = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, root, 0, KEY_READ | KEY_WOW64_64KEY, &hk) != ERROR_SUCCESS) continue;
        for (DWORD i = 0;; ++i) {
            wchar_t sub[256];
            DWORD n = 256;
            if (RegEnumKeyExW(hk, i, sub, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            HKEY hs = nullptr;
            if (RegOpenKeyExW(hk, sub, 0, KEY_READ | KEY_WOW64_64KEY, &hs) != ERROR_SUCCESS) continue;
            auto rd = [&](const wchar_t* name) {
                wchar_t buf[1024] = {};
                DWORD sz = sizeof buf - 2, type = 0;
                if (RegQueryValueExW(hs, name, nullptr, &type, (LPBYTE)buf, &sz) == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ))
                    return std::wstring(buf);
                return std::wstring();
            };
            std::wstring dn = lowerW(rd(L"DisplayName"));
            bool hit = false;
            for (auto nd : needles)
                if (!dn.empty() && dn.find(lowerW(nd)) != std::wstring::npos) hit = true;
            if (hit) {
                r.found = true;
                r.version = toUtf8(rd(L"DisplayVersion"));
                r.uninstall = rd(L"UninstallString");
                RegCloseKey(hs);
                RegCloseKey(hk);
                return r;
            }
            RegCloseKey(hs);
        }
        RegCloseKey(hk);
    }
    return r;
}

static RegProduct findDep(int i) {
    return i == 0 ? findProduct({L"vigem", L"virtual gamepad emulation"}) : findProduct({L"hidhide"});
}

static std::vector<int> verParts(const std::string& s) {
    std::vector<int> v;
    int cur = 0;
    bool has = false;
    for (char c : s) {
        if (c >= '0' && c <= '9') { cur = cur * 10 + (c - '0'); has = true; }
        else if (c == '.') { v.push_back(has ? cur : 0); cur = 0; has = false; }
    }
    if (has) v.push_back(cur);
    return v;
}

// <0: a старше b, 0: одинаковы, >0: a новее
static int verCmp(const std::string& a, const std::string& b) {
    auto x = verParts(a), y = verParts(b);
    size_t n = std::max<size_t>(3, std::max(x.size(), y.size()));
    for (size_t i = 0; i < n; ++i) {
        int p = i < x.size() ? x[i] : 0, q = i < y.size() ? y[i] : 0;
        if (p != q) return p < q ? -1 : 1;
    }
    return 0;
}

struct SysState {
    bool checked = false;
    bool vigem = false;
    HhState hh;
    RegProduct prod[2];  // записи об установке (версия, команда удаления)
};
static SysState g_sys;
static std::mutex g_sysMx;

static SysState sysSnapshot() {
    std::lock_guard<std::mutex> lk(g_sysMx);
    return g_sys;
}

static void sysRefreshNow() {
    SysState n;
    n.vigem = vigemInstalled();
    n.hh = hhQuery();
    n.prod[0] = findDep(0);
    n.prod[1] = findDep(1);
    n.checked = true;
    std::lock_guard<std::mutex> lk(g_sysMx);
    g_sys = n;
}

static void sysRefreshAsync() {
    g_worker.post("Проверка компонентов", [] { sysRefreshNow(); });
}

// ---- установка зависимостей: скачивание, проверка SHA-256, тихая установка
struct DepInfo {
    const char* title;
    const wchar_t* url;
    const char* sha256;
    const wchar_t* file;
    const char* version;  // версия, которую ставит pad2steam
};

// Значения должны совпадать с installer\pad2steam.iss
static const DepInfo kDeps[2] = {
    {"ViGEmBus 1.22.0",
     L"https://github.com/nefarius/ViGEmBus/releases/download/v1.22.0/ViGEmBus_1.22.0_x64_x86_arm64.exe",
     "89220a7865076b342892f98865f3499fb7c4cfd673159e89d352c360fd014c6a", L"ViGEmBus_1.22.0_x64_x86_arm64.exe", "1.22.0"},
    {"HidHide 1.5.230",
     L"https://github.com/nefarius/HidHide/releases/download/v1.5.230.0/HidHide_1.5.230_x64.exe",
     "f4bbbcb82e6258641b887c74bc81c4c5f66e4aa811808dfc304347687b7605f6", L"HidHide_1.5.230_x64.exe", "1.5.230"},
};

enum DepPhase { DP_IDLE = 0, DP_DOWNLOAD, DP_VERIFY, DP_INSTALL, DP_DONE, DP_ERROR, DP_REBOOT };
static int g_depPhase[2] = {DP_IDLE, DP_IDLE};
static std::string g_depMsg[2];

static void setDep(int i, int phase, const std::string& msg) {
    std::lock_guard<std::mutex> lk(g_sysMx);
    g_depPhase[i] = phase;
    g_depMsg[i] = msg;
}

static std::string sha256File(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return "";
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return "";
    DWORD objLen = 0, cb = 0;
    BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof objLen, &cb, 0);
    std::vector<UCHAR> obj(objLen);
    if (BCryptCreateHash(alg, &h, obj.data(), objLen, nullptr, 0, 0) < 0) {
        BCryptCloseAlgorithmProvider(alg, 0);
        return "";
    }
    std::vector<char> buf(1 << 16);
    while (f) {
        f.read(buf.data(), (std::streamsize)buf.size());
        std::streamsize n = f.gcount();
        if (n > 0) BCryptHashData(h, (PUCHAR)buf.data(), (ULONG)n, 0);
    }
    UCHAR dig[32] = {};
    BCryptFinishHash(h, dig, sizeof dig, 0);
    BCryptDestroyHash(h);
    BCryptCloseAlgorithmProvider(alg, 0);
    static const char* hex = "0123456789abcdef";
    std::string r;
    for (UCHAR b : dig) {
        r += hex[b >> 4];
        r += hex[b & 15];
    }
    return r;
}

static void installDependency(int i, const std::wstring& customDir) {
    const DepInfo& d = kDeps[i];
    wchar_t tmp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmp);
    fs::path dir = fs::path(tmp) / L"pad2steam-deps";
    std::error_code ec;
    fs::create_directories(dir, ec);
    fs::path file = dir / d.file;

    // Уже скачанный файл с верной суммой повторно не качаем (папка deps рядом с программой или временная папка)
    bool have = false;
    const fs::path offline = customDir.empty() ? g.baseDir / L"deps" : fs::path(customDir);
    for (const fs::path& cand : {offline / d.file, file}) {
        if (fs::exists(cand, ec) && sha256File(cand) == d.sha256) {
            file = cand;
            have = true;
            break;
        }
    }
    if (!have) {
        setDep(i, DP_DOWNLOAD, "Скачиваю…");
        logAsync("Скачиваю %s", d.title);
        fs::remove(file, ec);
        HRESULT hr = URLDownloadToFileW(nullptr, d.url, file.c_str(), 0, nullptr);
        if (FAILED(hr)) {
            setDep(i, DP_ERROR, "Не удалось скачать. Проверьте подключение к интернету.");
            logAsync("Ошибка скачивания %s (0x%08X)", d.title, (unsigned)hr);
            return;
        }
        setDep(i, DP_VERIFY, "Проверяю контрольную сумму…");
        if (sha256File(file) != d.sha256) {
            fs::remove(file, ec);
            setDep(i, DP_ERROR, "Контрольная сумма не совпала — файл удалён. Повторите попытку.");
            logAsync("Контрольная сумма %s не совпала", d.title);
            return;
        }
    } else {
        logAsync("%s: установщик уже скачан, повторная загрузка не нужна", d.title);
    }

    setDep(i, DP_INSTALL, "Устанавливаю… подтвердите запрос Windows.");
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = file.c_str();
    sei.lpParameters = L"/exenoui /qn /norestart";
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        DWORD e = GetLastError();
        setDep(i, DP_ERROR, e == ERROR_CANCELLED ? "Установка отменена." : "Не удалось запустить установщик.");
        return;
    }
    const DWORD waitResult = WaitForSingleObject(sei.hProcess, 10 * 60 * 1000);
    if (waitResult == WAIT_TIMEOUT) {
        CloseHandle(sei.hProcess);
        setDep(i, DP_ERROR, "Установка выполняется слишком долго. Проверьте состояние компонента в Windows.");
        logAsync("%s: превышено время ожидания установщика (10 минут)", d.title);
        return;
    }
    if (waitResult != WAIT_OBJECT_0) {
        const DWORD waitError = GetLastError();
        CloseHandle(sei.hProcess);
        setDep(i, DP_ERROR, "Не удалось дождаться завершения установщика.");
        logAsync("%s: ошибка ожидания установщика (%lu)", d.title, (unsigned long)waitError);
        return;
    }
    DWORD ec2 = 1;
    GetExitCodeProcess(sei.hProcess, &ec2);
    CloseHandle(sei.hProcess);

    sysRefreshNow();
    if (ec2 == 0) {
        setDep(i, DP_DONE, "Установлено.");
        logAsync("%s установлен", d.title);
    } else if (ec2 == 3010 || ec2 == 1641) {
        setDep(i, DP_REBOOT, "Установлено. Для завершения нужно перезагрузить компьютер.");
        logAsync("%s установлен, требуется перезагрузка", d.title);
    } else {
        char m[96];
        std::snprintf(m, sizeof m, "Установщик завершился с кодом %lu.", (unsigned long)ec2);
        setDep(i, DP_ERROR, m);
        logAsync("%s: %s", d.title, m);
    }
}

static void installDependencyAsync(int i) {
    setDep(i, DP_DOWNLOAD, "Ожидание…");
    const std::wstring dir = widen(g.s.depsDir);
    g_worker.post(i == 0 ? "Установка ViGEmBus" : "Установка HidHide", [i, dir] { installDependency(i, dir); });
}

static void uninstallDependency(int i) {
    const DepInfo& d = kDeps[i];
    RegProduct p = findDep(i);
    if (!p.found || p.uninstall.empty()) {
        setDep(i, DP_ERROR, "Не найдена запись об удалении — удалите компонент через «Приложения» Windows.");
        return;
    }
    if (i == 1) hhUnhideAll();  // сначала вернуть скрытые геймпады
    setDep(i, DP_INSTALL, "Удаляю… подтвердите запрос Windows.");
    std::wstring file, params;
    const size_t a = p.uninstall.find(L'{'), b = p.uninstall.find(L'}');
    if (lowerW(p.uninstall).find(L"msiexec") != std::wstring::npos && a != std::wstring::npos && b != std::wstring::npos && b > a) {
        file = L"msiexec.exe";
        params = L"/x " + p.uninstall.substr(a, b - a + 1) + L" /qn /norestart";
    } else {
        file = L"cmd.exe";
        params = L"/c \"" + p.uninstall + L"\"";
    }
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = file.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        setDep(i, DP_ERROR, GetLastError() == ERROR_CANCELLED ? "Удаление отменено." : "Не удалось запустить удаление.");
        return;
    }
    const DWORD waitResult = WaitForSingleObject(sei.hProcess, 10 * 60 * 1000);
    if (waitResult == WAIT_TIMEOUT) {
        CloseHandle(sei.hProcess);
        setDep(i, DP_ERROR, "Удаление выполняется слишком долго. Проверьте состояние компонента в Windows.");
        logAsync("%s: превышено время ожидания деинсталлятора (10 минут)", d.title);
        return;
    }
    if (waitResult != WAIT_OBJECT_0) {
        const DWORD waitError = GetLastError();
        CloseHandle(sei.hProcess);
        setDep(i, DP_ERROR, "Не удалось дождаться завершения удаления.");
        logAsync("%s: ошибка ожидания деинсталлятора (%lu)", d.title, (unsigned long)waitError);
        return;
    }
    DWORD code = 1;
    GetExitCodeProcess(sei.hProcess, &code);
    CloseHandle(sei.hProcess);
    sysRefreshNow();
    if (code == 0 || code == 1605) {
        setDep(i, DP_DONE, "Удалено.");
        logAsync("%s удалён", d.title);
    } else if (code == 3010 || code == 1641) {
        setDep(i, DP_REBOOT, "Удалено. Для завершения нужна перезагрузка.");
    } else {
        char m[96];
        std::snprintf(m, sizeof m, "Удаление завершилось с кодом %lu.", (unsigned long)code);
        setDep(i, DP_ERROR, m);
    }
}

static void uninstallDependencyAsync(int i) {
    setDep(i, DP_INSTALL, "Ожидание…");
    g_worker.post(i == 0 ? "Удаление ViGEmBus" : "Удаление HidHide", [i] { uninstallDependency(i); });
}

// ---- выбор папки: поток владеет состоянием результата до собственного завершения
struct PickState {
    std::atomic<bool> picking{false};
    std::atomic<bool> ready{false};
    std::mutex mutex;
    std::string result;
};
static std::shared_ptr<PickState> g_pickState = std::make_shared<PickState>();

static void pickFolderAsync() {
    const auto state = g_pickState;
    if (state->picking.exchange(true)) return;
    std::thread([state] {
        std::string result;
        const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (SUCCEEDED(comResult)) {
            try {
                BROWSEINFOW bi{};
                bi.lpszTitle = L"Папка с установщиками ViGEmBus и HidHide";
                bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
                if (LPITEMIDLIST pidl = SHBrowseForFolderW(&bi)) {
                    wchar_t path[MAX_PATH] = {};
                    if (SHGetPathFromIDListW(pidl, path)) result = toUtf8(path);
                    CoTaskMemFree(pidl);
                }
            } catch (...) {
                result.clear();
            }
            CoUninitialize();
        }
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->result = std::move(result);
        }
        state->ready = true;
        state->picking = false;
    }).detach();
}

// ---- режимы командной строки (используются установщиком)
//   --register-hidhide    добавить pad2steam в белый список HidHide и включить фильтр
//   --cleanup-hidhide     вернуть скрытые устройства и убрать pad2steam из белого списка
static int cliHidHide(bool reg, const fs::path& hiddenFile) {
    std::wstring cli = findHidHideCli();
    if (cli.empty()) return 2;
    std::string o;
    if (reg) {
        bool ok = hhRun(cli, L"--app-reg \"" + selfPath() + L"\"", o);
        ok = hhRun(cli, L"--cloak-on", o) && ok;
        return ok ? 0 : 1;
    }
    loadHidden(hiddenFile);
    hhUnhideAll();
    hhRun(cli, L"--app-unreg \"" + selfPath() + L"\"", o);
    return 0;
}

static std::atomic<bool> g_startAfterHide{false};

static std::atomic<int> g_slotReady{0};  // для каких слотов закончилось скрытие геймпада

static void startSlotNow(int i) {
    if (i < 0 || i >= slotCount() || !devOf(i)) return;
    Slot& sl = g.slot[i];
    sl.pending = false;
    std::string err = sl.emu.start(g.s.mode == 1);
    if (err.empty()) {
        g.emuStartedAt = SDL_GetTicks64();
        if (i == 0) logf("Эмуляция запущена: %s", g.s.mode == 1 ? "DualShock 4" : "Xbox 360");
        else logf("Геймпад 2: виртуальный %s создан", g.s.mode == 1 ? "DualShock 4" : "Xbox 360");
    } else {
        g.lastError = err;
        sl.retryAt = SDL_GetTicks64() + 5000;
        logf("Ошибка: %s", err.c_str());
    }
}

static void startEmuNow() {
    g.starting = false;
    g_startAfterHide = false;
    g.lastError.clear();
    // Запускаем только назначенные физические устройства. Это позволяет
    // корректно работать, даже если игрок 1 отключён, а игрок 2 назначен.
    // Ошибка одного слота не блокирует создание второго виртуального устройства.
    for (int i = 0; i < slotCount(); ++i)
        if (devOf(i)) startSlotNow(i);

    // Не оставляем физические устройства скрытыми, если не удалось запустить ни одного игрока.
    if (!emuRunning() && g_hiddenCount.load() > 0) {
        g_worker.post("Возвращаю геймпад после ошибки запуска", [] {
            hhUnhideAll();
            sysRefreshNow();
        });
    }
}

static void hideTargetsAsync(std::vector<HideTarget> targets, const char* title, int readySlot) {
    g_worker.post(title, [targets, readySlot] {
        if (!findHidHideCli().empty()) {
            for (auto& t : targets) {
                std::string err;
                if (hhHide(t, err)) logAsync("HidHide: геймпад «%s» скрыт, Steam увидит только виртуальный", t.name.c_str());
                else logAsync("HidHide: %s. Steam может видеть два геймпада.", err.c_str());
            }
        } else {
            logAsync("HidHide не установлен — Steam может видеть два геймпада (вкладка «Система»)");
        }
        sysRefreshNow();
        if (readySlot < 0) g_startAfterHide = true;
        else g_slotReady |= (1 << readySlot);
    });
}

static HideTarget hideTargetOf(const Dev& d) {
    HideTarget t;
    t.vid = d.vid;
    t.pid = d.pid;
    t.instancePath = d.instancePath;
    t.name = d.name;
    return t;
}

// Сначала скрываем настоящие геймпады от Steam (HidHide), затем создаём виртуальные.
// Порядок важен: виртуальный DualShock 4 имеет те же VID/PID, что и настоящий.
static void startEmu() {
    if (emuRunning() || g.starting) return;
    bool hasAssignedDevice = false;
    for (int i = 0; i < slotCount(); ++i) hasAssignedDevice = hasAssignedDevice || devOf(i) != nullptr;
    if (!hasAssignedDevice) {
        g.lastError = "Сначала подключите и выберите хотя бы один геймпад.";
        return;
    }
    std::vector<HideTarget> targets;
    if (g.s.hhAutoHide) {
        for (int i = 0; i < slotCount(); ++i) {
            Dev* d = devOf(i);
            if (!d || !d->vid) continue;
            bool dup = false;
            for (auto& t : targets)
                if ((!d->instancePath.empty() && alnumLower(t.instancePath) == alnumLower(d->instancePath)) ||
                    (d->instancePath.empty() && t.instancePath.empty() && t.vid == d->vid && t.pid == d->pid))
                    dup = true;
            if (!dup) targets.push_back(hideTargetOf(*d));
        }
    }
    if (!targets.empty()) {
        g.starting = true;
        hideTargetsAsync(targets, "Скрываю геймпады от Steam", -1);
        return;
    }
    startEmuNow();
}

static void stopEmu() {
    const bool cancelPendingStart = g.starting;
    g.starting = false;
    g_startAfterHide = false;
    g_slotReady = 0;
    for (auto& sl : g.slot) { sl.paused = false; sl.pending = false; sl.sentNeutral = false; }
    const bool hadEmulation = emuRunning();
    for (auto& sl : g.slot) sl.emu.stop();
    if (hadEmulation) logf("Эмуляция остановлена");

    // Worker выполняет задачи последовательно: очистка встанет после текущего HidHide.
    if (cancelPendingStart || g_hiddenCount.load() > 0) {
        g_worker.post("Возвращаю геймпад", [] {
            hhUnhideAll();
            logAsync("HidHide: геймпад снова виден системе");
            sysRefreshNow();
        });
    }
}

// Второй геймпад подключили, когда эмуляция уже работает: создаём для него виртуальный
static void ensureSlotEmus() {
    if (g.starting || !emuRunning()) return;
    const int ready = g_slotReady.exchange(0);
    for (int i = 0; i < slotCount(); ++i)
        if ((ready & (1 << i)) && g.slot[i].pending) startSlotNow(i);

    const Uint64 now = SDL_GetTicks64();
    for (int i = 0; i < slotCount(); ++i) {
        Slot& sl = g.slot[i];
        Dev* d = devOf(i);
        if (!d || sl.emu.running || sl.pending || now < sl.retryAt) continue;

        // Не перезапускаем уже работающего игрока при подключении второго
        // контроллера той же модели. Каждый слот получает отдельный виртуальный контроллер.
        if (g.s.hhAutoHide && d->vid) {
            sl.pending = true;
            hideTargetsAsync({hideTargetOf(*d)}, i == 0 ? "Скрываю геймпад игрока 1" : "Скрываю геймпад игрока 2", i);
        } else {
            startSlotNow(i);
        }
    }
}

// ---------------------------------------------------------------------
//  Световая панель
// ---------------------------------------------------------------------

static void hsv2rgb(float h, float s, float v, float out[3]) {
    h = h - std::floor(h);
    float c = v * s, x = c * (1.0f - std::fabs(std::fmod(h * 6.0f, 2.0f) - 1.0f)), m = v - c;
    float r = 0, gg = 0, b = 0;
    int sector = (int)(h * 6.0f);
    switch (sector) {
        case 0: r = c; gg = x; break;
        case 1: r = x; gg = c; break;
        case 2: gg = c; b = x; break;
        case 3: gg = x; b = c; break;
        case 4: r = x; b = c; break;
        default: r = c; b = x; break;
    }
    out[0] = r + m; out[1] = gg + m; out[2] = b + m;
}

static void updateLed(Dev& d, Slot& sl) {
    if (!d.hasLed) return;
    Uint64 now = SDL_GetTicks64();
    if (d.ledSent && now - d.ledAt < 40) return; // не чаще ~25 раз в секунду

    float c[3] = {0, 0, 0};
    int mode = g.s.ledMode;
    const bool gameColorAvailable = sl.emu.running && g.s.mode == 1 && sl.emu.fx.ledFromGame.load();
    if (mode == 4 && !gameColorAvailable) mode = 1; // пока Steam цвет не прислал — обычный цвет
    switch (mode) {
        case 0: break;
        case 1: c[0] = g.s.ledColor[0]; c[1] = g.s.ledColor[1]; c[2] = g.s.ledColor[2]; break;
        case 2: hsv2rgb((float)(now % 1000000) / 1000.0f * g.s.ledSpeed, 1.0f, 1.0f, c); break;
        case 3: {
            SDL_JoystickPowerLevel p = SDL_JoystickCurrentPowerLevel(SDL_GameControllerGetJoystick(d.gc));
            if (p == SDL_JOYSTICK_POWER_EMPTY || p == SDL_JOYSTICK_POWER_LOW) { c[0] = 1.0f; }
            else if (p == SDL_JOYSTICK_POWER_MEDIUM) { c[0] = 1.0f; c[1] = 0.6f; }
            else if (p == SDL_JOYSTICK_POWER_FULL) { c[1] = 1.0f; }
            else if (p == SDL_JOYSTICK_POWER_WIRED) { c[1] = 0.8f; c[2] = 1.0f; }
            else { c[0] = g.s.ledColor[0]; c[1] = g.s.ledColor[1]; c[2] = g.s.ledColor[2]; }
            break;
        }
        case 4:
            c[0] = sl.emu.fx.ledR.load() / 255.0f; c[1] = sl.emu.fx.ledG.load() / 255.0f; c[2] = sl.emu.fx.ledB.load() / 255.0f;
            break;
    }
    Uint8 rgb[3];
    for (int i = 0; i < 3; ++i) rgb[i] = (Uint8)std::lround(std::clamp(c[i] * g.s.ledBright, 0.0f, 1.0f) * 255.0f);
    sl.curLed[0] = rgb[0]; sl.curLed[1] = rgb[1]; sl.curLed[2] = rgb[2];

    bool changed = !d.ledSent || rgb[0] != d.led[0] || rgb[1] != d.led[1] || rgb[2] != d.led[2];
    if (changed || now - d.ledAt > 2000) { // раз в 2 секунды повторяем — на случай потери пакета
        SDL_GameControllerSetLED(d.gc, rgb[0], rgb[1], rgb[2]);
        d.led[0] = rgb[0]; d.led[1] = rgb[1]; d.led[2] = rgb[2];
        d.ledAt = now;
        d.ledSent = true;
    }
}

// ---------------------------------------------------------------------
//  Тачпад как мышь
// ---------------------------------------------------------------------

static void sendMouse(DWORD flags, LONG dx = 0, LONG dy = 0, DWORD data = 0) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.mouseData = data;
    in.mi.dwFlags = flags;
    SendInput(1, &in, sizeof(INPUT));
}

struct TouchCtx {
    bool prevDown[2] = {false, false};
    float px[2] = {0, 0}, py[2] = {0, 0};
    int prevCount = 0, maxCount = 0;
    Uint64 startAt = 0;
    float travel = 0;
    float accX = 0, accY = 0, accScroll = 0;
    bool clickHeld = false;
};
static TouchCtx tc;
static int g_tcOwner = -1;  // чей тачпад сейчас управляет мышью

// мышью управляет тачпад первого из геймпадов, у которого он есть (и который не на паузе)
static int mouseSlot() {
    for (int i = 0; i < slotCount(); ++i) {
        Dev* d = devOf(i);
        if (d && d->touchpads > 0 && !g.slot[i].paused) return i;
    }
    return -1;
}

static void updateTouchpad(Dev& d, int idx) {
    if (d.touchpads <= 0) return;
    Slot& sl = g.slot[idx];
    bool down[2] = {false, false};
    float x[2] = {0, 0}, y[2] = {0, 0};
    for (int f = 0; f < 2; ++f) {
        Uint8 state = 0;
        float xx = 0, yy = 0, pr = 0;
        if (SDL_GameControllerGetTouchpadFinger(d.gc, 0, f, &state, &xx, &yy, &pr) == 0) {
            down[f] = state != 0;
            x[f] = xx;
            y[f] = yy;
        }
    }
    for (int f = 0; f < 2; ++f) { sl.tpDown[f] = down[f]; sl.tpX[f] = x[f]; sl.tpY[f] = y[f]; }

    if (idx != mouseSlot()) return;  // курсором управляет другой геймпад
    if (g_tcOwner != idx) {
        if (tc.clickHeld) { sendMouse(MOUSEEVENTF_LEFTUP); tc.clickHeld = false; }
        tc = TouchCtx{};
        g_tcOwner = idx;
    }

    if (!g.s.touchMouse) {
        if (tc.clickHeld) { sendMouse(MOUSEEVENTF_LEFTUP); tc.clickHeld = false; }
        tc = TouchCtx{};
        return;
    }

    const Uint64 now = SDL_GetTicks64();

    // нажатие на тачпад -> левая кнопка мыши
    if (g.s.touchClickMouse) {
        bool click = SDL_GameControllerGetButton(d.gc, SDL_CONTROLLER_BUTTON_TOUCHPAD) != 0;
        if (click != tc.clickHeld) {
            sendMouse(click ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP);
            tc.clickHeld = click;
        }
    }

    int n = (down[0] ? 1 : 0) + (down[1] ? 1 : 0);
    if (n == 0) {
        // палец(ы) убрали: короткое касание без движения = тап
        if (tc.prevCount > 0 && g.s.touchTap && !tc.clickHeld && tc.travel < 0.03f && now - tc.startAt < 220) {
            DWORD downF = tc.maxCount >= 2 ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN;
            DWORD upF = tc.maxCount >= 2 ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP;
            sendMouse(downF);
            sendMouse(upF);
        }
        tc.prevCount = 0;
        tc.maxCount = 0;
        tc.travel = 0;
        tc.accX = tc.accY = tc.accScroll = 0;
        tc.prevDown[0] = tc.prevDown[1] = false;
        return;
    }

    if (tc.prevCount == 0) {
        tc.startAt = now;
        tc.travel = 0;
        tc.maxCount = 0;
    }
    tc.maxCount = std::max(tc.maxCount, n);

    // двигаем только если набор пальцев не изменился (иначе будет скачок)
    if (n == tc.prevCount && down[0] == tc.prevDown[0] && down[1] == tc.prevDown[1]) {
        if (n == 1) {
            int i = down[0] ? 0 : 1;
            float dx = x[i] - tc.px[i], dy = y[i] - tc.py[i];
            tc.travel += std::fabs(dx) + std::fabs(dy);
            // ширина тачпада ~ 1920 единиц, высота ~ 940: полный проход = 960 * чувствительность пикселей
            tc.accX += dx * 960.0f * g.s.touchSens;
            tc.accY += dy * 960.0f * g.s.touchSens;
            int mx = (int)tc.accX, my = (int)tc.accY;
            if (mx || my) {
                sendMouse(MOUSEEVENTF_MOVE, mx, my);
                tc.accX -= mx;
                tc.accY -= my;
            }
        } else if (n == 2) {
            float dy0 = y[0] - tc.py[0], dy1 = y[1] - tc.py[1];
            float dy = (dy0 + dy1) * 0.5f;
            tc.travel += std::fabs(dy0) * 0.5f + std::fabs(dy1) * 0.5f;
            if (g.s.touchScroll) {
                float k = g.s.touchScrollInvert ? -1.0f : 1.0f;
                tc.accScroll += dy * k * 2400.0f * g.s.touchScrollSpeed; // единиц колеса (120 = один «щелчок»)
                int w = (int)(tc.accScroll / 20.0f) * 20;
                if (w) {
                    sendMouse(MOUSEEVENTF_WHEEL, 0, 0, (DWORD)(LONG)w);
                    tc.accScroll -= w;
                }
            }
        }
    }
    for (int f = 0; f < 2; ++f) { tc.prevDown[f] = down[f]; tc.px[f] = x[f]; tc.py[f] = y[f]; }
    tc.prevCount = n;
}

// ---------------------------------------------------------------------
//  Горячие клавиши (глобальные: клавиатура опрашивается напрямую, поэтому работают поверх игр)
// ---------------------------------------------------------------------

enum { HK_CTRL = 1, HK_ALT = 2, HK_SHIFT = 4, HK_WIN = 8 };

static bool keyDown(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

static int currentMods() {
    return (keyDown(VK_CONTROL) ? HK_CTRL : 0) | (keyDown(VK_MENU) ? HK_ALT : 0) | (keyDown(VK_SHIFT) ? HK_SHIFT : 0) |
           ((keyDown(VK_LWIN) || keyDown(VK_RWIN)) ? HK_WIN : 0);
}

static bool comboDown(int mods, int vk) { return vk && currentMods() == mods && keyDown(vk); }

static std::string hkName(int mods, int vk) {
    std::string r;
    if (mods & HK_CTRL) r += "Ctrl + ";
    if (mods & HK_ALT) r += "Alt + ";
    if (mods & HK_SHIFT) r += "Shift + ";
    if (mods & HK_WIN) r += "Win + ";
    if (!vk) return r.empty() ? "не задано" : r;
    LONG lp = (LONG)(MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC) << 16);
    if ((vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE) lp |= (1 << 24);  // расширенные клавиши
    wchar_t name[64] = {};
    if (GetKeyNameTextW(lp, name, 64) > 0) {
        char u8[160] = {};
        WideCharToMultiByte(CP_UTF8, 0, name, -1, u8, (int)sizeof u8, nullptr, nullptr);
        r += u8;
    } else {
        char tmp[16];
        std::snprintf(tmp, sizeof tmp, "0x%02X", vk);
        r += tmp;
    }
    return r;
}

static void beepAsync(int freq) {
    if (!g.s.hkSound) return;
    g_worker.post("Звуковое уведомление", [freq] { Beep(static_cast<DWORD>(freq), 90); });
}

static void setPaused(int i, bool p, bool announce = true) {
    Slot& sl = g.slot[i];
    if (sl.paused == p) return;
    sl.paused = p;
    sl.sentNeutral = false;  // нейтральное состояние уйдёт сразу
    if (p)
        if (Dev* d = devOf(i)) SDL_GameControllerRumble(d->gc, 0, 0, 0);
    if (announce) {
        logf(p ? "Геймпад %d отключён (пауза)" : "Геймпад %d снова включён", i + 1);
        beepAsync(p ? 440 : 880);
    }
}

// все работающие геймпады на паузе
static bool pausedAllNow() {
    bool any = false;
    for (auto& sl : g.slot)
        if (sl.emu.running) {
            any = true;
            if (!sl.paused) return false;
        }
    return any;
}

static void setPausedAll(bool p) {
    for (int i = 0; i < 2; ++i)
        if (g.slot[i].emu.running) setPaused(i, p, false);
    logf(p ? "Геймпады отключены (пауза)" : "Геймпады снова включены");
    beepAsync(p ? 440 : 880);
}

static void pollHotkeys() {
    static bool prevPause = false, prevEmu = false;
    static Uint64 nextPoll = 0;
    const Uint64 now = SDL_GetTicks64();
    if (now < nextPoll) return;
    nextPoll = now + 8;
    const bool dp = g.s.hkEnabled && comboDown(g.s.hkPauseMods, g.s.hkPauseVk);
    const bool de = g.s.hkEnabled && comboDown(g.s.hkEmuMods, g.s.hkEmuVk);
    if (g.hkRec < 0) {  // во время записи нового сочетания команды не выполняем
        if (dp && !prevPause && emuRunning()) setPausedAll(!pausedAllNow());
        if (de && !prevEmu) {
            if (emuRunning()) stopEmu();
            else startEmu();
            beepAsync(emuRunning() ? 880 : 440);
        }
    }
    prevPause = dp;
    prevEmu = de;
}

// Запись нового сочетания: ждём не-модификатор при зажатых модификаторах
static void hkCaptureStep() {
    if (g.hkRec < 0) return;
    if (keyDown(VK_ESCAPE)) {
        g.hkRec = -1;
        g.hkNeedMod = false;
        return;
    }
    const int mods = currentMods();
    for (int vk = 0x08; vk <= 0xFE; ++vk) {
        if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN || vk == VK_ESCAPE ||
            (vk >= 0xA0 && vk <= 0xA5) || vk == VK_CAPITAL || vk == VK_NUMLOCK || vk == VK_SCROLL)
            continue;
        if (!keyDown(vk)) continue;
        if (!mods) {  // без модификатора клавиша срабатывала бы при обычной игре и наборе текста
            g.hkNeedMod = true;
            continue;
        }
        if (g.hkRec == 0) { g.s.hkPauseMods = mods; g.s.hkPauseVk = vk; }
        else { g.s.hkEmuMods = mods; g.s.hkEmuVk = vk; }
        g.hkRec = -1;
        g.hkNeedMod = false;
        markDirty();
        return;
    }
}

// ---------------------------------------------------------------------
//  Режим низкой задержки
// ---------------------------------------------------------------------

#ifndef PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION
#define PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION 0x4
#endif
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x2
#endif

static HANDLE g_timer = nullptr;

static void applyPerformance(bool on) {
    SetPriorityClass(GetCurrentProcess(), on ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
    SetThreadPriority(GetCurrentThread(), on ? THREAD_PRIORITY_HIGHEST : THREAD_PRIORITY_NORMAL);
    // Windows 10/11 урезает частоту таймеров у окон в фоне и свёрнутых — геймпад начинает «подлагивать».
    PROCESS_POWER_THROTTLING_STATE ps{};
    ps.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    if (on) {
        ps.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
        ps.StateMask = 0;  // 0 при включённом бите управления = «отключить троттлинг»
    }
    SetProcessInformation(GetCurrentProcess(), (PROCESS_INFORMATION_CLASS)4 /* ProcessPowerThrottling */, &ps, sizeof ps);
}

// Пауза между опросами по выбранной частоте. Точное время следующего опроса считается по счётчику QPC,
// поэтому частота не «плывёт»; длинную часть ожидания отдаём таймеру, последние доли мс — короткий spin.
static LONGLONG loopSleep(){
 static LARGE_INTEGER frequency=[] {LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return f;}();
 LARGE_INTEGER now{};QueryPerformanceCounter(&now);
 const auto plan=g_pollScheduler.schedule(now.QuadPart,frequency.QuadPart,g.s.pollHz);
 if(!plan.limited){YieldProcessor();QueryPerformanceCounter(&now);return now.QuadPart;}
 if(plan.waitMicroseconds>0.0){
  if(g_timer){
   const double timerWaitUs=plan.waitMicroseconds-pad2::timing::PollScheduler::spinWindowMicroseconds;
   if(timerWaitUs>40.0){LARGE_INTEGER due{};due.QuadPart=-(LONGLONG)(timerWaitUs*10.0);if(SetWaitableTimer(g_timer,&due,0,nullptr,nullptr,FALSE))WaitForSingleObject(g_timer,100);else{SDL_Delay((Uint32)(std::max)(1.0,plan.waitMicroseconds/1000.0));QueryPerformanceCounter(&now);return now.QuadPart;}}
   for(;;){QueryPerformanceCounter(&now);if(now.QuadPart>=plan.deadlineTicks)break;YieldProcessor();}
  }else{SDL_Delay((Uint32)(std::max)(1.0,plan.waitMicroseconds/1000.0));QueryPerformanceCounter(&now);}
 }
 return now.QuadPart;
}

// ---- физическое отключение геймпада по Bluetooth (как «Отключить контроллер» в DS4Windows)
#ifndef IOCTL_BTH_DISCONNECT_DEVICE
#define IOCTL_BTH_DISCONNECT_DEVICE 0x41000C
#endif

static bool parseBtAddr(const std::string& str, ULONGLONG& out) {
    ULONGLONG v = 0;
    int n = 0;
    for (char c : str) {
        int h = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
        if (h < 0) continue;  // разделители «-» и «:»
        v = (v << 4) | (ULONGLONG)h;
        ++n;
    }
    if (n != 12) return false;
    out = v;
    return true;
}

static bool btDisconnect(ULONGLONG addr, std::string& err) {
    BLUETOOTH_FIND_RADIO_PARAMS prm{};
    prm.dwSize = sizeof prm;
    HANDLE radio = nullptr;
    HBLUETOOTH_RADIO_FIND f = BluetoothFindFirstRadio(&prm, &radio);
    if (!f) {
        err = "Bluetooth-адаптер не найден";        return false;
    }
    bool ok = false;
    do {
        DWORD ret = 0;
        if (DeviceIoControl(radio, IOCTL_BTH_DISCONNECT_DEVICE, &addr, sizeof addr, nullptr, 0, &ret, nullptr)) ok = true;
        CloseHandle(radio);
    } while (!ok && BluetoothFindNextRadio(f, &radio));
    BluetoothFindRadioClose(f);
    if (!ok) err = "геймпад не подключён по Bluetooth (при подключении по USB его можно только отсоединить кабель)";
    return ok;
}

static void disconnectPad(const Dev& d) {
    ULONGLONG addr = 0;
    if (!parseBtAddr(d.serial, addr)) {
        logf("Отключение: не удалось определить Bluetooth-адрес геймпада");
        return;
    }
    logf("Отключаю геймпад «%s»…", d.name.c_str());
    beepAsync(500);
    g_worker.post("Отключение геймпада", [addr] {
        std::string err;
        if (btDisconnect(addr, err)) logAsync("Геймпад отключён. Чтобы подключить снова, нажмите на нём кнопку PS.");
        else logAsync("Отключение не удалось: %s", err.c_str());
    });
}

static int bitCount(int v) {
    int c = 0;
    for (; v; v >>= 1) c += v & 1;
    return c;
}

// комбинация на самом геймпаде: запись новой и отслеживание удержания
static void padOffStep(const PadState& state,const Dev& d,int idx){
    int cur=0;
    for(const auto& b:kBtn)if(state.raw[b.btn])cur|=1<<(int)b.btn;
    static Uint64 sinceArr[2] = {0, 0};
    static bool firedArr[2] = {false, false};
    Uint64& since = sinceArr[idx];
    bool& fired = firedArr[idx];
    if (g.padRec) {
        if (idx != g.view) return;  // комбинацию записываем на том геймпаде, который выбран в интерфейсе
        if (bitCount(cur) > bitCount(g.padRecPeak)) g.padRecPeak = cur;
        if (cur == 0 && g.padRecPeak) {  // всё отпустили — запоминаем самую большую нажатую комбинацию
            g.s.padOffMask = g.padRecPeak;
            g.padRec = false;
            g.padRecPeak = 0;
            markDirty();
        }
        since = 0;
        fired = false;
        return;
    }
    const int mask = g.s.padOffMask;
    if (!g.s.padOffEnable || mask == 0 || (cur & mask) != mask) {
        since = 0;
        fired = false;
        return;
    }
    const Uint64 now = SDL_GetTicks64();
    if (!since) since = now;
    if (!fired && now - since >= (Uint64)g.s.padOffHoldMs) {
        fired = true;
        disconnectPad(d);
    }
}

// обработка одного игрока: чтение геймпада -> отправка в его виртуальный геймпад
static void slotTick(int i) {
    Slot& sl = g.slot[i];
    Dev* d = devOf(i);
    if(d){
        sl.st=readPad(d->gc,g.s,!sl.paused); // одна выборка кнопок используется эмуляцией и shortcut-ом
        padOffStep(sl.st,*d,i);
        const Uint64 batteryNow=SDL_GetTicks64();
        if (batteryNow - d->batteryAt >= 1000) {
            d->battery = SDL_JoystickCurrentPowerLevel(SDL_GameControllerGetJoystick(d->gc));
            d->batteryAt = batteryNow;
        }
    }
    if (!d || sl.paused) {     // нет геймпада или «отключён» горячей клавишей: Steam получает нейтральное состояние
        if (tc.clickHeld && g_tcOwner == i) { sendMouse(MOUSEEVENTF_LEFTUP); tc.clickHeld = false; }
        if (!sl.sentNeutral) {
            sl.st = PadState{};
            sl.emu.send(sl.st);
            sl.sentNeutral = true;
        }
        return;
    }
    sl.sentNeutral = false;
    sl.emu.send(sl.st);
    updateLed(*d, sl);
    updateTouchpad(*d, i);

    // вибрация из игры -> реальный геймпад этого игрока
    static int lastL[2] = {0, 0}, lastS[2] = {0, 0};
    static Uint64 lastSent[2] = {0, 0};
    int l = sl.emu.fx.rumbleL.load(), sm = sl.emu.fx.rumbleS.load();
    Uint64 now = SDL_GetTicks64();
    if (l != lastL[i] || sm != lastS[i] || ((l || sm) && now - lastSent[i] > 150)) {
        SDL_GameControllerRumble(d->gc, (Uint16)(l * 257), (Uint16)(sm * 257), 300);
        lastL[i] = l;
        lastS[i] = sm;
        lastSent[i] = now;
    }
}

// один цикл обработки: все игроки
static void tick() {
    pollHotkeys();
    slotTick(0);
    if (slotCount() > 1 || g.slot[1].emu.running) slotTick(1);
}

// =====================================================================
//  Интерфейс
// =====================================================================

struct PageInfo {
    const char* title;
    const char* sub;
    int icon;
};
static const PageInfo kPages[10] = {
    {"Геймпад", "Нажимайте кнопки — они подсветятся на схеме. Клик по кнопке на схеме меняет её назначение.", 0},
    {"Кнопки", "Какая кнопка настоящего геймпада что отправляет в Steam.", 1},
    {"Стики и триггеры", "Мёртвые зоны, инверсия осей и порог триггеров.", 2},
    {"Световая панель", "Цвет и режим подсветки DualShock 4 / DualSense.", 3},
    {"Тачпад", "Управление курсором мыши с помощью тачпада геймпада.", 4},
    {"Профили", "Наборы настроек для разных игр.", 5},
    {"Управление", "Горячие клавиши, пауза и снижение задержки ввода.", 8},
    {"Система", "Необходимые компоненты и скрытие настоящего геймпада от Steam.", 6},
    {"Журнал", "Что происходило в программе.", 7},
    {"Обновление", "Проверка версии и установка обновлений portable-версии.", 9},
};

struct UiState {
    int page = 0;
    float pageAnim = 1.0f;
    ui::NavAnim nav;
    ui::PadViewState pad;
    ui::PadViewState pad2;
    float segAnim = 0.0f;
    float viewAnim = 0.0f;
    int remapBtn = -1;
    int pendingMode = -1;
    bool autoPageDone = false;
    bool updateAutoCheckStarted = false;
    ImFont* fontTitle = nullptr;
    ImFont* fontSmall = nullptr;
};
static UiState U;

static float S(float v) { return v * g.scale; }
static ImVec4 V(ImU32 c) { return ui::toVec4(c); }

static void switchPage(int p) {
    if (p == U.page) return;
    g.hkRec = -1;
    g.padRec = false;
    g.hkNeedMod = false;
    U.page = p;
    U.pageAnim = 0.0f;
}

// латиница + кириллица + общая пунктуация (тире, многоточие, кавычки) + стрелки
static const ImWchar kGlyphRanges[] = {0x0020, 0x00FF, 0x0400, 0x052F, 0x2010, 0x2027, 0x2030, 0x205E, 0x2190, 0x2193, 0};

static void applyTheme(float scale) {
    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    ImVec4* c = st.Colors;
    c[ImGuiCol_Text] = V(ui::col::text);
    c[ImGuiCol_TextDisabled] = V(ui::col::muted);
    c[ImGuiCol_WindowBg] = V(ui::col::bg);
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = V(ui::col::panelHi);
    c[ImGuiCol_Border] = V(ui::col::line);
    c[ImGuiCol_FrameBg] = V(ui::col::part);
    c[ImGuiCol_FrameBgHovered] = V(ui::col::panelHi);
    c[ImGuiCol_FrameBgActive] = V(ui::col::panelHi);
    c[ImGuiCol_Button] = V(ui::col::panelHi);
    c[ImGuiCol_ButtonHovered] = V(ui::alpha(ui::col::accent, 0.45f));
    c[ImGuiCol_ButtonActive] = V(ui::col::accent);
    c[ImGuiCol_Header] = V(ui::alpha(ui::col::accent, 0.25f));
    c[ImGuiCol_HeaderHovered] = V(ui::alpha(ui::col::accent, 0.40f));
    c[ImGuiCol_HeaderActive] = V(ui::alpha(ui::col::accent, 0.55f));
    c[ImGuiCol_SliderGrab] = V(ui::col::accent);
    c[ImGuiCol_SliderGrabActive] = V(ui::mix(ui::col::accent, IM_COL32(255, 255, 255, 255), 0.3f));
    c[ImGuiCol_CheckMark] = V(ui::col::accent);
    c[ImGuiCol_NavCursor] = V(ui::alpha(ui::col::accent, 0.9f));
    c[ImGuiCol_Separator] = V(ui::col::line);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = V(ui::col::line);
    c[ImGuiCol_ScrollbarGrabHovered] = V(ui::col::muted);
    c[ImGuiCol_PlotHistogram] = V(ui::col::accent);
    c[ImGuiCol_TableHeaderBg] = V(ui::col::panelHi);
    c[ImGuiCol_TableBorderStrong] = V(ui::col::line);
    c[ImGuiCol_TableBorderLight] = V(ui::alpha(ui::col::line, 0.5f));
    c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt] = V(ui::alpha(ui::col::panel, 0.5f));
    st.WindowRounding = 0.0f;
    st.ChildRounding = 12.0f;
    st.FrameRounding = 5.0f;
    st.GrabRounding = 8.0f;
    st.PopupRounding = 10.0f;
    st.ScrollbarRounding = 8.0f;
    st.WindowBorderSize = 0.0f;
    st.PopupBorderSize = 1.0f;
    st.FrameBorderSize = 1.0f;
    st.FramePadding = ImVec2(12, 7);
    st.ItemSpacing = ImVec2(12, 10);
    st.ScrollbarSize = 8.0f;
    st.ScaleAllSizes(scale);
}

// ---- единый стиль чекбоксов

static bool styledCheckbox(const char* label, bool* value) {
    const ImVec4 background = V(*value ? ui::col::accent : ui::col::part);
    const ImVec4 hovered = V(*value ? ui::mix(ui::col::accent, ui::col::text, 0.12f) : ui::col::panelHi);
    const ImVec4 active = V(*value ? ui::mix(ui::col::accent, ui::col::text, 0.2f) : ui::col::panelHi);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, background);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, hovered);
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, active);
    ImGui::PushStyleColor(ImGuiCol_CheckMark, V(IM_COL32(10, 20, 40, 255)));
    const bool changed = ImGui::Checkbox(label, value);
    ImGui::PopStyleColor(4);
    return changed;
}

// ---- карточки и мелкие элементы

static void cardBegin(const char* id) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, V(ui::col::panel));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, S(12));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(20), S(16)));
    ImGui::BeginChild(id, ImVec2(0, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}
static void cardEnd() {
    ImGui::EndChild();
    ImGui::Dummy(ImVec2(1, S(4)));
}

static void sectionTitle(const char* t) {
    ImGui::TextColored(V(ui::col::muted), "%s", t);
    ImGui::Dummy(ImVec2(1, S(2)));
}

static void chip(const char* text, ImU32 bg, ImU32 fg, bool sameLineIfFits, float rightEdge) {
    ImVec2 ts = ImGui::CalcTextSize(text);
    ImVec2 sz(ts.x + S(24), S(30));
    if (sameLineIfFits) {
        float nx = ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + sz.x;
        if (nx < rightEdge) ImGui::SameLine();
    }
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(sz);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), bg, sz.y * 0.5f);
    dl->AddText(ImVec2(p.x + S(12), p.y + (sz.y - ts.y) * 0.5f), fg, text);
}

static void statusDot(ImU32 c) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = ImGui::GetTextLineHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddCircleFilled(ImVec2(p.x + S(7), p.y + h * 0.5f), S(8), ui::alpha(c, 0.22f), 20);
    dl->AddCircleFilled(ImVec2(p.x + S(7), p.y + h * 0.5f), S(4.5f), c, 16);
    ImGui::Dummy(ImVec2(S(20), h));
    ImGui::SameLine(0, S(6));
}

// ---------------------------------------------------------------- стик с точками «вход / выход»

static void stickPanel(float rawX, float rawY, float outX, float outY, float dz, float size) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(size, size));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 c(p.x + size * 0.5f, p.y + size * 0.5f);
    float r = size * 0.5f - 2.0f;
    dl->AddCircleFilled(c, r, ui::col::part, 56);
    dl->AddCircle(c, r, ui::col::partEdge, 56, S(2));
    dl->AddLine(ImVec2(c.x - r, c.y), ImVec2(c.x + r, c.y), ui::alpha(ui::col::line, 0.8f));
    dl->AddLine(ImVec2(c.x, c.y - r), ImVec2(c.x, c.y + r), ui::alpha(ui::col::line, 0.8f));
    if (dz > 0.0f) {
        dl->AddCircleFilled(c, r * dz, ui::alpha(ui::col::warn, 0.12f), 40);
        dl->AddCircle(c, r * dz, ui::alpha(ui::col::warn, 0.85f), 40, S(1.5f));
    }
    dl->AddCircleFilled(ImVec2(c.x + rawX * r, c.y + rawY * r), S(5), ui::alpha(ui::col::muted, 0.8f), 16);
    dl->AddLine(c, ImVec2(c.x + outX * r, c.y + outY * r), ui::alpha(ui::col::accent, 0.6f), S(2));
    dl->AddCircleFilled(ImVec2(c.x + outX * r, c.y + outY * r), S(9), ui::col::accent, 24);
}

static void triggerBar(const char* label, float v) {
    ImGui::TextColored(V(ui::col::muted), "%s", label);
    char t[16];
    std::snprintf(t, sizeof t, "%d%%", (int)std::lround(v * 100.0f));
    ImGui::ProgressBar(v, ImVec2(S(220), S(20)), t);
}

static void axisIndicator(const char* label, float value) {
    ImGui::Text("%s %+.2f", label, value);
    ImGui::SameLine(0, S(6));
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = S(52), h = S(7), center = p.x + w * 0.5f;
    ImGui::Dummy(ImVec2(w, h));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a(p.x, p.y), b(p.x + w, p.y + h);
    dl->AddRectFilled(a, b, ui::col::part, h * 0.5f);
    const float extent = std::fabs(value) * w * 0.5f;
    if (extent > 0.5f) {
        const ImVec2 fillA(value >= 0.0f ? center : center - extent, p.y);
        const ImVec2 fillB(value >= 0.0f ? center + extent : center, p.y + h);
        dl->AddRectFilled(fillA, fillB, ui::col::accent, h * 0.5f);
    }
    dl->AddLine(ImVec2(center, p.y - S(1)), ImVec2(center, p.y + h + S(1)), ui::col::muted, S(1));
}

// ---------------------------------------------------------------- страницы

static void refreshControllerList() {
    SDL_GameControllerUpdate();
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i)) addDevice(i);
    assignSlots();
}

static void drawNoControllerCard(ImVec2 center, float width) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cardW = std::min(width, S(620));
    const float cardH = S(76);
    const ImVec2 a(center.x - cardW * 0.5f, center.y - cardH * 0.5f);
    const ImVec2 b(center.x + cardW * 0.5f, center.y + cardH * 0.5f);
    dl->AddRectFilled(a, b, ui::col::panel, S(12));
    dl->AddRect(a, b, ui::col::line, S(12), 0, S(1));
    const float textLeft = a.x + S(18);
    dl->AddText(ImGui::GetFont(), S(17), ImVec2(textLeft, a.y + S(12)), ui::col::text, "Геймпад не подключён");
    dl->AddText(ImGui::GetFont(), S(13), ImVec2(textLeft, a.y + S(40)), ui::col::muted,
                "Подключите по USB или Bluetooth. Проверьте драйвер ViGEmBus.");

    const ImVec2 saved = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(b.x - S(164), center.y - S(16)));
    ImGui::PushID("refresh_controller_list");
    if (ImGui::Button("Обновить список", ImVec2(S(146), S(32)))) refreshControllerList();
    ImGui::PopID();
    ImGui::SetCursorScreenPos(saved);
}

static void pageHomeTwoControllers() {
    const bool ps = g.s.mode == 1;
    const bool inactiveHide = g.s.padHideInactive && !g.winFocused;

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(V(ui::col::muted), "Отображение геймпадов");
    static const char* names[3] = {"Схема", "Простой", "Выкл"};
    for (int i = 0; i < 3; ++i) {
        ImGui::SameLine();
        const bool act = g.s.padView == i;
        if (act) {
            ImGui::PushStyleColor(ImGuiCol_Button, V(ui::alpha(ui::col::accent, 0.85f)));
            ImGui::PushStyleColor(ImGuiCol_Text, V(IM_COL32(10, 16, 30, 255)));
        }
        if (ImGui::Button(names[i])) { g.s.padView = i; markDirty(); }
        if (act) ImGui::PopStyleColor(2);
    }
    ImGui::SameLine(0, S(18));
    if (styledCheckbox("Скрывать, когда окно не активно", &g.s.padHideInactive)) markDirty();
    ImGui::Dummy(ImVec2(1, S(8)));

    if (g.s.padView == 2 || inactiveHide) {
        ImGui::Dummy(ImVec2(1, S(48)));
        ImGui::TextColored(V(ui::col::muted), g.s.padView == 2
            ? "Визуализация геймпадов выключена."
            : "Окно не активно — визуализация скрыта.");
        return;
    }

    const float gap = S(14);
    const float availW = ImGui::GetContentRegionAvail().x;
    const bool sideBySide = availW >= S(680);
    const float cardW = sideBySide ? (availW - gap) * 0.5f : availW;
    const float padW = std::min(cardW - S(24), S(430));
    const float cardH = (g.s.padView == 0 ? padW * 0.60f : S(150)) + S(194);

    int clickedButton = -1;
    int hoveredButton = -1;
    for (int player = 0; player < 2; ++player) {
        if (player == 1 && sideBySide) ImGui::SameLine(0, gap);
        ImGui::PushID(player);
        ImGui::BeginChild("dual_controller_card", ImVec2(cardW, cardH), ImGuiChildFlags_Borders);
        Dev* d = devOf(player);
        Slot& sl = g.slot[player];
        const PadState& st = sl.st;

        ImGui::TextColored(V(ui::col::accent), "ИГРОК %d", player + 1);
        ImGui::SameLine();
        statusDot(d ? (sl.paused ? ui::col::warn : ui::col::good) : ui::col::muted);
        ImGui::SameLine();
        ImGui::TextColored(V(d ? ui::col::text : ui::col::muted), "%s",
            d ? (sl.paused ? "На паузе" : (sl.emu.running ? "Подключён · эмуляция активна" : "Подключён"))
              : "Не назначен");
        if (d) {
            ImGui::TextDisabled("%s", d->name.c_str());
            const char* batteryText = "Заряд: нет данных";
            ImU32 batteryColor = ui::col::muted;
            switch (d->battery) {
                case SDL_JOYSTICK_POWER_EMPTY: batteryText = "Заряд: разряжен"; batteryColor = ui::col::bad; break;
                case SDL_JOYSTICK_POWER_LOW: batteryText = "Заряд: низкий"; batteryColor = ui::col::warn; break;
                case SDL_JOYSTICK_POWER_MEDIUM: batteryText = "Заряд: средний"; batteryColor = ui::col::warn; break;
                case SDL_JOYSTICK_POWER_FULL: batteryText = "Заряд: высокий"; batteryColor = ui::col::good; break;
                case SDL_JOYSTICK_POWER_WIRED: batteryText = "Проводное питание"; batteryColor = ui::col::good; break;
                default: break;
            }
            ImGui::SameLine();
            ImGui::TextColored(V(batteryColor), "%s", batteryText);
        } else {
            ImGui::TextColored(V(ui::col::muted), "Назначьте отдельное устройство в списке сверху.");
        }

        if (g.s.padView == 0) {
            ui::PadViewIn in;
            for (int b = 0; b < ui::PB_COUNT; ++b) {
                in.down[b] = st.raw[b];
                in.sendAs[b] = g.s.map[b];
            }
            in.lx = st.lx; in.ly = st.ly; in.rx = st.rx; in.ry = st.ry;
            in.lt = st.lt; in.rt = st.rt;
            in.ps = ps;
            in.connected = d != nullptr;
            in.hasLed = d && d->hasLed;
            in.led = IM_COL32(sl.curLed[0], sl.curLed[1], sl.curLed[2], 255);
            for (int f = 0; f < 2; ++f) {
                in.tpDown[f] = d && sl.tpDown[f];
                in.tpX[f] = d ? sl.tpX[f] : 0.0f;
                in.tpY[f] = d ? sl.tpY[f] : 0.0f;
            }
            in.caption = d ? d->name.c_str() : "";
            in.scale = g.scale;
            in.interactive = d != nullptr;
            ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), (cardW - padW) * 0.5f));
            ui::PadViewOut out = ui::drawGamepad(player == 0 ? "player_one_pad" : "player_two_pad",
                                                  player == 0 ? U.pad : U.pad2, in, padW);
            if (out.clicked >= 0) clickedButton = out.clicked;
            if (out.hovered >= 0) hoveredButton = out.hovered;
        } else {
            if (d) {
                const float stickSize = std::min(S(112), (cardW - S(90)) * 0.25f);
                ImGui::TextColored(V(ui::col::muted), "Стики");
                stickPanel(st.plx, st.ply, st.lx, st.ly, g.s.dz[0], stickSize);
                ImGui::SameLine();
                stickPanel(st.prx, st.pry, st.rx, st.ry, g.s.dz[1], stickSize);
                ImGui::SameLine();
                ImGui::BeginGroup();
                triggerBar(ps ? "L2" : "LT", st.lt);
                triggerBar(ps ? "R2" : "RT", st.rt);
                ImGui::EndGroup();
            } else {
                ImGui::Dummy(ImVec2(1, S(34)));
                ImGui::TextColored(V(ui::col::muted), "Ожидает подключения устройства");
            }
        }

        if (d) {
            ImGui::TextColored(V(ui::col::muted), "Нажато сейчас");
            bool any = false;
            const float edge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
            for (int i = 0; i < kBtnCount; ++i) {
                const int b = kBtn[i].btn;
                if (!st.raw[b]) continue;
                char label[96];
                const char* physicalName = ps ? kBtn[i].ps : kBtn[i].xbox;
                if (g.s.map[b] != b) std::snprintf(label, sizeof label, "%s → %s", physicalName, btnName(g.s.map[b], ps));
                else std::snprintf(label, sizeof label, "%s", physicalName);
                chip(label, g.s.map[b] != b ? ui::alpha(ui::col::warn, 0.9f) : ui::col::accent,
                     IM_COL32(10, 16, 30, 255), any, edge);
                any = true;
            }
            if (!any) ImGui::TextDisabled("Нет нажатых кнопок");
        }
        ImGui::Dummy(ImVec2(1, S(4)));
        ImGui::BeginDisabled(!d);
        if (ImGui::SmallButton("Проверить вибрацию") && d)
            SDL_GameControllerRumble(d->gc, 0xFFFF, 0xFFFF, 400);
        ImGui::SameLine();
        ImGui::BeginDisabled(!d || !sl.emu.running);
        if (ImGui::SmallButton(sl.paused ? "Включить" : "Пауза"))
            setPaused(player, !sl.paused);
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        ImGui::EndChild();
        ImGui::PopID();
    }

    if (hoveredButton >= 0 && hoveredButton < kBtnCount + 8) {
        const char* phys = nullptr;
        for (auto& k : kBtn) if (k.btn == hoveredButton) phys = k.xbox;
        if (phys) ImGui::SetTooltip("Кнопка «%s» — нажмите на схеме, чтобы изменить назначение.", phys);
    }
    if (clickedButton >= 0) {
        bool known = false;
        for (auto& k : kBtn) if (k.btn == clickedButton) known = true;
        if (known) { U.remapBtn = clickedButton; ImGui::OpenPopup("dual_remap_popup"); }
    }
    if (ImGui::BeginPopup("dual_remap_popup")) {
        const char* phys = "?";
        for (auto& k : kBtn) if (k.btn == U.remapBtn) phys = k.xbox;
        ImGui::TextColored(V(ui::col::muted), "Кнопка «%s» отправляет в Steam:", phys);
        ImGui::Separator();
        for (int j = 0; j < kBtnCount; ++j) {
            if (!kBtn[j].output) continue;
            const bool selected = g.s.map[U.remapBtn] == kBtn[j].btn;
            if (ImGui::Selectable(btnName(kBtn[j].btn, ps), selected)) {
                g.s.map[U.remapBtn] = kBtn[j].btn;
                markDirty();
            }
        }
        ImGui::Separator();
        if (ImGui::Selectable("Сбросить к исходной")) {
            g.s.map[U.remapBtn] = U.remapBtn;
            markDirty();
        }
        ImGui::EndPopup();
    }
}

static void pageHome() {
    if (slotCount() > 1) { pageHomeTwoControllers(); return; }
    Dev* ad = activeDev();
    const bool ps = g.s.mode == 1;
    ui::PadViewIn in;
    for (int b = 0; b < ui::PB_COUNT; ++b) {
        in.down[b] = vs().st.raw[b];
        in.sendAs[b] = g.s.map[b];
    }
    in.lx = vs().st.lx; in.ly = vs().st.ly; in.rx = vs().st.rx; in.ry = vs().st.ry;
    in.lt = vs().st.lt; in.rt = vs().st.rt;
    in.ps = ps;
    in.connected = ad != nullptr;
    in.hasLed = ad && ad->hasLed;
    in.led = IM_COL32(vs().curLed[0], vs().curLed[1], vs().curLed[2], 255);
    for (int f = 0; f < 2; ++f) { in.tpDown[f] = vs().tpDown[f]; in.tpX[f] = vs().tpX[f]; in.tpY[f] = vs().tpY[f]; }
    in.caption = ad ? ad->name.c_str() : "";
    in.scale = g.scale;

    // SDL2 сообщает категорию заряда, но не универсальный точный процент.
    // Не рисуем фиктивные проценты, если контроллер не отдаёт точные данные.
    if (ad) {
        const char* batteryText = "данные недоступны";
        ImU32 batteryColor = ui::col::muted;
        switch (ad->battery) {
            case SDL_JOYSTICK_POWER_EMPTY: batteryText = "разряжен"; batteryColor = ui::col::bad; break;
            case SDL_JOYSTICK_POWER_LOW: batteryText = "низкий"; batteryColor = ui::col::warn; break;
            case SDL_JOYSTICK_POWER_MEDIUM: batteryText = "средний"; batteryColor = ui::col::warn; break;
            case SDL_JOYSTICK_POWER_FULL: batteryText = "высокий"; batteryColor = ui::col::good; break;
            case SDL_JOYSTICK_POWER_WIRED: batteryText = "проводное питание"; batteryColor = ui::col::good; break;
            default: break;
        }
        statusDot(batteryColor);
        ImGui::Text("Заряд: %s", batteryText);
        ImGui::SameLine(0, S(18));
        ImGui::TextColored(V(ui::col::muted), "показан уровень, который сообщает сам контроллер");
        ImGui::Dummy(ImVec2(1, S(3)));
    }

    // ---- как показывать геймпад
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(V(ui::col::muted), "Отображение геймпада");
        static const char* names[3] = {"Схема", "Простой", "Выкл"};
        for (int i = 0; i < 3; ++i) {
            ImGui::SameLine();
            const bool act = g.s.padView == i;
            if (act) {
                ImGui::PushStyleColor(ImGuiCol_Button, V(ui::alpha(ui::col::accent, 0.85f)));
                ImGui::PushStyleColor(ImGuiCol_Text, V(IM_COL32(10, 16, 30, 255)));
            }
            if (ImGui::Button(names[i])) {
                g.s.padView = i;
                markDirty();
            }
            if (ImGui::IsItemHovered()) {
                const char* tips[] = {
                    "Показывать схему геймпада с подсветкой нажатых кнопок.",
                    "Показывать стики, триггеры и список активного ввода.",
                    "Полностью скрыть визуализацию геймпада."
                };
                ImGui::SetTooltip("%s", tips[i]);
            }
            if (act) ImGui::PopStyleColor(2);
        }
        ImGui::SameLine(0, S(20));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(S(5), S(5)));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, V(ui::col::panelHi));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, V(ui::alpha(ui::col::accent, 0.22f)));
        ImGui::PushStyleColor(ImGuiCol_CheckMark, V(ui::col::accent));
        if (styledCheckbox("Скрывать, когда окно не активно", &g.s.padHideInactive)) markDirty();
        ImGui::PopStyleColor(3);
        ImGui::PopStyleVar();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Скрывает визуализацию, пока окно Pad2System не находится на переднем плане.");
        if (slotCount() > 1) {
            ImGui::SameLine(0, S(20));
            ImGui::TextColored(V(ui::col::accent), "Геймпад %d из 2", g.view + 1);
        }
        ImGui::Dummy(ImVec2(1, S(2)));
    }
    const bool inactiveHide = g.s.padHideInactive && !g.winFocused;
    const bool showPad = g.s.padView != 2 && !inactiveHide;

    if (g.s.padView == 1 && !inactiveHide) {
        // простой вид: без схемы — стики, триггеры и список нажатого
        if (!ad) {
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            const ImVec2 avail = ImGui::GetContentRegionAvail();
            ImGui::Dummy(ImVec2(1, S(84)));
            drawNoControllerCard(ImVec2(origin.x + avail.x * 0.5f, origin.y + S(42)), avail.x);
        } else {
            const float sz = S(130), gap = S(24);
            ImVec2 av0 = ImGui::GetContentRegionAvail();
            const float total = sz * 2 + gap * 2 + S(220);
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (av0.x - total) * 0.5f));
            stickPanel(vs().st.plx, vs().st.ply, vs().st.lx, vs().st.ly, g.s.dz[0], sz);
            ImGui::SameLine(0, gap);
            stickPanel(vs().st.prx, vs().st.pry, vs().st.rx, vs().st.ry, g.s.dz[1], sz);
            ImGui::SameLine(0, gap);
            ImGui::BeginGroup();
            triggerBar(ps ? "L2" : "LT", vs().st.lt);
            triggerBar(ps ? "R2" : "RT", vs().st.rt);
            ImGui::EndGroup();
        }
    } else if (!showPad) {
        ImGui::Dummy(ImVec2(1, S(40)));
        ImGui::TextColored(V(ui::col::muted), g.s.padView == 2 ? "Показ геймпада выключен. Включить: кнопки «Вид» выше."
                                                                : "Окно не активно — геймпад скрыт.");
        ImGui::Dummy(ImVec2(1, S(40)));
    }

    if (g.s.padView == 0 && !inactiveHide) {
    ImVec2 av = ImGui::GetContentRegionAvail();
    const float reservedHeight = ad ? S(142) : S(226);
    const float padHeight = std::max(S(180), av.y - reservedHeight);
    float W = std::min(std::min(av.x, S(900)), padHeight / 0.60f);
    W = std::max(S(280), W);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (av.x - W) * 0.5f);
    const ImVec2 padOrigin = ImGui::GetCursorScreenPos();
    in.interactive = ad != nullptr;
    ui::PadViewOut out = ui::drawGamepad("pad", U.pad, in, W);
    if (!ad) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float padH = W * 0.60f;
        dl->AddRectFilled(padOrigin, ImVec2(padOrigin.x + W, padOrigin.y + padH),
                          IM_COL32(5, 8, 14, 132), S(10));
        ImGui::Dummy(ImVec2(W, S(8)));
        const ImVec2 cardPos = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(W, S(76)));
        drawNoControllerCard(ImVec2(cardPos.x + W * 0.5f, cardPos.y + S(38)), W);
    }

    if (out.hovered >= 0 && out.hovered < kBtnCount + 8) {
        int b = out.hovered;
        const char* phys = nullptr;
        for (auto& k : kBtn) if (k.btn == b) phys = k.xbox;
        if (phys) {
            ImGui::BeginTooltip();
            ImGui::Text("Кнопка «%s»", phys);
            if (g.s.map[b] != b) ImGui::TextColored(V(ui::col::warn), "Отправляет: %s (переназначено)", btnName(g.s.map[b], ps));
            else ImGui::TextColored(V(ui::col::muted), "Отправляет: %s", btnName(b, ps));
            ImGui::TextColored(V(ui::col::accent), "Нажмите, чтобы изменить");
            ImGui::EndTooltip();
        }
    }
    if (out.clicked >= 0) {
        bool known = false;
        for (auto& k : kBtn) if (k.btn == out.clicked) known = true;
        if (known) {
            U.remapBtn = out.clicked;
            ImGui::OpenPopup("remap_popup");
        }
    }
    if (ImGui::BeginPopup("remap_popup")) {
        const char* phys = "?";
        for (auto& k : kBtn) if (k.btn == U.remapBtn) phys = k.xbox;
        ImGui::TextColored(V(ui::col::muted), "Кнопка «%s» отправляет в Steam:", phys);
        ImGui::Separator();
        for (int j = 0; j < kBtnCount; ++j) {
            bool sel = g.s.map[U.remapBtn] == kBtn[j].btn;
            if (ImGui::Selectable(btnName(kBtn[j].btn, ps), sel)) {
                g.s.map[U.remapBtn] = kBtn[j].btn;
                markDirty();
            }
        }
        ImGui::Separator();
        if (ImGui::Selectable("Сбросить к исходной")) {
            g.s.map[U.remapBtn] = U.remapBtn;
            markDirty();
        }
        ImGui::EndPopup();
    }
    }  // схема

    // ---- единая панель живого ввода
    if (showPad && ad) {
        ImGui::Dummy(ImVec2(1, S(4)));
        cardBegin("pad_live_input");
        if (ImGui::BeginTable("pad_live_metrics", 2,
                              ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("Кнопки", ImGuiTableColumnFlags_WidthStretch, 1.15f);
            ImGui::TableSetupColumn("Стики и триггеры", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(V(ui::col::muted), "Нажато сейчас");
            bool any = false;
            const float rightEdge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
            for (int i = 0; i < kBtnCount; ++i) {
                const int b = kBtn[i].btn;
                if (!vs().st.raw[b]) continue;
                char label[96];
                const char* physicalName = ps ? kBtn[i].ps : kBtn[i].xbox;
                if (g.s.map[b] != b)
                    std::snprintf(label, sizeof label, "%s → %s", physicalName, btnName(g.s.map[b], ps));
                else
                    std::snprintf(label, sizeof label, "%s", physicalName);
                chip(label, g.s.map[b] != b ? ui::alpha(ui::col::warn, 0.9f) : ui::col::accent,
                     IM_COL32(10, 16, 30, 255), any, rightEdge);
                any = true;
            }
            const bool analogActive = std::fabs(vs().st.lx) > 0.04f || std::fabs(vs().st.ly) > 0.04f ||
                                      std::fabs(vs().st.rx) > 0.04f || std::fabs(vs().st.ry) > 0.04f ||
                                      vs().st.lt > 0.03f || vs().st.rt > 0.03f;
            if (!any && !analogActive)
                ImGui::TextDisabled("Ничего не нажато");

            ImGui::TableSetColumnIndex(1);
            ImGui::TextColored(V(ui::col::muted), "Оси стиков");
            axisIndicator("LX", vs().st.lx);
            ImGui::SameLine(0, S(14));
            axisIndicator("LY", vs().st.ly);
            ImGui::SameLine(0, S(22));
            axisIndicator("RX", vs().st.rx);
            ImGui::SameLine(0, S(14));
            axisIndicator("RY", vs().st.ry);
            ImGui::Dummy(ImVec2(1, S(3)));
            ImGui::TextColored(V(ui::col::muted), "Триггеры");
            ImGui::SameLine(0, S(12));
            const float triggerWidth = std::max(S(76), std::min(S(130), (ImGui::GetContentRegionAvail().x - S(12)) * 0.5f));
            ImGui::ProgressBar(vs().st.lt, ImVec2(triggerWidth, S(12)), ps ? "L2" : "LT");
            ImGui::SameLine(0, S(8));
            ImGui::ProgressBar(vs().st.rt, ImVec2(triggerWidth, S(12)), ps ? "R2" : "RT");
            ImGui::EndTable();
        }
        cardEnd();
    }

    ImGui::Dummy(ImVec2(1, S(4)));
    if (vs().paused)
        ImGui::TextColored(V(ui::col::warn), "Геймпад отключён (пауза). Включить снова: %s",
                           hkName(g.s.hkPauseMods, g.s.hkPauseVk).c_str());
    ImGui::BeginDisabled(!ad);
    if (ImGui::Button("Проверить вибрацию") && ad) SDL_GameControllerRumble(ad->gc, 0xFFFF, 0xFFFF, 400);
    ImGui::EndDisabled();
    if (!ad && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Сначала подключите геймпад");
    ImGui::SameLine();
    ImGui::BeginDisabled(!ad || !vs().emu.running);
    if (ImGui::Button(vs().paused ? "Включить геймпад" : "Отключить геймпад")) setPaused(g.view, !vs().paused);
    ImGui::EndDisabled();
    if (!ad && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Сначала подключите геймпад");
    ImGui::SameLine();
    if (showPad && ad && g.s.padView == 0)
        ImGui::TextColored(V(ui::col::muted), "Оранжевая точка на схеме — кнопка переназначена.");
}

static void pageButtons() {
    const bool ps = g.s.mode == 1;
    if (ImGui::Button("Сбросить всё")) { g.s.resetMap(); markDirty(); }
    ImGui::SameLine();
    ImGui::TextColored(V(ui::col::muted), "Нажатая на геймпаде кнопка подсвечивается в списке.");
    ImGui::Dummy(ImVec2(1, S(4)));

    if (ImGui::BeginTable("map", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn("Кнопка геймпада", 0, 1.0f);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, S(34));
        ImGui::TableSetupColumn("Отправляется как", 0, 1.4f);
        ImGui::TableHeadersRow();
        for (int i = 0; i < kBtnCount; ++i) {
            int b = kBtn[i].btn;
            bool down = vs().st.raw[b];
            ImGui::TableNextRow(0, S(38));
            if (down) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ui::alpha(ui::col::accent, 0.28f));
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::Text("%s", kBtn[i].xbox);
            if (strcmp(kBtn[i].xbox, kBtn[i].ps) != 0) {
                ImGui::SameLine();
                ImGui::TextColored(V(ui::col::muted), "(%s)", kBtn[i].ps);
            }
            ImGui::TableSetColumnIndex(1);
            if (g.s.map[b] != b) ImGui::TextColored(V(ui::col::warn), "→");
            ImGui::TableSetColumnIndex(2);
            ImGui::PushID(i);
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##to", btnName(g.s.map[b], ps))) {
                for (int j = 0; j < kBtnCount; ++j) {
                    if (!kBtn[j].output) continue;
                    if (ImGui::Selectable(btnName(kBtn[j].btn, ps), g.s.map[b] == kBtn[j].btn)) {
                        g.s.map[b] = kBtn[j].btn;
                        markDirty();
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

static void pageSticks() {
    bool ch = false;
    float ss = S(190);
    cardBegin("sticks_live");
    ImGui::BeginGroup();
    ImGui::TextColored(V(ui::col::muted), "Левый стик");
    stickPanel(vs().st.plx, vs().st.ply, vs().st.lx, vs().st.ly, g.s.dz[0], ss);
    ImGui::EndGroup();
    ImGui::SameLine(0, S(34));
    ImGui::BeginGroup();
    ImGui::TextColored(V(ui::col::muted), "Правый стик");
    stickPanel(vs().st.prx, vs().st.pry, vs().st.rx, vs().st.ry, g.s.dz[1], ss);
    ImGui::EndGroup();
    ImGui::SameLine(0, S(34));
    ImGui::BeginGroup();
    triggerBar("Левый триггер", vs().st.lt);
    triggerBar("Правый триггер", vs().st.rt);
    ImGui::TextColored(V(ui::col::muted), "Серая точка — вход, синяя — что получит Steam.");
    ImGui::TextColored(V(ui::col::muted), "Оранжевый круг — мёртвая зона.");
    ImGui::EndGroup();
    cardEnd();

    cardBegin("sticks_set");
    ImGui::PushItemWidth(S(340));
    ch |= ImGui::SliderFloat("Мёртвая зона левого стика", &g.s.dz[0], 0.0f, 0.6f, "%.2f");
    ch |= ImGui::SliderFloat("Мёртвая зона правого стика", &g.s.dz[1], 0.0f, 0.6f, "%.2f");
    ch |= ImGui::SliderFloat("Порог срабатывания триггеров", &g.s.trigger, 0.0f, 0.9f, "%.2f");
    ImGui::PopItemWidth();
    ImGui::Dummy(ImVec2(1, S(2)));
    ImGui::TextColored(V(ui::col::muted), "Инверсия осей");
    ch |= styledCheckbox("Левый X", &g.s.inv[0]); ImGui::SameLine();
    ch |= styledCheckbox("Левый Y", &g.s.inv[1]); ImGui::SameLine();
    ch |= styledCheckbox("Правый X", &g.s.inv[2]); ImGui::SameLine();
    ch |= styledCheckbox("Правый Y", &g.s.inv[3]);
    ch |= styledCheckbox("Поменять левый и правый стики местами", &g.s.swapSticks);
    cardEnd();
    if (ch) markDirty();
}

static void pageLight() {
    Dev* d = activeDev();
    bool ch = false;
    if (!d) ImGui::TextColored(V(ui::col::warn), "Геймпад не выбран.");
    else if (!d->hasLed) {
        ImGui::TextColored(V(ui::col::bad), "У этого геймпада нет управляемой световой панели, либо программа не получила к ней доступ.");
        ImGui::TextColored(V(ui::col::muted), "Закройте DS4Windows — он забирает геймпад себе. pad2steam должен быть в белом списке HidHide (вкладка «Система»).");
    }
    cardBegin("light_card");
    static const char* modes[] = {"Выключена", "Один цвет", "Радуга", "Уровень заряда батареи", "Цвет от игры / Steam"};
    ImGui::SetNextItemWidth(S(320));
    ch |= ImGui::Combo("Режим", &g.s.ledMode, modes, 5);
    if (g.s.ledMode == 1 || g.s.ledMode == 3 || g.s.ledMode == 4) {
        const char* lab = g.s.ledMode == 1 ? "Цвет" : (g.s.ledMode == 3 ? "Цвет, если заряд неизвестен" : "Запасной цвет");
        ch |= ImGui::ColorEdit3(lab, g.s.ledColor, ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_NoInputs);
    }
    if (g.s.ledMode == 2) {
        ImGui::SetNextItemWidth(S(320));
        ch |= ImGui::SliderFloat("Скорость радуги", &g.s.ledSpeed, 0.02f, 1.5f, "%.2f об/с");
    }
    ImGui::SetNextItemWidth(S(320));
    ch |= ImGui::SliderFloat("Яркость", &g.s.ledBright, 0.0f, 1.0f, "%.2f");
    ImGui::Dummy(ImVec2(1, S(4)));
    if (g.s.ledMode == 3) ImGui::TextColored(V(ui::col::muted), "Зелёный — полный, оранжевый — средний, красный — низкий, голубой — идёт зарядка по кабелю.");
    if (g.s.ledMode == 4)
        ImGui::TextColored(V(ui::col::muted), "Цвет присылает Steam через виртуальный DualShock 4. Пока он не пришёл, используется запасной цвет.");
    ImGui::Dummy(ImVec2(1, S(4)));
    ImGui::Text("Сейчас на геймпаде");
    ImGui::SameLine();
    ImGui::ColorButton("##cur", ImVec4(vs().curLed[0] / 255.0f, vs().curLed[1] / 255.0f, vs().curLed[2] / 255.0f, 1.0f),
                       ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker, ImVec2(S(70), S(24)));
    cardEnd();
    if (ch) markDirty();
}

static void pageTouch() {
    Dev* d = activeDev();
    bool ch = false;
    if (!d) ImGui::TextColored(V(ui::col::warn), "Геймпад не выбран.");
    else if (d->touchpads <= 0) ImGui::TextColored(V(ui::col::bad), "У этого геймпада нет тачпада, либо программа не получила к нему доступ.");

    cardBegin("touch_card");
    ch |= styledCheckbox("Тачпад управляет курсором мыши", &g.s.touchMouse);
    ImGui::BeginDisabled(!g.s.touchMouse);
    ImGui::SetNextItemWidth(S(320));
    ch |= ImGui::SliderFloat("Чувствительность курсора", &g.s.touchSens, 0.2f, 4.0f, "%.2f");
    ch |= styledCheckbox("Тап = клик (двумя пальцами — правый клик)", &g.s.touchTap);
    ch |= styledCheckbox("Нажатие на тачпад = левая кнопка мыши (в Steam не передаётся)", &g.s.touchClickMouse);
    ch |= styledCheckbox("Два пальца = прокрутка", &g.s.touchScroll);
    ImGui::SetNextItemWidth(S(320));
    ch |= ImGui::SliderFloat("Скорость прокрутки", &g.s.touchScrollSpeed, 0.2f, 4.0f, "%.2f");
    ch |= styledCheckbox("Обратное направление прокрутки", &g.s.touchScrollInvert);
    ImGui::EndDisabled();
    cardEnd();
    if (ch) markDirty();

    cardBegin("touch_live");
    ImGui::TextColored(V(ui::col::muted), "Живой просмотр касаний");
    float w = S(420), h = w * 0.49f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(w, h));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), ui::col::part, S(12));
    dl->AddRect(p, ImVec2(p.x + w, p.y + h), ui::col::partEdge, S(12), 0, S(2));
    for (int f = 0; f < 2; ++f) {
        if (!vs().tpDown[f]) continue;
        ImVec2 c(p.x + vs().tpX[f] * w, p.y + vs().tpY[f] * h);
        ImU32 fc = f == 0 ? ui::col::accent : ui::col::warn;
        dl->AddCircleFilled(c, S(18), ui::alpha(fc, 0.22f), 28);
        dl->AddCircleFilled(c, S(9), fc, 24);
    }
    ImGui::TextColored(V(ui::col::muted), "Сами касания в виртуальный геймпад не передаются — только нажатие на тачпад (кнопка Touchpad).");
    cardEnd();
}

static std::string sanitizeName(std::string n) {
    n = trim(n);
    for (auto& c : n)
        if (std::strchr("\\/:*?\"<>|", c)) c = '_';
    return n;
}

static void pageProfiles() {
    static char nameBuf[64] = "";
    cardBegin("prof_new");
    ImGui::TextColored(V(ui::col::muted), "Профиль хранит режим, мёртвые зоны, инверсию, переназначение кнопок, свет и тачпад.");
    ImGui::SetNextItemWidth(S(280));
    ImGui::InputTextWithHint("##pname", "Название профиля", nameBuf, sizeof nameBuf);
    ImGui::SameLine();
    if (ImGui::Button("Сохранить текущие настройки")) {
        std::string n = sanitizeName(nameBuf);
        if (!n.empty()) {
            std::error_code ec;
            fs::create_directories(g.profilesDir, ec);
            if (saveSettings(g.s, g.profilesDir / fs::u8path(n + ".ini"))) logf("Профиль сохранён: %s", n.c_str());
            else logf("Не удалось сохранить профиль: %s", n.c_str());
        }
    }
    cardEnd();

    std::error_code ec;
    std::vector<fs::path> files;
    if (fs::exists(g.profilesDir, ec))
        for (auto& e : fs::directory_iterator(g.profilesDir, ec))
            if (e.is_regular_file() && lower(e.path().extension().string()) == ".ini") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    if (files.empty()) ImGui::TextColored(V(ui::col::muted), "Профилей пока нет.");

    int id = 0;
    for (auto& p : files) {
        ImGui::PushID(id++);
        std::string stem = p.stem().u8string();
        cardBegin("prof_row");
        float rightX = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s", stem.c_str());
        ImGui::SameLine();
        ImGui::SetCursorPosX(rightX - S(230));
        if (ImGui::Button("Загрузить")) {
            Settings n;
            if (loadSettings(n, p)) {
                n.device = g.s.device;  // устройства и автозапуск не меняем
                n.device2 = g.s.device2; n.padCount = g.s.padCount;
                n.autostart = g.s.autostart;
                n.hhAutoHide = g.s.hhAutoHide;
                n.hkEnabled = g.s.hkEnabled; n.hkSound = g.s.hkSound;
                n.hkPauseMods = g.s.hkPauseMods; n.hkPauseVk = g.s.hkPauseVk;
                n.hkEmuMods = g.s.hkEmuMods; n.hkEmuVk = g.s.hkEmuVk;
                n.lowLatency = g.s.lowLatency; n.pollHz = g.s.pollHz;
                n.padView = g.s.padView; n.padHideInactive = g.s.padHideInactive;
                n.padOffEnable = g.s.padOffEnable; n.padOffMask = g.s.padOffMask; n.padOffHoldMs = g.s.padOffHoldMs;
                n.depsCheckOnStart = g.s.depsCheckOnStart; n.depsAutoInstall = g.s.depsAutoInstall; n.depsDir = g.s.depsDir;
                bool modeChanged = n.mode != g.s.mode;
                g.s = n;
                U.segAnim = (float)g.s.mode;
                markDirty();
                logf("Профиль загружен: %s", stem.c_str());
                if (modeChanged && emuRunning()) { stopEmu(); startEmu(); }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Удалить")) {
            std::error_code ec2;
            fs::remove(p, ec2);
            logf("Профиль удалён: %s", stem.c_str());
        }
        cardEnd();
        ImGui::PopID();
    }
}

static void pageLog() {
    if (ImGui::Button("Копировать")) {
        std::string all;
        for (auto& l : g.log) all += l + "\n";
        ImGui::SetClipboardText(all.c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Очистить")) g.log.clear();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, V(ui::col::panel));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(16), S(12)));
    ImGui::BeginChild("logchild", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
    for (auto& l : g.log) ImGui::TextUnformatted(l.c_str());
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 5.0f) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

// ---------------------------------------------------------------- «Управление»: горячие клавиши и задержка

static void hkRow(const char* label, int which, int& mods, int& vk, int defMods, int defVk) {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s", label);
    ImGui::SameLine(S(310));
    ImGui::PushID(which);
    const bool rec = g.hkRec == which;
    std::string txt = rec ? std::string("Нажмите сочетание…") : hkName(mods, vk);
    if (rec) {
        ImGui::PushStyleColor(ImGuiCol_Button, V(ui::alpha(ui::col::accent, 0.85f)));
        ImGui::PushStyleColor(ImGuiCol_Text, V(IM_COL32(10, 16, 30, 255)));
    }
    if (ImGui::Button(txt.c_str(), ImVec2(S(240), 0))) {
        g.hkRec = rec ? -1 : which;
        g.hkNeedMod = false;
    }
    if (rec) ImGui::PopStyleColor(2);
    ImGui::SameLine();
    if (ImGui::Button("Сбросить")) {
        mods = defMods;
        vk = defVk;
        markDirty();
    }
    ImGui::PopID();
}

static void pageKeys() {
    bool ch = false;
    cardBegin("keys_card");
    sectionTitle("ГОРЯЧИЕ КЛАВИШИ");
    ch |= styledCheckbox("Включить горячие клавиши (работают и поверх игр)", &g.s.hkEnabled);
    ch |= styledCheckbox("Звуковой сигнал при переключении", &g.s.hkSound);
    ImGui::Dummy(ImVec2(1, S(4)));
    hkRow("Отключить / включить геймпад", 0, g.s.hkPauseMods, g.s.hkPauseVk, 3, 0x79);
    hkRow("Запустить / остановить эмуляцию", 1, g.s.hkEmuMods, g.s.hkEmuVk, 3, 0x7A);
    if (g.hkNeedMod)
        ImGui::TextColored(V(ui::col::warn), "Добавьте Ctrl, Alt, Shift или Win — иначе клавиша срабатывала бы прямо во время игры.");
    else
        ImGui::TextColored(V(ui::col::muted), "Нажмите на поле, затем зажмите новое сочетание. Esc — отмена.");
    ImGui::Dummy(ImVec2(1, S(6)));
    ImGui::BeginDisabled(!emuRunning());
    if (ImGui::Button(pausedAllNow() ? "Включить геймпад" : "Отключить геймпад (пауза)")) setPausedAll(!pausedAllNow());
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextColored(V(ui::col::muted), emuRunning() ? "Steam получает пустое состояние, виртуальный геймпад остаётся на месте."
                                                        : "Пауза доступна, пока запущена эмуляция.");
    cardEnd();
    if (ch) markDirty();

    cardBegin("padoff_card");
    sectionTitle("ОТКЛЮЧЕНИЕ ГЕЙМПАДА КНОПКАМИ");
    if (styledCheckbox("Отключать геймпад комбинацией кнопок на нём", &g.s.padOffEnable)) markDirty();
    {
        const bool ps = g.s.mode == 1;
        std::string combo;
        for (const auto& b : kBtn)
            if (g.s.padOffMask & (1 << (int)b.btn)) {
                if (!combo.empty()) combo += " + ";
                combo += ps ? b.ps : b.xbox;
            }
        if (combo.empty()) combo = "не задана";
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Комбинация");
        ImGui::SameLine(S(310));
        const bool rec = g.padRec;
        std::string txt = rec ? std::string("Нажмите кнопки на геймпаде…") : combo;
        if (rec) {
            ImGui::PushStyleColor(ImGuiCol_Button, V(ui::alpha(ui::col::accent, 0.85f)));
            ImGui::PushStyleColor(ImGuiCol_Text, V(IM_COL32(10, 16, 30, 255)));
        }
        ImGui::BeginDisabled(!activeDev());
        if (ImGui::Button(txt.c_str(), ImVec2(S(240), 0))) {
            g.padRec = !g.padRec;
            g.padRecPeak = 0;
        }
        ImGui::EndDisabled();
        if (rec) ImGui::PopStyleColor(2);
        ImGui::SameLine();
        if (ImGui::Button("Сбросить##padoff")) {
            g.s.padOffMask = (1 << SDL_CONTROLLER_BUTTON_GUIDE) | (1 << SDL_CONTROLLER_BUTTON_START);
            g.padRec = false;
            markDirty();
        }
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Удерживать");
        ImGui::SameLine(S(310));
        ImGui::SetNextItemWidth(S(240));
        if (ImGui::SliderInt("##padoffhold", &g.s.padOffHoldMs, 300, 5000, "%d мс")) markDirty();
    }
    ImGui::Dummy(ImVec2(1, S(4)));
    ImGui::BeginDisabled(!activeDev());
    if (ImGui::Button("Отключить геймпад сейчас")) {
        if (Dev* ad = activeDev()) disconnectPad(*ad);
    }
    ImGui::EndDisabled();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(V(ui::col::muted),
                       "Работает по Bluetooth: геймпад выключается физически, как в DS4Windows. Включить снова — нажать на нём PS. "
                       "По USB программа отключить его не может — выньте кабель. Нажмите на кнопку комбинации, затем зажмите "
                       "нужные кнопки на геймпаде и отпустите.");
    ImGui::PopTextWrapPos();
    cardEnd();

    cardBegin("lat_card");
    sectionTitle("ЗАДЕРЖКА ВВОДА");
    if (styledCheckbox("Режим низкой задержки", &g.s.lowLatency)) {
        applyPerformance(g.s.lowLatency);
        markDirty();
    }
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(V(ui::col::muted),
                       "Высокий приоритет процесса и отключённое энергосбережение (Windows замедляет таймеры у свёрнутых окон "
                       "и окон в фоне). Состояние уходит драйверу только при изменении.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(1, S(8)));

    ImGui::Text("Сколько раз в секунду опрашивать геймпад");
    {
        static const int presets[] = {60, 125, 250, 500, 1000, 2000, 0};
        float rightEdge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        for (int i = 0; i < 7; ++i) {
            char lab[24];
            if (presets[i]) std::snprintf(lab, sizeof lab, "%d Гц", presets[i]);
            else std::snprintf(lab, sizeof lab, "Максимум");
            const bool act = g.s.pollHz == presets[i];
            if (i > 0) {
                float w = ImGui::CalcTextSize(lab).x + ImGui::GetStyle().FramePadding.x * 2;
                if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + w < rightEdge) ImGui::SameLine();
            }
            if (act) {
                ImGui::PushStyleColor(ImGuiCol_Button, V(ui::alpha(ui::col::accent, 0.85f)));
                ImGui::PushStyleColor(ImGuiCol_Text, V(IM_COL32(10, 16, 30, 255)));
            }
            if (ImGui::Button(lab)) {
                g.s.pollHz = presets[i];
                g_pollScheduler.reset();
                markDirty();
            }
            if (act) ImGui::PopStyleColor(2);
        }
        int shown = g.s.pollHz > 0 ? g.s.pollHz : 4000;
        ImGui::SetNextItemWidth(S(420));
        if (ImGui::SliderInt("##pollhz", &shown, 30, 4000, "%d обращений в секунду", ImGuiSliderFlags_Logarithmic)) {
            g.s.pollHz = shown;
            g_pollScheduler.reset();
            markDirty();
        }
    }
    {
        const int hz = g.s.pollHz;
        ImGui::PushTextWrapPos(0.0f);
        if (hz == 0) {
            ImGui::TextColored(V(ui::col::warn), "Максимум: цикл работает без пауз и полностью загружает одно ядро процессора. "
                                                 "Выигрыш по задержке почти нулевой.");
        } else if (hz > 2000) {
            ImGui::TextColored(V(ui::col::warn), "Выше 2000 Гц выигрыш практически нулевой: геймпад сам присылает данные реже, "
                                                 "а нагрузка на процессор растёт.");
        } else if (hz < 125) {
            ImGui::TextColored(V(ui::col::warn), "Низкая частота: опрос добавит до %.1f мс задержки. Подходит только для слабых компьютеров.",
                               1000.0 / hz);
        } else {
            ImGui::TextColored(V(ui::col::muted), "Опрос добавит не больше %.1f мс. Рекомендуется 500–1000 Гц.", 1000.0 / hz);
        }
        ImGui::TextColored(V(ui::col::muted), "Сам геймпад обычно присылает данные 100–1000 раз в секунду (зависит от модели и "
                                              "подключения), поэтому опрос заметно чаще этого ничего не даёт.");
        ImGui::PopTextWrapPos();
    }
    ImGui::Dummy(ImVec2(1, S(6)));

    const pad2::metrics::LoopMetrics& p = g_perf;
    const double inApp = p.loopAvg * 0.5 + p.sendAvg;  // в среднем событие ждёт полпериода опроса
    const double worst = p.loopMax + p.sendMax;
    const ImU32 qc = inApp < 2.0 ? ui::col::good : (inApp < 5.0 ? ui::col::warn : ui::col::bad);
    if (!emuRunning() && p.sendN == 0 && p.sendAvg == 0.0)
        ImGui::TextColored(V(ui::col::muted), "Отправка в драйвер измеряется, пока работает эмуляция.");
    ImGui::Text("Опрос геймпада:");
    ImGui::SameLine();
    ImGui::TextColored(V(p.rate >= 500 || !g.s.lowLatency ? ui::col::good : ui::col::warn), "%d раз в секунду", p.rate);
    ImGui::Text("Интервал между опросами:");
    ImGui::SameLine();
    ImGui::TextColored(V(ui::col::text), "в среднем %.2f мс, максимум %.2f мс", p.loopAvg, p.loopMax);
    ImGui::Text("Отправка в виртуальный геймпад:");
    ImGui::SameLine();
    ImGui::TextColored(V(ui::col::text), "в среднем %.3f мс, максимум %.2f мс", p.sendAvg, p.sendMax);
    ImGui::Dummy(ImVec2(1, S(4)));
    ImGui::Text("Задержка внутри программы:");
    ImGui::SameLine();
    ImGui::TextColored(V(qc), "~%.1f мс (в худшем случае %.1f мс)", inApp, worst);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, V(qc));
    ImGui::ProgressBar((float)std::min(inApp / 10.0, 1.0), ImVec2(S(420), S(8)), "");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(1, S(6)));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(V(ui::col::muted),
                       "Остальная задержка вне программы: радиоканал геймпада (Bluetooth обычно 4–10 мс; кабель USB или родной "
                       "адаптер — меньше) и сама игра. Для минимальной задержки подключайте геймпад кабелем и держите "
                       "pad2steam запущенным без лишних программ-перехватчиков (DS4Windows и т.п.).");
    ImGui::PopTextWrapPos();
    cardEnd();
}

// ---------------------------------------------------------------- «Система»

// Одна строка компонента: индикатор, версия, описание, кнопки управления
static void depRow(int idx, const char* name, const char* desc, bool installed, bool checked, bool busy, int phase,
                   const std::string& msg, const std::string& ver) {
    const float rightX = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    const float x0 = ImGui::GetCursorPosX();
    const bool working = phase >= DP_DOWNLOAD && phase <= DP_INSTALL;
    const bool update = installed && !ver.empty() && verCmp(ver, kDeps[idx].version) < 0;

    ImGui::PushID(idx);
    ImU32 dc = !checked ? ui::col::muted : (installed ? (update ? ui::col::warn : ui::col::good) : ui::col::bad);
    statusDot(dc);
    ImGui::Text("%s", name);
    ImGui::SameLine();
    if (!checked) {
        ImGui::TextColored(V(ui::col::muted), "проверяю…");
    } else if (installed) {
        ImGui::TextColored(V(ui::col::good), "установлен");
        if (!ver.empty()) {
            ImGui::SameLine();
            ImGui::TextColored(V(ui::col::muted), "· версия %s", ver.c_str());
        }
        if (update) {
            ImGui::SameLine();
            ImGui::TextColored(V(ui::col::warn), "· доступна %s", kDeps[idx].version);
        }
    } else {
        ImGui::TextColored(V(ui::col::bad), "не установлен");
    }

    ImGui::SetCursorPosX(x0 + S(26));
    ImGui::PushTextWrapPos(rightX);
    ImGui::TextColored(V(ui::col::muted), "%s", desc);
    if (phase != DP_IDLE && !msg.empty()) {
        ImU32 mc = phase == DP_ERROR ? ui::col::bad : (phase == DP_DONE ? ui::col::good : (phase == DP_REBOOT ? ui::col::warn : ui::col::accent));
        ImGui::SetCursorPosX(x0 + S(26));
        ImGui::TextColored(V(mc), "%s", msg.c_str());
    }
    ImGui::PopTextWrapPos();

    if (checked) {
        ImGui::SetCursorPosX(x0 + S(26));
        ImGui::BeginDisabled(working || busy);
        const bool primary = !installed || update;
        if (primary) {
            ImGui::PushStyleColor(ImGuiCol_Button, V(ui::alpha(ui::col::accent, 0.85f)));
            ImGui::PushStyleColor(ImGuiCol_Text, V(IM_COL32(10, 16, 30, 255)));
        }
        const char* lab = working ? "Выполняется…" : (!installed ? "Скачать и установить" : (update ? "Обновить" : "Переустановить"));
        if (ImGui::Button(lab)) installDependencyAsync(idx);
        if (primary) ImGui::PopStyleColor(2);
        if (installed) {
            ImGui::SameLine();
            if (ImGui::Button("Удалить")) ImGui::OpenPopup("confirm_remove");
        }
        ImGui::EndDisabled();
    }
    if (ImGui::BeginPopupModal("confirm_remove", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text("Удалить %s?", name);
        ImGui::PushTextWrapPos(S(380));
        ImGui::TextColored(V(ui::col::muted), "%s", idx == 0
            ? "Без ViGEmBus pad2steam не сможет создавать виртуальный геймпад. Эмуляция будет остановлена."
            : "Скрытые геймпады будут возвращены. Steam снова увидит настоящий геймпад вместе с виртуальным.");
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(1, S(6)));
        if (ImGui::Button("Удалить", ImVec2(S(120), 0))) {
            if (idx == 0 && emuRunning()) stopEmu();
            uninstallDependencyAsync(idx);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Отмена", ImVec2(S(120), 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopID();
    ImGui::Dummy(ImVec2(1, S(4)));
}

static void pageSystem() {
    SysState sys = sysSnapshot();
    int ph[2];
    std::string msg[2];
    {
        std::lock_guard<std::mutex> lk(g_sysMx);
        for (int i = 0; i < 2; ++i) { ph[i] = g_depPhase[i]; msg[i] = g_depMsg[i]; }
    }
    const bool busy = g_worker.isBusy();
    Dev* ad = activeDev();

    cardBegin("sys_deps");
    sectionTitle("НЕОБХОДИМЫЕ КОМПОНЕНТЫ");
    depRow(0, "ViGEmBus", "Драйвер, который создаёт виртуальный Xbox 360 / DualShock 4. Без него программа работать не будет.",
           sys.vigem, sys.checked, busy, ph[0], msg[0], sys.prod[0].version);
    ImGui::Separator();
    ImGui::Dummy(ImVec2(1, S(4)));
    depRow(1, "HidHide", "Прячет настоящий геймпад от Steam и игр, чтобы они видели только виртуальный (иначе будет «двойной» геймпад).",
           sys.hh.installed, sys.checked, busy, ph[1], msg[1], sys.prod[1].version);
    if (ImGui::Button("Проверить заново")) sysRefreshAsync();
    ImGui::SameLine();
    ImGui::TextColored(V(ui::col::muted), "Контрольная сумма проверяется, уже скачанные установщики повторно не загружаются.");
    if (busy) {
        ImGui::TextColored(V(ui::col::accent), "%s…", g_worker.current().c_str());
    }
    cardEnd();

    cardBegin("sys_opts");
    sectionTitle("ПАРАМЕТРЫ КОМПОНЕНТОВ");
    if (styledCheckbox("Проверять компоненты при запуске", &g.s.depsCheckOnStart)) markDirty();
    if (styledCheckbox("Сразу устанавливать недостающие (Windows спросит разрешение)", &g.s.depsAutoInstall)) markDirty();
    ImGui::Dummy(ImVec2(1, S(4)));
    ImGui::Text("Папка с готовыми установщиками");    {
        char buf[600];
        std::snprintf(buf, sizeof buf, "%s", g.s.depsDir.c_str());
        ImGui::SetNextItemWidth(S(420));
        if (ImGui::InputTextWithHint("##depsdir", "по умолчанию — папка deps рядом с программой", buf, sizeof buf)) {
            g.s.depsDir = buf;
            markDirty();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(g_pickState->picking.load());
        if (ImGui::Button("Выбрать…")) pickFolderAsync();
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Открыть")) {
            fs::path dir = g.s.depsDir.empty() ? g.baseDir / L"deps" : fs::path(widen(g.s.depsDir));
            std::error_code ec;
            fs::create_directories(dir, ec);
            ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(V(ui::col::muted), "Если в папке лежат ViGEmBus_1.22.0_x64_x86_arm64.exe и HidHide_1.5.230_x64.exe с верной "
                                          "контрольной суммой, они будут использованы без скачивания — удобно без интернета.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(1, S(4)));
    ImGui::BeginDisabled(!sys.hh.installed);
    if (ImGui::Button("Открыть настройки HidHide")) {
        fs::path client = fs::path(sys.hh.cli).parent_path() / L"HidHideClient.exe";
        ShellExecuteW(nullptr, L"open", client.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Папка скачанных установщиков")) {
        wchar_t tmp[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, tmp);
        fs::path dir = fs::path(tmp) / L"pad2steam-deps";
        std::error_code ec;
        fs::create_directories(dir, ec);
        ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    cardEnd();

    cardBegin("sys_hide");
    sectionTitle("СКРЫТИЕ НАСТОЯЩЕГО ГЕЙМПАДА");
    if (!sys.checked) {
        ImGui::TextColored(V(ui::col::muted), "Проверяю…");
    } else if (!sys.hh.installed) {
        ImGui::TextColored(V(ui::col::warn), "HidHide не установлен — Steam будет видеть два геймпада: настоящий и виртуальный.");
    } else {
        auto line = [&](const char* label, bool ok, const char* yes, const char* no) {
            statusDot(ok ? ui::col::good : ui::col::muted);
            ImGui::Text("%s", label);
            ImGui::SameLine();
            ImGui::TextColored(V(ok ? ui::col::good : ui::col::muted), "%s", ok ? yes : no);
        };
        line("Фильтр HidHide:", sys.hh.cloak, "включён", "выключен");
        line("pad2steam в белом списке:", sys.hh.appReg, "да", "нет");
        statusDot(sys.hh.hidden > 0 ? ui::col::good : ui::col::muted);
        ImGui::Text("Скрыто устройств: %d", sys.hh.hidden);
        ImGui::Dummy(ImVec2(1, S(4)));

        if (styledCheckbox("Скрывать геймпад автоматически, пока работает эмуляция", &g.s.hhAutoHide)) markDirty();
        ImGui::TextColored(V(ui::col::muted), "При остановке эмуляции геймпад снова станет виден.");
        ImGui::Dummy(ImVec2(1, S(4)));

        ImGui::BeginDisabled(busy || !ad);
        if (ImGui::Button("Скрыть выбранный геймпад сейчас")) {
            HideTarget t;
            t.vid = ad->vid; t.pid = ad->pid; t.name = ad->name;
            g_worker.post("Скрываю геймпад", [t] {
                std::string err;
                if (hhHide(t, err)) logAsync("HidHide: геймпад скрыт");
                else logAsync("HidHide: %s", err.c_str());
                sysRefreshNow();
            });
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(busy);
        if (ImGui::Button("Показать геймпад")) {
            g_worker.post("Возвращаю геймпад", [] {
                hhUnhideAll();
                logAsync("HidHide: скрытые устройства возвращены");
                sysRefreshNow();
            });
        }
        ImGui::EndDisabled();
    }
    cardEnd();

    cardBegin("sys_app");
    sectionTitle("ПРОГРАММА");
    {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Количество геймпадов");
        for (int n = 1; n <= 2; ++n) {
            ImGui::SameLine(n == 1 ? S(310) : 0);
            const bool act = g.s.padCount == n;
            if (act) {
                ImGui::PushStyleColor(ImGuiCol_Button, V(ui::alpha(ui::col::accent, 0.85f)));
                ImGui::PushStyleColor(ImGuiCol_Text, V(IM_COL32(10, 16, 30, 255)));
            }
            char lab[8];
            std::snprintf(lab, sizeof lab, "%d", n);
            if (ImGui::Button(lab, ImVec2(S(48), 0)) && !act) {
                g.s.padCount = n;
                if (n == 1) {  // второй геймпад больше не используем
                    g.view = 0;
                    U.viewAnim = 0.0f;
                    g.slot[1].pending = false;
                    g.slot[1].sentNeutral = false;
                    g.slot[1].emu.stop();
                    g.slot[1].devId = -1;
                } else {
                    assignSlots();
                }
                markDirty();
            }
            if (act) ImGui::PopStyleColor(2);
        }
        ImGui::TextColored(V(ui::col::muted), "Каждый геймпад получает свой виртуальный (Steam видит двух игроков). "
                                              "Настройки кнопок и стиков общие для обоих.");
        ImGui::Dummy(ImVec2(1, S(4)));
    }
    if (styledCheckbox("Запускать эмуляцию при старте программы", &g.s.autostart)) markDirty();
    ImGui::Dummy(ImVec2(1, S(2)));
    ImGui::TextColored(V(ui::col::muted), "Настройки: %s", g.dataDir.string().c_str());
    if (ImGui::Button("Открыть папку с настройками")) ShellExecuteW(nullptr, L"open", g.dataDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    cardEnd();
}


// =====================================================================
//  Обновление portable-версии через GitHub Releases
// =====================================================================

static std::mutex g_updateMx;
static bool g_updateChecking = false;
static bool g_updateChecked = false;
static bool g_updateAvailable = false;
static bool g_updateInstalling = false;
static std::string g_updateVersion;
static std::string g_updateError;
static std::wstring g_updateUrl;
static std::string g_updateSha256;

static void checkUpdateAsync() {
    {
        std::lock_guard<std::mutex> lock(g_updateMx);
        if (g_updateChecking || g_updateInstalling) return;
        g_updateChecking = true;
        g_updateError.clear();
    }
    g_worker.post("Проверка обновлений", [] {
        auto result = pad2update::check(PAD2SYSTEM_VERSION);
        std::lock_guard<std::mutex> lock(g_updateMx);
        g_updateChecking = false;
        g_updateChecked = true;
        g_updateAvailable = result.ok && result.available;
        g_updateVersion = result.version;
        g_updateUrl = result.downloadUrl;
        g_updateSha256 = result.expectedSha256;
        g_updateError = result.error;
    });
}

static bool installUpdateAsync() {
    std::wstring url;
    std::string expectedSha256;
    {
        std::lock_guard<std::mutex> lock(g_updateMx);
        if (!g_updateAvailable || g_updateUrl.empty() || !pad2update::isSha256Hex(g_updateSha256) || g_updateInstalling) return false;
        g_updateInstalling = true;
        url = g_updateUrl;
        expectedSha256 = g_updateSha256;
    }
    g_worker.post("Установка обновления", [url, expectedSha256] {
        std::string error;
        fs::path exe = fs::path(selfPath());
        if (!pad2update::install(url, expectedSha256, exe, GetCurrentProcessId(), error)) {
            std::lock_guard<std::mutex> lock(g_updateMx);
            g_updateInstalling = false;
            g_updateError = error;
            return;
        }
        SDL_Event quit{}; quit.type = SDL_QUIT; SDL_PushEvent(&quit);
    });
    return true;
}

static void pageUpdate() {
    bool checking, checked, available, installing;
    std::string version, error;
    {
        std::lock_guard<std::mutex> lock(g_updateMx);
        checking = g_updateChecking;
        checked = g_updateChecked;
        available = g_updateAvailable;
        installing = g_updateInstalling;
        version = g_updateVersion;
        error = g_updateError;
    }

    cardBegin("update_current");
    sectionTitle("ВЕРСИЯ ПРОГРАММЫ");
    ImGui::Text("Установленная версия");
    ImGui::SameLine();
    ImGui::TextColored(V(ui::col::accent), "v%s", PAD2SYSTEM_VERSION);
    ImGui::Dummy(ImVec2(1, S(5)));
    if (checking) {
        ImGui::TextColored(V(ui::col::accent), "Проверяю GitHub Releases…");
    } else if (installing) {
        ImGui::TextColored(V(ui::col::warn), "Загружаю обновление. Программа закроется и заменит только Pad2System.exe…");
    } else if (!error.empty()) {
        ImGui::TextColored(V(ui::col::bad), "%s", error.c_str());
    } else if (checked && available) {
        ImGui::TextColored(V(ui::col::good), "Доступна новая версия: %s", version.c_str());
        ImGui::TextColored(V(ui::col::muted), "Профили и настройки в portable-папке останутся без изменений.");
    } else if (checked) {
        ImGui::TextColored(V(ui::col::good), "Установлена последняя стабильная версия%s", version.empty() ? "" : "");
        if (!version.empty()) ImGui::TextColored(V(ui::col::muted), "Последний релиз: %s", version.c_str());
    } else {
        ImGui::TextColored(V(ui::col::muted), "Проверка ещё не выполнялась.");
    }
    ImGui::Dummy(ImVec2(1, S(10)));
    ImGui::BeginDisabled(checking || installing);
    if (ImGui::Button("Проверить обновления", ImVec2(S(210), S(38)))) checkUpdateAsync();
    if (available) {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, V(ui::col::good));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, V(ui::mix(ui::col::good, IM_COL32(255,255,255,255), 0.15f)));
        ImGui::PushStyleColor(ImGuiCol_Text, V(IM_COL32(8,24,14,255)));
        if (ImGui::Button("Обновить сейчас", ImVec2(S(190), S(38)))) installUpdateAsync();
        ImGui::PopStyleColor(3);
    }
    ImGui::EndDisabled();
    cardEnd();

    cardBegin("update_info");
    sectionTitle("КАК РАБОТАЕТ ОБНОВЛЕНИЕ");
    ImGui::BulletText("Проверяется последний стабильный релиз Pad2System на GitHub.");
    ImGui::BulletText("Скачивается portable ZIP, но вручную распаковывать его не нужно.");
    ImGui::BulletText("После закрытия программы заменяется только Pad2System.exe.");
    ImGui::BulletText("Профили, настройки, portable.txt и пользовательские файлы не удаляются.");
    ImGui::BulletText("Драйверы ViGEmBus и HidHide обновление приложения не затрагивает.");
    cardEnd();
}


// ---------------------------------------------------------------- каркас окна

static void drawBrand() {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetWindowPos();
    ImVec2 a(p.x + S(20), p.y + S(22)), b(a.x + S(42), a.y + S(42));
    dl->AddRectFilled(a, b, ui::col::accent, S(12));
    ui::drawIcon(dl, 0, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), S(21), IM_COL32(10, 20, 40, 255), S(2.0f));
    ImFont* tf = U.fontTitle ? U.fontTitle : ImGui::GetFont();
    dl->AddText(tf, S(22), ImVec2(a.x + S(54), a.y - S(2)), ui::col::text, "Pad2System");
    dl->AddText(U.fontSmall ? U.fontSmall : ImGui::GetFont(), S(12.0f),
                ImVec2(a.x + S(54), a.y + S(25)), ui::col::muted, "универсальный контроллер");
}

static void drawSidebarFooter(float sideW) {
    const bool run = emuRunning();
    const bool starting = g.starting;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float pulse = 0.55f + 0.45f * std::sin((float)ImGui::GetTime() * 3.0f);
    const ImU32 statusColor = run ? (pausedAllNow() ? ui::col::warn : ui::col::good)
                                 : (starting ? ui::col::warn : ui::col::muted);

    const ImVec2 cardPos(p.x + S(16), p.y);
    dl->AddRectFilled(cardPos, ImVec2(cardPos.x + sideW - S(32), cardPos.y + S(48)), ui::col::panel, S(8));
    if (run || starting)
        dl->AddCircleFilled(ImVec2(cardPos.x + S(14), cardPos.y + S(17)), S(8) * (0.8f + 0.4f * pulse),
                            ui::alpha(statusColor, 0.22f), 20);
    dl->AddCircleFilled(ImVec2(cardPos.x + S(14), cardPos.y + S(17)), S(4), statusColor, 16);
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(cardPos.x + S(28), cardPos.y + S(6)),
                ui::col::text, run ? (pausedAllNow() ? "Геймпад отключён" : "Эмуляция работает")
                                   : (starting ? "Запуск…" : "Остановлено"));

    char virtualType[96];
    std::snprintf(virtualType, sizeof virtualType, "%s%s",
                  g.s.mode == 1 ? "виртуальный DualShock 4" : "виртуальный Xbox 360",
                  g.slot[1].emu.running ? " × 2" : "");
    dl->AddText(U.fontSmall ? U.fontSmall : ImGui::GetFont(), S(12.0f),
                ImVec2(cardPos.x + S(28), cardPos.y + S(27)), ui::col::muted, virtualType);
    ImGui::Dummy(ImVec2(1, S(54)));

    ImGui::SetCursorPosX(S(16));
    char versionText[64];
    std::snprintf(versionText, sizeof versionText, "Pad2System v%s", PAD2SYSTEM_VERSION);
    const ImVec2 versionPos = ImGui::GetCursorScreenPos();
    dl->AddText(U.fontSmall ? U.fontSmall : ImGui::GetFont(), S(12.0f), versionPos,
                ui::col::muted, versionText);
    ImGui::Dummy(ImVec2(1, S(15)));
    ImGui::Dummy(ImVec2(1, S(5)));

    const float buttonWidth = sideW - S(32);
    ImGui::SetCursorPosX(S(16));
    ImGui::BeginDisabled(starting);
    if (!run) {
        ImGui::PushStyleColor(ImGuiCol_Button, V(ui::alpha(ui::col::good, 0.85f)));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, V(ui::col::good));
        ImGui::PushStyleColor(ImGuiCol_Text, V(IM_COL32(8, 24, 14, 255)));
        if (ImGui::Button("Запустить эмуляцию", ImVec2(buttonWidth, S(40)))) startEmu();
        ImGui::PopStyleColor(3);
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, V(ui::alpha(ui::col::bad, 0.85f)));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, V(ui::col::bad));
        ImGui::PushStyleColor(ImGuiCol_Text, V(IM_COL32(40, 8, 8, 255)));
        if (ImGui::Button("Остановить эмуляцию", ImVec2(buttonWidth, S(40)))) stopEmu();
        ImGui::PopStyleColor(3);
    }
    ImGui::EndDisabled();
    if (!g.lastError.empty()) {
        ImGui::SetCursorPosX(S(16));
        ImGui::PushTextWrapPos(sideW - S(16));
        ImGui::TextColored(V(ui::col::bad), "%s", g.lastError.c_str());
        ImGui::PopTextWrapPos();
    }
}

static const char* pageSubtitle() {
    if (U.page != 0) return kPages[U.page].sub;

    Dev* ad = activeDev();
    if (!ad)
        return "Подключите геймпад по USB или Bluetooth — он появится здесь автоматически.";
    if (g.s.padView == 2)
        return "Визуализация выключена. Выберите «Схема» или «Простой» в настройке «Отображение геймпада».";
    if (vs().paused)
        return "Геймпад на паузе. Нажмите «Включить геймпад» или используйте Ctrl+Alt+F10.";
    if (!vs().emu.running)
        return "Геймпад обнаружен. Запустите эмуляцию, чтобы передавать ввод в Steam.";
    return "Проверяйте нажатия в реальном времени. Нажмите кнопку на схеме, чтобы изменить её назначение.";
}

static void drawHeader() {
    Dev* ad = activeDev();
    const ImVec2 start = ImGui::GetCursorPos();
    const float avail = ImGui::GetContentRegionAvail().x;
    ImGui::PushFont(U.fontTitle);
    ImGui::TextUnformatted(kPages[U.page].title);
    ImGui::PopFont();
    const float titleBottom = ImGui::GetCursorPosY();

    // Параметры контроллера нужны только на страницах его настройки.
    if (U.page <= 4) {
    const bool two = slotCount() > 1;
    const float gap = S(12);
    const float segW = ui::segmentedWidth("Xbox 360", "DualShock 4", g.scale);
    const float viewW = two ? ui::segmentedWidth("1", "2", g.scale) + gap : 0.0f;
    const float comboW = std::clamp(avail - S(240) - gap - segW - viewW, S(160), S(220));
    const float x = start.x + avail - (comboW + gap + segW + viewW);
    ImGui::SetCursorPos(ImVec2(x, start.y + S(2)));
    if (two) {
        int v = g.view;
        if (ui::segmented("view", "1", "2", v, U.viewAnim, g.scale)) {
            g.view = v;
            g.padRec = false;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Какой геймпад показан и настраивается: 1 или 2");
        ImGui::SameLine(0, gap);
    }
    ImGui::SetNextItemWidth(comboW);
    const char* devicePreview = ad ? ad->name.c_str()
                                   : (g.devs.empty() ? "— геймпад не найден —" : "Выберите геймпад");
    ImGui::BeginDisabled(g.devs.empty());
    const bool devicePopupOpen = ImGui::BeginCombo("##dev", devicePreview);
    const ImVec2 deviceMin = ImGui::GetItemRectMin();
    const ImVec2 deviceMax = ImGui::GetItemRectMax();
    const bool deviceHovered = ImGui::IsItemHovered();
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 arrowMin(deviceMax.x - S(34), deviceMin.y + S(2));
        const ImVec2 arrowMax(deviceMax.x - S(2), deviceMax.y - S(2));
        dl->AddRectFilled(arrowMin, arrowMax,
                          ImGui::GetColorU32(V(deviceHovered ? ui::col::panelHi : ui::col::part)), S(4.0f));
        const float cx = deviceMax.x - S(17);
        const float cy = (deviceMin.y + deviceMax.y) * 0.5f;
        const float r = S(3.5f);
        const ImU32 arrowColor = !g.devs.empty() && deviceHovered ? ui::col::text : ui::col::muted;
        dl->AddLine(ImVec2(cx - r, cy - r * 0.45f), ImVec2(cx, cy + r * 0.45f), arrowColor, S(1.35f));
        dl->AddLine(ImVec2(cx, cy + r * 0.45f), ImVec2(cx + r, cy - r * 0.45f), arrowColor, S(1.35f));
    }
    if (devicePopupOpen) {
        for (auto& d : g.devs) {
            // Несколько одинаковых моделей часто имеют одно имя SDL. Даём каждому
            // пункту собственный ImGui ID и различимую подпись, чтобы их можно
            // было надёжно выбрать для разных игроков.
            int sameModelCount = 0;
            int sameModelIndex = 0;
            for (const auto& other : g.devs) {
                if (other.name != d.name) continue;
                ++sameModelCount;
                if (other.id == d.id) sameModelIndex = sameModelCount;
            }
            std::string label = d.name;
            if (sameModelCount > 1) {
                char suffix[48];
                std::snprintf(suffix, sizeof suffix, " — устройство %d", sameModelIndex);
                label += suffix;
            }
            for (int player = 0; player < slotCount(); ++player) {
                if (g.slot[player].devId == d.id) {
                    label += player == 0 ? " (игрок 1)" : " (игрок 2)";
                    break;
                }
            }
            ImGui::PushID(static_cast<int>(d.id));
            if (ImGui::Selectable(label.c_str(), d.id == g.slot[g.view].devId))
                assignDevice(g.view, d.id);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0, gap);
    int mode = g.s.mode;
    if (ui::segmented("mode", "Xbox 360", "DualShock 4", mode, U.segAnim, g.scale,
                      "Xbox 360 — максимальная совместимость с XInput. DualShock 4 — виртуальный контроллер PlayStation с поддержкой его раскладки и функций.")) {
        if (emuRunning()) {
            U.pendingMode = mode;
            ImGui::OpenPopup("confirm_mode_restart");
        } else {
            g.s.mode = mode;
            markDirty();
        }
    }
    if (ImGui::BeginPopupModal("confirm_mode_restart", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Эмуляция будет перезапущена.");
        ImGui::TextColored(V(ui::col::muted), "Виртуальный контроллер будет пересоздан в выбранном режиме.");
        ImGui::Dummy(ImVec2(1, S(6)));
        if (ImGui::Button("Перезапустить", ImVec2(S(132), S(34)))) {
            g.s.mode = U.pendingMode;
            markDirty();
            stopEmu();
            startEmu();
            U.pendingMode = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Отмена", ImVec2(S(100), S(34)))) {
            U.pendingMode = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    }

    ImGui::SetCursorPos(ImVec2(start.x, titleBottom));
    ImGui::TextColored(V(ui::col::muted), "%s", pageSubtitle());
    ImGui::Dummy(ImVec2(1, S(8)));
}

static void drawUI() {
    flushAsyncLog();
    hkCaptureStep();
    if (!U.updateAutoCheckStarted) { U.updateAutoCheckStarted = true; checkUpdateAsync(); }
    SysState sys = sysSnapshot();
    if (g_pickState->ready.exchange(false)) {
        std::lock_guard<std::mutex> lock(g_pickState->mutex);
        if (!g_pickState->result.empty()) {
            g.s.depsDir = g_pickState->result;
            markDirty();
        }
        g_pickState->result.clear();
    }
    if (sys.checked && !U.autoPageDone) {
        U.autoPageDone = true;
        const bool missing = !sys.vigem || !sys.hh.installed;
        if (!sys.vigem && g.s.depsCheckOnStart) {
            switchPage(7);
            logf("Не найден драйвер ViGEmBus — откройте вкладку «Система» и установите компоненты");
        }
        if (missing && g.s.depsAutoInstall) {
            logf("Устанавливаю недостающие компоненты");
            if (!sys.vigem) installDependencyAsync(0);
            if (!sys.hh.installed) installDependencyAsync(1);
        }
    }
    const float dt = ImGui::GetIO().DeltaTime;
    U.pageAnim += (1.0f - U.pageAnim) * (1.0f - std::exp(-dt * 14.0f));

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar();

    // ---- боковое меню
    const float sideW = S(252);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, V(ui::col::side));
    ImGui::BeginChild("side", ImVec2(sideW, 0), 0, ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleColor();
    drawBrand();

    const float footerHeight = S(146);
    ImGui::SetCursorPos(ImVec2(0, S(76)));
    const float navHeight = std::max(0.0f, ImGui::GetContentRegionAvail().y - footerHeight - S(4));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(16), 0));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, V(ui::col::side));
    ImGui::BeginChild("side_navigation", ImVec2(0, navHeight), 0,
                      0);
    ImGui::PopStyleColor();
    {
        ui::NavItem items[10];
        for (int i = 0; i < 10; ++i) {
            const char* group = i <= 4 ? "КОНТРОЛЛЕР" : (i <= 6 ? "ПРОФИЛИ И УПРАВЛЕНИЕ" : "ПРИЛОЖЕНИЕ");
            items[i] = {kPages[i].title, kPages[i].icon, 0, group};
        }
        if (sys.checked && (!sys.vigem || !sys.hh.installed)) items[7].badge = sys.vigem ? 1 : 2;
        {
            std::lock_guard<std::mutex> lock(g_updateMx);
            if (g_updateAvailable) items[9].badge = 1;
        }
        int c = ui::navSidebar("nav", items, 10, U.page, U.nav, g.scale, U.fontSmall);
        if (c >= 0) switchPage(c);
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    ImGui::SetCursorPos(ImVec2(0, ImGui::GetCursorPosY() + S(4) - ImGui::GetStyle().ItemSpacing.y));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, S(4)));
    ImGui::BeginChild("side_footer", ImVec2(0, 0), 0, ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar();
    drawSidebarFooter(sideW);
    ImGui::EndChild();
    ImGui::EndChild();

    // ---- содержимое
    ImGui::SameLine(0, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(30), S(24)));
    ImGui::BeginChild("content", ImVec2(0, 0),
                      ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_AlwaysVerticalScrollbar);
    ImGui::PopStyleVar();
    drawHeader();

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.15f + 0.85f * U.pageAnim);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (1.0f - U.pageAnim) * S(16));
    switch (U.page) {
        case 0: pageHome(); break;
        case 1: pageButtons(); break;
        case 2: pageSticks(); break;
        case 3: pageLight(); break;
        case 4: pageTouch(); break;
        case 5: pageProfiles(); break;
        case 6: pageKeys(); break;
        case 7: pageSystem(); break;
        case 8: pageLog(); break;
        case 9: pageUpdate(); break;
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::End();
}

// =====================================================================
//  main
// =====================================================================

static fs::path resolveDataDir(const fs::path& exeDir) {
    std::error_code ec;
    if (fs::exists(exeDir / "portable.txt", ec)) return exeDir;  // переносимый режим
    wchar_t buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, buf))) return fs::path(buf) / L"pad2steam";
    return exeDir;
}

int main(int argc, char** argv) {
    const fs::path exeDir = fs::path(selfPath()).parent_path();
    const fs::path dataDir = resolveDataDir(exeDir);

    // режимы командной строки для установщика (без окна)
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--register-hidhide")) return cliHidHide(true, dataDir / "hidden.txt");
        if (!std::strcmp(argv[i], "--cleanup-hidhide")) return cliHidHide(false, dataDir / "hidden.txt");
    }

    SetProcessDPIAware();
    timeBeginPeriod(1);  // точный SDL_Delay(1)
    struct TimerResolutionGuard{HANDLE& timer;~TimerResolutionGuard(){if(timer){CloseHandle(timer);timer=nullptr;}timeEndPeriod(1);}} timerGuard{g_timer};
    g_timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    // DualShock 4 и DualSense по HID: расширенные отчёты нужны для световой панели, вибрации и тачпада
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4_RUMBLE, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_HAPTIC) != 0) {
        MessageBoxA(nullptr, SDL_GetError(), "pad2steam", MB_ICONERROR);
        return 1;
    }

    g.baseDir = exeDir;
    g.dataDir = dataDir;
    g.settingsPath = dataDir / "settings.ini";
    g.profilesDir = dataDir / "profiles";
    {
        std::error_code ec;
        fs::create_directories(dataDir, ec);
        // перенос настроек из старой версии (рядом с exe)
        if (!fs::exists(g.settingsPath, ec) && fs::exists(exeDir / "settings.ini", ec))
            fs::copy_file(exeDir / "settings.ini", g.settingsPath, ec);
    }
    loadHidden(dataDir / "hidden.txt");

    float dpi = 96.0f;
    SDL_GetDisplayDPI(0, &dpi, nullptr, nullptr);
    g.scale = std::clamp(dpi / 96.0f, 1.0f, 3.0f);

    SDL_Window* win = SDL_CreateWindow("Pad2System", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, (int)(1180 * g.scale),
                                       (int)(810 * g.scale), SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!win) {
        MessageBoxA(nullptr, SDL_GetError(), "pad2steam", MB_ICONERROR);
        return 1;
    }
    SDL_SetWindowMinimumSize(win, (int)(1000 * g.scale), (int)(700 * g.scale));
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);  // без vsync: цикл геймпада не блокируется
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) {
        MessageBoxA(nullptr, SDL_GetError(), "pad2steam", MB_ICONERROR);
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigNavCursorVisibleAuto = true;
    io.ConfigNavCursorVisibleAlways = false;
    io.IniFilename = nullptr;
    ImFont* font = nullptr;
    const char* regular = "C:\\Windows\\Fonts\\segoeui.ttf";
    const char* semibold = "C:\\Windows\\Fonts\\seguisb.ttf";
    if (fs::exists(regular)) font = io.Fonts->AddFontFromFileTTF(regular, 18.0f * g.scale, nullptr, kGlyphRanges);
    if (!font) font = io.Fonts->AddFontDefault();
    if (fs::exists(regular))
        U.fontSmall = io.Fonts->AddFontFromFileTTF(regular, 12.5f * g.scale, nullptr, kGlyphRanges);
    if (!U.fontSmall) U.fontSmall = font;
    const char* titlePath = fs::exists(semibold) ? semibold : regular;
    if (fs::exists(titlePath)) U.fontTitle = io.Fonts->AddFontFromFileTTF(titlePath, 28.0f * g.scale, nullptr, kGlyphRanges);
    if (!U.fontTitle) U.fontTitle = font;
    applyTheme(g.scale);
    ImGui_ImplSDL2_InitForSDLRenderer(win, ren);
    ImGui_ImplSDLRenderer2_Init(ren);

    // настройки и устройства
    loadSettings(g.s, g.settingsPath);
    U.segAnim = (float)g.s.mode;
    applyPerformance(g.s.lowLatency);
    SDL_GameControllerAddMappingsFromFile((g.baseDir / "gamecontrollerdb.txt").string().c_str());
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_IsGameController(i)) addDevice(i);
    logf("pad2steam запущен");

    // если в прошлый раз программа закрылась аварийно — возвращаем скрытые геймпады
    if (g_hiddenCount.load() > 0) g_worker.post("Возвращаю геймпад", [] { hhUnhideAll(); });
    sysRefreshAsync();
    if (g.s.autostart) startEmu();

    bool running = true;
    Uint64 lastDraw = 0;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            ImGui_ImplSDL2_ProcessEvent(&e);
            if (e.type == SDL_QUIT) running = false;
            else if (e.type == SDL_CONTROLLERDEVICEADDED) addDevice(e.cdevice.which);
            else if (e.type == SDL_CONTROLLERDEVICEREMOVED) removeDevice(e.cdevice.which);
        }

        tick();  // чтение и отправка состояния — каждую итерацию (~1000 Гц)
        if (g_startAfterHide.exchange(false) && g.starting) startEmuNow();
        ensureSlotEmus();

        Uint64 now = SDL_GetTicks64();
        if (g.dirty && now >= g.dirtyAt && now - g.dirtyAt > 800) {
            if (saveSettings(g.s, g.settingsPath)) {
                g.dirty = false;
            } else {
                logf("Не удалось сохранить настройки; повтор через 2 секунды");
                g.dirtyAt = now + 2000;
            }
        }

        bool minimized = (SDL_GetWindowFlags(win) & SDL_WINDOW_MINIMIZED) != 0;
        // интерфейс в фоне перерисовываем реже, чтобы не отнимать время у опроса геймпада
        const bool focused = (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) != 0;
        g.winFocused = focused;
        if (!minimized && now - lastDraw >= (focused ? 16u : 66u)) {
            lastDraw = now;
            ImGui_ImplSDLRenderer2_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
            drawUI();
            ImGui::Render();
            SDL_SetRenderDrawColor(ren, 18, 20, 28, 255);
            SDL_RenderClear(ren);
            ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), ren);
            SDL_RenderPresent(ren);
        }
        perfLoopTick(loopSleep());
    }

    SDL_HideWindow(win);
    if (!saveSettings(g.s, g.settingsPath))
        logf("Не удалось сохранить настройки при завершении приложения");
    stopEmu();               // вернёт скрытые геймпады фоновой задачей
    g_worker.shutdown();     // дожидаемся окончания фоновых задач
    for (auto& d : g.devs) SDL_GameControllerClose(d.gc);
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}