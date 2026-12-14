// Турбо Карт — геймпады: подключение на лету, мёртвые зоны, кривая руля
#include "input.h"
#include <cmath>
#include <cctype>

PadInput gPad;

static const float kStickDead = 0.16f;   // мёртвая зона стика (по кругу)
static const float kTrigDead = 0.06f;    // мёртвая зона курков

static float Rescale(float v, float dead) {
    float a = fabsf(v);
    if (a <= dead) return 0.0f;
    a = (a - dead) / (1.0f - dead);
    return copysignf(a > 1.0f ? 1.0f : a, v);
}

static PadStyle StyleFromName(const char* name) {
    if (!name) return PAD_STYLE_XBOX;
    std::string n(name);
    for (char& c : n) c = (char)tolower((unsigned char)c);
    const char* ps[] = { "ps3", "ps4", "ps5", "playstation", "dualshock", "dualsense", "sony", "wireless controller" };
    for (const char* k : ps) if (n.find(k) != std::string::npos) return PAD_STYLE_PS;
    return PAD_STYLE_XBOX;
}

float PadInput::Trigger(int pad, int which) const {
    if (pad < 0 || pad >= kMax || !trigSeen[pad][which]) return 0.0f;
    float v = GetGamepadAxisMovement(pad, which ? GAMEPAD_AXIS_RIGHT_TRIGGER : GAMEPAD_AXIS_LEFT_TRIGGER);
    float t = (v + 1.0f) * 0.5f;                     // покой −1 → 0, до упора +1 → 1
    if (t <= kTrigDead) return 0.0f;
    t = (t - kTrigDead) / (1.0f - kTrigDead);
    return t > 1.0f ? 1.0f : t;
}

void PadInput::Update(float dt) {
    lostActive = false;
    if (toastTime > 0) toastTime -= dt;

    for (int i = 0; i < kMax; i++) {
        bool now = IsGamepadAvailable(i);
        if (now && !avail[i]) {
            const char* nm = GetGamepadName(i);
            toast = std::string("Геймпад подключён") + (nm && *nm ? std::string(": ") + nm : std::string());
            toastTime = 3.0f;
        }
        if (!now && avail[i]) {
            trigSeen[i][0] = trigSeen[i][1] = false;
            if (i == active) {
                active = -1;
                lostActive = true;
                last = DEVICE_KEYBOARD;
                toast = "Геймпад отключён";
                toastTime = 3.0f;
            }
        }
        avail[i] = now;
        if (!now) continue;

        // курок, который на старте отдаёт 0 (неизвестная раскладка), не считаем нажатым, пока он не сдвинется
        for (int t = 0; t < 2; t++) {
            float v = GetGamepadAxisMovement(i, t ? GAMEPAD_AXIS_RIGHT_TRIGGER : GAMEPAD_AXIS_LEFT_TRIGGER);
            if (fabsf(v) > 0.01f) trigSeen[i][t] = true;
        }
        // любое действие делает этот геймпад основным
        bool act = false;
        for (int b = GAMEPAD_BUTTON_LEFT_FACE_UP; b <= GAMEPAD_BUTTON_RIGHT_THUMB && !act; b++)
            if (b != GAMEPAD_BUTTON_LEFT_TRIGGER_2 && b != GAMEPAD_BUTTON_RIGHT_TRIGGER_2 && IsGamepadButtonPressed(i, b)) act = true;
        if (fabsf(GetGamepadAxisMovement(i, GAMEPAD_AXIS_LEFT_X)) > 0.5f || fabsf(GetGamepadAxisMovement(i, GAMEPAD_AXIS_LEFT_Y)) > 0.5f) act = true;
        if (Trigger(i, 0) > 0.3f || Trigger(i, 1) > 0.3f) act = true;
        if (act) {
            if (active != i) style = StyleFromName(GetGamepadName(i));
            active = i;
            last = DEVICE_GAMEPAD;
        }
    }
    // клавиатура снова главная, как только нажали клавишу
    bool key = false;
    while (GetKeyPressed() != 0) key = true;
    if (key && last != DEVICE_TOUCH) last = DEVICE_KEYBOARD;

    // навигация в меню: крестовина или стик, с автоповтором при удержании
    menuStep = 0;
    int dir = 0;
    if (active >= 0) {
        float x = GetGamepadAxisMovement(active, GAMEPAD_AXIS_LEFT_X);
        float th = menuHeld != 0 ? 0.35f : 0.6f;   // гистерезис, чтобы не дрожало
        if (Down(PB_DPAD_LEFT) || x < -th) dir = -1;
        else if (Down(PB_DPAD_RIGHT) || x > th) dir = 1;
    }
    if (dir != 0 && dir != menuHeld) { menuStep = dir; menuRepeat = 0.42f; }
    else if (dir != 0) {
        menuRepeat -= dt;
        if (menuRepeat <= 0) { menuStep = dir; menuRepeat = 0.18f; }
    }
    menuHeld = dir;
}

float PadInput::Steer() const {
    if (active < 0) return 0.0f;
    float x = GetGamepadAxisMovement(active, GAMEPAD_AXIS_LEFT_X);
    float y = GetGamepadAxisMovement(active, GAMEPAD_AXIS_LEFT_Y);
    float len = sqrtf(x * x + y * y);
    float s = 0.0f;
    if (len > kStickDead) {
        // мёртвая зона по кругу, затем мягкая кривая: точный руль у центра, полный — у края
        float k = Rescale(len, kStickDead) / len;
        float a = fminf(fabsf(x * k), 1.0f);
        s = copysignf(0.35f * a + 0.65f * a * a, x);
    }
    if (Down(PB_DPAD_LEFT)) s = -1.0f;
    if (Down(PB_DPAD_RIGHT)) s = 1.0f;
    return s;
}

float PadInput::Gas() const {
    if (active < 0) return 0.0f;
    float g = Trigger(active, 1);
    // на телефоне курок часто приходит ещё и как обычная кнопка R2
    if (Down(PB_A) || Down(GAMEPAD_BUTTON_RIGHT_TRIGGER_2)) g = 1.0f;
    return g;
}

float PadInput::Brake() const {
    if (active < 0) return 0.0f;
    float b = Trigger(active, 0);
    if (Down(PB_X) || Down(GAMEPAD_BUTTON_LEFT_TRIGGER_2)) b = 1.0f;
    return b;
}

bool PadInput::Drift() const {
    return Down(PB_RB) || Down(PB_LB);
}
