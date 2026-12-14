#include "kart.h"

const CharacterInfo kCharacters[SPECIES_COUNT] = {
    { "Шмыг",   "Скунс. Мастер дрифта",         SKUNK,   { 140, 70, 225, 255 }, { 255, 210, 40, 255 },  { 58, 56, 76, 255 },   { 244, 244, 250, 255 }, 0.70f, 0.80f, 0.95f,
      "Облако", "оставляет облако: соперники в нём крутятся" },
    { "Искра",  "Лиса. Быстрее всех на прямых", FOX,     { 20, 180, 170, 255 }, { 255, 140, 30, 255 },  { 238, 120, 36, 255 }, { 252, 242, 230, 255 }, 0.95f, 0.65f, 0.70f,
      "Рывок", "огненный рывок вперёд" },
    { "Бандит", "Енот. Резкий старт",           RACCOON, { 252, 196, 30, 255 }, { 40, 40, 48, 255 },    { 130, 130, 142, 255 },{ 214, 214, 220, 255 }, 0.75f, 0.95f, 0.75f,
      "Кража", "забирает ускорение у соперника впереди" },
    { "Квак",   "Лягушка. Цепкий в поворотах",  FROG,    { 228, 44, 56, 255 },  { 250, 250, 250, 255 }, { 96, 198, 72, 255 },  { 226, 242, 140, 255 }, 0.70f, 0.80f, 0.95f,
      "Прыжок", "высокий прыжок: в воздухе ничто не страшно" },
    // футболист: fur — кожа, fur2 — волосы
    { "Финт",   "Футболист. Хорош во всём",     FOOTBALLER, { 30, 96, 226, 255 }, { 255, 204, 40, 255 }, { 246, 204, 172, 255 }, { 236, 112, 34, 255 }, 0.82f, 0.82f, 0.82f,
      "Удар", "мяч летит вперёд и сбивает соперника" },
};

void Prims::Init() {
    sphere = GenMeshSphere(1, 14, 18);
    cube = GenMeshCube(1, 1, 1);
    cyl = GenMeshCylinder(1, 1, 18);
    cone = GenMeshCone(1, 1, 14);
    Image img = GenImageColor(4, 4, WHITE);
    tex = LoadTextureFromImage(img);
    UnloadImage(img);
}
void Prims::Unload() { UnloadMesh(sphere); UnloadMesh(cube); UnloadMesh(cyl); UnloadMesh(cone); UnloadTexture(tex); }

int gAiLevel = 1;

Matrix Kart::Transform() const {
    Vector3 f = { sinf(yaw + spin), 0, cosf(yaw + spin) };
    f = Vector3Normalize(Vector3Subtract(f, Vector3Scale(up, Vector3DotProduct(f, up))));
    Vector3 x = Vector3Normalize(Vector3CrossProduct(up, f));
    return BasisMatrix(x, up, f, pos);
}

