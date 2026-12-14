#include "track.h"
#include <algorithm>

// Контрольные точки трассы (x, высота, z). Старт — первая точка, едем к -Z.
static const Vector3 kIsland[] = {
    {   0, 0.0f,   60 }, {   0, 0.0f,  -20 }, {   6, 0.5f,  -80 }, {  40, 3.0f, -130 },
    { 100, 6.0f, -140 }, { 148, 8.0f, -100 }, { 142, 7.0f,  -40 }, {  96, 4.0f,  -16 },
    {  78, 3.0f,   36 }, { 104, 6.0f,   80 }, { 156, 10.f,  108 }, { 172, 12.f,  168 },
    { 134, 13.f,  212 }, {  62, 10.f,  220 }, {  12, 6.0f,  194 }, { -48, 3.0f,  206 },
    {-112, 4.0f,  186 }, {-152, 7.0f,  134 }, {-140, 6.0f,   72 }, { -92, 3.0f,   58 },
    { -48, 2.0f,  112 }, {  -8, 1.0f,  122 },
};
static const int kIslandN = sizeof(kIsland) / sizeof(kIsland[0]);

// центростремительный Catmull-Rom
static Vector3 CatmullRom(Vector3 p0, Vector3 p1, Vector3 p2, Vector3 p3, float t) {
    auto tj = [](float ti, Vector3 a, Vector3 b) { return ti + powf(Vector3Distance(a, b), 0.5f); };
    float t0 = 0, t1 = tj(t0, p0, p1), t2 = tj(t1, p1, p2), t3 = tj(t2, p2, p3);
    float tt = Lerp(t1, t2, t);
    auto L = [](Vector3 a, Vector3 b, float ta, float tb, float t) {
        if (fabsf(tb - ta) < 1e-5f) return a;
        return Vector3Add(Vector3Scale(a, (tb - t) / (tb - ta)), Vector3Scale(b, (t - ta) / (tb - ta)));
    };
    Vector3 A1 = L(p0, p1, t0, t1, tt), A2 = L(p1, p2, t1, t2, tt), A3 = L(p2, p3, t2, t3, tt);
    Vector3 B1 = L(A1, A2, t0, t2, tt), B2 = L(A2, A3, t1, t3, tt);
    return L(B1, B2, t1, t2, tt);
}

// контрольные точки трассы из гармоник: замкнутая петля вокруг середины карты
static std::vector<Vector3> ShapeCtrl(const TrackTheme& th) {
    const int N = 22;
    std::vector<Vector3> p(N);
    for (int i = 0; i < N; i++) {
        float a = th.rot - i * 2 * PI / N;
        float r = th.R0;
        for (const Harm& h : th.h) r += th.R0 * h.amp * cosf(h.k * a + h.phase);
        p[i] = { 10 + cosf(a) * r * th.aspect, th.hBase + th.height * sinf(th.hk * a + th.hPhase), 40 + sinf(a) * r / th.aspect };
    }
    // прямая старта: две соседние точки — на касательной через точку старта
    Vector3 t = Vector3Normalize(Vector3Subtract(p[1], p[N - 1]));
    t.y = 0; t = Vector3Normalize(t);
    float d = 0.5f * (Vector3Distance(p[0], p[1]) + Vector3Distance(p[0], p[N - 1]));
    p[1] = Vector3Add(p[0], Vector3Scale(t, d)); p[1].y = 0.5f * (p[0].y + p[2].y);
    p[N - 1] = Vector3Subtract(p[0], Vector3Scale(t, d)); p[N - 1].y = 0.5f * (p[0].y + p[N - 2].y);
    return p;
}

