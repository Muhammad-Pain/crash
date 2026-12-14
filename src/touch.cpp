#include "touch.h"
#include "raymath.h"
#include <cmath>

TouchInput gTouch;

static const float kStickRange = 95.0f;   // насколько сдвинуть палец для полного поворота (единицы интерфейса)

void TouchInput::Update(float leftZoneX, bool racing) {
    std::vector<TouchPoint> now;
    auto toUi = [&](Vector2 p) { return Vector2{ (p.x - offX) / uiScale, (p.y - offY) / uiScale }; };
#if defined(PLATFORM_ANDROID)
    int n = GetTouchPointCount();
    for (int i = 0; i < n; i++) now.push_back({ GetTouchPointId(i), toUi(GetTouchPosition(i)), {}, false });
#else
    // на компьютере мышь заменяет один палец (для проверки сенсорного режима)
    if (enabled && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) now.push_back({ 0, toUi(GetMousePosition()), {}, false });
#endif
    ended.clear();
    for (const TouchPoint& o : pts) {
        bool still = false;
        for (const TouchPoint& t : now) if (t.id == o.id) still = true;
        if (!still) ended.push_back(o);
    }
    for (TouchPoint& t : now) {
        t.fresh = true;
        t.start = t.pos;
        for (const TouchPoint& o : pts) if (o.id == t.id) { t.fresh = false; t.start = o.start; }
    }
    pts = now;
    any = !pts.empty() || !ended.empty();

    // руль: первый палец, коснувшийся левой части экрана, становится центром «джойстика»
    bool steerAlive = false;
    for (const TouchPoint& t : pts) if (t.id == steerId) { steerAlive = true; steerPos = t.pos; }
    if (!steerAlive) steerId = -1;
    if (steerId < 0 && racing) {
        for (const TouchPoint& t : pts)
            if (t.fresh && t.pos.x < leftZoneX) { steerId = t.id; steerOrigin = steerPos = t.pos; break; }
    }
    steer = 0;
    if (steerId >= 0) {
        float dx = steerPos.x - steerOrigin.x;
        // центр догоняет палец, если тот ушёл дальше края: сменить направление можно сразу
        if (dx > kStickRange) { steerOrigin.x = steerPos.x - kStickRange; dx = kStickRange; }
        if (dx < -kStickRange) { steerOrigin.x = steerPos.x + kStickRange; dx = -kStickRange; }
        float a = fabsf(dx) / kStickRange;
        a = a < 0.08f ? 0.0f : (a - 0.08f) / 0.92f;
        steer = copysignf(0.3f * a + 0.7f * a * a, dx);
    }
}

bool TouchInput::Held(Vector2 c, float r, int skipId) const {
    for (const TouchPoint& t : pts)
        if (t.id != skipId && Vector2Distance(t.pos, c) <= r) return true;
    return false;
}

bool TouchInput::HeldRect(Rectangle r, int skipId) const {
    for (const TouchPoint& t : pts)
        if (t.id != skipId && CheckCollisionPointRec(t.pos, r)) return true;
    return false;
}

bool TouchInput::TappedRect(Rectangle r) const {
    for (const TouchPoint& t : ended)
        if (CheckCollisionPointRec(t.pos, r) && CheckCollisionPointRec(t.start, r)) return true;
    return false;
}

bool TouchInput::TappedCircle(Vector2 c, float r) const {
    for (const TouchPoint& t : ended)
        if (Vector2Distance(t.pos, c) <= r && Vector2Distance(t.start, c) <= r) return true;
    return false;
}
