// Турбо Карт — общие утилиты: математика, шум, сборка мешей
#pragma once
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <vector>
#include <cmath>
#include <cstdint>
#include <string>
#include <cstring>

// ---------- случайные числа ----------
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed = 1234567u) : s(seed ? seed : 1u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float f() { return (next() & 0xFFFFFF) / 16777216.0f; }          // 0..1
    float range(float a, float b) { return a + (b - a) * f(); }
};

// ---------- шум ----------
inline float Hash2(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFFFF) / 16777216.0f;
}
inline float ValueNoise(float x, float y) {
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    float a = Hash2(xi, yi), b = Hash2(xi + 1, yi), c = Hash2(xi, yi + 1), d = Hash2(xi + 1, yi + 1);
    return Lerp(Lerp(a, b, u), Lerp(c, d, u), v);
}
inline float Fbm(float x, float y, int oct = 5) {
    float sum = 0, amp = 0.5f, freq = 1;
    for (int i = 0; i < oct; i++) { sum += amp * ValueNoise(x * freq, y * freq); freq *= 2.03f; amp *= 0.5f; }
    return sum;
}

inline Color ColorLerp3(Color a, Color b, float t) {
    t = Clamp(t, 0, 1);
    return Color{ (unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t),
                  (unsigned char)(a.b + (b.b - a.b) * t), (unsigned char)(a.a + (b.a - a.a) * t) };
}
inline Color ColorScale(Color c, float k) {
    return Color{ (unsigned char)Clamp(c.r * k, 0, 255), (unsigned char)Clamp(c.g * k, 0, 255),
                  (unsigned char)Clamp(c.b * k, 0, 255), c.a };
}
inline float WrapAngle(float a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}
inline float Damp(float current, float target, float speed, float dt) {
    return Lerp(current, target, 1.0f - expf(-speed * dt));
}
inline Vector3 DampV(Vector3 c, Vector3 t, float speed, float dt) {
    return Vector3Lerp(c, t, 1.0f - expf(-speed * dt));
}

// ---------- сборка мешей без индексов (нет лимита 65535 вершин) ----------
struct MeshBuilder {
    std::vector<float> pos, nrm, uv;
    std::vector<unsigned char> col;

    void Vert(Vector3 p, Vector3 n, Vector2 t, Color c) {
        pos.insert(pos.end(), { p.x, p.y, p.z });
        nrm.insert(nrm.end(), { n.x, n.y, n.z });
        uv.insert(uv.end(), { t.x, t.y });
        col.insert(col.end(), { c.r, c.g, c.b, c.a });
    }
    // треугольник с плоской нормалью
    void TriFlat(Vector3 a, Vector3 b, Vector3 c, Color col_) {
        Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
        Vert(a, n, { 0, 0 }, col_); Vert(b, n, { 1, 0 }, col_); Vert(c, n, { 0, 1 }, col_);
    }
    // четырёхугольник a-b-c-d (против часовой при взгляде с лицевой стороны)
    void Quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 na, Vector3 nb, Vector3 nc, Vector3 nd,
              Vector2 ta, Vector2 tb, Vector2 tc, Vector2 td, Color ca, Color cb, Color cc, Color cd) {
        Vert(a, na, ta, ca); Vert(b, nb, tb, cb); Vert(c, nc, tc, cc);
        Vert(a, na, ta, ca); Vert(c, nc, tc, cc); Vert(d, nd, td, cd);
    }
    // добавить готовый меш raylib с трансформом и цветом
    void AddMesh(const Mesh& m, Matrix xf, Color c, float shade = 1.0f) {
        Matrix nm = MatrixTranspose(MatrixInvert(xf));
        auto emit = [&](int i) {
            Vector3 p = { m.vertices[i * 3], m.vertices[i * 3 + 1], m.vertices[i * 3 + 2] };
            Vector3 n = m.normals ? Vector3{ m.normals[i * 3], m.normals[i * 3 + 1], m.normals[i * 3 + 2] } : Vector3{ 0, 1, 0 };
            Vector2 t = m.texcoords ? Vector2{ m.texcoords[i * 2], m.texcoords[i * 2 + 1] } : Vector2{ 0, 0 };
            p = Vector3Transform(p, xf);
            Vector3 tn = { nm.m0 * n.x + nm.m4 * n.y + nm.m8 * n.z, nm.m1 * n.x + nm.m5 * n.y + nm.m9 * n.z,
                           nm.m2 * n.x + nm.m6 * n.y + nm.m10 * n.z };
            Vert(p, Vector3Normalize(tn), t, ColorScale(c, shade));
        };
        if (m.indices) { for (int k = 0; k < m.triangleCount * 3; k++) emit(m.indices[k]); }
        else { for (int k = 0; k < m.vertexCount; k++) emit(k); }
    }
    // четырёхугольник с автоматическим порядком обхода по нормали n
    void QuadN(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 n, Vector2 ta, Vector2 tb, Vector2 tc, Vector2 td, Color col_) {
        Vector3 g = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
        if (Vector3DotProduct(g, n) >= 0) Quad(a, b, c, d, n, n, n, n, ta, tb, tc, td, col_, col_, col_, col_);
        else Quad(a, d, c, b, n, n, n, n, ta, td, tc, tb, col_, col_, col_, col_);
    }
    int Count() const { return (int)pos.size() / 3; }
    Mesh Build() const {
        Mesh m = { 0 };
        int n = Count();
        m.vertexCount = n;
        m.triangleCount = n / 3;
        m.vertices = (float*)MemAlloc(sizeof(float) * pos.size());
        m.normals = (float*)MemAlloc(sizeof(float) * nrm.size());
        m.texcoords = (float*)MemAlloc(sizeof(float) * uv.size());
        m.colors = (unsigned char*)MemAlloc(col.size());
        memcpy(m.vertices, pos.data(), sizeof(float) * pos.size());
        memcpy(m.normals, nrm.data(), sizeof(float) * nrm.size());
        memcpy(m.texcoords, uv.data(), sizeof(float) * uv.size());
        memcpy(m.colors, col.data(), col.size());
        UploadMesh(&m, false);
        return m;
    }
};

// матрица из базиса (right, up, forward) и позиции; forward = -Z модели не используется,
// модели строятся так: +X вправо, +Y вверх, +Z вперёд
inline Matrix BasisMatrix(Vector3 right, Vector3 up, Vector3 fwd, Vector3 pos) {
    Matrix m = { 0 };
    m.m0 = right.x; m.m1 = right.y; m.m2 = right.z;
    m.m4 = up.x;    m.m5 = up.y;    m.m6 = up.z;
    m.m8 = fwd.x;   m.m9 = fwd.y;   m.m10 = fwd.z;
    m.m12 = pos.x;  m.m13 = pos.y;  m.m14 = pos.z; m.m15 = 1;
    return m;
}
// S * R * T в порядке raylib (сначала масштаб, затем поворот, затем перенос)
inline Matrix TRS(Vector3 t, Vector3 eulerRad, Vector3 s) {
    return MatrixMultiply(MatrixMultiply(MatrixScale(s.x, s.y, s.z), MatrixRotateXYZ(eulerRad)), MatrixTranslate(t.x, t.y, t.z));
}
