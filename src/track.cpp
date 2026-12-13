#include "track.h"

// Контрольные точки трассы (x, высота, z). Старт — первая точка, едем к -Z.
static const Vector3 kCtrl[] = {
    {   0, 0.0f,   60 }, {   0, 0.0f,  -20 }, {   6, 0.5f,  -80 }, {  40, 3.0f, -130 },
    { 100, 6.0f, -140 }, { 148, 8.0f, -100 }, { 142, 7.0f,  -40 }, {  96, 4.0f,  -16 },
    {  78, 3.0f,   36 }, { 104, 6.0f,   80 }, { 156, 10.f,  108 }, { 172, 12.f,  168 },
    { 134, 13.f,  212 }, {  62, 10.f,  220 }, {  12, 6.0f,  194 }, { -48, 3.0f,  206 },
    {-112, 4.0f,  186 }, {-152, 7.0f,  134 }, {-140, 6.0f,   72 }, { -92, 3.0f,   58 },
    { -48, 2.0f,  112 }, {  -8, 1.0f,  122 },
};
static const int kCtrlN = sizeof(kCtrl) / sizeof(kCtrl[0]);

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

void Track::Build() {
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
    for (int k = 0; k < 4; k++) pads.push_back({ (int)(fr[k] * n), lat[k] });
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

float Track::TerrainHeight(float x, float z) const {
    // холмы
    float n = Fbm(x * 0.0055f + 3.1f, z * 0.0055f - 1.7f, 5);
    float hills = (n - 0.47f) * 64.0f;
    float ridge = Fbm(x * 0.02f, z * 0.02f, 3);
    hills += (ridge - 0.5f) * 6.0f;
    // горы по краям карты
    float cx = x - 10, cz = z - 40;
    float r = sqrtf(cx * cx + cz * cz);
    float edge = Clamp((r - 260) / 160.0f, 0, 1);
    edge = edge * edge * (3 - 2 * edge);
    hills += edge * (40 + 70 * Fbm(x * 0.01f + 7, z * 0.01f + 2, 4));
    // приплюснуть рельеф у трассы
    TrackProj pr = Project({ x, 0, z });
    float d = fabsf(pr.lateral);
    float road = RoadHeight(pr, Clamp(pr.lateral, -wallOffset - 2, wallOffset + 2)) - 0.12f;
    float k = Clamp((d - (wallOffset + 1.5f)) / 26.0f, 0, 1);
    k = k * k * (3 - 2 * k);
    return Lerp(road, hills, k);
}
