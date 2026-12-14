// Турбо Карт — карты, гонщики, физика, ИИ
#pragma once
#include "common.h"
#include "track.h"
#include "render.h"
#include "particles.h"

enum Species { SKUNK = 0, FOX, RACCOON, FROG, FOOTBALLER, SPECIES_COUNT };

struct CharacterInfo {
    const char* name;
    const char* title;
    Species species;
    Color kart, accent, fur, fur2;
    float speed, accel, handling; // 0..1 для экрана выбора
    const char* ability;          // своя способность
    const char* abilityAbout;
};
extern const CharacterInfo kCharacters[SPECIES_COUNT];

struct Prims {
    Mesh sphere{}, cube{}, cyl{}, cone{};
    Texture2D tex{};
    void Init();
    void Unload();
};

struct KartInput {
    float throttle = 0; // -1..1
    float steer = 0;    // -1..1 (вправо +)
    bool drift = false; // удерживается кнопка дрифта
};

struct Kart {
    int ch = 0;
    bool player = false;
    Vector3 pos{};
    float yaw = 0, moveYaw = 0, speed = 0, vy = 0;
    bool grounded = true;
    Vector3 up{ 0, 1, 0 };
    int hint = 0;
    float lateral = 0;
    // гонка
    float progress = 0, lastAlong = 0;
    int lap = 1;
    bool finished = false;
    float finishTime = 0;
    int place = 1;
    // дрифт и ускорение
    bool drifting = false, driftPrev = false;
    int driftDir = 0, driftLevel = 0;
    float driftTime = 0;
    float boostTime = 0;
    float padCooldown = 0;
    bool offroad = false;
    // визуальное
    float steerVis = 0, wheelSpin = 0, lean = 0, squash = 0, bodyBob = 0;
    float wallHit = 0;
    // ИИ
    float skill = 1.0f, aiOffset = 0, aiPhase = 0;
    float aiThink = 0;
    // тайный путь: номер или -1
    int cut = -1;
    float secretMsg = 0;          // надпись «тайный путь!»
    // способность и её последствия
    float abilityCd = 4.0f;       // перезарядка
    float abilityFlash = 0;       // вспышка при применении
    float stun = 0, stunMax = 1, spin = 0;   // оглушение: карт крутится и теряет скорость
    float leap = 0;               // прыжок Квака: в воздухе неуязвим

    Vector3 Fwd() const { return { sinf(yaw), 0, cosf(yaw) }; }
    void Stun(float t) { if (leap > 0 && !grounded) return; if (stun < t) { stun = t; stunMax = t; } drifting = false; boostTime = 0; }
    Matrix Transform() const;
    Vector3 Local(Vector3 p) const { return Vector3Transform(p, Transform()); }
};

void KartUpdate(Kart& k, const KartInput& in, float dt, const Track& T, Particles& fx, float time);
KartInput AiInput(Kart& k, const Track& T, float playerProgress, float time);
extern int gAiLevel;   // сложность ботов: 0 — лёгкие, 1 — средние, 2 — сильные
void DrawFootball(const Prims& P, std::vector<DrawItem>& out, Vector3 c, float r, float spin);
void KartDraw(const Kart& k, const Prims& P, std::vector<DrawItem>& out, float time);
void KartCollide(std::vector<Kart>& karts);
