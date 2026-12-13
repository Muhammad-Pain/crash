// ТУРБО КАРТ — аркадные гонки на картах (C++ / raylib)
// Персонажи и вся графика — оригинальные, создаются процедурно.
#include "common.h"
#include "track.h"
#include "render.h"
#include "world.h"
#include "kart.h"
#include "particles.h"
#include <algorithm>
#include <string>

enum State { MENU, COUNTDOWN, RACE, FINISHED };

struct Game {
    World world;
    Renderer R;
    Particles fx;
    Prims prims;
    Font font{};
    std::vector<Kart> karts;
    int playerChar = SKUNK;
    int laps = 3;
    State state = MENU;
    float stateTime = 0, raceTime = 0, time = 0;
    Camera3D cam{};
    float camYaw = 0;
    std::vector<int> finishOrder;
    bool autopilot = false;
    // камера для особых кадров (скриншоты)
    bool camOverride = false;
    bool heroNames = false;   // кадр «гонщики»: только имена над героями
    Camera3D camShot{};

    Kart& Player() { return karts[0]; }

    void SetupRace() {
        karts.clear();
        finishOrder.clear();
        Track& T = world.track;
        int others[3], o = 0;
        for (int c = 0; c < SPECIES_COUNT; c++) if (c != playerChar) others[o++] = c;
        for (int i = 0; i < 4; i++) {
            Kart k;
            k.ch = i == 0 ? playerChar : others[i - 1];
            k.player = i == 0;
            // игрок стартует последним — есть кого обгонять
            int slot = i == 0 ? 3 : i - 1;
            int row = slot / 2, col = slot % 2;
            int si = (int)T.s.size() - 4 - row * 5;
            float lat = col ? 3.2f : -3.2f;
            k.pos = T.PointAt(si, lat, 0.05f);
            const TrackSample& S = T.At(si);
            k.yaw = k.moveYaw = atan2f(S.fwd.x, S.fwd.z);
            k.up = S.up;
            k.hint = si;
            TrackProj pr = T.Project(k.pos, si);
            k.lastAlong = pr.along;
            k.progress = pr.along > T.length / 2 ? pr.along - T.length : pr.along;
            k.aiOffset = lat * 0.6f;
            k.aiPhase = 0.7f + i * 0.9f;
            k.skill = 0.95f;
            karts.push_back(k);
        }
        camYaw = karts[0].yaw;
        fx.list.clear();
    }

    void Init(bool high) {
        int cps[256 + 128], nc = 0;
        for (int c = 32; c < 127; c++) cps[nc++] = c;
        for (int c = 0x400; c < 0x460; c++) cps[nc++] = c;
        cps[nc++] = 0x2190; cps[nc++] = 0x2192; cps[nc++] = 0x2191; cps[nc++] = 0x2193; cps[nc++] = 0x2014;
        std::string fp = std::string(GetApplicationDirectory()) + "assets/fonts/DejaVuSans-Bold.ttf";
        if (!FileExists(fp.c_str())) fp = "assets/fonts/DejaVuSans-Bold.ttf";
        font = LoadFontEx(fp.c_str(), 64, cps, nc);
        SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
        R.Init(GetScreenWidth(), GetScreenHeight(), -6.0f);
        R.SetQuality(high);
        world.Build(font, high);
        R.waterLevel = world.track.waterLevel;
        fx.Init();
        prims.Init();
        SetupRace();
        cam.up = { 0, 1, 0 };
        cam.fovy = 68;
        cam.projection = CAMERA_PERSPECTIVE;
    }

    void Unload() { world.Unload(); R.Unload(); fx.Unload(); prims.Unload(); UnloadFont(font); }

    KartInput PlayerInput() {
        KartInput in;
        if (autopilot) {
            KartInput ai = AiInput(Player(), world.track, Player().progress, time);
            Player().skill = 1.0f;
            return ai;
        }
        float up = (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) ? 1.0f : 0.0f;
        float dn = (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) ? 1.0f : 0.0f;
        float rt = (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) ? 1.0f : 0.0f;
        float lf = (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) ? 1.0f : 0.0f;
        in.throttle = up - dn;
        in.steer = rt - lf;
        in.drift = IsKeyDown(KEY_SPACE) || IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        return in;
    }

