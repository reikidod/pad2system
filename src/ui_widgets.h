// ui_widgets.h — визуальные виджеты pad2steam (без зависимостей от Windows и SDL):
//   * drawGamepad  — геймпад по центру окна с подсветкой нажатых кнопок и кликами по кнопкам
//   * navSidebar   — боковое меню с анимацией
//   * segmented    — переключатель из двух вариантов
//   * иконки меню
#pragma once
#include <cstring>
#include "imgui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace ui {

// Индексы кнопок совпадают с SDL_GameControllerButton
enum PadBtn {
    PB_A = 0, PB_B, PB_X, PB_Y, PB_BACK, PB_GUIDE, PB_START, PB_LSTICK, PB_RSTICK,
    PB_LB, PB_RB, PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT,
    PB_MISC1, PB_P1, PB_P2, PB_P3, PB_P4, PB_TOUCH, PB_COUNT
};

// ---------------------------------------------------------------- цвета

inline ImU32 rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

inline ImU32 mix(ImU32 a, ImU32 b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto ch = [&](int sh) {
        float x = (float)((a >> sh) & 255), y = (float)((b >> sh) & 255);
        return (ImU32)(x + (y - x) * t + 0.5f) << sh;
    };
    return ch(0) | ch(8) | ch(16) | ch(24);
}

inline ImU32 alpha(ImU32 c, float k) {
    ImU32 a = (ImU32)(((c >> 24) & 255) * std::clamp(k, 0.0f, 1.0f) + 0.5f);
    return (c & 0x00FFFFFFu) | (a << 24);
}

inline ImVec4 toVec4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

namespace col {
static const ImU32 bg        = IM_COL32(18, 20, 28, 255);
static const ImU32 side      = IM_COL32(24, 27, 37, 255);
static const ImU32 panel     = IM_COL32(31, 35, 48, 255);
static const ImU32 panelHi   = IM_COL32(40, 45, 62, 255);
static const ImU32 line      = IM_COL32(58, 64, 86, 255);
static const ImU32 text      = IM_COL32(226, 230, 242, 255);
static const ImU32 muted     = IM_COL32(157, 166, 190, 255);
static const ImU32 accent    = IM_COL32(79, 156, 255, 255);
static const ImU32 good      = IM_COL32(72, 199, 128, 255);
static const ImU32 warn      = IM_COL32(246, 183, 60, 255);
static const ImU32 bad       = IM_COL32(240, 96, 96, 255);
static const ImU32 bodyFill  = IM_COL32(57, 64, 84, 255);
static const ImU32 bodyEdge  = IM_COL32(126, 137, 170, 255);
static const ImU32 part      = IM_COL32(26, 28, 40, 255);
static const ImU32 partEdge  = IM_COL32(112, 123, 156, 255);
}  // namespace col

// ---------------------------------------------------------------- геймпад

struct PadViewState {
    float glow[PB_COUNT] = {};   // плавная подсветка (0..1) для каждой кнопки
    float hover[PB_COUNT] = {};  // плавная подсветка при наведении
};

struct PadViewIn {
    bool down[PB_COUNT] = {};      // физически нажатые кнопки
    int sendAs[PB_COUNT] = {};     // во что переназначена каждая кнопка
    float lx = 0, ly = 0, rx = 0, ry = 0;  // стики после обработки, -1..1 (вверх = минус)
    float lt = 0, rt = 0;          // триггеры 0..1
    bool ps = false;               // раскладка DualShock (иначе Xbox)
    bool connected = false;
    bool hasLed = false;           // рисовать световую панель
    ImU32 led = 0;
    bool tpDown[2] = {false, false};
    float tpX[2] = {0, 0}, tpY[2] = {0, 0};
    const char* caption = "";      // подпись под геймпадом
    float scale = 1.0f;
    bool interactive = true;
};

struct PadViewOut {
    int hovered = -1;  // индекс кнопки под курсором
    int clicked = -1;  // индекс кнопки, по которой кликнули
};

inline void textCentered(ImDrawList* dl, ImVec2 c, const char* t, float size, ImU32 color) {
    ImFont* f = ImGui::GetFont();
    ImVec2 s = f->CalcTextSizeA(size, FLT_MAX, 0.0f, t);
    dl->AddText(f, size, ImVec2(c.x - s.x * 0.5f, c.y - s.y * 0.5f), color, t);
}

