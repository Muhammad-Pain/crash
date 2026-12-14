// Турбо Карт — геймпады (Xbox, PlayStation и любые другие с раскладкой SDL/GLFW)
#pragma once
#include "raylib.h"
#include <string>

enum PadStyle { PAD_STYLE_XBOX = 0, PAD_STYLE_PS };
enum InputDevice { DEVICE_KEYBOARD = 0, DEVICE_GAMEPAD, DEVICE_TOUCH };

// Кнопки по смыслу. Названия как у Xbox, на PlayStation это крест / круг / квадрат / треугольник.
enum PadBtn {
    PB_A = GAMEPAD_BUTTON_RIGHT_FACE_DOWN,     // Xbox A, PS крест
    PB_B = GAMEPAD_BUTTON_RIGHT_FACE_RIGHT,    // Xbox B, PS круг
    PB_X = GAMEPAD_BUTTON_RIGHT_FACE_LEFT,     // Xbox X, PS квадрат
    PB_Y = GAMEPAD_BUTTON_RIGHT_FACE_UP,       // Xbox Y, PS треугольник
    PB_LB = GAMEPAD_BUTTON_LEFT_TRIGGER_1,
    PB_RB = GAMEPAD_BUTTON_RIGHT_TRIGGER_1,
    PB_BACK = GAMEPAD_BUTTON_MIDDLE_LEFT,
    PB_START = GAMEPAD_BUTTON_MIDDLE_RIGHT,
    PB_DPAD_LEFT = GAMEPAD_BUTTON_LEFT_FACE_LEFT,
    PB_DPAD_RIGHT = GAMEPAD_BUTTON_LEFT_FACE_RIGHT,
};

struct PadInput {
    static const int kMax = 4;
    int active = -1;                  // геймпад, с которого играют (последний, где нажимали кнопки)
    bool avail[kMax] = {};
    bool trigSeen[kMax][2] = {};      // курок уже присылал настоящее значение (защита от «залипшего» газа)
    InputDevice last = DEVICE_KEYBOARD;
    PadStyle style = PAD_STYLE_XBOX;
    std::string toast;
    float toastTime = 0;
    bool lostActive = false;          // в этом кадре отключился геймпад, на котором играли
    int menuStep = 0;                 // -1 / +1: шаг влево / вправо в меню (с автоповтором)
    int menuHeld = 0;
    float menuRepeat = 0;

    void Update(float dt);            // один раз за кадр
    bool Connected() const { return active >= 0; }
    bool Down(int b) const { return active >= 0 && IsGamepadButtonDown(active, b); }
    bool Pressed(int b) const { return active >= 0 && IsGamepadButtonPressed(active, b); }
    float Trigger(int pad, int which) const;   // 0..1, which: 0 — левый, 1 — правый

    // управление картом
    float Steer() const;              // -1..1, вправо +
    float Gas() const;                // 0..1
    float Brake() const;              // 0..1
    bool Drift() const;
};

extern PadInput gPad;
