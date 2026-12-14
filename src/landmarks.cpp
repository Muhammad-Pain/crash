// Турбо Карт — достопримечательности у трасс. Всё стилизовано и собрано из простых фигур:
// Гиссарская крепость и медресе, раскопки Саразма, дворец Хульбук, водопад у Искандеркуля, памирское селение.
#include "world.h"
#include <algorithm>

void AddRock(MeshBuilder& mb, const Mesh& sphere, Vector3 pos, Vector3 scale, float rot, Color col);

namespace {
const Color kClay = { 196, 158, 112, 255 }, kClayDark = { 150, 112, 76, 255 }, kTurq = { 40, 172, 186, 255 };
const Color kDark = { 46, 34, 28, 255 }, kWhite = { 238, 232, 220, 255 }, kWood = { 128, 86, 52, 255 };

struct LB {
    World& W;
    Track& T;
    MeshBuilder brick, plain, tile, glow, water;
    Mesh cube{}, cyl{}, sph{}, cone{}, rockS{};
    LB(World& w) : W(w), T(w.track) {
        cube = GenMeshCube(1, 1, 1); cyl = GenMeshCylinder(1, 1, 16); sph = GenMeshSphere(1, 12, 16); cone = GenMeshCone(1, 1, 16);
        rockS = GenMeshSphere(1, 5, 7);
    }
    ~LB() { UnloadMesh(cube); UnloadMesh(cyl); UnloadMesh(sph); UnloadMesh(cone); UnloadMesh(rockS); }