inline PadViewOut drawGamepad(const char* id, PadViewState& st, const PadViewIn& in, float W) {
    PadViewOut out;
    const float sc = in.scale;
    const float H = W * 0.60f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float dt = ImGui::GetIO().DeltaTime;
    const float k = 1.0f - std::exp(-dt * 24.0f);

    auto P = [&](float fx, float fy) { return ImVec2(o.x + fx * W, o.y + fy * H); };
    auto R = [&](float f) { return f * W; };

    ImGui::PushID(id);

    for (int b = 0; b < PB_COUNT; ++b) {
        float target = (in.connected && in.down[b]) ? 1.0f : 0.0f;
        st.glow[b] += (target - st.glow[b]) * k;
    }

    // ---- корпус
    auto capsule = [&](ImVec2 a, ImVec2 b, float r, ImU32 c) {
        const int steps = 18;
        for (int i = 0; i <= steps; ++i) {
            float t = (float)i / steps;
            dl->AddCircleFilled(ImVec2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t), r, c, 40);
        }
    };
    auto body = [&](float grow, ImU32 c) {
        ImVec2 a = P(0.17f, 0.20f), b = P(0.83f, 0.74f);
        dl->AddRectFilled(ImVec2(a.x - grow, a.y - grow), ImVec2(b.x + grow, b.y + grow), c, R(0.10f) + grow);
        capsule(P(0.235f, 0.52f), P(0.130f, 0.82f), R(0.100f) + grow, c);
        capsule(P(0.765f, 0.52f), P(0.870f, 0.82f), R(0.100f) + grow, c);
    };
    // мягкая тень
    for (int i = 3; i >= 1; --i) {
        ImVec2 a = P(0.17f, 0.20f), b = P(0.83f, 0.74f);
        float g = i * 5.0f * sc;
        dl->AddRectFilled(ImVec2(a.x - g, a.y - g + 6 * sc), ImVec2(b.x + g, b.y + g + 6 * sc), rgba(0, 0, 0, 14), R(0.10f) + g);
    }
    body(2.0f * sc, col::bodyEdge);
    body(0.0f, col::bodyFill);
    // лёгкий блик на верхней грани
    dl->AddRectFilled(P(0.21f, 0.205f), P(0.79f, 0.225f), rgba(255, 255, 255, 10), R(0.01f));

    // ---- вспомогательные
    auto hit = [&](int btn, ImVec2 a, ImVec2 b, const char* label) -> bool {
        if (!in.interactive) return false;
        ImGui::SetCursorScreenPos(a);
        ImGui::InvisibleButton(label, ImVec2(std::max(b.x - a.x, 4.0f), std::max(b.y - a.y, 4.0f)));
        bool hv = ImGui::IsItemHovered();
        if (hv) out.hovered = btn;
        if (ImGui::IsItemClicked()) out.clicked = btn;
        st.hover[btn] += ((hv ? 1.0f : 0.0f) - st.hover[btn]) * k;
        return hv;
    };
    auto badge = [&](int btn, ImVec2 p) {
        if (in.sendAs[btn] != btn) {
            dl->AddCircleFilled(p, 5.5f * sc, col::bg, 16);
            dl->AddCircleFilled(p, 4.0f * sc, col::warn, 16);
        }
    };
    auto glowRing = [&](ImVec2 c, float r, float g, ImU32 color) {
        if (g < 0.02f) return;
        dl->AddCircleFilled(c, r + 10 * sc * g, alpha(color, 0.10f * g), 40);
        dl->AddCircle(c, r + 3 * sc + 3 * sc * g, alpha(color, 0.65f * g), 40, 2.5f * sc);
    };
    auto hoverRing = [&](ImVec2 c, float r, int btn) {
        float h = st.hover[btn];
        if (h > 0.02f) dl->AddCircle(c, r + 3.5f * sc, rgba(255, 255, 255, (int)(150 * h)), 40, 1.5f * sc);
    };
    auto hoverRect = [&](ImVec2 a, ImVec2 b, float rounding, int btn) {
        float h = st.hover[btn];
        if (h > 0.02f)
            dl->AddRect(ImVec2(a.x - 2 * sc, a.y - 2 * sc), ImVec2(b.x + 2 * sc, b.y + 2 * sc), rgba(255, 255, 255, (int)(150 * h)),
                        rounding, 0, 1.5f * sc);
    };
    const float tsz = 13.0f * sc;

    // ---- триггеры (аналоговые)
    for (int side = 0; side < 2; ++side) {
        float x0 = side == 0 ? 0.19f : 0.68f, x1 = x0 + 0.13f;
        ImVec2 a = P(x0, 0.0f), b = P(x1, 0.085f);
        float v = side == 0 ? in.lt : in.rt;
        dl->AddRectFilled(a, b, col::part, R(0.012f));
        float fillH = (b.y - a.y) * std::clamp(v, 0.0f, 1.0f);
        if (fillH > 0.5f) {
            dl->PushClipRect(ImVec2(a.x, b.y - fillH), b, true);
            dl->AddRectFilled(a, b, mix(col::accent, rgba(255, 255, 255), 0.0f), R(0.012f));
            dl->PopClipRect();
        }
        dl->AddRect(a, b, col::partEdge, R(0.012f), 0, 1.3f * sc);
        char lab[8];
        std::snprintf(lab, sizeof lab, "%s", in.ps ? (side == 0 ? "L2" : "R2") : (side == 0 ? "LT" : "RT"));
        textCentered(dl, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), lab, tsz, v > 0.5f ? rgba(10, 20, 40) : col::muted);
        if (v > 0.02f) {
            char pct[8];
            std::snprintf(pct, sizeof pct, "%d%%", (int)std::lround(v * 100.0f));
            textCentered(dl, ImVec2((a.x + b.x) * 0.5f, a.y - 9 * sc), pct, 11.0f * sc, alpha(col::accent, 0.9f));
        }
    }

    // ---- плечевые кнопки (LB/RB, L1/R1)
    for (int side = 0; side < 2; ++side) {
        int btn = side == 0 ? PB_LB : PB_RB;
        float x0 = side == 0 ? 0.16f : 0.66f, x1 = x0 + 0.18f;
        ImVec2 a = P(x0, 0.10f), b = P(x1, 0.185f);
        hit(btn, a, b, side == 0 ? "lb" : "rb");
        float g = st.glow[btn];
        dl->AddRectFilled(a, b, mix(col::part, col::accent, g), R(0.014f));
        dl->AddRect(a, b, mix(col::partEdge, col::accent, g), R(0.014f), 0, 1.3f * sc);
        if (g > 0.02f) dl->AddRect(a, b, alpha(col::accent, 0.5f * g), R(0.014f), 0, 5.0f * sc);
        hoverRect(a, b, R(0.014f), btn);
        const char* lab = in.ps ? (side == 0 ? "L1" : "R1") : (side == 0 ? "LB" : "RB");
        textCentered(dl, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), lab, tsz, g > 0.5f ? rgba(10, 20, 40) : col::muted);
        badge(btn, ImVec2(b.x - 4 * sc, a.y + 2 * sc));
    }

    // ---- стики
    auto stick = [&](ImVec2 c, float ax, float ay, int btn, const char* label) {
        float r = R(0.062f);
        hit(btn, ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), label);
        float g = st.glow[btn];
        glowRing(c, r, g, col::accent);
        dl->AddCircleFilled(c, r, col::part, 48);
        dl->AddCircle(c, r, col::partEdge, 48, 2.0f * sc);
        dl->AddCircle(c, r * 0.62f, rgba(255, 255, 255, 12), 40, 1.0f * sc);
        float len = std::sqrt(ax * ax + ay * ay);
        float cl = len > 1.0f ? 1.0f / len : 1.0f;
        ImVec2 t(c.x + ax * cl * r * 0.42f, c.y + ay * cl * r * 0.42f);
        if (len > 0.05f) dl->AddLine(c, t, alpha(col::accent, 0.7f), 3.0f * sc);
        float tr = r * 0.66f;
        dl->AddCircleFilled(ImVec2(t.x, t.y + 2 * sc), tr, rgba(0, 0, 0, 70), 40);
        dl->AddCircleFilled(t, tr, mix(rgba(64, 70, 94), col::accent, g), 40);
        dl->AddCircle(t, tr, mix(rgba(120, 128, 160), rgba(255, 255, 255), g), 40, 1.6f * sc);
        dl->AddCircle(t, tr * 0.55f, rgba(0, 0, 0, 50), 32, 1.2f * sc);
        hoverRing(c, r, btn);
        badge(btn, ImVec2(c.x + r * 0.8f, c.y - r * 0.8f));
    };

    // ---- крестовина
    auto dpad = [&](ImVec2 c) {
        float t = R(0.027f), L = R(0.056f);
        struct Arm { int btn; ImVec2 a, b; const char* id; };
        Arm arms[4] = {
            {PB_UP, ImVec2(c.x - t / 2, c.y - L), ImVec2(c.x + t / 2, c.y), "up"},
            {PB_DOWN, ImVec2(c.x - t / 2, c.y), ImVec2(c.x + t / 2, c.y + L), "down"},
            {PB_LEFT, ImVec2(c.x - L, c.y - t / 2), ImVec2(c.x, c.y + t / 2), "left"},
            {PB_RIGHT, ImVec2(c.x, c.y - t / 2), ImVec2(c.x + L, c.y + t / 2), "right"},
        };
        dl->AddCircleFilled(c, L + 6 * sc, rgba(0, 0, 0, 38), 40);
        dl->AddRectFilled(ImVec2(c.x - t / 2, c.y - t / 2), ImVec2(c.x + t / 2, c.y + t / 2), col::part);
        for (auto& a : arms) {
            hit(a.btn, a.a, a.b, a.id);
            float g = st.glow[a.btn];
            dl->AddRectFilled(a.a, a.b, mix(col::part, col::accent, g), R(0.006f));
            dl->AddRect(a.a, a.b, mix(col::partEdge, col::accent, g), R(0.006f), 0, 1.4f * sc);
            if (g > 0.02f) dl->AddRect(a.a, a.b, alpha(col::accent, 0.5f * g), R(0.006f), 0, 5.0f * sc);
            hoverRect(a.a, a.b, R(0.006f), a.btn);
            // стрелка
            ImVec2 m((a.a.x + a.b.x) * 0.5f, (a.a.y + a.b.y) * 0.5f);
            float s = R(0.007f);
            ImVec2 p1, p2, p3;
            if (a.btn == PB_UP) { p1 = ImVec2(m.x, m.y - s); p2 = ImVec2(m.x - s, m.y + s); p3 = ImVec2(m.x + s, m.y + s); }
            else if (a.btn == PB_DOWN) { p1 = ImVec2(m.x, m.y + s); p2 = ImVec2(m.x - s, m.y - s); p3 = ImVec2(m.x + s, m.y - s); }
            else if (a.btn == PB_LEFT) { p1 = ImVec2(m.x - s, m.y); p2 = ImVec2(m.x + s, m.y - s); p3 = ImVec2(m.x + s, m.y + s); }
            else { p1 = ImVec2(m.x + s, m.y); p2 = ImVec2(m.x - s, m.y - s); p3 = ImVec2(m.x - s, m.y + s); }
            dl->AddTriangleFilled(p1, p2, p3, g > 0.5f ? rgba(10, 20, 40) : alpha(col::muted, 0.8f));
            badge(a.btn, ImVec2(a.b.x - 2 * sc, a.a.y + 2 * sc));
        }
    };

    // ---- кнопки A B X Y / ✕ ○ □ △
    auto faceBtn = [&](int btn, ImVec2 c, ImU32 color, const char* xboxLabel, int psShape) {
        float r = R(0.031f);
        hit(btn, ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), xboxLabel);
        float g = st.glow[btn];
        glowRing(c, r, g, color);
        dl->AddCircleFilled(c, r, mix(col::part, color, g * 0.92f), 40);
        dl->AddCircle(c, r, mix(col::partEdge, color, std::max(0.45f, g)), 40, 1.8f * sc);
        ImU32 lc = g > 0.5f ? rgba(10, 14, 24) : color;
        if (!in.ps) {
            textCentered(dl, c, xboxLabel, 17.0f * sc, lc);
        } else {
            float s = r * 0.46f, th = 2.0f * sc;
            if (psShape == 0) {  // крест
                dl->AddLine(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), lc, th);
                dl->AddLine(ImVec2(c.x - s, c.y + s), ImVec2(c.x + s, c.y - s), lc, th);
            } else if (psShape == 1) {  // круг
                dl->AddCircle(c, s * 1.05f, lc, 28, th);
            } else if (psShape == 2) {  // квадрат
                dl->AddRect(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), lc, 0, 0, th);
            } else {  // треугольник
                dl->AddTriangle(ImVec2(c.x, c.y - s * 1.15f), ImVec2(c.x - s * 1.1f, c.y + s * 0.85f),
                                ImVec2(c.x + s * 1.1f, c.y + s * 0.85f), lc, th);
            }
        }
        hoverRing(c, r, btn);
        badge(btn, ImVec2(c.x + r * 0.85f, c.y - r * 0.85f));
    };

    // ---- раскладка зависит от режима: Xbox или PlayStation
    ImVec2 faceC = P(0.745f, 0.38f);
    if (!in.ps) {
        stick(P(0.27f, 0.38f), in.lx, in.ly, PB_LSTICK, "ls");
        dpad(P(0.375f, 0.62f));
        stick(P(0.625f, 0.62f), in.rx, in.ry, PB_RSTICK, "rs");
    } else {
        dpad(P(0.27f, 0.38f));
        stick(P(0.375f, 0.62f), in.lx, in.ly, PB_LSTICK, "ls");
        stick(P(0.625f, 0.62f), in.rx, in.ry, PB_RSTICK, "rs");
    }
    float d = R(0.052f);
    faceBtn(PB_Y, ImVec2(faceC.x, faceC.y - d), in.ps ? rgba(86, 214, 170) : rgba(247, 205, 70), "Y", 3);
    faceBtn(PB_A, ImVec2(faceC.x, faceC.y + d), in.ps ? rgba(110, 150, 255) : rgba(84, 208, 120), "A", 0);
    faceBtn(PB_X, ImVec2(faceC.x - d, faceC.y), in.ps ? rgba(236, 140, 210) : rgba(96, 150, 250), "X", 2);
    faceBtn(PB_B, ImVec2(faceC.x + d, faceC.y), rgba(240, 92, 92), "B", 1);

    // ---- центральные кнопки
    auto smallBtn = [&](int btn, ImVec2 c, float r, const char* label, const char* cap, bool pill) {
        float g;
        if (pill) {
            ImVec2 a(c.x - r * 0.55f, c.y - r * 1.5f), b(c.x + r * 0.55f, c.y + r * 1.5f);
            hit(btn, a, b, label);
            g = st.glow[btn];
            dl->AddRectFilled(a, b, mix(col::part, col::accent, g), r);
            dl->AddRect(a, b, mix(col::partEdge, col::accent, g), r, 0, 1.4f * sc);
            if (g > 0.02f) dl->AddRect(a, b, alpha(col::accent, 0.5f * g), r, 0, 5.0f * sc);
            hoverRect(a, b, r, btn);
            badge(btn, ImVec2(b.x, a.y));
        } else {
            hit(btn, ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), label);
            g = st.glow[btn];
            glowRing(c, r, g, col::accent);
            dl->AddCircleFilled(c, r, mix(col::part, col::accent, g), 32);
            dl->AddCircle(c, r, mix(col::partEdge, col::accent, g), 32, 1.5f * sc);
            hoverRing(c, r, btn);
            badge(btn, ImVec2(c.x + r * 0.8f, c.y - r * 0.8f));
        }
        if (cap && *cap) textCentered(dl, ImVec2(c.x, c.y + (pill ? r * 2.4f : r + 9 * sc)), cap, 10.5f * sc, col::muted);
    };
    if (!in.ps) {
        smallBtn(PB_BACK, P(0.435f, 0.395f), R(0.0135f), "back", "BACK", false);
        smallBtn(PB_START, P(0.565f, 0.395f), R(0.0135f), "start", "START", false);
        // кнопка Guide с логотипом
        ImVec2 c = P(0.5f, 0.265f);
        float r = R(0.024f);
        hit(PB_GUIDE, ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), "guide");
        float g = st.glow[PB_GUIDE];
        glowRing(c, r, g, col::good);
        dl->AddCircleFilled(c, r, mix(col::part, col::good, g * 0.9f), 40);
        dl->AddCircle(c, r, mix(col::partEdge, col::good, std::max(0.4f, g)), 40, 1.8f * sc);
        dl->AddCircle(c, r * 0.55f, g > 0.5f ? rgba(10, 20, 14) : alpha(col::good, 0.85f), 28, 1.8f * sc);
        dl->AddLine(ImVec2(c.x - r * 0.4f, c.y - r * 0.4f), ImVec2(c.x + r * 0.4f, c.y + r * 0.4f),
                    g > 0.5f ? rgba(10, 20, 14) : alpha(col::good, 0.85f), 1.8f * sc);
        dl->AddLine(ImVec2(c.x + r * 0.4f, c.y - r * 0.4f), ImVec2(c.x - r * 0.4f, c.y + r * 0.4f),
                    g > 0.5f ? rgba(10, 20, 14) : alpha(col::good, 0.85f), 1.8f * sc);
        hoverRing(c, r, PB_GUIDE);
        badge(PB_GUIDE, ImVec2(c.x + r * 0.8f, c.y - r * 0.8f));
    } else {
        smallBtn(PB_BACK, P(0.325f, 0.275f), R(0.0105f), "share", "SHARE", true);
        smallBtn(PB_START, P(0.675f, 0.275f), R(0.0105f), "options", "OPTIONS", true);
        // кнопка PS
        ImVec2 c = P(0.5f, 0.575f);
        float r = R(0.020f);
        hit(PB_GUIDE, ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), "ps");
        float g = st.glow[PB_GUIDE];
        glowRing(c, r, g, col::accent);
        dl->AddCircleFilled(c, r, mix(col::part, col::accent, g * 0.9f), 40);
        dl->AddCircle(c, r, mix(col::partEdge, col::accent, std::max(0.4f, g)), 40, 1.8f * sc);
        textCentered(dl, c, "PS", 12.0f * sc, g > 0.5f ? rgba(10, 20, 40) : col::muted);
        hoverRing(c, r, PB_GUIDE);
        badge(PB_GUIDE, ImVec2(c.x + r * 0.8f, c.y - r * 0.8f));

        // тачпад
        ImVec2 a = P(0.395f, 0.225f), b = P(0.605f, 0.445f);
        hit(PB_TOUCH, a, b, "touchpad");
        float gt = st.glow[PB_TOUCH];
        dl->AddRectFilled(a, b, mix(col::part, rgba(40, 70, 120), gt), R(0.018f));
        dl->AddRect(a, b, mix(col::partEdge, col::accent, gt), R(0.018f), 0, 1.6f * sc);
        if (gt > 0.02f) dl->AddRect(a, b, alpha(col::accent, 0.5f * gt), R(0.018f), 0, 5.0f * sc);
        hoverRect(a, b, R(0.018f), PB_TOUCH);
        textCentered(dl, ImVec2((a.x + b.x) * 0.5f, b.y - 11 * sc), "TOUCHPAD", 10.0f * sc, col::muted);
        for (int f = 0; f < 2; ++f) {
            if (!in.tpDown[f]) continue;
            ImVec2 fp(a.x + std::clamp(in.tpX[f], 0.0f, 1.0f) * (b.x - a.x), a.y + std::clamp(in.tpY[f], 0.0f, 1.0f) * (b.y - a.y));
            ImU32 fc = f == 0 ? col::accent : col::warn;
            dl->AddCircleFilled(fp, 13 * sc, alpha(fc, 0.22f), 28);
            dl->AddCircleFilled(fp, 7 * sc, fc, 24);
        }
        badge(PB_TOUCH, ImVec2(b.x - 3 * sc, a.y + 3 * sc));
    }

    // ---- световая панель
    if (in.hasLed) {
        ImVec2 a = P(0.405f, 0.195f), b = P(0.595f, 0.195f);
        for (int i = 4; i >= 1; --i) dl->AddLine(a, b, alpha(in.led, 0.07f * (5 - i)), (3.0f + i * 3.0f) * sc);
        dl->AddLine(a, b, in.led, 3.5f * sc);
    }

    // ---- подпись под геймпадом
    ImVec2 cap = P(0.5f, 0.90f);
    if (in.connected && in.caption && *in.caption) {
        textCentered(dl, cap, in.caption, 14.0f * sc, col::muted);
    }

    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(W, H));
    ImGui::PopID();
    return out;
}