    void Step(float dt) {
        time += dt;
        stateTime += dt;
        Track& T = world.track;
        bool racing = state == RACE || state == FINISHED;
        for (size_t i = 0; i < karts.size(); i++) {
            Kart& k = karts[i];
            KartInput in;
            if (racing) {
                if (k.player && !k.finished) in = PlayerInput();
                else { in = AiInput(k, T, Player().progress, time); if (k.player) k.skill = 0.9f; }
            }
            KartUpdate(k, in, dt, T, fx, time);
            if (racing && !k.finished && k.progress >= laps * T.length) {
                k.finished = true;
                k.finishTime = raceTime;
                finishOrder.push_back((int)i);
            }
        }
        KartCollide(karts);
        fx.Update(dt);
        if (racing) raceTime += dt;
        // места
        std::vector<int> ord(karts.size());
        for (size_t i = 0; i < ord.size(); i++) ord[i] = (int)i;
        std::sort(ord.begin(), ord.end(), [&](int a, int b) {
            auto ia = std::find(finishOrder.begin(), finishOrder.end(), a), ib = std::find(finishOrder.begin(), finishOrder.end(), b);
            if (ia != finishOrder.end() || ib != finishOrder.end()) return ia < ib;
            return karts[a].progress > karts[b].progress;
        });
        for (size_t p = 0; p < ord.size(); p++) karts[ord[p]].place = (int)p + 1;

        if (state == COUNTDOWN && stateTime >= 3.0f) { state = RACE; stateTime = 0; }
        if (state == RACE && Player().finished) { state = FINISHED; stateTime = 0; }
        UpdateCamera(dt);
    }

    void UpdateCamera(float dt) {
        Kart& p = Player();
        if (state == MENU || (state == FINISHED && stateTime > 2.5f)) {
            float a = time * 0.3f;
            Vector3 c = p.pos;
            cam.position = DampV(cam.position, { c.x + sinf(a) * 6.5f, c.y + 2.2f, c.z + cosf(a) * 6.5f }, 3, dt);
            cam.target = DampV(cam.target, { c.x, c.y + 1.0f, c.z }, 5, dt);
            cam.fovy = Damp(cam.fovy, 55, 3, dt);
            return;
        }
        float target = p.yaw + WrapAngle(p.moveYaw - p.yaw) * 0.5f;
        camYaw = WrapAngle(camYaw + WrapAngle(target - camYaw) * (1 - expf(-5.0f * dt)));
        Vector3 f = { sinf(camYaw), 0, cosf(camYaw) };
        float boost = p.boostTime > 0 ? 1.0f : 0.0f;
        float dist = 5.3f + boost * 0.8f + Clamp(p.speed / 30, 0, 1) * 0.6f;
        Vector3 want = Vector3Add(Vector3Subtract(p.pos, Vector3Scale(f, dist)), { 0, 2.5f, 0 });
        cam.position = DampV(cam.position, want, 12, dt);
        float ground = world.track.RoadHeight(world.track.Project(cam.position, p.hint), Clamp(world.track.Project(cam.position, p.hint).lateral, -12, 12));
        if (cam.position.y < ground + 1.0f) cam.position.y = ground + 1.0f;
        cam.target = Vector3Add(Vector3Add(p.pos, Vector3Scale(f, 3.5f)), { 0, 1.3f, 0 });
        cam.fovy = Damp(cam.fovy, 66 + Clamp(p.speed / 30, 0, 1) * 6 + boost * 10, 4, dt);
    }