    // текстурные координаты по миру: кирпич и изразцы не растягиваются на больших стенах
    static void WorldUV(MeshBuilder& m, int from, float sc) {
        for (int v = from; v < m.Count(); v++) {
            float x = m.pos[v * 3], y = m.pos[v * 3 + 1], z = m.pos[v * 3 + 2];
            float nx = fabsf(m.nrm[v * 3]), ny = fabsf(m.nrm[v * 3 + 1]), nz = fabsf(m.nrm[v * 3 + 2]);
            float u, w;
            if (ny > 0.7f) { u = x; w = z; } else if (nx > nz) { u = z; w = -y; } else { u = x; w = -y; }
            m.uv[v * 2] = u / sc; m.uv[v * 2 + 1] = w / sc;
        }
    }
    void Box(MeshBuilder& m, Vector3 c, Vector3 sz, float yaw, Color col, float uv = 3.0f) {
        int from = m.Count();
        m.AddMesh(cube, TRS(c, { 0, yaw, 0 }, sz), col);
        if (uv > 0) WorldUV(m, from, uv);
    }
    void Cyl(MeshBuilder& m, Vector3 base, float r, float h, Color col, float uv = 3.0f) {
        int from = m.Count();
        m.AddMesh(cyl, TRS(base, { 0, 0, 0 }, { r, h, r }), col);
        if (uv > 0) WorldUV(m, from, uv);
    }
    void Sph(MeshBuilder& m, Vector3 c, Vector3 s, Color col, float yaw = 0) { m.AddMesh(sph, TRS(c, { 0, yaw, 0 }, s), col); }
    void Cone(MeshBuilder& m, Vector3 base, float r, float h, Color col) { m.AddMesh(cone, TRS(base, { 0, 0, 0 }, { r, h, r }), col); }
    // зубцы по верху стены от a до b
    void Merlons(MeshBuilder& m, Vector3 a, Vector3 b, float y, float step, Color col) {
        float len = Vector3Distance({ a.x, 0, a.z }, { b.x, 0, b.z });
        int cnt = std::max(1, (int)(len / step));
        float yaw = atan2f(b.x - a.x, b.z - a.z);
        for (int k = 0; k <= cnt; k += 1) {
            if (k % 2) continue;
            Vector3 p = Vector3Lerp(a, b, (float)k / cnt);
            Box(m, { p.x, y + 0.6f, p.z }, { 1.0f, 1.2f, step * 0.9f }, yaw, col);
        }
    }
    // стена с зубцами по рельефу
    void Wall(Vector3 a, Vector3 b, float h, float th, Color col, bool merlons = true) {
        float len = Vector3Distance({ a.x, 0, a.z }, { b.x, 0, b.z });
        int seg = std::max(1, (int)(len / 5.0f));
        float yaw = atan2f(b.x - a.x, b.z - a.z);
        for (int k = 0; k < seg; k++) {
            Vector3 p = Vector3Lerp(a, b, (k + 0.5f) / seg);
            float g = T.TerrainHeight(p.x, p.z);
            Box(brick, { p.x, g + h / 2 - 2.0f, p.z }, { th, h + 4.0f, len / seg + 0.05f }, yaw, col);
            if (merlons) {
                Vector3 p0 = Vector3Lerp(a, b, (float)k / seg), p1 = Vector3Lerp(a, b, (k + 1.0f) / seg);
                p0.y = p1.y = 0;
                Merlons(brick, p0, p1, g + h - 2.0f + 2.0f, 1.25f, col);
            }
        }
    }
    // круглая башня с зубчатой короной
    void Tower(Vector3 base, float r, float h, Color col) {
        Cyl(brick, { base.x, base.y - 3, base.z }, r, h + 3, col);
        Cyl(brick, { base.x, base.y + h * 0.55f, base.z }, r * 1.04f, 0.5f, ColorScale(col, 0.82f));
        Cyl(brick, { base.x, base.y + h - 0.2f, base.z }, r * 1.08f, 0.6f, ColorScale(col, 0.9f));
        for (int k = 0; k < 12; k++) {
            if (k % 2) continue;
            float a = k * 2 * PI / 12;
            Box(brick, { base.x + cosf(a) * r * 0.92f, base.y + h + 0.9f, base.z + sinf(a) * r * 0.92f }, { 1.2f, 1.4f, 0.8f }, -a, col);
        }
        // бойницы
        for (int k = 0; k < 4; k++) {
            float a = k * PI / 2 + 0.4f;
            Box(plain, { base.x + cosf(a) * r * 1.0f, base.y + h * 0.75f, base.z + sinf(a) * r * 1.0f }, { 0.35f, 1.3f, 0.35f }, -a, kDark, 0);
        }
    }
    // портал-пештак с изразцами, лицом в сторону face (единичный вектор по горизонтали)
    void Portal(Vector3 base, Vector3 face, float w, float h, float d, Color col) {
        Vector3 side = Vector3Normalize(Vector3CrossProduct({ 0, 1, 0 }, face));
        float yaw = atan2f(face.x, face.z);
        Box(brick, { base.x, base.y + h / 2 - 1, base.z }, { w, h + 2, d }, yaw, col);
        // изразцовая панель
        Vector3 c = Vector3Add(base, Vector3Scale(face, d / 2 + 0.06f));
        float pw = w * 0.78f, ph = h * 0.8f;
        Vector3 bl = Vector3Add(c, Vector3Add(Vector3Scale(side, -pw / 2), { 0, 0.6f, 0 }));
        Vector3 br = Vector3Add(c, Vector3Add(Vector3Scale(side, pw / 2), { 0, 0.6f, 0 }));
        Vector3 tl = Vector3Add(bl, { 0, ph, 0 }), tr = Vector3Add(br, { 0, ph, 0 });
        tile.QuadN(bl, br, tr, tl, face, { 0, ph / 1.6f }, { pw / 1.6f, ph / 1.6f }, { pw / 1.6f, 0 }, { 0, 0 }, WHITE);
        // глубокая арка входа
        Vector3 ac = Vector3Add(base, Vector3Scale(face, d / 2 + 0.1f));
        Box(plain, { ac.x, ac.y + ph * 0.36f, ac.z }, { pw * 0.5f, ph * 0.72f, 0.3f }, yaw, kDark, 0);
        Sph(plain, { ac.x, ac.y + ph * 0.72f, ac.z }, { pw * 0.25f, pw * 0.3f, 0.32f }, kDark, yaw);
    }
    void Dome(Vector3 base, float r, Color col) {
        Cyl(brick, base, r * 0.92f, r * 0.55f, kClay);
        Sph(plain, { base.x, base.y + r * 0.55f, base.z }, { r, r * 0.95f, r }, col);
        Cone(plain, { base.x, base.y + r * 1.4f, base.z }, 0.18f, 1.2f, { 220, 180, 60, 255 });
    }
    // точка трассы подальше от старта и тайных путей, на прямом участке
    int Pick(float frac) const {
        int n = (int)T.s.size(), best = (int)(frac * n);
        float bc = 1e9f;
        for (int q = -40; q <= 40; q++) {
            int i = (((int)(frac * n) + q) % n + n) % n;
            bool bad = i < 40 || i > n - 40;
            for (const Shortcut& c : T.cuts) if (T.Ahead(c.a - 25, i) <= T.Ahead(c.a - 25, c.b + 25)) bad = true;
            float cv = fabsf(T.At(i).curv) + (bad ? 1.0f : 0.0f);
            if (cv < bc) { bc = cv; best = i; }
        }
        return best;
    }
    // точка сбоку от трассы: side * lat от центра, along — вдоль трассы
    Vector3 Spot(int i, float lat, float along = 0) const {
        const TrackSample& S = T.At(i);
        Vector3 r = Vector3Normalize({ S.right.x, 0, S.right.z }), f = Vector3Normalize({ S.fwd.x, 0, S.fwd.z });
        Vector3 p = Vector3Add(Vector3Add(S.pos, Vector3Scale(r, lat)), Vector3Scale(f, along));
        p.y = T.TerrainHeight(p.x, p.z);
        return p;
    }
    void Keep(Vector3 p, float r) { W.keepOut.push_back({ p.x, p.z, r }); }
    void Finish() {
        W.Add(brick, W.texBrick, 0.12f, 0, 0.08f, true);
        W.Add(plain, W.texNoise, 0.35f, 0, 0.15f, true);
        W.Add(tile, W.texTile, 0.55f, 0.05f, 0.1f, false);
        W.Add(water, W.texNoise, 0.9f, 0.0f, 0.3f, false);
        W.Add(glow, W.texNoise, 0.3f, 0.45f, 0.2f, false);
        if (!glow.pos.empty()) W.glowItems.push_back((int)W.items.size() - 1);
    }
};

// ---------- Гиссар: ворота с двумя башнями над дорогой, стены, медресе ----------
void Hissar(LB& L) {
    Track& T = L.T;
    int gi = L.Pick(0.24f);
    const TrackSample& S = T.At(gi);
    Vector3 r = Vector3Normalize({ S.right.x, 0, S.right.z }), f = Vector3Normalize({ S.fwd.x, 0, S.fwd.z });
    float yaw = atan2f(f.x, f.z);
    float span = T.wallOffset + 4.2f;
    float g = S.pos.y;
    for (int sd = -1; sd <= 1; sd += 2) {
        Vector3 tp = Vector3Add(S.pos, Vector3Scale(r, sd * span));
        tp.y = g;
        L.Tower(tp, 3.4f, 13.0f, kClay);
        L.Keep(tp, 6);
        // крепостная стена уходит от башни в стороны
        Vector3 a = Vector3Add(tp, Vector3Scale(r, sd * 3.0f));
        Vector3 b = Vector3Add(tp, Vector3Add(Vector3Scale(r, sd * 46.0f), Vector3Scale(f, -14.0f)));
        L.Wall(a, b, 7.0f, 2.4f, kClay);
        L.Tower({ b.x, T.TerrainHeight(b.x, b.z), b.z }, 3.0f, 9.0f, kClay);
        for (int k = 0; k <= 8; k++) L.Keep(Vector3Lerp(a, b, k / 8.0f), 5);
    }
    L.W.sights.push_back(S.pos);
    // перекрытие ворот над дорогой
    Vector3 top = { S.pos.x, g + 11.0f, S.pos.z };
    L.Box(L.brick, top, { 2 * span, 4.0f, 4.4f }, yaw, kClay);
    L.Box(L.brick, { top.x, top.y - 2.3f, top.z }, { 2 * span - 2, 0.6f, 4.8f }, yaw, kClayDark);
    for (int face = -1; face <= 1; face += 2) {
        Vector3 c = Vector3Add(top, Vector3Scale(f, face * 2.0f));
        Vector3 a = Vector3Add(c, Vector3Scale(r, -span)), b = Vector3Add(c, Vector3Scale(r, span));
        L.Merlons(L.brick, a, b, top.y + 2.0f, 1.25f, kClay);
    }
    // «пяты» арки по краям проезда
    for (int sd = -1; sd <= 1; sd += 2) {
        Vector3 p = Vector3Add(top, Vector3Scale(r, sd * (span - 3.2f)));
        L.Box(L.brick, { p.x, top.y - 3.4f, p.z }, { 3.2f, 2.6f, 4.0f }, yaw, kClay);
        Vector3 q = Vector3Add(top, Vector3Scale(r, sd * (span - 5.5f)));
        L.Box(L.brick, { q.x, top.y - 2.6f, q.z }, { 2.0f, 1.2f, 4.0f }, yaw, kClay);
    }
    // медресе с порталом и двумя куполами
    int mi = L.Pick(0.56f);
    int out = -T.insideSign;
    Vector3 mc = L.Spot(mi, out * (T.wallOffset + 36));
    const TrackSample& M = T.At(mi);
    Vector3 mf = Vector3Normalize({ M.fwd.x, 0, M.fwd.z });
    Vector3 face = Vector3Scale(Vector3Normalize({ M.right.x, 0, M.right.z }), (float)-out);   // к трассе
    float my = atan2f(mf.x, mf.z);
    L.Box(L.brick, { mc.x, mc.y + 2.5f, mc.z }, { 18, 11, 28 }, my, kClay);
    L.Box(L.brick, { mc.x, mc.y + 8.1f, mc.z }, { 18.6f, 0.4f, 28.6f }, my, kClayDark);
    Vector3 pp = Vector3Add(mc, Vector3Scale(face, 9.2f));
    L.Portal(pp, face, 11, 13, 3, kClay);
    for (int sd = -1; sd <= 1; sd += 2) {
        Vector3 d = Vector3Add(mc, Vector3Add(Vector3Scale(mf, sd * 7.5f), Vector3Scale(face, -1.5f)));
        L.Dome({ d.x, mc.y + 8.2f, d.z }, 3.6f, kTurq);
        Vector3 gl = Vector3Add(pp, Vector3Scale(mf, sd * 6.0f));
        L.Cyl(L.brick, { gl.x, mc.y - 2, gl.z }, 0.8f, 15.5f, kClay);
        L.Cone(L.plain, { gl.x, mc.y + 13.5f, gl.z }, 1.0f, 1.6f, kTurq);
    }
    L.Keep(mc, 24);
    L.W.sights.push_back(mc);
}

// ---------- Саразм: раскопанные стены из сырца под навесом, очаги, музей ----------
void Sarazm(LB& L) {
    Track& T = L.T;
    int si = L.Pick(0.36f);
    int out = -T.insideSign;
    Vector3 c = L.Spot(si, out * (T.wallOffset + 32));
    const TrackSample& S = T.At(si);
    Vector3 f = Vector3Normalize({ S.fwd.x, 0, S.fwd.z }), r = Vector3Normalize({ S.right.x, 0, S.right.z });
    float yaw = atan2f(f.x, f.z);
    Rng rng(777);
    Color mud = { 182, 136, 94, 255 }, soil = { 148, 108, 74, 255 };
    L.Box(L.plain, { c.x, c.y - 0.35f, c.z }, { 36, 1.0f, 46 }, yaw, soil, 0);
    // комнаты древнего города: сетка стен с проходами
    for (int gx = 0; gx <= 4; gx++)
        for (int gz = 0; gz <= 5; gz++) {
            Vector3 p = Vector3Add(c, Vector3Add(Vector3Scale(r, (gx - 2) * 8.0f), Vector3Scale(f, (gz - 2.5f) * 8.0f)));
            float hgt = rng.range(0.6f, 1.4f);
            if (gz < 5 && rng.f() < 0.8f) {
                Vector3 q = Vector3Add(p, Vector3Scale(f, 4.0f));
                L.Box(L.brick, { q.x, c.y + hgt / 2 - 0.2f, q.z }, { 0.7f, hgt + 0.4f, rng.range(4.5f, 8.0f) }, yaw, ColorScale(mud, rng.range(0.9f, 1.05f)), 1.5f);
            }
            if (gx < 4 && rng.f() < 0.8f) {
                Vector3 q = Vector3Add(p, Vector3Scale(r, 4.0f));
                L.Box(L.brick, { q.x, c.y + hgt / 2 - 0.2f, q.z }, { rng.range(4.5f, 8.0f), hgt + 0.4f, 0.7f }, yaw, ColorScale(mud, rng.range(0.9f, 1.05f)), 1.5f);
            }
        }
    // круглые очаги-алтари
    for (int k = 0; k < 4; k++) {
        Vector3 p = Vector3Add(c, Vector3Add(Vector3Scale(r, rng.range(-12, 12)), Vector3Scale(f, rng.range(-16, 16))));
        L.Cyl(L.plain, { p.x, c.y - 0.2f, p.z }, 1.4f, 0.6f, { 196, 150, 104, 255 }, 0);
        L.Cyl(L.plain, { p.x, c.y + 0.25f, p.z }, 0.8f, 0.2f, { 60, 44, 36, 255 }, 0);
    }
    // навес над раскопом
    Color post = { 120, 124, 130, 255 }, roof = { 196, 170, 132, 255 };
    for (int px = -1; px <= 1; px += 2)
        for (int pz = -1; pz <= 1; pz++) {
            Vector3 p = Vector3Add(c, Vector3Add(Vector3Scale(r, px * 19.0f), Vector3Scale(f, pz * 23.0f)));
            L.Box(L.plain, { p.x, c.y + 3.2f, p.z }, { 0.4f, 8.0f, 0.4f }, yaw, post, 0);
        }
    L.Box(L.plain, { c.x, c.y + 7.4f, c.z }, { 40, 0.3f, 50 }, yaw, roof, 0);
    for (int pz = -1; pz <= 1; pz++) {
        Vector3 p = Vector3Add(c, Vector3Scale(f, pz * 23.0f));
        L.Box(L.plain, { p.x, c.y + 7.0f, p.z }, { 40, 0.5f, 0.5f }, yaw, post, 0);
    }
    L.Keep(c, 32);
    L.W.sights.push_back(c);
    // музей у раскопа
    Vector3 m = Vector3Add(c, Vector3Add(Vector3Scale(f, 36.0f), Vector3Scale(r, out * 4.0f)));
    m.y = T.TerrainHeight(m.x, m.z);
    L.Box(L.brick, { m.x, m.y + 1.6f, m.z }, { 16, 7, 11 }, yaw, kWhite);
    L.Box(L.plain, { m.x, m.y + 3.2f, m.z }, { 16.2f, 1.2f, 11.2f }, yaw, { 80, 140, 190, 255 }, 0);
    L.Box(L.plain, { m.x, m.y + 5.2f, m.z }, { 17, 0.4f, 12 }, yaw, { 160, 120, 80, 255 }, 0);
    L.Keep(m, 12);
}

// ---------- Хульбук: дворец на террасе, зубчатые стены, угловые башни, изразцовый портал ----------
void Hulbuk(LB& L) {
    Track& T = L.T;
    int hi = L.Pick(0.6f);
    int out = -T.insideSign;
    Vector3 c = L.Spot(hi, out * (T.wallOffset + 44));
    const TrackSample& S = T.At(hi);
    Vector3 f = Vector3Normalize({ S.fwd.x, 0, S.fwd.z }), r = Vector3Scale(Vector3Normalize({ S.right.x, 0, S.right.z }), (float)out);
    float yaw = atan2f(f.x, f.z);
    float W2 = 28, D2 = 20;
    Color stone = { 206, 172, 124, 255 };
    // терраса
    L.Box(L.brick, { c.x, c.y - 1.5f, c.z }, { 2 * D2 + 10, 6.0f, 2 * W2 + 10 }, yaw, ColorScale(stone, 0.85f));
    float base = c.y + 1.5f;
    Vector3 corner[4];
    for (int k = 0; k < 4; k++) {
        float sx = (k == 0 || k == 3) ? -1.0f : 1.0f, sz = k < 2 ? -1.0f : 1.0f;
        corner[k] = Vector3Add(c, Vector3Add(Vector3Scale(r, sx * D2), Vector3Scale(f, sz * W2)));
        corner[k].y = base;
    }
    for (int k = 0; k < 4; k++) {
        Vector3 a = corner[k], b = corner[(k + 1) % 4];
        float len = Vector3Distance(a, b);
        Vector3 mid = Vector3Scale(Vector3Add(a, b), 0.5f);
        float wy = atan2f(b.x - a.x, b.z - a.z);
        L.Box(L.brick, { mid.x, base + 4.0f, mid.z }, { 2.4f, 9.0f, len }, wy, stone);
        L.Merlons(L.brick, a, b, base + 8.5f, 1.3f, stone);
        L.Tower(a, 4.0f, 11.0f, stone);
    }
    // портал лицом к трассе (сторона, ближняя к дороге: -r)
    Vector3 face = Vector3Negate(r);
    Vector3 pp = Vector3Add(c, Vector3Scale(face, D2 + 1.2f));
    pp.y = base;
    L.Portal(pp, face, 15, 15, 3.5f, stone);
    for (int sd = -1; sd <= 1; sd += 2) {
        Vector3 m = Vector3Add(pp, Vector3Scale(f, sd * 9.5f));
        L.Cyl(L.brick, { m.x, base - 1, m.z }, 1.4f, 17.0f, stone);
        L.Sph(L.plain, { m.x, base + 16.4f, m.z }, { 1.5f, 1.3f, 1.5f }, kTurq);
    }
    // дворец внутри с куполом
    Vector3 pal = Vector3Add(c, Vector3Scale(r, 6.0f));
    L.Box(L.brick, { pal.x, base + 5.0f, pal.z }, { 14, 10, 30 }, yaw, ColorScale(stone, 1.05f));
    L.Dome({ pal.x, base + 10.0f, pal.z }, 5.0f, { 30, 110, 190, 255 });
    for (int sd = -1; sd <= 1; sd += 2) {
        Vector3 d = Vector3Add(pal, Vector3Scale(f, sd * 10.0f));
        L.Dome({ d.x, base + 10.0f, d.z }, 2.6f, kTurq);
    }
    L.Keep(c, 46);
    L.W.sights.push_back(c);
}

// ---------- Искандеркуль: водопад на скале, причал, домики ----------
void Iskanderkul(LB& L) {
    Track& T = L.T;
    int out = -T.insideSign;
    int wi = L.Pick(0.45f);
    Vector3 c = L.Spot(wi, out * (T.wallOffset + 40));
    Rng rng(4242);
    Color rock = { 132, 128, 124, 255 };
    // скала из громадных глыб
    for (int k = 0; k < 9; k++) {
        float s = rng.range(7, 12);
        Vector3 p = { c.x + rng.range(-12, 12), c.y + rng.range(0, 16), c.z + rng.range(-12, 12) };
        AddRock(L.plain, L.rockS, p, { s * 1.2f, s, s }, rng.range(0, 6), ColorScale(rock, rng.range(0.85f, 1.1f)));
    }
    const TrackSample& S = T.At(wi);
    Vector3 face = Vector3Scale(Vector3Normalize({ S.right.x, 0, S.right.z }), (float)-out);
    Vector3 side = Vector3Normalize(Vector3CrossProduct({ 0, 1, 0 }, face));
    Vector3 wf = Vector3Add(c, Vector3Scale(face, 11.0f));
    float yaw = atan2f(face.x, face.z);
    // струи водопада и пена
    for (int k = 0; k < 3; k++) {
        Vector3 p = Vector3Add(wf, Vector3Scale(side, (k - 1) * 1.6f));
        float hgt = 24 - k * 3;
        L.Box(L.glow, { p.x, c.y + hgt / 2, p.z }, { 1.4f, hgt, 0.6f }, yaw, { 214, 238, 252, 255 }, 0);
    }
    Vector3 pool = Vector3Add(wf, Vector3Scale(face, 4.0f));
    L.Cyl(L.water, { pool.x, c.y - 0.1f, pool.z }, 6.0f, 0.3f, { 40, 140, 160, 255 }, 0);
    for (int k = 0; k < 10; k++) {
        Vector3 p = Vector3Add(pool, { rng.range(-3, 3), 0.3f, rng.range(-3, 3) });
        L.Sph(L.glow, p, { rng.range(0.6f, 1.2f), 0.5f, rng.range(0.6f, 1.2f) }, { 245, 250, 255, 255 });
    }
    L.Keep(c, 22);
    L.W.sights.push_back(c);
    // причал в озеро и лодка
    int pi = L.Pick(0.76f);
    int in = T.insideSign;
    const TrackSample& P = T.At(pi);
    Vector3 r = Vector3Scale(Vector3Normalize({ P.right.x, 0, P.right.z }), (float)in);
    float py = atan2f(r.x, r.z);
    Vector3 p0 = Vector3Add(P.pos, Vector3Scale(r, T.wallOffset + 4));
    Vector3 p1 = Vector3Add(P.pos, Vector3Scale(r, T.wallOffset + 34));
    Vector3 mid = Vector3Scale(Vector3Add(p0, p1), 0.5f);
    float deck = T.waterLevel + 0.8f;
    L.Box(L.plain, { mid.x, deck, mid.z }, { 3.0f, 0.3f, 30 }, py, kWood, 0);
    for (int k = 0; k <= 6; k++) {
        Vector3 q = Vector3Lerp(p0, p1, k / 6.0f);
        for (int sd = -1; sd <= 1; sd += 2) {
            Vector3 s2 = Vector3Add(q, Vector3Scale(Vector3Normalize(Vector3CrossProduct({ 0, 1, 0 }, r)), sd * 1.4f));
            L.Cyl(L.plain, { s2.x, T.waterLevel - 6, s2.z }, 0.18f, 7.2f, ColorScale(kWood, 0.8f), 0);
        }
    }
    Vector3 boat = Vector3Add(p1, Vector3Add(Vector3Scale(Vector3Normalize(Vector3CrossProduct({ 0, 1, 0 }, r)), 3.5f), Vector3Scale(r, -4.0f)));
    L.Box(L.plain, { boat.x, T.waterLevel + 0.3f, boat.z }, { 1.6f, 0.7f, 4.4f }, py, { 220, 60, 50, 255 }, 0);
    L.Box(L.plain, { boat.x, T.waterLevel + 0.62f, boat.z }, { 1.3f, 0.12f, 4.0f }, py, kWhite, 0);
    // домики на берегу
    int hi = L.Pick(0.86f);
    for (int k = 0; k < 3; k++) {
        Vector3 h = L.Spot(hi, -in * (T.wallOffset + 16 + k * 2.0f), (k - 1) * 13.0f);
        const TrackSample& H = T.At(hi);
        float hy = atan2f(H.fwd.x, H.fwd.z) + k * 0.2f;
        L.Box(L.plain, { h.x, h.y + 1.2f, h.z }, { 6, 4, 5 }, hy, { 176, 130, 86, 255 }, 0);
        for (int sd = -1; sd <= 1; sd += 2) {
            Vector3 rr = { cosf(hy) * sd * 1.6f, 0, -sinf(hy) * sd * 1.6f };
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(3.6f, 0.25f, 5.6f), MatrixRotateZ(sd * 0.55f)), MatrixMultiply(MatrixRotateY(hy), MatrixTranslate(h.x + rr.x, h.y + 3.9f, h.z + rr.z)));
            L.plain.AddMesh(L.cube, m, { 190, 60, 50, 255 });
        }
        L.Keep(h, 6);
    }
}

