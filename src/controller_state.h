#pragma once
#include <SDL.h>
struct PadState {
    bool raw[SDL_CONTROLLER_BUTTON_MAX] = {}; // физические кнопки
    bool btn[SDL_CONTROLLER_BUTTON_MAX] = {}; // кнопки после переназначения
    float plx = 0, ply = 0, prx = 0, pry = 0; // стики до мёртвой зоны (вверх = минус)
    float lx = 0, ly = 0, rx = 0, ry = 0;     // стики после обработки
    float lt = 0, rt = 0;                     // триггеры 0..1
};