// ---------------- физика ----------------
void KartUpdate(Kart& k, const KartInput& in, float dt, const Track& T, Particles& fx, float time) {
    const CharacterInfo& C = kCharacters[k.ch];
    float maxS = 27.0f * (0.96f + 0.08f * C.speed) * k.skill;
    float accel = 15.0f * (0.9f + 0.2f * C.accel);
    float turnK = 0.92f + 0.16f * C.handling;
    if (k.offroad) maxS *= 0.55f;
    if (k.boostTime > 0) { maxS *= 1.35f; accel *= 2.6f; }
    if (k.finished && !k.player) maxS *= 0.6f;
    // оглушение: карт крутится и сбрасывает скорость
    if (k.stun > 0) {
        k.stun -= dt;
        maxS *= 0.32f;
        float u = 1 - Clamp(k.stun / k.stunMax, 0, 1);
        k.spin = (1 - (1 - u) * (1 - u)) * 4 * PI;
        if (k.stun <= 0) { k.stun = 0; k.spin = 0; }
        if (k.speed > maxS) k.speed = Damp(k.speed, maxS, 3.0f, dt);
    }
    k.leap = fmaxf(0, k.leap - dt);
    k.abilityCd = fmaxf(0, k.abilityCd - dt);
    k.abilityFlash = fmaxf(0, k.abilityFlash - dt);
    k.secretMsg = fmaxf(0, k.secretMsg - dt);

    // скорость
    if (in.throttle > 0.05f) {
        if (k.speed < maxS) k.speed = fminf(maxS, k.speed + accel * in.throttle * dt * (k.speed < 8 ? 1.4f : 1.0f));
    } else if (in.throttle < -0.05f) {
        if (k.speed > 0.5f) k.speed -= 30.0f * fminf(1.0f, -in.throttle * 1.25f) * dt;  // курок: тормоз по силе нажатия
        else k.speed = fmaxf(-9.0f, k.speed - 10.0f * dt);
    } else {
        float d = 6.0f * dt;
        k.speed = fabsf(k.speed) < d ? 0 : k.speed - copysignf(d, k.speed);
    }
    if (k.speed > maxS) k.speed = Damp(k.speed, maxS, 1.6f, dt);

    // дрифт
    bool pressed = in.drift && !k.driftPrev;
    k.driftPrev = in.drift;
    if (pressed && k.grounded && fabsf(in.steer) > 0.25f && k.speed > 10) {
        k.drifting = true;
        k.driftDir = in.steer > 0 ? 1 : -1;
        k.driftTime = 0;
        k.driftLevel = 0;
        k.vy = 4.2f;
        k.grounded = false;
    }
    if (k.drifting && (!in.drift || k.speed < 7)) {
        float b[] = { 0, 0.7f, 1.15f, 1.7f };
        if (k.driftLevel > 0 && k.speed >= 7) {
            k.boostTime = fmaxf(k.boostTime, b[k.driftLevel]);
            k.speed += 3.0f;
        }
        k.drifting = false;
        k.driftLevel = 0;
    }
    float steerAmt = in.steer * Clamp(fabsf(k.speed) / 7.0f, 0, 1) * (k.speed >= 0 ? 1 : -1);
    if (k.drifting) {
        float rate = Lerp(0.75f, 2.55f, (in.steer * k.driftDir + 1) * 0.5f) * turnK;
        k.yaw -= k.driftDir * rate * dt;
        if (k.grounded) k.driftTime += dt * (1.0f + 0.6f * fmaxf(0.0f, in.steer * k.driftDir));
        k.driftLevel = k.driftTime > 2.7f ? 3 : k.driftTime > 1.7f ? 2 : k.driftTime > 0.8f ? 1 : 0;
    } else {
        float turnRate = (2.2f - 0.6f * Clamp(fabsf(k.speed) / 30.0f, 0, 1)) * turnK;
        k.yaw -= steerAmt * turnRate * dt;
    }
    k.yaw = WrapAngle(k.yaw);
    float grip = k.drifting ? 2.2f : (k.grounded ? 11.0f : 1.5f);
    k.moveYaw = WrapAngle(k.moveYaw + WrapAngle(k.yaw - k.moveYaw) * (1 - expf(-grip * dt)));

    Vector3 dir = { sinf(k.moveYaw), 0, cosf(k.moveYaw) };
    k.pos.x += dir.x * k.speed * dt;
    k.pos.z += dir.z * k.speed * dt;

    // привязка к трассе или к тайному пути
    TrackProj pr = T.Project(k.pos, k.hint);
    int n = (int)T.s.size();
    k.wallHit = fmaxf(0, k.wallHit - dt);
    auto wallClamp = [&](Vector3 rh, Vector3 along, float& lat, float lim) {
        if (fabsf(lat) <= lim) return;
        float side = lat > 0 ? 1.0f : -1.0f;
        float push = side * lim - lat;
        k.pos = Vector3Add(k.pos, Vector3Scale(rh, push));
        lat = side * lim;
        float into = Vector3DotProduct(dir, Vector3Scale(rh, side));
        if (into > 0.05f) {
            k.speed *= 1.0f - 0.5f * into;
            // поворачиваем вдоль стены
            float tYaw = atan2f(along.x, along.z);
            if (k.speed < 0) tYaw += PI;
            k.yaw = WrapAngle(k.yaw + WrapAngle(tYaw - k.yaw) * 0.35f);
            k.moveYaw = k.yaw;
            if (k.wallHit <= 0) {
                Vector3 hp = Vector3Add(k.pos, Vector3Add(Vector3Scale(rh, side * 0.9f), { 0, 0.5f, 0 }));
                for (int q = 0; q < 18; q++)
                    fx.Emit(hp, { fx.rng.range(-5, 5), fx.rng.range(1, 6), fx.rng.range(-5, 5) }, fx.rng.range(0.2f, 0.5f), 0.18f, 0.05f,
                            Color{ 255, 230, 120, 255 }, Color{ 255, 120, 30, 255 }, 1.0f, 18, true);
                k.wallHit = 0.25f;
            }
        }
    };
    float ground = 0, along = pr.along;
    Vector3 gUp = pr.up;
    bool onCut = false;
    if (k.cut >= 0 && k.cut < (int)T.cuts.size()) {
        const Shortcut& sc = T.cuts[k.cut];
        CutProj cp = T.ProjectCut(k.cut, k.pos);
        bool ends = cp.u < 0.2f || cp.u > 0.8f;
        if ((ends && fabsf(pr.lateral) < T.halfWidth + T.curbWidth) || cp.u >= 0.999f || cp.u <= 0.001f) k.cut = -1;
        else {
            onCut = true;
            float lat = cp.lateral;
            // у концов путь сливается с трассой: стенки пути держат, только если карт за ограждением трассы
            if (!(ends && fabsf(pr.lateral) <= T.wallOffset - 1.0f)) wallClamp(cp.right, cp.fwd, lat, sc.wall - 1.0f);
            k.lateral = pr.lateral;
            k.offroad = false;
            ground = cp.center.y + 0.09f;
            gUp = Vector3Normalize(Vector3CrossProduct(cp.right, cp.fwd));
            along = T.At(sc.a).dist + cp.u * sc.arc;
            if (along >= T.length) along -= T.length;
            k.hint = (sc.a + (int)(cp.u * T.Ahead(sc.a, sc.b))) % n;
            // ускоритель посередине пути
            if (fabsf((cp.u - 0.5f) * sc.length) < 2.6f && fabsf(lat) < 2.0f && k.padCooldown <= 0) {
                k.boostTime = fmaxf(k.boostTime, 1.6f);
                k.speed = fmaxf(k.speed, 31.0f);
                k.padCooldown = 0.5f;
            }
        }
    }
    if (!onCut) {
        k.hint = pr.i;
        k.lateral = pr.lateral;
        Vector3 rh = Vector3Normalize({ pr.right.x, 0, pr.right.z });
        float lim = T.wallOffset - 1.0f;
        // съезд на тайный путь: только для игрока, через проём в ограждении
        bool inCorridor = false;
        if (fabsf(k.lateral) > T.halfWidth + T.curbWidth * 0.5f) {
            for (int ci = 0; ci < (int)T.cuts.size(); ci++) {
                const Shortcut& sc = T.cuts[ci];
                if ((k.lateral > 0 ? 1 : -1) != sc.side || !T.InGap(sc, pr.i)) continue;
                CutProj cp = T.ProjectCut(ci, k.pos);
                if (fabsf(cp.lateral) < sc.half + 0.6f && cp.u > 0.005f && cp.u < 0.995f) {
                    inCorridor = true;
                    if (k.player && fabsf(k.lateral) > T.halfWidth + T.curbWidth) {
                        k.cut = ci;
                        if (cp.u < 0.5f) k.secretMsg = 2.2f;
                    }
                }
            }
        }
        if (k.cut < 0) wallClamp(rh, pr.fwd, k.lateral, lim);
        k.offroad = !inCorridor && fabsf(k.lateral) > T.halfWidth + T.curbWidth * 0.6f;
        ground = T.RoadHeight(pr, k.lateral) + 0.02f;
        if (k.cut >= 0) ground = fmaxf(ground, T.ProjectCut(k.cut, k.pos).center.y + 0.09f);
    }
    (void)n;

    k.vy -= 26.0f * dt;
    k.pos.y += k.vy * dt;
    if (k.pos.y <= ground) {
        if (!k.grounded && k.vy < -3.0f) {
            k.squash = 0.18f;
            for (int q = 0; q < 6; q++)
                fx.Emit(Vector3Add(k.pos, { fx.rng.range(-0.8f, 0.8f), 0.1f, fx.rng.range(-0.8f, 0.8f) }), { fx.rng.range(-1, 1), 0.6f, fx.rng.range(-1, 1) },
                        0.6f, 0.5f, 1.4f, Color{ 230, 226, 220, 150 }, Color{ 230, 226, 220, 0 }, 2.0f, -0.5f, false);
        }
        k.pos.y = ground;
        k.vy = 0;
        k.grounded = true;
    } else k.grounded = k.pos.y < ground + 0.03f;
    k.up = Vector3Normalize(DampV(k.up, gUp, 8.0f, dt));

    // ускорители
    k.padCooldown -= dt;
    for (const BoostPad& bp : T.pads) {
        if (onCut) break;
        int d = abs(pr.i - bp.sample);
        if (d > (int)T.s.size() / 2) d = (int)T.s.size() - d;
        if (d <= 2 && fabsf(k.lateral - bp.lateral) < 2.2f && k.padCooldown <= 0) {
            k.boostTime = fmaxf(k.boostTime, 1.3f);
            k.speed = fmaxf(k.speed, 30.0f);
            k.padCooldown = 0.5f;
        }
    }
    k.boostTime = fmaxf(0, k.boostTime - dt);

    // прогресс по кругу
    float delta = along - k.lastAlong;
    if (delta < -T.length / 2) delta += T.length;
    if (delta > T.length / 2) delta -= T.length;
    k.progress += delta;
    k.lastAlong = along;
    k.lap = (int)floorf(k.progress / T.length) + 1;

    // визуальные величины
    k.steerVis = Damp(k.steerVis, k.drifting ? -k.driftDir * 0.15f + in.steer * 0.3f : in.steer, 12, dt);
    k.wheelSpin += k.speed * dt / 0.35f;
    float leanT = k.drifting ? k.driftDir * 0.12f : in.steer * Clamp(k.speed / 25, 0, 1) * 0.10f;
    k.lean = Damp(k.lean, leanT, 6, dt);
    k.squash = fmaxf(0, k.squash - dt * 0.9f);
    k.bodyBob = sinf(time * 22 + k.ch) * 0.012f * Clamp(fabsf(k.speed) / 10, 0, 1);

    // ---------- частицы ----------
    Matrix M = k.Transform();
    auto L = [&](Vector3 p) { return Vector3Transform(p, M); };
    auto rate = [&](float perSec) { float n = perSec * dt; int c = (int)n; if (fx.rng.f() < n - c) c++; return c; };
    Vector3 back = Vector3Negate(k.Fwd());
    if (k.drifting && k.grounded) {
        Color sc[] = { { 255, 255, 220, 255 }, { 80, 170, 255, 255 }, { 255, 150, 30, 255 }, { 220, 80, 255, 255 } };
        Color c = sc[k.driftLevel];
        for (int side = -1; side <= 1; side += 2) {
            Vector3 wp = L({ side * 0.8f, 0.08f, -0.75f });
            int cnt = rate(k.driftLevel > 0 ? 90.0f : 25.0f);
            for (int q = 0; q < cnt; q++) {
                Vector3 v = Vector3Add(Vector3Scale(back, fx.rng.range(2, 6)), { fx.rng.range(-2.5f, 2.5f), fx.rng.range(1.5f, 4.5f), fx.rng.range(-2.5f, 2.5f) });
                fx.Emit(wp, v, fx.rng.range(0.15f, 0.35f), k.driftLevel > 0 ? 0.16f : 0.08f, 0.03f, c, ColorScale(c, 0.6f), 2.0f, 14, true);
            }
            int sm = rate(20);
            for (int q = 0; q < sm; q++)
                fx.Emit(wp, Vector3Add(Vector3Scale(back, 1.5f), { fx.rng.range(-0.6f, 0.6f), 0.8f, fx.rng.range(-0.6f, 0.6f) }), fx.rng.range(0.5f, 0.9f), 0.5f, 1.8f,
                        Color{ 236, 236, 240, 110 }, Color{ 236, 236, 240, 0 }, 1.5f, -0.4f, false);
        }
    }
    if (k.boostTime > 0) {
        for (int side = -1; side <= 1; side += 2) {
            Vector3 ep = L({ side * 0.26f, 0.72f, -1.32f });
            int cnt = rate(140);
            for (int q = 0; q < cnt; q++)
                fx.Emit(ep, Vector3Add(Vector3Scale(back, fx.rng.range(6, 11)), { fx.rng.range(-0.6f, 0.6f), fx.rng.range(-0.2f, 0.6f), fx.rng.range(-0.6f, 0.6f) }),
                        fx.rng.range(0.10f, 0.20f), 0.42f, 0.12f, Color{ 255, 236, 150, 255 }, Color{ 255, 70, 20, 255 }, 3.0f, -1.0f, true);
        }
    } else if (fx.rng.f() < dt * 6) {
        Vector3 ep = L({ (fx.rng.f() < 0.5f ? -1 : 1) * 0.26f, 0.72f, -1.32f });
        fx.Emit(ep, Vector3Add(Vector3Scale(back, 1.0f), { 0, 0.6f, 0 }), 0.9f, 0.15f, 0.6f, Color{ 160, 160, 170, 90 }, Color{ 200, 200, 210, 0 }, 1.0f, -0.3f, false);
    }
    if (k.offroad && fabsf(k.speed) > 5 && k.grounded) {
        int cnt = rate(fabsf(k.speed) * 2.0f);
        for (int q = 0; q < cnt; q++) {
            Vector3 wp = L({ (fx.rng.f() < 0.5f ? -1 : 1) * 0.8f, 0.1f, -0.7f });
            fx.Emit(wp, { fx.rng.range(-1.5f, 1.5f), fx.rng.range(0.8f, 2.5f), fx.rng.range(-1.5f, 1.5f) }, fx.rng.range(0.5f, 1.0f), 0.4f, 1.6f,
                    Color{ 150, 160, 90, 170 }, Color{ 190, 175, 130, 0 }, 1.5f, 1.0f, false);
        }
    }
}