    // ---------- отрисовка ----------
    void RenderScene() {
        std::vector<DrawItem> items = world.items;
        for (int pi : world.padItems) items[pi].emissive = 1.0f + 0.7f * (0.5f + 0.5f * sinf(time * 9));
        for (const Kart& k : karts) KartDraw(k, prims, items, time);
        Camera3D c = camOverride ? camShot : cam;
        Kart& p = Player();
        Vector3 focus = Vector3Add(p.pos, Vector3Scale(p.Fwd(), 30));
        if (camOverride) focus = c.target;
        float boost = (state == RACE && p.boostTime > 0 && !camOverride) ? Clamp(p.boostTime * 2, 0, 1) : 0;
        R.RenderFrame(items, c, focus, time, boost, [&] { fx.Draw(c, R.particle); });
        BeginTextureMode(R.outRT);
        DrawHUD();
        EndTextureMode();
    }

    void Text(const char* t, float x, float y, float size, Color c, int align = 0, bool shadow = true) {
        Vector2 sz = MeasureTextEx(font, t, size, 1);
        if (align == 1) x -= sz.x / 2;
        if (align == 2) x -= sz.x;
        if (shadow) DrawTextEx(font, t, { x + fminf(size * 0.05f, 4.0f), y + fminf(size * 0.06f, 4.0f) }, size, 1, Color{ 0, 0, 0, (unsigned char)(c.a * 0.6f) });
        DrawTextEx(font, t, { x, y }, size, 1, c);
    }
    static std::string FmtTime(float t) {
        int m = (int)(t / 60); float s = t - m * 60;
        return TextFormat("%d:%05.2f", m, s);
    }
    void Panel(float x, float y, float w, float h, float a = 0.45f) {
        DrawRectangleRounded({ x, y, w, h }, 0.25f, 8, Color{ 10, 14, 30, (unsigned char)(a * 255) });
        DrawRectangleRoundedLinesEx({ x, y, w, h }, 0.25f, 8, 2, Color{ 255, 255, 255, 40 });
    }

    void DrawMinimap(float x, float y, float size) {
        Track& T = world.track;
        static float minx = 1e9, maxx = -1e9, minz = 1e9, maxz = -1e9;
        if (minx > maxx) for (auto& s : T.s) { minx = fminf(minx, s.pos.x); maxx = fmaxf(maxx, s.pos.x); minz = fminf(minz, s.pos.z); maxz = fmaxf(maxz, s.pos.z); }
        float sc = (size - 30) / fmaxf(maxx - minx, maxz - minz);
        float ox = x + (size - (maxx - minx) * sc) / 2, oy = y + (size - (maxz - minz) * sc) / 2;
        auto M = [&](Vector3 p) { return Vector2{ ox + (maxx - p.x) * sc, oy + (maxz - p.z) * sc }; };
        Panel(x, y, size, size, 0.35f);
        for (size_t i = 0; i < T.s.size(); i += 2) {
            Vector2 a = M(T.s[i].pos), b = M(T.At((int)i + 2).pos);
            DrawLineEx(a, b, 7, Color{ 0, 0, 0, 120 });
            DrawLineEx(a, b, 4, Color{ 235, 235, 245, 230 });
        }
        Vector2 s0 = M(T.s[0].pos);
        DrawCircleV(s0, 4, Color{ 255, 255, 255, 255 });
        for (int i = (int)karts.size() - 1; i >= 0; i--) {
            Vector2 p = M(karts[i].pos);
            Color c = kCharacters[karts[i].ch].kart;
            DrawCircleV(p, karts[i].player ? 8.0f : 6.0f, BLACK);
            DrawCircleV(p, karts[i].player ? 6.0f : 4.5f, c);
        }
    }