void Track::Build(const TrackTheme& th) {
    theme = &th;
    waterLevel = th.waterLevel;
    std::vector<Vector3> ctrl = th.shape < 0 ? std::vector<Vector3>(kIsland, kIsland + kIslandN) : ShapeCtrl(th);
    const int kCtrlN = (int)ctrl.size();
    const Vector3* kCtrl = ctrl.data();
    // 1) плотная выборка сплайна
    std::vector<Vector3> dense;
    for (int i = 0; i < kCtrlN; i++) {
        Vector3 p0 = kCtrl[(i - 1 + kCtrlN) % kCtrlN], p1 = kCtrl[i], p2 = kCtrl[(i + 1) % kCtrlN], p3 = kCtrl[(i + 2) % kCtrlN];
        for (int k = 0; k < 60; k++) dense.push_back(CatmullRom(p0, p1, p2, p3, k / 60.0f));
    }
    std::vector<float> acc(dense.size() + 1, 0);
    for (size_t i = 0; i < dense.size(); i++) acc[i + 1] = acc[i] + Vector3Distance(dense[i], dense[(i + 1) % dense.size()]);
    length = acc.back();

    // 2) равномерная перевыборка шагом ~2 м
    int n = (int)(length / 2.0f);
    s.resize(n);
    size_t j = 0;
    for (int i = 0; i < n; i++) {
        float d = length * i / n;
        while (j + 1 < acc.size() - 1 && acc[j + 1] < d) j++;
        float seg = acc[j + 1] - acc[j];
        float t = seg > 0 ? (d - acc[j]) / seg : 0;
        s[i].pos = Vector3Lerp(dense[j], dense[(j + 1) % dense.size()], t);
        s[i].dist = d;
    }
    // сглаживание высоты
    for (int pass = 0; pass < 4; pass++) {
        std::vector<float> h(n);
        for (int i = 0; i < n; i++) h[i] = (At(i - 2).pos.y + At(i - 1).pos.y + At(i).pos.y + At(i + 1).pos.y + At(i + 2).pos.y) / 5.0f;
        for (int i = 0; i < n; i++) s[i].pos.y = h[i];
    }
    // 3) направления и кривизна
    std::vector<float> yaw(n);
    for (int i = 0; i < n; i++) {
        Vector3 f = Vector3Normalize(Vector3Subtract(At(i + 1).pos, At(i - 1).pos));
        s[i].fwd = f;
        yaw[i] = atan2f(f.x, f.z);
    }
    std::vector<float> curv(n);
    for (int i = 0; i < n; i++) {
        float a = WrapAngle(yaw[(i + 3) % n] - yaw[(i - 3 + n) % n]);
        curv[i] = a / (6 * 2.0f);
    }
    for (int pass = 0; pass < 6; pass++) {
        std::vector<float> c2(n);
        for (int i = 0; i < n; i++) c2[i] = (curv[(i - 1 + n) % n] + curv[i] * 2 + curv[(i + 1) % n]) / 4;
        curv = c2;
    }
    // 4) вираж: в повороте дорога наклоняется внутрь
    for (int i = 0; i < n; i++) {
        s[i].curv = curv[i];
        float bank = Clamp(-curv[i] * 9.0f, -0.20f, 0.20f);
        Vector3 f = s[i].fwd;
        Vector3 r = Vector3Normalize(Vector3CrossProduct(f, { 0, 1, 0 }));
        Vector3 u = Vector3CrossProduct(r, f);
        Quaternion q = QuaternionFromAxisAngle(f, bank);
        s[i].right = Vector3RotateByQuaternion(r, q);
        s[i].up = Vector3RotateByQuaternion(u, q);
    }
    // 5) ускорители на прямых
    pads.clear();
    float fr[] = { 0.06f, 0.30f, 0.52f, 0.78f };
    float lat[] = { 0.0f, -3.5f, 3.0f, -2.0f };
    for (int k = 0; k < 4; k++) {
        // ставим на самый прямой участок рядом
        int best = (int)(fr[k] * n);
        if (k > 0) {
            float bc = 1e9f;
            for (int q = -25; q <= 25; q++) { float c = fabsf(At(best + q).curv); if (c < bc) { bc = c; best = ((best + q) % n + n) % n; } }
        }
        pads.push_back({ best, lat[k] });
    }
    // 6) где середина петли
    TrackProj pc = Project({ 10, 0, 40 });
    insideSign = pc.lateral >= 0 ? 1 : -1;
    // 7) тайные пути
    FindShortcuts();
}

