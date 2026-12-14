// ТУРБО КАРТ — аркадные гонки на картах (C++ / raylib)
// Персонажи и вся графика — оригинальные, создаются процедурно.
#include "common.h"
#include "track.h"
#include "render.h"
#include "world.h"
#include "kart.h"
#include "particles.h"
#include "input.h"
#include "touch.h"
#include <algorithm>
#include <string>

enum State { MENU, COUNTDOWN, RACE, FINISHED };

// Настройка графики: авто (подбирается под скорость устройства) или вручную
enum GfxMode { GFXM_AUTO = 0, GFXM_LOW, GFXM_MEDIUM, GFXM_HIGH, GFXM_COUNT };
static const char* kGfxNames[] = { "авто", "низкая", "средняя", "высокая" };
static const char* kQualityNames[] = { "низкая", "средняя", "высокая" };

// Лестница автонастройки: уровень графики и доля разрешения экрана для 3D
struct GfxStep { int q; float scale; };
static const GfxStep kLadder[] = {
    { GFX_LOW, 0.6f }, { GFX_LOW, 0.8f }, { GFX_MEDIUM, 0.7f }, { GFX_MEDIUM, 0.85f }, { GFX_HIGH, 0.8f }, { GFX_HIGH, 1.0f },
};
static const int kLadderCount = (int)(sizeof(kLadder) / sizeof(kLadder[0]));