    void DrawHUD() {
        float W = (float)R.w, H = (float)R.h;
        Kart& p = Player();
        if (heroNames) {
            Camera3D c = camOverride ? camShot : cam;
            for (const Kart& k : karts) {
                Vector2 s = GetWorldToScreenEx(k.Local({ 0, 2.75f, 0 }), c, R.w, R.h);
                Text(kCharacters[k.ch].name, s.x, s.y - 30, 34, kCharacters[k.ch].kart, 1);
            }
            Text("ТУРБО КАРТ", W / 2, 24, 64, Color{ 255, 214, 60, 255 }, 1);
            return;
        }
        if (state == MENU) {
            float pulse = 0.5f + 0.5f * sinf(time * 3);
            Text("ТУРБО КАРТ", W / 2, 34, 92, Color{ 255, 214, 60, 255 }, 1);
            Text("аркадные гонки на картах", W / 2, 132, 28, Color{ 255, 255, 255, 230 }, 1);
            const CharacterInfo& C = kCharacters[playerChar];
            float px = 40, py = H - 290;
            Panel(px, py, 420, 250, 0.55f);
            Text(C.name, px + 24, py + 16, 54, C.kart);
            Text(C.title, px + 24, py + 78, 24, WHITE);
            const char* lbl[] = { "Скорость", "Разгон", "Управление" };
            float vals[] = { C.speed, C.accel, C.handling };
            for (int i = 0; i < 3; i++) {
                float yy = py + 124 + i * 36;
                Text(lbl[i], px + 24, yy, 22, Color{ 220, 225, 240, 255 }, 0, false);
                DrawRectangleRounded({ px + 180, yy + 4, 210, 16 }, 1, 6, Color{ 255, 255, 255, 40 });
                DrawRectangleRounded({ px + 180, yy + 4, 210 * vals[i], 16 }, 1, 6, C.accent);
            }
            for (int i = 0; i < SPECIES_COUNT; i++) {
                float cx = px + 40 + i * 40, cy = py - 22;
                DrawCircle((int)cx, (int)cy, i == playerChar ? 13.0f : 9.0f, i == playerChar ? WHITE : Color{ 255, 255, 255, 90 });
                DrawCircle((int)cx, (int)cy, i == playerChar ? 10.0f : 7.0f, kCharacters[i].kart);
            }
            float rx = W - 470, ry = H - 250;
            Panel(rx, ry, 430, 210, 0.45f);
            Text("←  →   выбор гонщика", rx + 22, ry + 18, 24, WHITE, 0, false);
            Text("W / ↑   газ,   S / ↓   тормоз", rx + 22, ry + 54, 22, Color{ 220, 225, 240, 255 }, 0, false);
            Text("A D / ← →   руль", rx + 22, ry + 86, 22, Color{ 220, 225, 240, 255 }, 0, false);
            Text("ПРОБЕЛ   дрифт (держать)", rx + 22, ry + 118, 22, Color{ 220, 225, 240, 255 }, 0, false);
            Text(R.high ? "F1   графика: высокая" : "F1   графика: простая", rx + 22, ry + 150, 22, Color{ 160, 230, 255, 255 }, 0, false);
            Text("ENTER — СТАРТ", W / 2, H - 70, 40, Color{ 255, 255, 255, (unsigned char)(150 + 105 * pulse) }, 1);
            return;
        }
        // круг и время
        Panel(24, 20, 230, 110);
        Text("КРУГ", 44, 30, 22, Color{ 200, 210, 235, 255 }, 0, false);
        int lap = std::min(std::max(p.lap, 1), laps);
        Text(TextFormat("%d/%d", lap, laps), 44, 52, 52, WHITE);
        Text(FmtTime(p.finished ? p.finishTime : raceTime).c_str(), 150, 30, 22, Color{ 255, 230, 150, 255 }, 0, false);
        // место
        Panel(W - 190, 20, 166, 110);
        Text("МЕСТО", W - 170, 30, 22, Color{ 200, 210, 235, 255 }, 0, false);
        Color pc = p.place == 1 ? Color{ 255, 210, 50, 255 } : WHITE;
        Text(TextFormat("%d", p.place), W - 170, 46, 70, pc);
        Text(TextFormat("/%d", (int)karts.size()), W - 112, 76, 30, Color{ 200, 210, 235, 255 });
        // спидометр
        {
            Vector2 c = { W - 110, H - 110 };
            float kmh = fabsf(p.speed) * 3.6f;
            float frac = Clamp(kmh / 150.0f, 0, 1);
            DrawCircleV(c, 92, Color{ 10, 14, 30, 120 });
            DrawRing(c, 74, 86, 135, 405, 48, Color{ 255, 255, 255, 50 });
            Color gc = p.boostTime > 0 ? Color{ 255, 140, 40, 255 } : Color{ 90, 210, 255, 255 };
            DrawRing(c, 74, 86, 135, 135 + 270 * frac, 48, gc);
            Text(TextFormat("%d", (int)kmh), c.x, c.y - 34, 48, WHITE, 1);
            Text("км/ч", c.x, c.y + 18, 20, Color{ 200, 210, 235, 255 }, 1, false);
        }
        // дрифт / турбо
        if (p.drifting) {
            float x = W / 2 - 150, y = H - 70;
            Color lc[] = { { 200, 200, 200, 255 }, { 80, 170, 255, 255 }, { 255, 150, 30, 255 }, { 220, 80, 255, 255 } };
            Text("ДРИФТ", W / 2, y - 40, 28, lc[p.driftLevel], 1);
            for (int i = 0; i < 3; i++) {
                float seg = Clamp((p.driftTime - (i == 0 ? 0 : i == 1 ? 0.8f : 1.7f)) / (i == 0 ? 0.8f : i == 1 ? 0.9f : 1.0f), 0, 1);
                DrawRectangleRounded({ x + i * 102, y, 96, 18 }, 1, 6, Color{ 255, 255, 255, 50 });
                DrawRectangleRounded({ x + i * 102, y, 96 * seg, 18 }, 1, 6, lc[i + 1]);
            }
        } else if (p.boostTime > 0) {
            unsigned char a = (unsigned char)(180 + 75 * sinf(time * 20));
            Text("ТУРБО!", W / 2, H - 100, 52, Color{ 255, 170, 40, a }, 1);
        }
        DrawMinimap(24, H - 244, 220);
        // обратный отсчёт
        if (state == COUNTDOWN) {
            int n = 3 - (int)stateTime;
            float f = stateTime - floorf(stateTime);
            float s = 1.6f - f * 0.6f;
            Text(TextFormat("%d", n), W / 2, H / 2 - 110 * s / 1.2f, 160 * s, Color{ 255, 220, 60, (unsigned char)(255 * (1 - f * 0.5f)) }, 1);
        } else if (state == RACE && stateTime < 1.0f) {
            Text("СТАРТ!", W / 2, H / 2 - 90, 130, Color{ 120, 255, 120, (unsigned char)(255 * (1 - stateTime)) }, 1);
        } else if (state == RACE && p.lap == laps && p.progress - (laps - 1) * world.track.length < 40) {
            Text("ПОСЛЕДНИЙ КРУГ!", W / 2, 150, 48, Color{ 255, 120, 80, 255 }, 1);
        }
        if (state == FINISHED) {
            if (stateTime < 2.5f) { Text("ФИНИШ!", W / 2, H / 2 - 120, 120, Color{ 255, 220, 60, 255 }, 1); return; }
            float pw = 520, ph = 330, px = W / 2 - pw / 2, py = H / 2 - ph / 2;
            Panel(px, py, pw, ph, 0.7f);
            Text("РЕЗУЛЬТАТЫ", W / 2, py + 18, 42, Color{ 255, 214, 60, 255 }, 1);
            std::vector<int> ord(karts.size());
            for (size_t i = 0; i < ord.size(); i++) ord[i] = (int)i;
            std::sort(ord.begin(), ord.end(), [&](int a, int b) { return karts[a].place < karts[b].place; });
            for (size_t r = 0; r < ord.size(); r++) {
                const Kart& k = karts[ord[r]];
                float yy = py + 84 + r * 46;
                Color c = k.player ? Color{ 255, 240, 140, 255 } : WHITE;
                Text(TextFormat("%d.", (int)r + 1), px + 40, yy, 32, c);
                DrawCircle((int)(px + 100), (int)(yy + 18), 10, kCharacters[k.ch].kart);
                Text(kCharacters[k.ch].name, px + 124, yy, 32, c);
                Text(k.finished ? FmtTime(k.finishTime).c_str() : "—", px + pw - 40, yy, 32, c, 2);
            }
            Text("ENTER — ещё раз     ESC — меню", W / 2, py + ph - 46, 24, Color{ 200, 210, 235, 255 }, 1, false);
        }
    }