TrackProj Track::Project(Vector3 p, int hint) const {
    int n = (int)s.size();
    int best = 0;
    float bestD = 1e30f;
    auto test = [&](int i) {
        const Vector3& a = At(i).pos;
        float dx = p.x - a.x, dz = p.z - a.z, dy = hint >= 0 ? (p.y - a.y) * 0.3f : 0.0f;
        float d = dx * dx + dz * dz + dy * dy;
        if (d < bestD) { bestD = d; best = ((i % n) + n) % n; }
    };
    if (hint >= 0) { for (int k = -40; k <= 40; k++) test(hint + k); }
    else {
        for (int i = 0; i < n; i += 4) test(i);
        int c = best;
        for (int k = -6; k <= 6; k++) test(c + k);
    }
    // выбрать сегмент [best-1,best] или [best,best+1]
    TrackProj pr;
    int i0 = best;
    Vector3 a = At(i0).pos, b = At(i0 + 1).pos;
    Vector3 ab = { b.x - a.x, 0, b.z - a.z };
    float t = Vector3DotProduct({ p.x - a.x, 0, p.z - a.z }, ab) / fmaxf(Vector3DotProduct(ab, ab), 1e-4f);
    if (t < 0) {
        i0 = best - 1; a = At(i0).pos; b = At(i0 + 1).pos;
        ab = { b.x - a.x, 0, b.z - a.z };
        t = Vector3DotProduct({ p.x - a.x, 0, p.z - a.z }, ab) / fmaxf(Vector3DotProduct(ab, ab), 1e-4f);
    }
    t = Clamp(t, 0, 1);
    const TrackSample &A = At(i0), &B = At(i0 + 1);
    pr.i = ((i0 % n) + n) % n;
    pr.t = t;
    pr.center = Vector3Lerp(A.pos, B.pos, t);
    pr.fwd = Vector3Normalize(Vector3Lerp(A.fwd, B.fwd, t));
    pr.right = Vector3Normalize(Vector3Lerp(A.right, B.right, t));
    pr.up = Vector3Normalize(Vector3Lerp(A.up, B.up, t));
    Vector3 rh = Vector3Normalize({ pr.right.x, 0, pr.right.z });
    pr.lateral = Vector3DotProduct({ p.x - pr.center.x, 0, p.z - pr.center.z }, rh);
    pr.along = A.dist + t * Vector3Distance(A.pos, B.pos);
    return pr;
}

float Track::Hills(float x, float z) const {
    const TrackTheme& th = *theme;
    float n = Fbm(x * 0.0055f + 3.1f, z * 0.0055f - 1.7f, 5);
    float hills = (n - 0.47f) * th.hillAmp;
    float ridge = Fbm(x * 0.02f, z * 0.02f, 3);
    hills += (ridge - 0.5f) * 6.0f;
    // горы по краям карты
    float cx = x - 10, cz = z - 40;
    float r = sqrtf(cx * cx + cz * cz);
    float edge = Clamp((r - 260) / 160.0f, 0, 1);
    edge = edge * edge * (3 - 2 * edge);
    float m = Fbm(x * 0.01f + 7, z * 0.01f + 2, 4);
    hills += edge * (40 + 70 * m) * th.mountAmp;
    // в Таджикистане нет моря: низины не уходят под воду
    if (th.landmark != LM_ISLAND && th.lakeDepth <= 0) {
        float floorH = waterLevel + 3.0f;
        if (hills < floorH) hills = floorH + (hills - floorH) * 0.08f;
    }
    return hills;
}

float Track::TerrainHeight(float x, float z) const {
    float hills = Hills(x, z);
    // приплюснуть рельеф у трассы
    TrackProj pr = Project({ x, 0, z });
    float d = fabsf(pr.lateral);
    float road = RoadHeight(pr, Clamp(pr.lateral, -wallOffset - 2, wallOffset + 2)) - 0.12f;
    float k = Clamp((d - (wallOffset + 1.5f)) / 26.0f, 0, 1);
    k = k * k * (3 - 2 * k);
    float h = Lerp(road, hills, k);
    // озеро внутри петли
    if (theme->lakeDepth > 0) {
        float in = pr.lateral * insideSign - (wallOffset + 5);
        float kl = Clamp(in / 34.0f, 0, 1);
        kl = kl * kl * (3 - 2 * kl);
        h = Lerp(h, waterLevel - theme->lakeDepth, kl);
    }
    // тайные пути прорезают рельеф
    if (!cuts.empty()) {
        float ch = 0;
        float dc = CutDist(x, z, &ch);
        float kc = Clamp((dc - (cuts[0].half + 2.0f)) / 18.0f, 0, 1);
        kc = kc * kc * (3 - 2 * kc);
        h = Lerp(ch - 0.12f, h, kc);
    }
    return h;
}