#if defined(PLATFORM_ANDROID)
static const bool kPhone = true;
#else
static const bool kPhone = false;
#endif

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
    bool paused = false;
    bool forcePadHints = false;  // для скриншотов: подсказки как для геймпада
    // камера для особых кадров (скриншоты)
    bool camOverride = false;
    bool heroNames = false;   // кадр «гонщики»: только имена над героями
    Camera3D camShot{};

    // интерфейс рисуется в своей системе координат: высота 720, ширина по пропорциям экрана
    float uiW = 1280, uiH = 720, uiScale = 1;

    // настройки
    int gfxMode = GFXM_HIGH;
    bool autoGas = true;      // сенсорное управление: карт едет сам, палец нужен только для тормоза
    // автонастройка графики
    int autoLevel = 3;
    float autoT = 0, autoGood = 0, autoUpBlock = 0, autoSinceUp = 1e9f;
    int autoN = 0, autoSkip = 120;   // первые кадры после загрузки не считаем: там прогрев шейдеров

    Kart& Player() { return karts[0]; }

    bool TouchMode() const { return gTouch.enabled && gPad.last != DEVICE_GAMEPAD; }

    void ApplyGfx() {
        if (gfxMode == GFXM_AUTO) { R.Configure(kLadder[autoLevel].q, kLadder[autoLevel].scale); return; }
        int q = gfxMode == GFXM_LOW ? GFX_LOW : gfxMode == GFXM_MEDIUM ? GFX_MEDIUM : GFX_HIGH;
        float s = kPhone ? (q == GFX_LOW ? 0.75f : q == GFX_MEDIUM ? 0.85f : 1.0f) : 1.0f;
        R.Configure(q, s);
    }
    std::string GfxText() const {
        if (gfxMode == GFXM_AUTO) return std::string("авто (") + kQualityNames[R.quality] + ")";
        return kGfxNames[gfxMode];
    }
    void CycleGfx() {
        // высокая → средняя → низкая → авто → высокая
        gfxMode = gfxMode == GFXM_HIGH ? GFXM_MEDIUM : gfxMode == GFXM_MEDIUM ? GFXM_LOW : gfxMode == GFXM_LOW ? GFXM_AUTO : GFXM_HIGH;
        autoGood = 0; autoT = 0; autoN = 0; autoSkip = 2;
        ApplyGfx();
        SaveSettings();
    }

    // подбор графики под устройство: падает FPS — ниже, долго всё плавно — пробуем выше
    void AutoGfx(float frameTime) {
        if (gfxMode != GFXM_AUTO) return;
        autoUpBlock -= frameTime;
        autoSinceUp += frameTime;
        if (autoSkip > 0) { autoSkip--; return; }   // кадр с пересозданием текстур не считаем
        autoT += fminf(frameTime, 0.25f);
        autoN++;
        if (autoT < 1.5f) return;
        float avg = autoT / autoN;
        autoT = 0; autoN = 0;
        if (avg > 1.0f / 45.0f && autoLevel > 0) {
            autoLevel--;
            if (autoSinceUp < 12.0f) autoUpBlock = 60.0f;   // только что поднимали — дольше не пробуем
            autoGood = 0; autoSkip = 3;
            ApplyGfx();
            SaveSettings();
        } else if (avg < 1.0f / 55.0f) {
            autoGood += 1.5f;
            if (autoGood >= 6.0f && autoLevel < kLadderCount - 1 && autoUpBlock <= 0) {
                autoLevel++;
                autoSinceUp = 0; autoGood = 0; autoSkip = 3;
                ApplyGfx();
                SaveSettings();
            }
        } else autoGood = 0;
    }

    void LoadSettings() {
        if (!kPhone) return;
        char* txt = LoadFileText("settings.txt");
        if (!txt) return;
        int g = gfxMode, a = autoGas ? 1 : 0, l = autoLevel;
        const char* p = strstr(txt, "gfx="); if (p) g = atoi(p + 4);
        p = strstr(txt, "autogas="); if (p) a = atoi(p + 8);
        p = strstr(txt, "level="); if (p) l = atoi(p + 6);
        UnloadFileText(txt);
        if (g >= 0 && g < GFXM_COUNT) gfxMode = g;
        autoGas = a != 0;
        if (l >= 0 && l < kLadderCount) autoLevel = l;
    }
    void SaveSettings() {
        if (!kPhone) return;
        SaveFileText("settings.txt", (char*)TextFormat("gfx=%d\nautogas=%d\nlevel=%d\n", gfxMode, autoGas ? 1 : 0, autoLevel));
    }

    void SetupRace() {
        karts.clear();
        finishOrder.clear();
        paused = false;
        Track& T = world.track;
        int others[SPECIES_COUNT], o = 0;
        for (int c = 0; c < SPECIES_COUNT; c++) if (c != playerChar) others[o++] = c;
        for (int i = 0; i < SPECIES_COUNT; i++) {
            Kart k;
            k.ch = i == 0 ? playerChar : others[i - 1];
            k.player = i == 0;
            // игрок стартует последним — есть кого обгонять
            int slot = i == 0 ? SPECIES_COUNT - 1 : i - 1;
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

    void Init(int startGfx) {
        int sw = GetScreenWidth(), sh = GetScreenHeight();
        // на очень плотных экранах картинку для интерфейса держим не выше 1440 строк
        if (sh > 1440) { sw = sw * 1440 / sh; sh = 1440; }
        uiScale = sh / 720.0f;
        uiH = 720.0f;
        uiW = sw / uiScale;

        int cps[256 + 128], nc = 0;
        for (int c = 32; c < 127; c++) cps[nc++] = c;
        for (int c = 0x400; c < 0x460; c++) cps[nc++] = c;
        cps[nc++] = 0x2190; cps[nc++] = 0x2192; cps[nc++] = 0x2191; cps[nc++] = 0x2193; cps[nc++] = 0x2014; cps[nc++] = 0x21BA;
        std::string fp = std::string(GetApplicationDirectory()) + "assets/fonts/DejaVuSans-Bold.ttf";
        if (!FileExists(fp.c_str())) fp = "assets/fonts/DejaVuSans-Bold.ttf";
        // шрифт с запасом по размеру: на экранах телефонов текст остаётся чётким
        int fsz = (int)Clamp(roundf(64 * uiScale * 1.25f), 64, 128);
        font = LoadFontEx(fp.c_str(), fsz, cps, nc);
        GenTextureMipmaps(&font.texture);
        SetTextureFilter(font.texture, TEXTURE_FILTER_TRILINEAR);
        R.Init(sw, sh, -6.0f);
        gfxMode = startGfx;
        LoadSettings();
        ApplyGfx();
        world.Build(font, true);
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
        // клавиатура и геймпад работают одновременно
        float gas = fmaxf(up, gPad.Gas()), brk = fmaxf(dn, gPad.Brake());
        float keySteer = rt - lf;
        in.steer = keySteer != 0 ? keySteer : gPad.Steer();
        in.drift = IsKeyDown(KEY_SPACE) || IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT) || gPad.Drift();
        if (TouchMode()) {
            TouchLayout L = Layout();
            if (gTouch.steer != 0) in.steer = gTouch.steer;
            bool tBrake = gTouch.Held(L.brake, L.brakeR * 1.2f, gTouch.steerId);
            bool tGas = autoGas ? !tBrake : gTouch.Held(L.gas, L.gasR * 1.2f, gTouch.steerId);
            if (tGas) gas = 1.0f;
            if (tBrake) { brk = 1.0f; if (autoGas) gas = 0.0f; }
            if (gTouch.Held(L.drift, L.driftR * 1.2f, gTouch.steerId)) in.drift = true;
        }
        in.throttle = Clamp(gas - brk, -1, 1);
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
        rlPushMatrix();
        rlScalef(uiScale, uiScale, 1);
        DrawHUD();
        rlPopMatrix();
        EndTextureMode();
    }

    // ---------- сенсорное управление ----------
    struct TouchLayout {
        Vector2 gas, brake, drift; float gasR, brakeR, driftR;
        Vector2 stickIdle; float stickR;
        Rectangle pause, reset;
        // меню
        Rectangle prevChar, nextChar, start, gfxBtn, gasBtn;
        // пауза и финиш
        Rectangle resume, pauseGfx, toMenuBtn, again, finMenu;
    };
    TouchLayout Layout() const {
        TouchLayout L{};
        float W = uiW, H = uiH;
        if (autoGas) {
            L.drift = { W - 150, H - 150 }; L.driftR = 95;
            L.brake = { W - 335, H - 105 }; L.brakeR = 62;
            L.gas = { -1000, -1000 }; L.gasR = 0;
        } else {
            L.gas = { W - 140, H - 150 }; L.gasR = 92;
            L.drift = { W - 320, H - 120 }; L.driftR = 72;
            L.brake = { W - 215, H - 305 }; L.brakeR = 56;
        }
        L.stickIdle = { 190, H - 170 }; L.stickR = 95;
        L.pause = { W - 190 - 96, 30, 80, 80 };
        L.reset = { W - 190 - 186, 30, 80, 80 };
        L.prevChar = { W / 2 - 340, H / 2 - 80, 110, 150 };
        L.nextChar = { W / 2 + 230, H / 2 - 80, 110, 150 };
        L.start = { W / 2 - 170, H - 126, 340, 92 };
        float rx = W - 470, ry = H - 290;
        L.gfxBtn = { rx + 20, ry + 66, 390, 72 };
        L.gasBtn = { rx + 20, ry + 152, 390, 72 };
        float pw = 560, ph = 380, px = W / 2 - pw / 2, py = H / 2 - ph / 2;
        L.resume = { px + 80, py + 110, pw - 160, 66 };
        L.pauseGfx = { px + 80, py + 190, pw - 160, 66 };
        L.toMenuBtn = { px + 80, py + 270, pw - 160, 66 };
        float fph = 150 + 46.0f * karts.size(), fpy = H / 2 - fph / 2;
        L.again = { W / 2 - 250, fpy + fph + 14, 230, 70 };
        L.finMenu = { W / 2 + 20, fpy + fph + 14, 230, 70 };
        return L;
    }

    void TouchButton(Rectangle r, const char* label, float size, Color fill, bool pressed) {
        Color f = pressed ? ColorScale(fill, 1.25f) : fill;
        DrawRectangleRounded(r, 0.35f, 10, f);
        DrawRectangleRoundedLinesEx(r, 0.35f, 10, 3, Color{ 255, 255, 255, (unsigned char)(pressed ? 230 : 120) });
        Vector2 m = MeasureTextEx(font, label, size, 1);
        Text(label, r.x + r.width / 2, r.y + (r.height - m.y) / 2, size, WHITE, 1, false);
    }
    void RoundButton(Vector2 c, float r, const char* label, float size, Color col, bool pressed) {
        DrawCircleV(c, r, Color{ 10, 14, 30, (unsigned char)(pressed ? 170 : 110) });
        DrawRing(c, r - 6, r, 0, 360, 48, Color{ col.r, col.g, col.b, (unsigned char)(pressed ? 255 : 170) });
        if (pressed) DrawCircleV(c, r - 10, Color{ col.r, col.g, col.b, 90 });
        Vector2 m = MeasureTextEx(font, label, size, 1);
        Text(label, c.x, c.y - m.y / 2, size, Color{ 255, 255, 255, (unsigned char)(pressed ? 255 : 220) }, 1, false);
    }

    void DrawTouchRace() {
        TouchLayout L = Layout();
        // руль
        if (gTouch.steerId >= 0) {
            Vector2 o = gTouch.steerOrigin;
            float dx = Clamp(gTouch.steerPos.x - o.x, -L.stickR, L.stickR);
            DrawCircleV(o, L.stickR, Color{ 10, 14, 30, 90 });
            DrawRing(o, L.stickR - 5, L.stickR, 0, 360, 48, Color{ 255, 255, 255, 120 });
            DrawCircleV({ o.x + dx, o.y }, 44, Color{ 255, 255, 255, 170 });
            DrawCircleV({ o.x + dx, o.y }, 36, Color{ 90, 210, 255, 200 });
        } else {
            Vector2 o = L.stickIdle;
            DrawCircleV(o, L.stickR, Color{ 10, 14, 30, 60 });
            DrawRing(o, L.stickR - 4, L.stickR, 0, 360, 48, Color{ 255, 255, 255, 70 });
            Text("←", o.x - 58, o.y - 22, 40, Color{ 255, 255, 255, 150 }, 1, false);
            Text("→", o.x + 58, o.y - 22, 40, Color{ 255, 255, 255, 150 }, 1, false);
            Text("руль", o.x, o.y + L.stickR + 6, 20, Color{ 255, 255, 255, 140 }, 1, false);
        }
        int sid = gTouch.steerId;
        if (!autoGas) RoundButton(L.gas, L.gasR, "ГАЗ", 30, Color{ 110, 230, 110, 255 }, gTouch.Held(L.gas, L.gasR * 1.2f, sid));
        RoundButton(L.drift, L.driftR, "ДРИФТ", 28, Color{ 255, 170, 40, 255 }, gTouch.Held(L.drift, L.driftR * 1.2f, sid));
        RoundButton(L.brake, L.brakeR, "ТОРМОЗ", 18, Color{ 255, 95, 95, 255 }, gTouch.Held(L.brake, L.brakeR * 1.2f, sid));
        // пауза и «на трассу»
        DrawRectangleRounded(L.pause, 0.3f, 8, Color{ 10, 14, 30, 130 });
        DrawRectangle((int)(L.pause.x + 27), (int)(L.pause.y + 22), 9, 36, WHITE);
        DrawRectangle((int)(L.pause.x + 44), (int)(L.pause.y + 22), 9, 36, WHITE);
        if (state == RACE) {
            DrawRectangleRounded(L.reset, 0.3f, 8, Color{ 10, 14, 30, 130 });
            Text("↺", L.reset.x + 40, L.reset.y + 10, 52, WHITE, 1, false);
        }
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

    // ---------- значки кнопок геймпада ----------
    bool PadHints() const { return forcePadHints || gPad.last == DEVICE_GAMEPAD; }

    // рисует значок кнопки (если draw) и возвращает его ширину; y — верх строки текста
    float PadIcon(const std::string& tok, float x, float y, float size, bool draw) {
        bool ps = gPad.style == PAD_STYLE_PS;
        float r = size * 0.56f;
        Vector2 c = { x + r, y + size * 0.55f };
        Color dark = { 24, 28, 44, 235 }, rim = { 255, 255, 255, 200 };
        int face = tok == "A" ? 0 : tok == "B" ? 1 : tok == "X" ? 2 : tok == "Y" ? 3 : -1;
        if (face >= 0) {
            if (!draw) return r * 2;
            DrawCircleV(c, r, dark);
            if (ps) {
                Color pc[] = { { 120, 170, 255, 255 }, { 255, 95, 95, 255 }, { 255, 140, 210, 255 }, { 90, 220, 160, 255 } };
                float q = r * 0.48f, th = fmaxf(2.0f, size * 0.09f);
                DrawRing(c, r - th, r, 0, 360, 32, Color{ pc[face].r, pc[face].g, pc[face].b, 120 });
                if (face == 0) { DrawLineEx({ c.x - q, c.y - q }, { c.x + q, c.y + q }, th, pc[0]); DrawLineEx({ c.x - q, c.y + q }, { c.x + q, c.y - q }, th, pc[0]); }
                if (face == 1) DrawRing(c, q - th * 0.5f, q + th * 0.5f, 0, 360, 32, pc[1]);
                if (face == 2) DrawRectangleLinesEx({ c.x - q * 0.9f, c.y - q * 0.9f, q * 1.8f, q * 1.8f }, th, pc[2]);
                if (face == 3) {
                    Vector2 a = { c.x, c.y - q }, b = { c.x - q, c.y + q * 0.75f }, d = { c.x + q, c.y + q * 0.75f };
                    DrawLineEx(a, b, th, pc[3]); DrawLineEx(b, d, th, pc[3]); DrawLineEx(d, a, th, pc[3]);
                }
            } else {
                Color xc[] = { { 110, 220, 90, 255 }, { 255, 90, 80, 255 }, { 80, 160, 255, 255 }, { 255, 210, 60, 255 } };
                DrawRing(c, r - fmaxf(2.0f, size * 0.08f), r, 0, 360, 32, xc[face]);
                Vector2 m = MeasureTextEx(font, tok.c_str(), size * 0.78f, 1);
                DrawTextEx(font, tok.c_str(), { c.x - m.x / 2, c.y - m.y / 2 }, size * 0.78f, 1, xc[face]);
            }
            return r * 2;
        }
        if (tok == "LS" || tok == "DPAD") {
            if (!draw) return r * 2;
            DrawCircleV(c, r, dark);
            if (tok == "LS") {
                DrawRing(c, r * 0.72f, r * 0.86f, 0, 360, 32, rim);
                DrawCircleV(c, r * 0.42f, rim);
            } else {
                float w = r * 0.42f, l = r * 0.80f;
                DrawRectangleRec({ c.x - w / 2, c.y - l, w, l * 2 }, rim);
                DrawRectangleRec({ c.x - l, c.y - w / 2, l * 2, w }, rim);
            }
            return r * 2;
        }
        // плечевые кнопки, курки, центральные кнопки — плашка с надписью
        const char* lbl = tok.c_str();
        if (tok == "LB") lbl = ps ? "L1" : "LB";
        if (tok == "RB") lbl = ps ? "R1" : "RB";
        if (tok == "LT") lbl = ps ? "L2" : "LT";
        if (tok == "RT") lbl = ps ? "R2" : "RT";
        if (tok == "START") lbl = ps ? "OPTIONS" : "START";
        if (tok == "BACK") lbl = ps ? "SHARE" : "BACK";
        float fs = size * 0.62f;
        Vector2 m = MeasureTextEx(font, lbl, fs, 1);
        float w = m.x + size * 0.6f, h = size * 1.05f;
        if (draw) {
            Rectangle rr = { x, y + size * 0.55f - h / 2, w, h };
            DrawRectangleRounded(rr, 0.45f, 8, dark);
            DrawRectangleRoundedLinesEx(rr, 0.45f, 8, fmaxf(1.5f, size * 0.07f), rim);
            DrawTextEx(font, lbl, { x + (w - m.x) / 2, rr.y + (h - m.y) / 2 }, fs, 1, WHITE);
        }
        return w;
    }

    // строка с подсказкой: текст и значки в фигурных скобках, например "{A} или {RT}  газ"
    float HintLine(const char* s, float x, float y, float size, Color col, int align = 0, bool shadow = false) {
        struct Part { bool icon; std::string t; };
        std::vector<Part> parts;
        std::string cur;
        for (const char* p = s; *p; p++) {
            if (*p == '{') {
                const char* e = strchr(p, '}');
                if (!e) break;
                if (!cur.empty()) { parts.push_back({ false, cur }); cur.clear(); }
                parts.push_back({ true, std::string(p + 1, e) });
                p = e;
            } else cur += *p;
        }
        if (!cur.empty()) parts.push_back({ false, cur });
        float gap = size * 0.12f, total = 0;
        for (auto& pt : parts) total += (pt.icon ? PadIcon(pt.t, 0, 0, size, false) + gap * 2 : MeasureTextEx(font, pt.t.c_str(), size, 1).x);
        if (align == 1) x -= total / 2;
        if (align == 2) x -= total;
        for (auto& pt : parts) {
            if (pt.icon) { x += gap; x += PadIcon(pt.t, x, y, size, true) + gap; }
            else { Text(pt.t.c_str(), x, y, size, col, 0, shadow); x += MeasureTextEx(font, pt.t.c_str(), size, 1).x; }
        }
        return total;
    }

    void DrawToast() {
        if (gPad.toastTime <= 0 || gPad.toast.empty()) return;
        float W = uiW;
        float a = Clamp(gPad.toastTime / 0.4f, 0, 1);
        Vector2 m = MeasureTextEx(font, gPad.toast.c_str(), 26, 1);
        float w = m.x + 48, x = W / 2 - w / 2, y = 200;
        DrawRectangleRounded({ x, y, w, 48 }, 0.5f, 8, Color{ 10, 14, 30, (unsigned char)(190 * a) });
        Text(gPad.toast.c_str(), W / 2, y + 10, 26, Color{ 255, 255, 255, (unsigned char)(255 * a) }, 1, false);
    }

    void DrawPause() {
        float W = uiW, H = uiH;
        DrawRectangle(0, 0, (int)W + 1, (int)H + 1, Color{ 5, 8, 20, 150 });
        std::string gfx = "графика: " + GfxText();
        if (TouchMode()) {
            TouchLayout L = Layout();
            float pw = 560, ph = 380, px = W / 2 - pw / 2, py = H / 2 - ph / 2;
            Panel(px, py, pw, ph, 0.75f);
            Text("ПАУЗА", W / 2, py + 22, 64, Color{ 255, 214, 60, 255 }, 1);
            TouchButton(L.resume, "Продолжить", 30, Color{ 40, 140, 70, 235 }, gTouch.HeldRect(L.resume));
            TouchButton(L.pauseGfx, ("Графика: " + GfxText()).c_str(), 26, Color{ 40, 80, 150, 235 }, gTouch.HeldRect(L.pauseGfx));
            TouchButton(L.toMenuBtn, "Выйти в меню", 28, Color{ 150, 50, 50, 235 }, gTouch.HeldRect(L.toMenuBtn));
            return;
        }
        float pw = 560, ph = 300, px = W / 2 - pw / 2, py = H / 2 - ph / 2;
        Panel(px, py, pw, ph, 0.75f);
        Text("ПАУЗА", W / 2, py + 22, 64, Color{ 255, 214, 60, 255 }, 1);
        Color tc = { 225, 230, 245, 255 };
        if (PadHints()) {
            HintLine("{A} или {START}   продолжить", W / 2, py + 120, 28, tc, 1);
            HintLine("{B}   выйти в меню", W / 2, py + 168, 28, tc, 1);
            HintLine(("{BACK}   " + gfx).c_str(), W / 2, py + 216, 28, tc, 1);
        } else {
            Text("P или ENTER   продолжить", W / 2, py + 120, 28, tc, 1, false);
            Text("ESC   выйти в меню", W / 2, py + 168, 28, tc, 1, false);
            Text(("F1   " + gfx).c_str(), W / 2, py + 216, 28, tc, 1, false);
        }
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
        float W = uiW, H = uiH;
        Kart& p = Player();
        bool touch = TouchMode();
        std::string gfx = "графика: " + GfxText();
        if (heroNames) {
            Camera3D c = camOverride ? camShot : cam;
            for (const Kart& k : karts) {
                Vector2 s = GetWorldToScreenEx(k.Local({ 0, 2.75f, 0 }), c, (int)W, (int)H);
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
            Color tc = { 220, 225, 240, 255 };
            if (touch) {
                TouchLayout L = Layout();
                // стрелки выбора гонщика по бокам от карта
                TouchButton(L.prevChar, "←", 64, Color{ 10, 14, 30, 150 }, gTouch.HeldRect(L.prevChar));
                TouchButton(L.nextChar, "→", 64, Color{ 10, 14, 30, 150 }, gTouch.HeldRect(L.nextChar));
                float rx = W - 470, ry = H - 290;
                Panel(rx, ry, 430, 250, 0.45f);
                Text("Настройки", rx + 22, ry + 16, 28, WHITE, 0, false);
                TouchButton(L.gfxBtn, ("Графика: " + GfxText()).c_str(), 26, Color{ 40, 80, 150, 235 }, gTouch.HeldRect(L.gfxBtn));
                TouchButton(L.gasBtn, autoGas ? "Автогаз: включён" : "Автогаз: выключен", 26, Color{ 40, 110, 90, 235 }, gTouch.HeldRect(L.gasBtn));
                Color sc = Color{ 230, 60, 60, (unsigned char)(215 + 40 * pulse) };
                TouchButton(L.start, "СТАРТ", 50, sc, gTouch.HeldRect(L.start));
            } else if (PadHints()) {
                float rx = W - 500, ry = H - 290;
                Panel(rx, ry, 470, 250, 0.45f);
                HintLine("{LS} / {DPAD}   выбор гонщика", rx + 22, ry + 16, 24, WHITE);
                HintLine("{RT} или {A}   газ", rx + 22, ry + 54, 22, tc);
                HintLine("{LT} или {X}   тормоз, назад", rx + 22, ry + 88, 22, tc);
                HintLine("{LS}   руль", rx + 22, ry + 122, 22, tc);
                HintLine("{RB} или {LB}   дрифт (держать)", rx + 22, ry + 156, 22, tc);
                HintLine(("{BACK}   " + gfx).c_str(), rx + 22, ry + 190, 22, Color{ 160, 230, 255, 255 });
                HintLine("{A} — СТАРТ", W / 2, H - 70, 40, Color{ 255, 255, 255, (unsigned char)(150 + 105 * pulse) }, 1);
            } else {
                float rx = W - 470, ry = H - 250;
                Panel(rx, ry, 430, 210, 0.45f);
                Text("←  →   выбор гонщика", rx + 22, ry + 18, 24, WHITE, 0, false);
                Text("W / ↑   газ,   S / ↓   тормоз", rx + 22, ry + 54, 22, tc, 0, false);
                Text("A D / ← →   руль", rx + 22, ry + 86, 22, tc, 0, false);
                Text("ПРОБЕЛ   дрифт (держать)", rx + 22, ry + 118, 22, tc, 0, false);
                Text(("F1   " + gfx).c_str(), rx + 22, ry + 150, 22, Color{ 160, 230, 255, 255 }, 0, false);
                Text("ENTER — СТАРТ", W / 2, H - 70, 40, Color{ 255, 255, 255, (unsigned char)(150 + 105 * pulse) }, 1);
            }
            DrawToast();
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
        // спидометр (в сенсорном режиме — маленький, сверху по центру: внизу справа кнопки)
        {
            float k = touch ? 0.7f : 1.0f;
            Vector2 c = touch ? Vector2{ W / 2, 82 } : Vector2{ W - 110, H - 110 };
            float kmh = fabsf(p.speed) * 3.6f;
            float frac = Clamp(kmh / 150.0f, 0, 1);
            DrawCircleV(c, 92 * k, Color{ 10, 14, 30, 120 });
            DrawRing(c, 74 * k, 86 * k, 135, 405, 48, Color{ 255, 255, 255, 50 });
            Color gc = p.boostTime > 0 ? Color{ 255, 140, 40, 255 } : Color{ 90, 210, 255, 255 };
            DrawRing(c, 74 * k, 86 * k, 135, 135 + 270 * frac, 48, gc);
            Text(TextFormat("%d", (int)kmh), c.x, c.y - 34 * k, 48 * k, WHITE, 1);
            Text("км/ч", c.x, c.y + 18 * k, 20 * k, Color{ 200, 210, 235, 255 }, 1, false);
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
        if (touch) DrawMinimap(24, 142, 190);
        else DrawMinimap(24, H - 244, 220);
        // обратный отсчёт
        if (state == COUNTDOWN) {
            int n = 3 - (int)stateTime;
            float f = stateTime - floorf(stateTime);
            float s = 1.6f - f * 0.6f;
            Text(TextFormat("%d", n), W / 2, H / 2 - 110 * s / 1.2f, 160 * s, Color{ 255, 220, 60, (unsigned char)(255 * (1 - f * 0.5f)) }, 1);
        } else if (state == RACE && stateTime < 1.0f) {
            Text("СТАРТ!", W / 2, H / 2 - 90, 130, Color{ 120, 255, 120, (unsigned char)(255 * (1 - stateTime)) }, 1);
        } else if (state == RACE && p.lap == laps && p.progress - (laps - 1) * world.track.length < 40) {
            Text("ПОСЛЕДНИЙ КРУГ!", W / 2, touch ? 176 : 150, 48, Color{ 255, 120, 80, 255 }, 1);
        }
        if (touch && !paused && !(state == FINISHED && stateTime >= 2.5f)) DrawTouchRace();
        DrawToast();
        if (paused) { DrawPause(); return; }
        if (state == FINISHED) {
            if (stateTime < 2.5f) { Text("ФИНИШ!", W / 2, H / 2 - 120, 120, Color{ 255, 220, 60, 255 }, 1); return; }
            float pw = 520, ph = 150 + 46.0f * karts.size(), px = W / 2 - pw / 2, py = H / 2 - ph / 2;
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
            if (touch) {
                TouchLayout L = Layout();
                TouchButton(L.again, "Ещё раз", 30, Color{ 40, 140, 70, 235 }, gTouch.HeldRect(L.again));
                TouchButton(L.finMenu, "Меню", 30, Color{ 40, 80, 150, 235 }, gTouch.HeldRect(L.finMenu));
            } else if (PadHints()) HintLine("{A} — ещё раз     {B} — меню", W / 2, py + ph - 48, 24, Color{ 200, 210, 235, 255 }, 1);
            else Text("ENTER — ещё раз     ESC — меню", W / 2, py + ph - 46, 24, Color{ 200, 210, 235, 255 }, 1, false);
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
        // все гонщики в ряд
        Track& T = g.world.track;
        int si = 40;
        const TrackSample& S = T.At(si);
        float lats[SPECIES_COUNT] = { -6.0f, -3.0f, 0.0f, 3.0f, 6.0f };
        for (int i = 0; i < SPECIES_COUNT; i++) {
            Kart& k = g.karts[i];
            int ch = i == 0 ? 0 : g.karts[i].ch;
            (void)ch;
            k.pos = T.PointAt(si, lats[k.ch], 0.02f);
            k.yaw = k.moveYaw = atan2f(S.fwd.x, S.fwd.z) + PI + 0.35f;
            k.up = S.up; k.speed = 0; k.hint = si;
        }
        g.camOverride = true;
        g.camShot.position = Vector3Add(T.PointAt(si - 7, 0), { 0, 2.1f, 0 });
        g.camShot.target = Vector3Add(T.PointAt(si, 0), { 0, 1.2f, 0 });
        g.camShot.up = { 0, 1, 0 }; g.camShot.fovy = 50; g.camShot.projection = CAMERA_PERSPECTIVE;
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
        const TrackSample& S = T.At((int)T.s.size() - 21);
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
            // тот же кадр на средней и низкой графике
            g.R.Configure(GFX_MEDIUM, 1.0f);
            g.SaveShot(dir, "00_medium_graphics_same_frame.png");
            g.R.Configure(GFX_LOW, 1.0f);
            g.SaveShot(dir, "00_simple_graphics_same_frame.png");
            g.ApplyGfx();
            if (gTouch.enabled) {
                // сенсорное управление: левый палец ведёт руль вправо, правый держит «дрифт»
                Game::TouchLayout L = g.Layout();
                gTouch.steerId = 7;
                gTouch.steerOrigin = L.stickIdle;
                gTouch.steerPos = { L.stickIdle.x + 60, L.stickIdle.y };
                gTouch.pts = { { 7, gTouch.steerPos, L.stickIdle, false }, { 8, L.drift, L.drift, false } };
                g.SaveShot(dir, "14_touch_race.png");
                gTouch.pts.clear(); gTouch.steerId = -1;
            }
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
    if (gTouch.enabled) {
        g.paused = true;
        g.SaveShot(dir, "15_touch_pause.png");
        g.paused = false;
        g.SetupRace();
        g.state = MENU; g.stateTime = 0;
        for (int i = 0; i < 150; i++) g.Step(dt);
        g.SaveShot(dir, "16_touch_menu.png");
        return;
    }
    // подсказки для геймпада: пауза и меню (Xbox и PlayStation)
    g.forcePadHints = true;
    g.paused = true;
    g.SaveShot(dir, "10_pause_gamepad.png");
    g.paused = false;
    g.autopilot = false;
    g.SetupRace();
    g.state = MENU; g.stateTime = 0;
    for (int i = 0; i < 150; i++) g.Step(dt);
    gPad.style = PAD_STYLE_XBOX;
    g.SaveShot(dir, "09_menu_gamepad_xbox.png");
    gPad.style = PAD_STYLE_PS;
    g.SaveShot(dir, "09_menu_gamepad_ps.png");
    gPad.style = PAD_STYLE_XBOX;
    g.forcePadHints = false;

    // новый гонщик — футболист Финт: меню, крупный план и кубок на финише
    g.playerChar = FOOTBALLER;
    g.SetupRace();
    g.state = MENU; g.stateTime = 0;
    for (int i = 0; i < 150; i++) g.Step(dt);
    g.SaveShot(dir, "11_fint_menu.png");
    {
        Track& T = g.world.track;
        Kart& p = g.Player();
        int si = 60;
        const TrackSample& S = T.At(si);
        p.pos = T.PointAt(si, 0, 0.02f);
        p.yaw = p.moveYaw = atan2f(S.fwd.x, S.fwd.z);
        p.up = S.up; p.speed = 0; p.hint = si; p.lean = 0; p.steerVis = 0;
        for (size_t i = 1; i < g.karts.size(); i++) g.karts[i].pos = T.PointAt(si + 40 + (int)i * 6, 0, 0.02f);
        Vector3 f = p.Fwd();
        Vector3 r = Vector3Normalize(Vector3CrossProduct(f, { 0, 1, 0 }));
        g.camOverride = true;
        g.camShot.position = Vector3Add(Vector3Add(p.pos, Vector3Add(Vector3Scale(r, -2.6f), Vector3Scale(f, 3.4f))), { 0, 1.5f, 0 });
        g.camShot.target = Vector3Add(p.pos, { 0, 0.95f, 0 });
        g.camShot.up = { 0, 1, 0 }; g.camShot.fovy = 45; g.camShot.projection = CAMERA_PERSPECTIVE;
        g.state = RACE;
        g.time = 0.6f;
        g.SaveShot(dir, "12_fint_closeup.png");
        p.finished = true;
        g.time = 2.3f;
        g.camShot.position = Vector3Add(Vector3Add(p.pos, Vector3Add(Vector3Scale(r, -1.6f), Vector3Scale(f, 4.2f))), { 0, 1.9f, 0 });
        g.camShot.target = Vector3Add(p.pos, { 0, 1.35f, 0 });
        g.SaveShot(dir, "13_fint_cup.png");
        g.camOverride = false;
        g.state = MENU;
    }
}

int main(int argc, char** argv) {
    const char* shots = nullptr;
    bool low = false, touchFlag = false;
    int winW = 1280, winH = 720;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shots") && i + 1 < argc) shots = argv[++i];
        if (!strcmp(argv[i], "--low")) low = true;
        if (!strcmp(argv[i], "--touch")) touchFlag = true;      // сенсорное управление на компьютере (мышью)
        if (!strcmp(argv[i], "--size") && i + 2 < argc) { winW = atoi(argv[i + 1]); winH = atoi(argv[i + 2]); i += 2; }
    }
#if defined(PLATFORM_ANDROID)
    (void)touchFlag; (void)winW; (void)winH;
    // телефон: весь экран в родном разрешении
    InitWindow(0, 0, "Турбо Карт");
    SetTargetFPS(60);
    gTouch.enabled = true;
    gPad.last = DEVICE_TOUCH;
#else
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE);
    if (shots) SetTraceLogLevel(LOG_WARNING);
    InitWindow(winW, winH, "Турбо Карт");
    SetTargetFPS(shots ? 0 : 144);
    gTouch.enabled = touchFlag;
    if (touchFlag) gPad.last = DEVICE_TOUCH;
#endif
    SetExitKey(KEY_NULL);

    Game g;
    g.Init(low ? GFXM_LOW : (kPhone ? GFXM_AUTO : GFXM_HIGH));
    gTouch.uiScale = g.uiScale * ((float)GetScreenHeight() / g.R.h);
    if (shots) {
        RunShots(g, shots);
        g.Unload();
        CloseWindow();
        return 0;
    }

    float acc = 0;
    const float dt = 1.0f / 120.0f;
    bool quit = false;
    auto resetToTrack = [&] {
        Kart& p = g.Player();
        const TrackSample& S = g.world.track.At(p.hint);
        p.pos = g.world.track.PointAt(p.hint, 0, 0.5f);
        p.yaw = p.moveYaw = atan2f(S.fwd.x, S.fwd.z);
        p.speed = 0;
    };
    auto startRace = [&] { g.SetupRace(); g.state = COUNTDOWN; g.stateTime = 0; g.raceTime = 0; };
    auto toMenu = [&] { g.SetupRace(); g.state = MENU; g.stateTime = 0; };
    auto nextChar = [&](int d) { g.playerChar = (g.playerChar + SPECIES_COUNT + d) % SPECIES_COUNT; g.SetupRace(); };
    while (!WindowShouldClose() && !quit) {
        float ft = GetFrameTime();
        gPad.Update(ft);
        // сенсорный экран: координаты пересчитываются с учётом полос по краям окна
        {
            float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
            float sc = fminf(sw / g.R.w, sh / g.R.h);
            gTouch.uiScale = g.uiScale * sc;
            gTouch.offX = (sw - g.R.w * sc) / 2;
            gTouch.offY = (sh - g.R.h * sc) / 2;
            bool racing = (g.state == RACE || g.state == COUNTDOWN) && !g.paused;
            gTouch.Update(g.uiW * 0.42f, racing);
            if (gTouch.enabled && gTouch.any) gPad.last = DEVICE_TOUCH;
        }
        bool touch = g.TouchMode();
        Game::TouchLayout L = g.Layout();
        bool back = IsKeyPressed(KEY_BACK);   // кнопка «назад» на телефоне

        if (IsKeyPressed(KEY_F1) || gPad.Pressed(PB_BACK)) g.CycleGfx();
        if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
        if (IsKeyPressed(KEY_F12)) {
            Image img = LoadImageFromTexture(g.R.outRT.texture);
            ImageFlipVertical(&img);
            ExportImage(img, TextFormat("turbokart_%d.png", (int)(GetTime() * 1000)));
            UnloadImage(img);
        }
        switch (g.state) {
        case MENU:
            if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D) || gPad.menuStep > 0) nextChar(1);
            if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A) || gPad.menuStep < 0) nextChar(-1);
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || gPad.Pressed(PB_A) || gPad.Pressed(PB_START)) startRace();
            if (IsKeyPressed(KEY_ESCAPE) || back) quit = true;
            if (touch) {
                if (gTouch.TappedRect(L.prevChar)) nextChar(-1);
                if (gTouch.TappedRect(L.nextChar)) nextChar(1);
                if (gTouch.TappedRect(L.gfxBtn)) g.CycleGfx();
                if (gTouch.TappedRect(L.gasBtn)) { g.autoGas = !g.autoGas; g.SaveSettings(); }
                for (int i = 0; i < SPECIES_COUNT; i++)
                    if (gTouch.TappedCircle({ 80.0f + i * 40, g.uiH - 312 }, 20)) { g.playerChar = i; g.SetupRace(); }
                if (gTouch.TappedRect(L.start)) startRace();
            }
            break;
        case FINISHED:
            if (IsKeyPressed(KEY_ENTER) || gPad.Pressed(PB_A) || gPad.Pressed(PB_START)) startRace();
            if (IsKeyPressed(KEY_ESCAPE) || gPad.Pressed(PB_B) || back) toMenu();
            if (touch && g.stateTime >= 2.5f) {
                if (gTouch.TappedRect(L.again)) startRace();
                else if (gTouch.TappedRect(L.finMenu)) toMenu();
            }
            break;
        default:  // обратный отсчёт и гонка
            if (IsKeyPressed(KEY_ESCAPE)) { toMenu(); break; }
            if (g.paused) {
                if (IsKeyPressed(KEY_P) || IsKeyPressed(KEY_ENTER) || gPad.Pressed(PB_START) || gPad.Pressed(PB_A) || back) g.paused = false;
                else if (gPad.Pressed(PB_B)) toMenu();
                else if (touch) {
                    if (gTouch.TappedRect(L.resume)) g.paused = false;
                    else if (gTouch.TappedRect(L.pauseGfx)) g.CycleGfx();
                    else if (gTouch.TappedRect(L.toMenuBtn)) toMenu();
                }
                break;
            }
            // пауза: кнопкой, клавишей P, «назад» на телефоне или сама, если отключился геймпад, на котором играли
            if (IsKeyPressed(KEY_P) || gPad.Pressed(PB_START) || gPad.lostActive || back) { g.paused = true; break; }
            if (touch && gTouch.TappedRect(L.pause)) { g.paused = true; break; }
            if ((IsKeyPressed(KEY_R) || gPad.Pressed(PB_Y) || (touch && gTouch.TappedRect(L.reset))) && g.state == RACE) resetToTrack();
            break;
        }
#if defined(PLATFORM_ANDROID)
        // приложение свернули — ставим гонку на паузу
        if (!IsWindowFocused() && (g.state == RACE || g.state == COUNTDOWN)) g.paused = true;
#endif
        acc += fminf(ft, 0.1f);
        if (g.paused) acc = 0;
        while (acc >= dt) { g.Step(dt); acc -= dt; }
        g.RenderScene();
        g.R.Present();
        g.AutoGfx(ft);
    }
    g.SaveSettings();
    g.Unload();
    CloseWindow();
    return 0;
}
