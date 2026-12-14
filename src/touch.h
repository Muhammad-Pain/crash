// Турбо Карт — сенсорный экран: кнопки на экране, плавающий «руль» под левым пальцем
#pragma once
#include "raylib.h"
#include <vector>

struct TouchPoint {
    int id;
    Vector2 pos;     // в координатах интерфейса
    Vector2 start;   // где палец коснулся экрана
    bool fresh;      // коснулся в этом кадре
};

struct TouchInput {
    bool enabled = false;          // показывать сенсорное управление (телефон или ключ --touch)
    std::vector<TouchPoint> pts;   // пальцы на экране сейчас
    std::vector<TouchPoint> ended; // пальцы, которые отпустили в этом кадре
    bool any = false;              // в этом кадре было касание

    // руль: левый палец
    int steerId = -1;
    Vector2 steerOrigin{}, steerPos{};
    float steer = 0;

    // перевод экранных координат в координаты интерфейса
    float uiScale = 1, offX = 0, offY = 0;

    void Update(float leftZoneX, bool racing);
    // кнопки: удерживается (любой палец внутри круга), нажата (палец отпущен внутри)
    bool Held(Vector2 c, float r, int skipId = -1) const;
    bool HeldRect(Rectangle r, int skipId = -1) const;
    bool TappedRect(Rectangle r) const;
    bool TappedCircle(Vector2 c, float r) const;
};

extern TouchInput gTouch;