// ---------------- тайные пути ----------------
CutProj Track::ProjectCut(int ci, Vector3 p) const {
    const Shortcut& c = cuts[ci];
    CutProj r{};
    float best = 1e30f;
    int m = (int)c.pts.size();
    for (int i = 0; i + 1 < m; i++) {
        Vector3 a = c.pts[i], b = c.pts[i + 1];
        float abx = b.x - a.x, abz = b.z - a.z;
        float t = ((p.x - a.x) * abx + (p.z - a.z) * abz) / fmaxf(abx * abx + abz * abz, 1e-4f);
        t = Clamp(t, 0, 1);
        float qx = a.x + abx * t - p.x, qz = a.z + abz * t - p.z;
        float d = qx * qx + qz * qz;
        if (d < best) { best = d; r.i = i; r.t = t; }
    }
    Vector3 a = c.pts[r.i], b = c.pts[r.i + 1];
    r.center = Vector3Lerp(a, b, r.t);
    r.fwd = Vector3Normalize(Vector3Subtract(b, a));
    Vector3 fh = Vector3Normalize({ r.fwd.x, 0, r.fwd.z });
    r.right = Vector3Normalize(Vector3CrossProduct(fh, { 0, 1, 0 }));
    r.lateral = (p.x - r.center.x) * r.right.x + (p.z - r.center.z) * r.right.z;
    r.u = (c.dist[r.i] + r.t * (c.dist[r.i + 1] - c.dist[r.i])) / c.length;
    return r;
}

float Track::CutDist(float x, float z, float* height) const {
    float best = 1e30f, bh = 0;
    for (const Shortcut& c : cuts) {
        int m = (int)c.pts.size();
        for (int i = 0; i + 1 < m; i++) {
            Vector3 a = c.pts[i], b = c.pts[i + 1];
            float abx = b.x - a.x, abz = b.z - a.z;
            float t = Clamp(((x - a.x) * abx + (z - a.z) * abz) / fmaxf(abx * abx + abz * abz, 1e-4f), 0, 1);
            float qx = a.x + abx * t - x, qz = a.z + abz * t - z;
            float d = qx * qx + qz * qz;
            if (d < best) { best = d; bh = Lerp(a.y, b.y, t); }
        }
    }
    if (height) *height = bh;
    return sqrtf(best);
}

bool Track::InGap(const Shortcut& c, int i) const {
    return Ahead(c.gapA0, i) <= Ahead(c.gapA0, c.gapA1) || Ahead(c.gapB0, i) <= Ahead(c.gapB0, c.gapB1);
}