// ---------------- ИИ ----------------
KartInput AiInput(Kart& k, const Track& T, float playerProgress, float time) {
    KartInput in;
    int n = (int)T.s.size();
    int look = 5 + (int)(fmaxf(k.speed, 0) * 0.33f);
    float off = k.aiOffset + sinf(k.progress * 0.012f + k.aiPhase) * 2.4f;
    // на внутреннюю сторону в поворотах
    float cAhead = T.At(k.hint + look + 4).curv;
    off += Clamp(cAhead * 160.0f, -3.5f, 3.5f);
    off = Clamp(off, -T.halfWidth + 1.5f, T.halfWidth - 1.5f);
    Vector3 tgt = T.PointAt(k.hint + look, off);
    float desired = atan2f(tgt.x - k.pos.x, tgt.z - k.pos.z);
    float err = WrapAngle(desired - k.yaw);
    in.steer = Clamp(-err * 2.4f, -1, 1);
    float maxC = 0;
    for (int q = 4; q < 34; q += 2) maxC = fmaxf(maxC, fabsf(T.At(k.hint + q).curv));
    in.throttle = 1.0f;
    if (fabsf(err) > 0.6f) in.throttle = 0.4f;
    // подтягивание отстающих / придержка лидеров
    float gap = playerProgress - k.progress;
    float rb = Clamp(gap / 120.0f, -1, 1);
    float target;
    if (gAiLevel <= 0) target = (k.aiPhase > 2.0f ? 0.89f : 0.87f) + rb * 0.04f;          // лёгкие
    else if (gAiLevel == 1) target = k.aiPhase > 2.0f ? 0.97f + rb * 0.05f : 0.94f + rb * 0.06f;
    else target = (k.aiPhase > 2.0f ? 1.0f : 0.985f) + rb * 0.04f;                         // сильные
    k.skill = Lerp(k.skill, target, 0.02f);
    // дрифт в длинных поворотах: сильные боты дрифтуют чаще, лёгкие — редко
    float driftWin = gAiLevel <= 0 ? 0.2f : gAiLevel == 1 ? 0.5f : 0.9f;
    if (!k.drifting) {
        if (maxC > 0.020f && k.speed > 16 && fabsf(in.steer) > 0.3f && fmodf(time + k.aiPhase, 1.0f) < driftWin) in.drift = true;
    } else {
        in.drift = maxC > 0.010f && k.driftTime < 2.9f;
        // держим рулём нужный радиус
        in.steer = Clamp(-err * 2.0f * k.driftDir, -1, 1) * k.driftDir;
    }
    (void)n;
    return in;
}