// ---------------------------------------------------------------- иконки меню

inline void drawIcon(ImDrawList* dl, int icon, ImVec2 c, float s, ImU32 color, float th) {
    switch (icon) {
        case 0: {  // геймпад
            dl->AddRect(ImVec2(c.x - s * 0.62f, c.y - s * 0.34f), ImVec2(c.x + s * 0.62f, c.y + s * 0.34f), color, s * 0.3f, 0, th);
            dl->AddLine(ImVec2(c.x - s * 0.36f, c.y), ImVec2(c.x - s * 0.12f, c.y), color, th);
            dl->AddLine(ImVec2(c.x - s * 0.24f, c.y - s * 0.12f), ImVec2(c.x - s * 0.24f, c.y + s * 0.12f), color, th);
            dl->AddCircleFilled(ImVec2(c.x + s * 0.25f, c.y - s * 0.06f), th * 0.9f, color, 12);
            dl->AddCircleFilled(ImVec2(c.x + s * 0.40f, c.y + s * 0.08f), th * 0.9f, color, 12);
            break;
        }
        case 1: {  // кнопки
            float r = s * 0.17f, d = s * 0.34f;
            dl->AddCircle(ImVec2(c.x, c.y - d), r, color, 16, th);
            dl->AddCircle(ImVec2(c.x, c.y + d), r, color, 16, th);
            dl->AddCircle(ImVec2(c.x - d, c.y), r, color, 16, th);
            dl->AddCircleFilled(ImVec2(c.x + d, c.y), r * 1.05f, color, 16);
            break;
        }
        case 2: {  // стики
            dl->AddCircle(c, s * 0.62f, color, 28, th);
            dl->AddCircleFilled(ImVec2(c.x + s * 0.16f, c.y - s * 0.12f), s * 0.24f, color, 20);
            break;
        }
        case 3: {  // световая панель
            dl->AddLine(ImVec2(c.x - s * 0.55f, c.y + s * 0.2f), ImVec2(c.x + s * 0.55f, c.y + s * 0.2f), color, th * 2.0f);
            for (int i = -2; i <= 2; ++i) {
                float x = c.x + i * s * 0.26f, h = (i == 0 ? 0.52f : (std::abs(i) == 1 ? 0.40f : 0.26f)) * s;
                dl->AddLine(ImVec2(x, c.y - h + s * 0.0f), ImVec2(x, c.y - s * 0.05f), color, th * 0.8f);
            }
            break;
        }
        case 4: {  // тачпад
            dl->AddRect(ImVec2(c.x - s * 0.6f, c.y - s * 0.42f), ImVec2(c.x + s * 0.6f, c.y + s * 0.42f), color, s * 0.14f, 0, th);
            dl->AddCircleFilled(ImVec2(c.x + s * 0.1f, c.y + s * 0.02f), s * 0.17f, color, 18);
            dl->AddCircle(ImVec2(c.x + s * 0.1f, c.y + s * 0.02f), s * 0.3f, alpha(color, 0.55f), 20, th * 0.8f);
            break;
        }
        case 5: {  // профили
            for (int i = -1; i <= 1; ++i) {
                float y = c.y + i * s * 0.34f;
                dl->AddRectFilled(ImVec2(c.x - s * 0.58f, y - s * 0.07f), ImVec2(c.x - s * 0.42f, y + s * 0.07f), color, 2.0f);
                dl->AddLine(ImVec2(c.x - s * 0.24f, y), ImVec2(c.x + s * 0.58f, y), color, th);
            }
            break;
        }
        case 6: {  // система (шестерёнка)
            dl->AddCircle(c, s * 0.34f, color, 24, th);
            for (int i = 0; i < 8; ++i) {
                float a = i * 3.14159265f / 4.0f;
                dl->AddLine(ImVec2(c.x + std::cos(a) * s * 0.44f, c.y + std::sin(a) * s * 0.44f),
                            ImVec2(c.x + std::cos(a) * s * 0.62f, c.y + std::sin(a) * s * 0.62f), color, th * 1.6f);
            }
            break;
        }
        case 9: {  // обновление: круговой цикл со стрелкой
            const float radius = s * 0.43f;
            const float start = -2.35f;
            const float finish = 3.75f;
            dl->PathArcTo(c, radius, start, finish, 32);
            dl->PathStroke(color, false, th * 1.25f);
            const ImVec2 tip(c.x + std::cos(start) * radius, c.y + std::sin(start) * radius);
            const float angle = start + 1.15f;
            const ImVec2 back(c.x + std::cos(angle) * radius, c.y + std::sin(angle) * radius);
            const ImVec2 tangent(-std::sin(start), std::cos(start));
            const ImVec2 normal(std::cos(start), std::sin(start));
            const ImVec2 p1(tip.x - tangent.x * s * 0.16f + normal.x * s * 0.10f,
                            tip.y - tangent.y * s * 0.16f + normal.y * s * 0.10f);
            const ImVec2 p2(tip.x - tangent.x * s * 0.16f - normal.x * s * 0.10f,
                            tip.y - tangent.y * s * 0.16f - normal.y * s * 0.10f);
            dl->AddTriangleFilled(tip, p1, p2, color);
            break;
        }
        case 8: {  // клавиатура
            dl->AddRect(ImVec2(c.x - s * 0.66f, c.y - s * 0.40f), ImVec2(c.x + s * 0.66f, c.y + s * 0.40f), color, s * 0.14f, 0, th);
            for (int r = 0; r < 2; ++r)
                for (int k = 0; k < 4; ++k) {
                    float x = c.x - s * 0.42f + k * s * 0.28f, y = c.y - s * 0.16f + r * s * 0.22f;
                    dl->AddRectFilled(ImVec2(x - s * 0.06f, y - s * 0.05f), ImVec2(x + s * 0.06f, y + s * 0.05f), color);
                }
            dl->AddLine(ImVec2(c.x - s * 0.34f, c.y + s * 0.22f), ImVec2(c.x + s * 0.34f, c.y + s * 0.22f), color, th);
            break;
        }
        default: {  // журнал
            dl->AddRect(ImVec2(c.x - s * 0.46f, c.y - s * 0.6f), ImVec2(c.x + s * 0.46f, c.y + s * 0.6f), color, 3.0f, 0, th);
            for (int i = -1; i <= 1; ++i)
                dl->AddLine(ImVec2(c.x - s * 0.26f, c.y + i * s * 0.28f), ImVec2(c.x + s * 0.26f, c.y + i * s * 0.28f), color, th);
            break;
        }
    }
}