    bool SaveShot(const char* dir, const char* name) {
        RenderScene();
        Image img = LoadImageFromTexture(R.outRT.texture);
        ImageFlipVertical(&img);
        bool ok = ExportImage(img, TextFormat("%s/%s", dir, name));
        UnloadImage(img);
        TraceLog(LOG_WARNING, "shot %s -> %d", name, ok);
        return ok;
    }
};

// Автоматический показ: делает набор кадров (меню, старт, гонка, дрифт, ускорение, сравнение графики)
static void RunShots(Game& g, const char* dir) {
    const float dt = 1.0f / 60.0f;
    g.state = MENU; g.stateTime = 0;
    for (int i = 0; i < 150; i++) g.Step(dt);
    g.SaveShot(dir, "01_menu.png");
    {
        // все четыре гонщика в ряд
        Track& T = g.world.track;
        int si = 40;
        const TrackSample& S = T.At(si);
        float lats[] = { -4.5f, -1.5f, 1.5f, 4.5f };
        for (int i = 0; i < 4; i++) {
            Kart& k = g.karts[i];
            int ch = i == 0 ? 0 : g.karts[i].ch;
            (void)ch;
            k.pos = T.PointAt(si, lats[k.ch], 0.02f);
            k.yaw = k.moveYaw = atan2f(S.fwd.x, S.fwd.z) + PI + 0.35f;
            k.up = S.up; k.speed = 0; k.hint = si;
        }
        g.camOverride = true;
        g.camShot.position = Vector3Add(T.PointAt(si - 6, 0), { 0, 1.9f, 0 });
        g.camShot.target = Vector3Add(T.PointAt(si, 0), { 0, 1.2f, 0 });
        g.camShot.up = { 0, 1, 0 }; g.camShot.fovy = 42; g.camShot.projection = CAMERA_PERSPECTIVE;
        g.heroNames = true;
        g.SaveShot(dir, "08_heroes.png");
        g.heroNames = false;
        g.camOverride = false;
        g.SetupRace();
    }

    g.state = COUNTDOWN; g.stateTime = 0;
    for (int i = 0; i < 70; i++) g.Step(dt);
    {
        Track& T = g.world.track;
        const TrackSample& S = T.At((int)T.s.size() - 16);
        g.camOverride = true;
        g.camShot.position = Vector3Add(Vector3Add(S.pos, Vector3Scale(S.right, -5.5f)), { 0, 3.2f, 0 });
        g.camShot.target = Vector3Add(T.At(2).pos, { 0, 3.5f, 0 });
        g.camShot.up = { 0, 1, 0 }; g.camShot.fovy = 60; g.camShot.projection = CAMERA_PERSPECTIVE;
        g.SaveShot(dir, "02_start.png");
        g.camOverride = false;
    }
    g.autopilot = true;
    int stage = 0;
    for (int i = 0; i < 60 * 150 && stage < 5; i++) {
        g.Step(dt);
        Kart& p = g.Player();
        if (stage == 0 && g.raceTime > 16 && !p.drifting && p.boostTime <= 0 && fabsf(p.lateral) < 6) {
            g.SaveShot(dir, "03_race.png");
            g.R.SetQuality(false);
            g.SaveShot(dir, "00_simple_graphics_same_frame.png");
            g.R.SetQuality(true);
            stage = 1;
        } else if (stage == 1 && g.raceTime > 24 && p.drifting && p.driftLevel >= 2) {
            g.SaveShot(dir, "04_drift.png"); stage = 2;
        } else if (stage == 2 && p.boostTime > 0.6f && p.boostTime < 1.0f) {
            g.SaveShot(dir, "05_turbo.png"); stage = 3;
        } else if (stage == 3 && g.raceTime > 52 && p.grounded) {
            Vector3 f = p.Fwd();
            Vector3 r = Vector3Normalize(Vector3CrossProduct(f, { 0, 1, 0 }));
            g.camOverride = true;
            float side = p.lateral > 0 ? -1.0f : 1.0f;
            g.camShot.position = Vector3Add(Vector3Add(p.pos, Vector3Add(Vector3Scale(r, side * 3.4f), Vector3Scale(f, 3.6f))), { 0, 1.0f, 0 });
            g.camShot.target = Vector3Add(p.pos, { 0, 1.15f, 0 });
            g.camShot.fovy = 50;
            g.SaveShot(dir, "06_closeup.png");
            g.camOverride = false;
            stage = 4;
        } else if (stage == 4 && g.raceTime > 70) {
            Track& T = g.world.track;
            g.camOverride = true;
            g.camShot.position = Vector3Add(p.pos, { 30, 22, -25 });
            g.camShot.target = Vector3Add(p.pos, Vector3Scale(p.Fwd(), 25));
            g.camShot.fovy = 55;
            (void)T;
            g.SaveShot(dir, "07_aerial.png");
            g.camOverride = false;
            stage = 5;
        }
    }
}