void KartCollide(std::vector<Kart>& karts) {
    for (size_t a = 0; a < karts.size(); a++)
        for (size_t b = a + 1; b < karts.size(); b++) {
            Vector3 d = Vector3Subtract(karts[b].pos, karts[a].pos);
            d.y = 0;
            float dist = Vector3Length(d);
            float minD = 1.8f;
            if (dist < minD && dist > 1e-4f) {
                Vector3 nrm = Vector3Scale(d, 1 / dist);
                float pen = (minD - dist) * 0.5f;
                karts[a].pos = Vector3Subtract(karts[a].pos, Vector3Scale(nrm, pen));
                karts[b].pos = Vector3Add(karts[b].pos, Vector3Scale(nrm, pen));
                float s = (karts[a].speed + karts[b].speed) * 0.5f;
                karts[a].speed = Lerp(karts[a].speed, s, 0.3f);
                karts[b].speed = Lerp(karts[b].speed, s, 0.3f);
            }
        }
}

// ---------------- модель ----------------
struct PartSink {
    const Prims& P;
    std::vector<DrawItem>& out;
    Matrix base;
    void Add(const Mesh& m, Matrix local, Color c, float spec = 0.35f, float rim = 0.25f, float em = 0) {
        out.push_back({ &m, MatrixMultiply(local, base), c, P.tex, spec, em, rim, true });
    }
    void Sphere(Vector3 p, Vector3 s, Color c, float spec = 0.25f, Vector3 rot = { 0, 0, 0 }) { Add(P.sphere, TRS(p, rot, s), c, spec, 0.35f); }
    void Box(Vector3 p, Vector3 s, Color c, float spec = 0.45f, Vector3 rot = { 0, 0, 0 }) { Add(P.cube, TRS(p, rot, s), c, spec, 0.2f); }
    // цилиндр по центру, ось Y
    void Cyl(Vector3 p, Vector3 s, Color c, Vector3 rot, float spec = 0.5f) {
        Matrix m = MatrixMultiply(MatrixTranslate(0, -0.5f, 0), TRS(p, rot, s));
        Add(P.cyl, m, c, spec, 0.2f);
    }
    // «палка» от a до b
    void Limb(Vector3 a, Vector3 b, float r, Color c) {
        Vector3 d = Vector3Subtract(b, a);
        float len = Vector3Length(d);
        Quaternion q = QuaternionFromVector3ToVector3({ 0, 1, 0 }, Vector3Scale(d, 1 / len));
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(r, len, r), QuaternionToMatrix(q)), MatrixTranslate(a.x, a.y, a.z));
        Add(P.cyl, m, c, 0.2f, 0.3f);
    }
    void Cone(Vector3 p, Vector3 s, Color c, Vector3 rot) { Add(P.cone, TRS(p, rot, s), c, 0.2f, 0.3f); }
};