// ---------- Памир: селение с памирскими домами, юрты, яки, каменная пирамидка ----------
static void Yak(LB& L, Vector3 p, float yaw) {
    Color fur = { 46, 38, 34, 255 };
    Vector3 f = { sinf(yaw), 0, cosf(yaw) }, r = { cosf(yaw), 0, -sinf(yaw) };
    L.Sph(L.plain, { p.x, p.y + 1.25f, p.z }, { 0.85f, 0.75f, 1.4f }, fur, yaw);
    L.Sph(L.plain, { p.x, p.y + 0.95f, p.z }, { 0.95f, 0.55f, 1.45f }, ColorScale(fur, 0.85f), yaw);
    Vector3 h = Vector3Add(p, Vector3Scale(f, 1.45f));
    L.Sph(L.plain, { h.x, p.y + 1.25f, h.z }, { 0.42f, 0.45f, 0.5f }, fur, yaw);
    for (int sd = -1; sd <= 1; sd += 2) {
        Vector3 hp = Vector3Add(h, Vector3Scale(r, sd * 0.42f));
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(0.09f, 0.5f, 0.09f), MatrixRotateZ(-sd * 0.9f)), MatrixMultiply(MatrixRotateY(yaw), MatrixTranslate(hp.x, p.y + 1.55f, hp.z)));
        L.plain.AddMesh(L.cone, m, { 236, 230, 214, 255 });
        for (int fb = -1; fb <= 1; fb += 2) {
            Vector3 lp = Vector3Add(p, Vector3Add(Vector3Scale(r, sd * 0.45f), Vector3Scale(f, fb * 0.8f)));
            L.Cyl(L.plain, { lp.x, p.y - 0.2f, lp.z }, 0.14f, 1.0f, fur, 0);
        }
    }
}

