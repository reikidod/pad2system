#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "controller_state.h"
#include <ViGEm/Client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
namespace pad2::controller {
inline XUSB_REPORT toX360(const PadState& s) {
    XUSB_REPORT r{};
    auto set = [&](SDL_GameControllerButton b, USHORT flag) { if (s.btn[b]) r.wButtons |= flag; };
    set(SDL_CONTROLLER_BUTTON_A, XUSB_GAMEPAD_A);
    set(SDL_CONTROLLER_BUTTON_B, XUSB_GAMEPAD_B);
    set(SDL_CONTROLLER_BUTTON_X, XUSB_GAMEPAD_X);
    set(SDL_CONTROLLER_BUTTON_Y, XUSB_GAMEPAD_Y);
    set(SDL_CONTROLLER_BUTTON_BACK, XUSB_GAMEPAD_BACK);
    set(SDL_CONTROLLER_BUTTON_START, XUSB_GAMEPAD_START);
    set(SDL_CONTROLLER_BUTTON_GUIDE, XUSB_GAMEPAD_GUIDE);
    set(SDL_CONTROLLER_BUTTON_LEFTSTICK, XUSB_GAMEPAD_LEFT_THUMB);
    set(SDL_CONTROLLER_BUTTON_RIGHTSTICK, XUSB_GAMEPAD_RIGHT_THUMB);
    set(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, XUSB_GAMEPAD_LEFT_SHOULDER);
    set(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, XUSB_GAMEPAD_RIGHT_SHOULDER);
    set(SDL_CONTROLLER_BUTTON_DPAD_UP, XUSB_GAMEPAD_DPAD_UP);
    set(SDL_CONTROLLER_BUTTON_DPAD_DOWN, XUSB_GAMEPAD_DPAD_DOWN);
    set(SDL_CONTROLLER_BUTTON_DPAD_LEFT, XUSB_GAMEPAD_DPAD_LEFT);
    set(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, XUSB_GAMEPAD_DPAD_RIGHT);

    auto axis = [](float v) { return (SHORT)std::lround(std::clamp(v, -1.f, 1.f) * 32767.f); };
    r.sThumbLX = axis(s.lx);
    r.sThumbLY = axis(-s.ly); // в XInput вверх = плюс
    r.sThumbRX = axis(s.rx);
    r.sThumbRY = axis(-s.ry);
    r.bLeftTrigger = (BYTE)std::lround(std::clamp(s.lt, 0.f, 1.f) * 255.f);
    r.bRightTrigger = (BYTE)std::lround(std::clamp(s.rt, 0.f, 1.f) * 255.f);
    return r;
}

inline DS4_REPORT toDs4(const PadState& s) {
    DS4_REPORT r;
    std::memset(&r, 0, sizeof r);
    DS4_REPORT_INIT(&r);
    auto set = [&](SDL_GameControllerButton b, USHORT flag) { if (s.btn[b]) r.wButtons |= flag; };
    set(SDL_CONTROLLER_BUTTON_A, DS4_BUTTON_CROSS);
    set(SDL_CONTROLLER_BUTTON_B, DS4_BUTTON_CIRCLE);
    set(SDL_CONTROLLER_BUTTON_X, DS4_BUTTON_SQUARE);
    set(SDL_CONTROLLER_BUTTON_Y, DS4_BUTTON_TRIANGLE);
    set(SDL_CONTROLLER_BUTTON_BACK, DS4_BUTTON_SHARE);
    set(SDL_CONTROLLER_BUTTON_START, DS4_BUTTON_OPTIONS);
    set(SDL_CONTROLLER_BUTTON_LEFTSTICK, DS4_BUTTON_THUMB_LEFT);
    set(SDL_CONTROLLER_BUTTON_RIGHTSTICK, DS4_BUTTON_THUMB_RIGHT);
    set(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, DS4_BUTTON_SHOULDER_LEFT);
    set(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, DS4_BUTTON_SHOULDER_RIGHT);
    if (s.btn[SDL_CONTROLLER_BUTTON_GUIDE]) r.bSpecial |= DS4_SPECIAL_BUTTON_PS;
    if (s.btn[SDL_CONTROLLER_BUTTON_TOUCHPAD]) r.bSpecial |= DS4_SPECIAL_BUTTON_TOUCHPAD;

    bool u = s.btn[SDL_CONTROLLER_BUTTON_DPAD_UP], d = s.btn[SDL_CONTROLLER_BUTTON_DPAD_DOWN];
    bool l = s.btn[SDL_CONTROLLER_BUTTON_DPAD_LEFT], rt = s.btn[SDL_CONTROLLER_BUTTON_DPAD_RIGHT];
    DS4_DPAD_DIRECTIONS dir = DS4_BUTTON_DPAD_NONE;
    if (u && rt) dir = DS4_BUTTON_DPAD_NORTHEAST;
    else if (d && rt) dir = DS4_BUTTON_DPAD_SOUTHEAST;
    else if (d && l) dir = DS4_BUTTON_DPAD_SOUTHWEST;
    else if (u && l) dir = DS4_BUTTON_DPAD_NORTHWEST;
    else if (u) dir = DS4_BUTTON_DPAD_NORTH;
    else if (rt) dir = DS4_BUTTON_DPAD_EAST;
    else if (d) dir = DS4_BUTTON_DPAD_SOUTH;
    else if (l) dir = DS4_BUTTON_DPAD_WEST;
    DS4_SET_DPAD(&r, dir);

    auto axis = [](float v) { return (BYTE)std::lround((std::clamp(v, -1.f, 1.f) * 0.5f + 0.5f) * 255.f); };
    r.bThumbLX = axis(s.lx);
    r.bThumbLY = axis(s.ly);
    r.bThumbRX = axis(s.rx);
    r.bThumbRY = axis(s.ry);
    r.bTriggerL = (BYTE)std::lround(std::clamp(s.lt, 0.f, 1.f) * 255.f);
    r.bTriggerR = (BYTE)std::lround(std::clamp(s.rt, 0.f, 1.f) * 255.f);
    return r;
}


} // namespace pad2::controller