// ---------- футболист «Финт»: мяч, кубок и сам гонщик ----------
static const Color kGold = { 255, 198, 46, 255 };

// футбольный мяч: белый шар с тёмными пятнами по вершинам икосаэдра
static void DrawBall(PartSink& D, Vector3 c, float r, float spin);
void DrawFootball(const Prims& P, std::vector<DrawItem>& out, Vector3 c, float r, float spin) {
    PartSink S{ P, out, MatrixIdentity() };
    DrawBall(S, c, r, spin);
}
static void DrawBall(PartSink& D, Vector3 c, float r, float spin) {
    D.Sphere(c, { r, r, r }, { 248, 248, 250, 255 }, 0.5f);
    const float g = 1.618f;
    Vector3 v[12] = { { 0, 1, g }, { 0, 1, -g }, { 0, -1, g }, { 0, -1, -g }, { 1, g, 0 }, { 1, -g, 0 },
                      { -1, g, 0 }, { -1, -g, 0 }, { g, 0, 1 }, { g, 0, -1 }, { -g, 0, 1 }, { -g, 0, -1 } };
    Matrix rot = MatrixMultiply(MatrixRotateX(spin * 0.7f), MatrixRotateY(spin));
    for (Vector3 d : v) {
        Vector3 n = Vector3Transform(Vector3Normalize(d), rot);
        D.Sphere(Vector3Add(c, Vector3Scale(n, r * 0.93f)), { r * 0.24f, r * 0.24f, r * 0.24f }, { 34, 38, 52, 255 }, 0.4f);
    }
}

// золотой кубок (s — масштаб), низ подставки в точке p
static void DrawCup(PartSink& D, Vector3 p, float s) {
    auto P = [&](float x, float y, float z) { return Vector3{ p.x + x * s, p.y + y * s, p.z + z * s }; };
    D.Cyl(P(0, 0.04f, 0), { 0.15f * s, 0.08f * s, 0.15f * s }, { 60, 64, 80, 255 }, { 0, 0, 0 }, 0.6f);  // подставка
    D.Cyl(P(0, 0.12f, 0), { 0.10f * s, 0.08f * s, 0.10f * s }, kGold, { 0, 0, 0 }, 1.0f);
    D.Cyl(P(0, 0.24f, 0), { 0.035f * s, 0.18f * s, 0.035f * s }, kGold, { 0, 0, 0 }, 1.0f);              // ножка
    D.Sphere(P(0, 0.42f, 0), { 0.16f * s, 0.15f * s, 0.16f * s }, kGold, 1.0f);                           // чаша
    D.Cyl(P(0, 0.52f, 0), { 0.165f * s, 0.06f * s, 0.165f * s }, kGold, { 0, 0, 0 }, 1.0f);
    for (int q = -1; q <= 1; q += 2)                                                                     // ручки
        D.Sphere(P(q * 0.19f, 0.44f, 0), { 0.05f * s, 0.09f * s, 0.03f * s }, kGold, 1.0f);
}