void Pamir(LB& L) {
    Track& T = L.T;
    int out = -T.insideSign;
    Rng rng(9090);
    int vi = L.Pick(0.3f);
    const TrackSample& V = T.At(vi);
    L.W.sights.push_back(L.Spot(vi, out * (T.wallOffset + 28)));
    float vy = atan2f(V.fwd.x, V.fwd.z);
    for (int k = 0; k < 4; k++) {
        Vector3 h = L.Spot(vi, out * (T.wallOffset + 22 + (k % 2) * 16), (k - 1.5f) * 18.0f);
        float hy = vy + rng.range(-0.3f, 0.3f);
        // памирский дом: белёные стены на каменном цоколе, плоская крыша, ступенчатый световой фонарь
        L.Box(L.brick, { h.x, h.y - 0.6f, h.z }, { 11, 2.4f, 11 }, hy, { 140, 132, 124, 255 });
        L.Box(L.plain, { h.x, h.y + 2.2f, h.z }, { 10, 4.0f, 10 }, hy, kWhite, 0);
        L.Box(L.plain, { h.x, h.y + 4.35f, h.z }, { 10.6f, 0.4f, 10.6f }, hy, { 110, 86, 66, 255 }, 0);
        for (int q = 0; q < 3; q++) L.Box(L.plain, { h.x, h.y + 4.75f + q * 0.38f, h.z }, { 3.2f - q * 0.8f, 0.4f, 3.2f - q * 0.8f }, hy + q * PI / 4, kWood, 0);
        Vector3 door = Vector3Add(h, { sinf(hy) * 5.05f, 0, cosf(hy) * 5.05f });
        L.Box(L.plain, { door.x, h.y + 1.2f, door.z }, { 1.4f, 2.4f, 0.2f }, hy, { 70, 52, 40, 255 }, 0);
        // тополя у дома
        for (int q = 0; q < 2; q++) {
            Vector3 t = Vector3Add(h, { rng.range(-8, 8), 0, rng.range(-8, 8) });
            if (fabsf(t.x - h.x) < 6 && fabsf(t.z - h.z) < 6) t.x += 7;
            t.y = T.TerrainHeight(t.x, t.z);
            L.Cyl(L.plain, { t.x, t.y - 0.3f, t.z }, 0.25f, 3.0f, { 150, 140, 120, 255 }, 0);
            for (int z = 0; z < 3; z++) L.Sph(L.plain, { t.x, t.y + 4.0f + z * 2.4f, t.z }, { 1.2f - z * 0.25f, 2.2f, 1.2f - z * 0.25f }, ColorFromHSV(rng.range(70, 95), 0.55f, 0.6f));
            L.Keep(t, 2);
        }
        L.Keep(h, 9);
    }
    // юрты и яки
    int yi = L.Pick(0.66f);
    const TrackSample& Y = T.At(yi);
    float yy = atan2f(Y.fwd.x, Y.fwd.z);
    for (int k = 0; k < 3; k++) {
        Vector3 y = L.Spot(yi, out * (T.wallOffset + 24 + k * 3.0f), (k - 1) * 12.0f);
        L.Cyl(L.plain, { y.x, y.y - 0.4f, y.z }, 3.3f, 3.0f, { 242, 238, 228, 255 }, 0);
        L.Cyl(L.plain, { y.x, y.y + 1.5f, y.z }, 3.36f, 0.45f, { 196, 40, 40, 255 }, 0);
        L.Cone(L.plain, { y.x, y.y + 2.55f, y.z }, 3.5f, 2.0f, { 236, 230, 218, 255 });
        L.Cyl(L.plain, { y.x, y.y + 4.2f, y.z }, 0.6f, 0.4f, kWood, 0);
        Vector3 door = Vector3Add(y, { sinf(yy + PI) * 3.3f, 0, cosf(yy + PI) * 3.3f });
        L.Box(L.plain, { door.x, y.y + 0.9f, door.z }, { 1.2f, 1.8f, 0.3f }, yy, { 220, 120, 30, 255 }, 0);
        L.Keep(y, 5);
    }
    for (int k = 0; k < 7; k++) {
        Vector3 p = L.Spot(yi, out * (T.wallOffset + rng.range(36, 60)), rng.range(-30, 30));
        if (!L.W.Free(p.x, p.z, 2)) continue;
        Yak(L, p, rng.range(0, 6.28f));
        L.Keep(p, 2.5f);
    }
    // каменная пирамидка на перевале
    int ci = L.Pick(0.9f);
    Vector3 cp = L.Spot(ci, out * (T.wallOffset + 6));
    for (int k = 0; k < 6; k++) {
        float s = 1.3f - k * 0.18f;
        AddRock(L.plain, L.rockS, { cp.x, cp.y + 0.3f + k * 0.55f, cp.z }, { s, 0.5f, s * 0.9f }, k * 1.1f, { 150, 140, 130, 255 });
    }
    L.Keep(cp, 3);
}
}  // namespace

void World::BuildLandmarks(bool high) {
    (void)high;
    LB L(*this);
    switch (theme->landmark) {
    case LM_HISSAR: Hissar(L); break;
    case LM_SARAZM: Sarazm(L); break;
    case LM_HULBUK: Hulbuk(L); break;
    case LM_ISKANDERKUL: Iskanderkul(L); break;
    case LM_PAMIR: Pamir(L); break;
    default: break;
    }
    L.Finish();
}