int main(int argc, char** argv) {
    const char* shots = nullptr;
    bool low = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shots") && i + 1 < argc) shots = argv[++i];
        if (!strcmp(argv[i], "--low")) low = true;
    }
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    if (shots) SetTraceLogLevel(LOG_WARNING);
    InitWindow(1280, 720, "Турбо Карт");
    SetExitKey(KEY_NULL);
    SetTargetFPS(shots ? 0 : 144);

    Game g;
    g.Init(!low);
    if (shots) {
        RunShots(g, shots);
        g.Unload();
        CloseWindow();
        return 0;
    }

    float acc = 0;
    const float dt = 1.0f / 120.0f;
    bool quit = false;
    while (!WindowShouldClose() && !quit) {
        if (IsKeyPressed(KEY_F1)) g.R.SetQuality(!g.R.high);
        if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
        if (IsKeyPressed(KEY_F12)) {
            Image img = LoadImageFromTexture(g.R.outRT.texture);
            ImageFlipVertical(&img);
            ExportImage(img, TextFormat("turbokart_%d.png", (int)(GetTime() * 1000)));
            UnloadImage(img);
        }
        switch (g.state) {
        case MENU:
            if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) { g.playerChar = (g.playerChar + 1) % SPECIES_COUNT; g.SetupRace(); }
            if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) { g.playerChar = (g.playerChar + SPECIES_COUNT - 1) % SPECIES_COUNT; g.SetupRace(); }
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) { g.SetupRace(); g.state = COUNTDOWN; g.stateTime = 0; g.raceTime = 0; }
            if (IsKeyPressed(KEY_ESCAPE)) quit = true;
            break;
        case FINISHED:
            if (IsKeyPressed(KEY_ENTER)) { g.SetupRace(); g.state = COUNTDOWN; g.stateTime = 0; g.raceTime = 0; }
            if (IsKeyPressed(KEY_ESCAPE)) { g.SetupRace(); g.state = MENU; g.stateTime = 0; }
            break;
        default:
            if (IsKeyPressed(KEY_ESCAPE)) { g.SetupRace(); g.state = MENU; g.stateTime = 0; }
            if (IsKeyPressed(KEY_R) && g.state == RACE) {
                Kart& p = g.Player();
                const TrackSample& S = g.world.track.At(p.hint);
                p.pos = g.world.track.PointAt(p.hint, 0, 0.5f);
                p.yaw = p.moveYaw = atan2f(S.fwd.x, S.fwd.z);
                p.speed = 0;
            }
            break;
        }
        acc += fminf(GetFrameTime(), 0.1f);
        while (acc >= dt) { g.Step(dt); acc -= dt; }
        g.RenderScene();
        g.R.Present();
    }
    g.Unload();
    CloseWindow();
    return 0;
}