static void DrawFootballer(PartSink& D, const CharacterInfo& C, const Kart& k, float time) {
    Color skin = C.fur, hair = C.fur2;
    Color shirt = C.kart, white = { 250, 250, 252, 255 }, black = { 22, 22, 26, 255 };
    Color skinDark = { 226, 170, 140, 255 };
    // туловище: синяя футболка с белой полосой и придуманной эмблемой
    D.Sphere({ 0, 0.45f, 0 }, { 0.42f, 0.5f, 0.36f }, shirt, 0.3f);
    D.Sphere({ 0, 0.5f, 0 }, { 0.425f, 0.055f, 0.365f }, white, 0.3f);
    D.Cyl({ 0, 0.86f, 0.02f }, { 0.22f, 0.06f, 0.2f }, white, { 0, 0, 0 }, 0.3f);           // воротник
    D.Sphere({ 0.15f, 0.65f, 0.29f }, { 0.08f, 0.095f, 0.04f }, C.accent, 0.9f);             // эмблема-щит
    D.Sphere({ 0.15f, 0.66f, 0.32f }, { 0.035f, 0.04f, 0.015f }, white, 0.6f);               // мяч на эмблеме
    // голова
    const float hy = 1.13f, hz = 0.04f;
    D.Sphere({ 0, hy, hz }, { 0.42f, 0.4f, 0.4f }, skin, 0.25f);
    for (int s = -1; s <= 1; s += 2) {
        D.Sphere({ s * 0.41f, hy, 0.02f }, { 0.06f, 0.1f, 0.08f }, skin);                      // уши
        D.Sphere({ s * 0.25f, 1.04f, 0.34f }, { 0.05f, 0.035f, 0.03f }, { 250, 176, 160, 255 }); // щёки
    }
    D.Sphere({ 0, 1.08f, 0.44f }, { 0.055f, 0.045f, 0.04f }, skinDark);                          // нос
    {                                                                                            // улыбка дугой
        auto pt = [](float t) { return Vector3{ t * 0.1f, 0.99f - (1 - t * t) * 0.035f, 0.418f - t * t * 0.022f }; };
        for (int q = -4; q < 4; q++) D.Limb(pt(q / 4.0f), pt((q + 1) / 4.0f), 0.014f, { 120, 46, 46, 255 });
    }
    // глаза (моргание как у всех)
    float blink = fmodf(time + C.species * 0.7f, 3.7f) < 0.12f ? 0.15f : 1.0f;
    for (int s = -1; s <= 1; s += 2) {
        D.Sphere({ s * 0.14f, 1.2f, 0.37f }, { 0.1f, 0.12f * blink, 0.06f }, white, 0.8f);
        D.Sphere({ s * 0.135f, 1.2f, 0.41f }, { 0.06f, 0.07f * blink, 0.03f }, { 70, 150, 90, 255 }, 0.8f);
        D.Sphere({ s * 0.13f, 1.2f, 0.43f }, { 0.035f, 0.04f * blink, 0.02f }, black, 0.9f);
        D.Sphere({ s * 0.11f, 1.23f, 0.445f }, { 0.014f, 0.014f * blink, 0.01f }, white, 0.9f);
        D.Box({ s * 0.14f, 1.35f, 0.36f }, { 0.13f, 0.03f, 0.04f }, hair, 0.2f, { 0, 0, s * 0.18f }); // брови
    }
    // рыжие лохматые волосы, хохолок треплет ветер
    D.Sphere({ 0, 1.3f, -0.06f }, { 0.44f, 0.3f, 0.4f }, hair, 0.2f);
    for (int q = -2; q <= 2; q++)
        D.Sphere({ q * 0.1f, 1.43f - fabsf((float)q) * 0.02f, 0.27f - fabsf((float)q) * 0.03f }, { 0.11f, 0.08f, 0.09f }, hair, 0.2f);
    for (int s = -1; s <= 1; s += 2)                                                             // виски
        D.Sphere({ s * 0.35f, 1.27f, -0.04f }, { 0.12f, 0.16f, 0.22f }, hair, 0.2f);
    float wind = Clamp(fabsf(k.speed) / 25.0f, 0, 1);
    float flap = sinf(time * 16) * 0.1f * wind;
    for (int q = 0; q < 5; q++) {                                                                // зачёс назад, его треплет ветер
        float x = (q - 2) * 0.09f;
        D.Sphere({ x, 1.55f - fabsf(x) * 0.4f, 0.1f - fabsf(x) * 0.3f }, { 0.08f, 0.07f, 0.2f }, hair, 0.2f, { -0.35f - 0.25f * wind + flap, 0, -x * 0.8f });
    }
    // руки: рукава футболки с белыми манжетами
    float sv = k.steerVis * 0.08f;
    for (int s = -1; s <= 1; s += 2) {
        Vector3 sh = { s * 0.33f, 0.72f, 0.06f };
        bool cheer = k.finished && s > 0;   // на финише поднимает кубок над головой
        Vector3 hand = cheer ? Vector3{ 0.42f, 1.62f + sinf(time * 7) * 0.05f, 0.2f }
                             : Vector3{ s * 0.17f + sv * (s > 0 ? 1 : -1) * 0.5f, 0.42f + s * sv, 0.62f };
        Vector3 mid = Vector3Lerp(sh, hand, 0.35f);
        D.Sphere(sh, { 0.13f, 0.13f, 0.13f }, shirt, 0.3f);
        D.Limb(sh, mid, 0.1f, shirt);
        D.Sphere(mid, { 0.1f, 0.1f, 0.1f }, white, 0.3f);
        D.Limb(mid, hand, 0.072f, skin);
        D.Sphere(hand, { 0.09f, 0.09f, 0.09f }, skin);
        if (cheer) DrawCup(D, Vector3Add(hand, { 0, 0.04f, 0 }), 1.0f);
    }
}