// ---------------------------------------------------------------- боковое меню

struct NavItem {
    const char* label;
    int icon;
    int badge;  // 0 — нет, 1 — предупреждение, 2 — ошибка
    const char* group;
};

struct NavAnim {
    float hover[16] = {};
    float sel[16] = {};
};

// возвращает индекс нажатого пункта или -1
inline int navSidebar(const char* id, const NavItem* items, int n, int selected, NavAnim& an, float scale) {
    int clicked = -1;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float dt = ImGui::GetIO().DeltaTime;
    const float k = 1.0f - std::exp(-dt * 16.0f);
    const float w = ImGui::GetContentRegionAvail().x;
    const float h = 41.0f * scale;
    const float rowGap = 2.0f * scale;
    ImGui::PushID(id);

    const char* lastGroup = nullptr;
    for (int i = 0; i < n; ++i) {
        const bool newGroup = items[i].group &&
            (!lastGroup || std::strcmp(lastGroup, items[i].group) != 0);

        if (newGroup) {
            ImGui::Dummy(ImVec2(1.0f, lastGroup ? 7.0f * scale : 3.0f * scale));
            const float groupFontSize = 12.5f * scale;
            const ImVec2 groupPos = ImGui::GetCursorScreenPos();
            dl->AddText(ImGui::GetFont(), groupFontSize,
                        ImVec2(groupPos.x + 15.0f * scale, groupPos.y),
                        col::muted, items[i].group);
            ImGui::Dummy(ImVec2(1.0f, groupFontSize + 3.0f * scale));
            lastGroup = items[i].group;
        }

        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(i);
        ImGui::InvisibleButton("item", ImVec2(w, h));
        const bool hv = ImGui::IsItemHovered();
        const bool focused = ImGui::GetIO().NavActive && ImGui::IsItemFocused();
        if (ImGui::IsItemClicked()) clicked = i;
        ImGui::PopID();

        an.hover[i] += ((hv ? 1.0f : 0.0f) - an.hover[i]) * k;
        an.sel[i] += ((i == selected ? 1.0f : 0.0f) - an.sel[i]) * k;
        const float hvv = an.hover[i], sl = an.sel[i];

        const ImVec2 a(p.x, p.y), b(p.x + w, p.y + h);
        const float bgA = 0.075f * hvv + 0.17f * sl;
        if (bgA > 0.003f) dl->AddRectFilled(a, b, alpha(col::accent, bgA), 8.0f * scale);
        if (sl > 0.02f) {
            const float bh = h * 0.56f * sl;
            dl->AddRectFilled(ImVec2(a.x, (a.y + b.y) * 0.5f - bh * 0.5f),
                              ImVec2(a.x + 3.0f * scale, (a.y + b.y) * 0.5f + bh * 0.5f),
                              col::accent, 2.0f * scale);
        }
        if (focused) {
            dl->AddRect(ImVec2(a.x + 0.5f * scale, a.y + 0.5f * scale),
                        ImVec2(b.x - 0.5f * scale, b.y - 0.5f * scale),
                        alpha(col::accent, 0.24f), 7.0f * scale, 0, 3.0f * scale);
            dl->AddRect(ImVec2(a.x + scale, a.y + scale), ImVec2(b.x - scale, b.y - scale),
                        alpha(col::accent, 1.0f), 7.0f * scale, 0, 1.6f * scale);
        }

        const float t = std::max(hvv * 0.8f, sl);
        const ImU32 tc = mix(col::muted, col::text, t);
        const ImU32 ic = mix(col::muted, col::accent, std::max(hvv * 0.7f, sl));
        const float shift = 1.5f * scale * hvv;
        drawIcon(dl, items[i].icon,
                 ImVec2(a.x + 23.0f * scale + shift, (a.y + b.y) * 0.5f),
                 16.0f * scale, ic, 1.6f * scale);

        ImFont* font = ImGui::GetFont();
        const float fontSize = ImGui::GetFontSize();
        const float textLeft = a.x + 46.0f * scale + shift;
        const float textRight = b.x - (items[i].badge ? 30.0f : 10.0f) * scale;
        dl->PushClipRect(ImVec2(textLeft, a.y), ImVec2(std::max(textLeft, textRight), b.y), true);
        dl->AddText(font, fontSize,
                    ImVec2(textLeft, (a.y + b.y) * 0.5f - fontSize * 0.5f),
                    tc, items[i].label);
        dl->PopClipRect();

        if (items[i].badge) {
            const ImU32 bc = items[i].badge == 2 ? col::bad : col::warn;
            const float pulse = 0.65f + 0.35f * std::sin((float)ImGui::GetTime() * 4.0f);
            const ImVec2 center(b.x - 16.0f * scale, (a.y + b.y) * 0.5f);
            dl->AddCircleFilled(center, 9.0f * scale * pulse, alpha(bc, 0.25f), 20);
            dl->AddCircleFilled(center, 4.5f * scale, bc, 16);
        }

        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + rowGap));
    }

    ImGui::PopID();
    return clicked;
}