bool Track::MakeShortcut(int a, int b, int side, Shortcut& out) const {
    int n = (int)s.size();
    out = Shortcut{};
    out.side = side; out.a = a; out.b = b;
    float sl = side * (halfWidth + 2.5f), so = side * (wallOffset + 7.0f);
    Vector3 P[6];
    P[1] = PointAt(a, sl); P[2] = PointAt(a + 8, so); P[3] = PointAt(b - 8, so); P[4] = PointAt(b, sl);
    P[0] = Vector3Subtract(P[1], Vector3Scale(At(a).fwd, 16));
    P[5] = Vector3Add(P[4], Vector3Scale(At(b).fwd, 16));
    std::vector<Vector3> dense;
    for (int k = 1; k <= 3; k++)
        for (int q = 0; q < 40; q++) dense.push_back(CatmullRom(P[k - 1], P[k], P[k + 1], P[k + 2], q / 40.0f));
    dense.push_back(P[4]);
    std::vector<float> acc(dense.size(), 0);
    for (size_t i = 1; i < dense.size(); i++) acc[i] = acc[i - 1] + Vector3Distance({ dense[i].x, 0, dense[i].z }, { dense[i - 1].x, 0, dense[i - 1].z });
    float L = acc.back();
    int m = (int)(L / 2.0f) + 1;
    size_t j = 0;
    for (int i = 0; i <= m; i++) {
        float d = L * i / m;
        while (j + 2 < acc.size() && acc[j + 1] < d) j++;
        float seg = acc[j + 1] - acc[j];
        float t = seg > 0 ? (d - acc[j]) / seg : 0;
        Vector3 p = Vector3Lerp(dense[j], dense[j + 1], t);
        // высота: плавно от съезда к возврату
        float u = d / L;
        u = u * u * (3 - 2 * u);
        p.y = Lerp(P[1].y, P[4].y, u) - 0.02f;
        out.pts.push_back(p);
        out.dist.push_back(d);
    }
    out.length = L;
    out.arc = s[b].dist - s[a].dist;
    if (out.arc < 0) out.arc += length;
    if (L > out.arc * 0.78f || out.arc - L < 30) return false;
    // плавность: на каждые 2 м поворот не круче радиуса 13 м
    for (size_t i = 1; i + 1 < out.pts.size(); i++) {
        Vector3 d0 = Vector3Subtract(out.pts[i], out.pts[i - 1]), d1 = Vector3Subtract(out.pts[i + 1], out.pts[i]);
        float a0 = atan2f(d0.x, d0.z), a1 = atan2f(d1.x, d1.z);
        if (fabsf(WrapAngle(a1 - a0)) > 2.0f / 13.0f) return false;
    }
    // не задевает трассу и не уходит в горы
    for (size_t i = 0; i < out.pts.size(); i++) {
        Vector3 p = out.pts[i];
        float rr = sqrtf((p.x - 10) * (p.x - 10) + (p.z - 40) * (p.z - 40));
        if (rr > 300) return false;
        bool middle = out.dist[i] > 22 && out.dist[i] < L - 22;
        for (int q = 0; q < n; q += 2) {
            bool nearEnds = Ahead(a - 26, q) <= 52 || Ahead(b - 26, q) <= 52;
            if (!middle && nearEnds) continue;
            float dx = s[q].pos.x - p.x, dz = s[q].pos.z - p.z;
            float lim = middle ? wallOffset + out.wall + 1.5f : wallOffset + out.wall + 3.0f;
            if (dx * dx + dz * dz < lim * lim) return false;
        }
    }
    // проёмы в ограждении: где ось пути пересекает полосу ограждения трассы
    int ga0 = -1, ga1 = -1, gb0 = -1, gb1 = -1;
    int hint = a;
    for (size_t i = 0; i < out.pts.size(); i++) {
        TrackProj pr = Project(out.pts[i], hint);
        hint = pr.i;
        float al = fabsf(pr.lateral);
        if (al < halfWidth || al > wallOffset + out.wall + 2.0f) continue;
        bool first = out.dist[i] < L / 2;
        int lo = pr.i - 3, hi = pr.i + 4;
        if (first) { if (ga0 < 0) ga0 = lo; ga1 = hi; }
        else { if (gb0 < 0) gb0 = lo; gb1 = hi; }
    }
    if (ga0 < 0 || gb0 < 0 || ga1 - ga0 > 24 || gb1 - gb0 > 24) return false;
    out.gapA0 = (ga0 % n + n) % n; out.gapA1 = (ga1 % n + n) % n;
    out.gapB0 = (gb0 % n + n) % n; out.gapB1 = (gb1 % n + n) % n;
    return true;
}

void Track::FindShortcuts() {
    cuts.clear();
    int n = (int)s.size();
    struct Cand { int a, b, side; float gain; };
    std::vector<Cand> cand;
    for (int a = 45; a < n - 90; a += 2)
        for (int len = 44; len <= 185; len += 3) {
            int b = a + len;
            if (b > n - 45) break;
            float arc = s[b].dist - s[a].dist;
            for (int side = -1; side <= 1; side += 2) {
                Vector3 A = PointAt(a, side * 20.0f), B = PointAt(b, side * 20.0f);
                float chord = Vector3Distance({ A.x, 0, A.z }, { B.x, 0, B.z }) + 24;
                if (chord > arc * 0.68f) continue;
                cand.push_back({ a, b, side, fminf(arc - chord, 110.0f) - 0.04f * arc });
            }
        }
    std::sort(cand.begin(), cand.end(), [](const Cand& x, const Cand& y) { return x.gain > y.gain; });
    int tried = 0;
    for (const Cand& c : cand) {
        if (cuts.size() >= 2 || tried > 2500) break;
        bool overlap = false;
        for (const Shortcut& o : cuts) if (!(c.b + 30 < o.a || c.a > o.b + 30)) overlap = true;
        if (overlap) continue;
        tried++;
        Shortcut sc;
        if (!MakeShortcut(c.a, c.b, c.side, sc)) continue;
        // два пути не должны сближаться
        bool close = false;
        for (const Shortcut& o : cuts)
            for (const Vector3& p : sc.pts) for (const Vector3& q : o.pts)
                if ((p.x - q.x) * (p.x - q.x) + (p.z - q.z) * (p.z - q.z) < 18 * 18) close = true;
        if (close) continue;
        cuts.push_back(sc);
    }
    std::sort(cuts.begin(), cuts.end(), [](const Shortcut& x, const Shortcut& y) { return x.a < y.a; });
}