static void DrawDriver(PartSink& S, const CharacterInfo& C, const Kart& k, float time) {
    Color fur = C.fur, fur2 = C.fur2;
    Color black = { 22, 22, 26, 255 }, white = { 250, 250, 252, 255 };
    // сиденье водителя; наклон в повороте
    Matrix lean = MatrixMultiply(MatrixRotateZ(k.lean * 1.6f), MatrixTranslate(0, 0.55f + k.bodyBob, -0.32f));
    PartSink D{ S.P, S.out, MatrixMultiply(lean, S.base) };
    if (C.species == FOOTBALLER) { DrawFootballer(D, C, k, time); return; }
    bool frog = C.species == FROG;
    float hy = frog ? 1.02f : 1.12f;
    D.Sphere({ 0, 0.45f, 0 }, { 0.42f, 0.5f, 0.36f }, fur);
    D.Sphere({ 0, 0.42f, 0.13f }, { 0.32f, 0.38f, 0.26f }, C.species == SKUNK ? fur : fur2);
    // шарф развевается
    D.Cyl({ 0, 0.84f, 0.0f }, { 0.31f, 0.09f, 0.29f }, C.accent, { 0, 0, 0 }, 0.3f);
    float fl = sinf(time * 18 + C.species) * 0.25f;
    D.Box({ 0.12f, 0.86f, -0.42f }, { 0.12f, 0.05f, 0.5f }, C.accent, 0.3f, { fl * 0.4f, 0.25f, fl });
    // голова
    if (frog) D.Sphere({ 0, hy, 0.06f }, { 0.48f, 0.32f, 0.42f }, fur);
    else D.Sphere({ 0, hy, 0.05f }, { 0.40f, 0.37f, 0.38f }, fur);
    // морда и нос
    switch (C.species) {
    case SKUNK:
        D.Sphere({ 0, 1.03f, 0.32f }, { 0.19f, 0.15f, 0.18f }, fur);
        D.Sphere({ 0, 1.09f, 0.48f }, { 0.07f, 0.06f, 0.06f }, { 245, 130, 160, 255 }, 0.6f);
        D.Sphere({ 0, 1.42f, 0.02f }, { 0.08f, 0.1f, 0.33f }, white);        // белая полоса на голове
        D.Sphere({ 0, 1.16f, 0.36f }, { 0.05f, 0.06f, 0.12f }, white);       // и на переносице
        D.Sphere({ 0, 0.58f, -0.26f }, { 0.12f, 0.42f, 0.18f }, white);      // полоса на спине
        for (int s = -1; s <= 1; s += 2) {
            D.Sphere({ s * 0.24f, 1.42f, 0.0f }, { 0.11f, 0.13f, 0.06f }, fur);
            D.Sphere({ s * 0.24f, 1.42f, 0.03f }, { 0.06f, 0.08f, 0.04f }, { 240, 150, 170, 255 });
        }
        break;
    case FOX:
        D.Sphere({ 0, 1.02f, 0.36f }, { 0.17f, 0.13f, 0.28f }, fur2);
        D.Sphere({ 0, 1.06f, 0.62f }, { 0.07f, 0.06f, 0.06f }, black, 0.7f);
        for (int s = -1; s <= 1; s += 2) {
            D.Cone({ s * 0.2f, 1.36f, -0.02f }, { 0.13f, 0.34f, 0.08f }, fur, { 0, 0, -s * 0.28f });
            D.Cone({ s * 0.285f, 1.6f, -0.01f }, { 0.06f, 0.13f, 0.05f }, black, { 0, 0, -s * 0.28f });
            D.Sphere({ s * 0.2f, 1.02f, 0.2f }, { 0.16f, 0.12f, 0.14f }, fur2);
        }
        break;
    case RACCOON:
        D.Sphere({ 0, 1.03f, 0.33f }, { 0.18f, 0.14f, 0.2f }, fur2);
        D.Sphere({ 0, 1.08f, 0.52f }, { 0.07f, 0.06f, 0.06f }, black, 0.7f);
        D.Sphere({ 0, 1.2f, 0.25f }, { 0.36f, 0.11f, 0.14f }, { 40, 40, 46, 255 });  // «маска»
        for (int s = -1; s <= 1; s += 2) {
            D.Sphere({ s * 0.25f, 1.42f, 0.0f }, { 0.13f, 0.13f, 0.06f }, fur);
            D.Sphere({ s * 0.25f, 1.42f, 0.03f }, { 0.07f, 0.07f, 0.04f }, { 50, 50, 56, 255 });
        }
        break;
    case FROG:
        D.Box({ 0, 0.95f, 0.43f }, { 0.4f, 0.02f, 0.04f }, { 120, 40, 50, 255 }, 0.2f);
        for (int s = -1; s <= 1; s += 2) D.Sphere({ s * 0.3f, 0.98f, 0.3f }, { 0.08f, 0.05f, 0.04f }, { 250, 140, 160, 255 });
        break;
    default: break;
    }
    // глаза (моргание)
    float blink = fmodf(time + C.species * 0.7f, 3.7f) < 0.12f ? 0.15f : 1.0f;
    for (int s = -1; s <= 1; s += 2) {
        if (frog) {
            D.Sphere({ s * 0.19f, 1.32f, 0.14f }, { 0.16f, 0.16f * blink, 0.15f }, fur);
            D.Sphere({ s * 0.19f, 1.34f, 0.2f }, { 0.12f, 0.12f * blink, 0.11f }, white, 0.8f);
            D.Sphere({ s * 0.19f, 1.34f, 0.3f }, { 0.06f, 0.07f * blink, 0.04f }, black, 0.9f);
        } else {
            D.Sphere({ s * 0.14f, 1.2f, 0.31f }, { 0.1f, 0.12f * blink, 0.06f }, white, 0.8f);
            D.Sphere({ s * 0.13f, 1.2f, 0.36f }, { 0.05f, 0.06f * blink, 0.03f }, black, 0.9f);
        }
    }
    // руки к рулю
    float sv = k.steerVis * 0.08f;
    for (int s = -1; s <= 1; s += 2) {
        Vector3 sh = { s * 0.33f, 0.72f, 0.06f };
        Vector3 hand = { s * 0.17f + sv * (s > 0 ? 1 : -1) * 0.5f, 0.42f + s * sv, 0.62f };
        D.Limb(sh, hand, 0.075f, fur);
        D.Sphere(hand, { 0.09f, 0.09f, 0.09f }, frog ? fur2 : fur);
    }
    // хвост
    if (C.species == SKUNK) {
        Vector3 c = { 0, 0.9f, -0.74f };
        for (int q = 0; q < 6; q++) {
            float t = q / 5.0f;
            float a = DEG2RAD * Lerp(-115.0f, 75.0f, t) + sinf(time * 5) * 0.04f;
            float s = Lerp(0.2f, 0.37f, t);
            float R = 0.5f;
            Vector3 p = Vector3Add(c, { 0, sinf(a) * R, cosf(a) * R });
            D.Sphere(p, { s * 1.05f, s, s }, fur);
            if (q > 0) {
                Vector3 w = Vector3Add(c, { 0, sinf(a) * (R + s * 0.72f), cosf(a) * (R + s * 0.72f) });
                D.Sphere(w, { s * 0.42f, s * 0.5f, s * 0.55f }, white);
            }
        }
    } else if (C.species == FOX) {
        for (int q = 0; q < 5; q++) {
            float t = q / 4.0f;
            float wag = sinf(time * 6 + t * 2) * 0.12f * t;
            Vector3 p = { wag, 0.55f + t * 0.45f, -0.45f - t * 0.75f };
            float s = Lerp(0.2f, 0.34f, sinf(t * PI * 0.8f));
            D.Sphere(p, { s, s * 0.9f, s * 1.2f }, q == 4 ? fur2 : fur);
        }
    } else if (C.species == RACCOON) {
        for (int q = 0; q < 6; q++) {
            float t = q / 5.0f;
            Vector3 p = { sinf(time * 5) * 0.06f * t, 0.5f + t * 0.55f, -0.45f - t * 0.6f };
            D.Sphere(p, { 0.2f, 0.18f, 0.16f }, q % 2 ? Color{ 45, 45, 52, 255 } : fur);
        }
    }
}