// ---------------------------------------------------------------- переключатель из двух вариантов

inline float segmentedWidth(const char* a, const char* b, float scale) {
    ImFont* f = ImGui::GetFont();
    float fs = ImGui::GetFontSize();
    return f->CalcTextSizeA(fs, FLT_MAX, 0, a).x + f->CalcTextSizeA(fs, FLT_MAX, 0, b).x + 4.0f * 18.0f * scale;
}

inline bool segmented(const char* id, const char* a, const char* b, int& v, float& anim, float scale,
                       const char* tooltip = nullptr) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* f = ImGui::GetFont();
    float fs = ImGui::GetFontSize();
    ImVec2 sa = f->CalcTextSizeA(fs, FLT_MAX, 0, a), sb = f->CalcTextSizeA(fs, FLT_MAX, 0, b);
    float pad = 18.0f * scale, h = 34.0f * scale;
    float wa = sa.x + pad * 2, wb = sb.x + pad * 2;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    bool changed = false;
    ImGui::SetCursorScreenPos(p);
    ImGui::InvisibleButton("a", ImVec2(wa, h));
    if (ImGui::IsItemClicked() && v != 0) { v = 0; changed = true; }
    bool ha = ImGui::IsItemHovered();
    ImGui::SetCursorScreenPos(ImVec2(p.x + wa, p.y));
    ImGui::InvisibleButton("b", ImVec2(wb, h));
    if (ImGui::IsItemClicked() && v != 1) { v = 1; changed = true; }
    bool hb = ImGui::IsItemHovered();
    if (tooltip && (ha || hb)) ImGui::SetTooltip("%s", tooltip);
    ImGui::PopID();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(wa + wb, h));

    anim += ((float)v - anim) * (1.0f - std::exp(-ImGui::GetIO().DeltaTime * 16.0f));
    ImVec2 e(p.x + wa + wb, p.y + h);
    dl->AddRectFilled(p, e, col::part, h * 0.5f);
    dl->AddRect(p, e, col::line, h * 0.5f, 0, 1.0f);
    float tx0 = p.x + 3.0f + anim * wa, tw = (wa - 6.0f) + (wb - wa) * anim;
    dl->AddRectFilled(ImVec2(tx0, p.y + 3.0f), ImVec2(tx0 + tw, e.y - 3.0f), col::accent, (h - 6.0f) * 0.5f);
    ImU32 ca = mix(ha ? col::text : col::muted, rgba(10, 20, 40), 1.0f - anim);
    ImU32 cb = mix(rgba(10, 20, 40), hb ? col::text : col::muted, 1.0f - anim);
    dl->AddText(f, fs, ImVec2(p.x + pad, p.y + (h - sa.y) * 0.5f), ca, a);
    dl->AddText(f, fs, ImVec2(p.x + wa + pad, p.y + (h - sb.y) * 0.5f), cb, b);
    return changed;
}

}  // namespace ui