void KartDraw(const Kart& k, const Prims& P, std::vector<DrawItem>& out, float time) {
    const CharacterInfo& C = kCharacters[k.ch];
    float sq = k.squash;
    Matrix body = MatrixMultiply(MatrixScale(1 + sq * 0.5f, 1 - sq, 1 + sq * 0.3f), k.Transform());
    PartSink S{ P, out, body };
    Color kc = C.kart, ac = C.accent;
    Color dark = { 34, 34, 40, 255 }, chrome = { 210, 214, 222, 255 }, tyre = { 28, 28, 30, 255 };
    // корпус
    S.Box({ 0, 0.34f, 0.05f }, { 1.25f, 0.2f, 2.0f }, kc, 0.7f);
    for (int s = -1; s <= 1; s += 2) {
        S.Box({ s * 0.6f, 0.46f, 0.05f }, { 0.32f, 0.3f, 1.3f }, kc, 0.7f);
        S.Box({ s * 0.62f, 0.52f, 0.05f }, { 0.34f, 0.06f, 1.1f }, ac, 0.6f);
    }
    S.Box({ 0, 0.47f, 0.95f }, { 0.9f, 0.26f, 0.7f }, kc, 0.75f, { -0.12f, 0, 0 });
    S.Box({ 0, 0.31f, 1.3f }, { 1.45f, 0.14f, 0.22f }, dark, 0.3f);
    if (C.species == FOOTBALLER) {
        // кубок на носу карта (на финише он у гонщика в руке), мяч на боковом понтоне
        if (!k.finished) DrawCup(S, { 0, 0.5f, 1.2f }, 0.75f);
        DrawBall(S, { -0.66f, 0.78f, -0.42f }, 0.2f, k.wheelSpin * 0.05f + time * 0.4f);
    } else S.Sphere({ 0, 0.56f, 1.25f }, { 0.22f, 0.12f, 0.1f }, ac, 0.6f);
    // двигатель, выхлоп, спойлер
    S.Box({ 0, 0.62f, -0.88f }, { 0.78f, 0.45f, 0.5f }, { 90, 92, 104, 255 }, 0.8f);
    for (int s = -1; s <= 1; s += 2) {
        S.Cyl({ s * 0.26f, 0.72f, -1.18f }, { 0.09f, 0.42f, 0.09f }, chrome, { PI / 2, 0, 0 }, 1.0f);
        S.Box({ s * 0.5f, 0.95f, -1.0f }, { 0.06f, 0.42f, 0.1f }, dark, 0.3f);
    }
    S.Box({ 0, 1.18f, -1.05f }, { 1.5f, 0.07f, 0.42f }, ac, 0.7f, { 0.12f, 0, 0 });
    // сиденье и руль
    S.Box({ 0, 0.82f, -0.62f }, { 0.62f, 0.62f, 0.14f }, dark, 0.2f, { -0.2f, 0, 0 });
    S.Cyl({ 0, 0.82f, 0.52f }, { 0.04f, 0.42f, 0.04f }, dark, { -1.0f, 0, 0 }, 0.4f);
    S.Cyl({ 0, 0.97f, 0.36f }, { 0.2f, 0.04f, 0.2f }, dark, { -1.0f, 0, k.steerVis * 0.6f }, 0.3f);
    // колёса
    struct W { float x, z, r, w; bool front; } wh[] = { { 0.8f, -0.74f, 0.4f, 0.38f, false }, { -0.8f, -0.74f, 0.4f, 0.38f, false },
                                                        { 0.74f, 0.82f, 0.33f, 0.3f, true }, { -0.74f, 0.82f, 0.33f, 0.3f, true } };
    for (auto& w : wh) {
        float steer = w.front ? -k.steerVis * 0.42f : 0;
        Matrix spin = MatrixRotateY(k.wheelSpin);
        Matrix place = MatrixMultiply(MatrixMultiply(MatrixRotateZ(PI / 2), MatrixRotateY(steer)), MatrixTranslate(w.x, w.r, w.z));
        Matrix tyreM = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -0.5f, 0), MatrixScale(w.r, w.w, w.r)), spin), place);
        S.Add(P.cyl, tyreM, tyre, 0.15f, 0.15f);
        Matrix hubM = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -0.5f, 0), MatrixScale(w.r * 0.58f, w.w + 0.03f, w.r * 0.58f)), spin), place);
        S.Add(P.cyl, hubM, ac, 0.9f, 0.2f);
        // спица, чтобы было видно вращение
        Matrix spoke = MatrixMultiply(MatrixMultiply(MatrixScale(w.r * 1.7f, w.w + 0.05f, 0.09f), spin), place);
        S.Add(P.cube, spoke, chrome, 0.9f, 0.1f);
    }
    // номер-эмблема на носу
    DrawDriver(S, C, k, time);
}
