#include "world.h"
#include <functional>

// ---------- процедурные текстуры ----------
static float TileNoise(float x, float y, int period) {
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    auto H = [&](int a, int b) { return Hash2(((a % period) + period) % period, ((b % period) + period) % period); };
    return Lerp(Lerp(H(xi, yi), H(xi + 1, yi), u), Lerp(H(xi, yi + 1), H(xi + 1, yi + 1), u), v);
}
static float TileFbm(float x, float y, int period, int oct) {
    float s = 0, a = 0.5f; int p = period; float f = 1;
    for (int i = 0; i < oct; i++) { s += a * TileNoise(x * f, y * f, p); f *= 2; p *= 2; a *= 0.5f; }
    return s;
}
static Texture2D TexFromFn(int w, int h, const std::function<Color(float, float, int, int)>& fn, bool mip = true) {
    Color* px = (Color*)MemAlloc(w * h * sizeof(Color));
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) px[y * w + x] = fn((x + 0.5f) / w, (y + 0.5f) / h, x, y);
    Image img = { px, w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    if (mip) { GenTextureMipmaps(&t); SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_8X); }
    else SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    return t;
}
static Color Gray(float v, float r = 1, float g = 1, float b = 1) {
    return Color{ (unsigned char)Clamp(v * r * 255, 0, 255), (unsigned char)Clamp(v * g * 255, 0, 255), (unsigned char)Clamp(v * b * 255, 0, 255), 255 };
}

bool World::Free(float x, float z, float r) const {
    for (const Vector3& k : keepOut) if ((x - k.x) * (x - k.x) + (z - k.y) * (z - k.y) < (k.z + r) * (k.z + r)) return false;
    return true;
}

void World::BuildTextures(Font font) {
    // асфальт: u — поперёк дороги, v — вдоль (12 м на повтор)
    texAsphalt = TexFromFn(512, 512, [](float u, float v, int x, int y) {
        float n = TileFbm(u * 16, v * 16, 16, 5);
        float g = 0.34f + (n - 0.5f) * 0.10f;
        float sp = Hash2(x * 7 + 3, y * 13 + 1);
        if (sp > 0.965f) g += 0.10f; else if (sp < 0.03f) g -= 0.07f;
        float line = fabsf(u - 0.5f);
        g -= 0.035f * expf(-powf((line - 0.12f) / 0.06f, 2));      // накатанная колея
        float pat = TileFbm(u * 4, v * 2, 4, 3);
        g += (pat - 0.5f) * 0.05f;                                 // пятна, заплатки
        if ((u > 0.012f && u < 0.032f) || (u > 0.968f && u < 0.988f)) g = 0.86f + (n - 0.5f) * 0.08f; // краевые линии
        return Gray(g, 0.96f, 0.98f, 1.03f);
    });
    texGrass = TexFromFn(256, 256, [](float u, float v, int x, int y) {
        float n = TileFbm(u * 8, v * 8, 8, 5);
        float blade = Hash2(x, y);
        float g = 0.80f + (n - 0.5f) * 0.25f + (blade - 0.5f) * 0.10f;
        return Gray(g, 0.97f, 1.0f, 0.92f);
    });
    texNoise = TexFromFn(128, 128, [](float u, float v, int, int) {
        float n = TileFbm(u * 8, v * 8, 8, 4);
        return Gray(0.82f + n * 0.25f);
    });
    texChecker = TexFromFn(64, 64, [](float u, float v, int, int) {
        bool c = ((int)(u * 2) + (int)(v * 2)) % 2 == 0;
        return c ? Color{ 245, 245, 245, 255 } : Color{ 20, 20, 24, 255 };
    });
    texPad = TexFromFn(128, 256, [](float u, float v, int, int) {
        float band = fmodf(v * 3.0f, 1.0f);
        float chev = band - (0.55f - fabsf(u - 0.5f) * 0.9f);
        bool on = chev > 0.0f && chev < 0.28f && fabsf(u - 0.5f) < 0.42f;
        float edge = fminf(u, 1 - u);
        if (edge < 0.05f) return Color{ 255, 220, 60, 255 };
        return on ? Color{ 120, 245, 255, 255 } : Color{ 18, 40, 120, 255 };
    });
    // кирпич из сырца: ряды со сдвигом, швы темнее
    texBrick = TexFromFn(256, 256, [](float u, float v, int x, int y) {
        int row = (int)(v * 8);
        float uu = u * 4 + (row % 2) * 0.5f;
        float fu = uu - floorf(uu), fv = v * 8 - row;
        float n = TileFbm(u * 16, v * 16, 16, 4);
        float g = 0.86f + (n - 0.5f) * 0.22f + (Hash2((int)floorf(uu) + row * 31, row) - 0.5f) * 0.12f;
        if (fu < 0.04f || fv < 0.08f) g = 0.58f + n * 0.1f;
        return Gray(g);
    });
    // изразцы: восьмиконечные звёзды, бирюза, синева и белый
    texTile = TexFromFn(256, 256, [](float u, float v, int, int) {
        float fu = u * 4 - floorf(u * 4) - 0.5f, fv = v * 4 - floorf(v * 4) - 0.5f;
        float a = fabsf(fu) + fabsf(fv), b = fmaxf(fabsf(fu), fabsf(fv));
        float star = fminf(a * 0.75f, b);
        Color c;
        if (star < 0.16f) c = Color{ 250, 246, 236, 255 };
        else if (star < 0.24f) c = Color{ 236, 184, 60, 255 };
        else if (star < 0.36f) c = Color{ 24, 150, 170, 255 };
        else c = Color{ 20, 60, 140, 255 };
        if (fabsf(star - 0.24f) < 0.015f || fabsf(star - 0.36f) < 0.015f) c = Color{ 245, 245, 240, 255 };
        return c;
    });
    // баннер арки старта
    {
        int W = 1024, H = 64;
        Image img = GenImageGradientLinear(W, H, 0, Color{ 230, 40, 50, 255 }, Color{ 150, 10, 30, 255 });
        for (int x = 0; x < 96; x++)
            for (int y = 0; y < H; y++) {
                bool c = ((x / 16) + (y / 16)) % 2 == 0;
                Color k = c ? Color{ 250, 250, 250, 255 } : Color{ 20, 20, 20, 255 };
                ImageDrawPixel(&img, x, y, k);
                ImageDrawPixel(&img, W - 1 - x, y, k);
            }
        const char* txt = theme->banner;
        float fs = 52;
        while (fs > 24 && MeasureTextEx(font, txt, fs, 4).x > W - 230) fs -= 2;
        Vector2 sz = MeasureTextEx(font, txt, fs, 4);
        ImageDrawTextEx(&img, font, txt, { (W - sz.x) / 2 + 3, (H - sz.y) / 2 + 3 }, fs, 4, Color{ 60, 0, 10, 255 });
        ImageDrawTextEx(&img, font, txt, { (W - sz.x) / 2, (H - sz.y) / 2 }, fs, 4, Color{ 255, 236, 120, 255 });
        texBanner = LoadTextureFromImage(img);
        UnloadImage(img);
        GenTextureMipmaps(&texBanner);
        SetTextureFilter(texBanner, TEXTURE_FILTER_TRILINEAR);
    }
}

void World::Add(MeshBuilder& b, Texture2D tex, float spec, float emissive, float rim, bool shadow) {
    if (b.Count() == 0) return;
    meshes.push_back(b.Build());
    items.push_back({ nullptr, MatrixIdentity(), WHITE, tex, spec, emissive, rim, shadow });
}

// камень: сфера, смещённая шумом, с гранёными нормалями
void AddRock(MeshBuilder& mb, const Mesh& sphere, Vector3 pos, Vector3 scale, float rot, Color col) {
    Matrix xf = MatrixMultiply(MatrixMultiply(MatrixScale(scale.x, scale.y, scale.z), MatrixRotateY(rot)), MatrixTranslate(pos.x, pos.y, pos.z));
    auto P = [&](int i) {
        Vector3 p = { sphere.vertices[i * 3], sphere.vertices[i * 3 + 1], sphere.vertices[i * 3 + 2] };
        float k = 0.75f + 0.5f * ValueNoise(p.x * 2.1f + pos.x, p.z * 2.1f + p.y * 1.7f + pos.z);
        p = Vector3Scale(p, k);
        if (p.y < -0.3f) p.y = -0.3f;
        return Vector3Transform(p, xf);
    };
    int cnt = sphere.indices ? sphere.triangleCount * 3 : sphere.vertexCount;
    for (int k = 0; k < cnt; k += 3) {
        int i0 = sphere.indices ? sphere.indices[k] : k, i1 = sphere.indices ? sphere.indices[k + 1] : k + 1, i2 = sphere.indices ? sphere.indices[k + 2] : k + 2;
        float sh = 0.9f + 0.2f * Hash2(k, (int)pos.x);
        mb.TriFlat(P(i0), P(i1), P(i2), ColorScale(col, sh));
    }
}

void World::Build(Font font, int id, bool high) {
    themeId = id;
    theme = &kThemes[id];
    const TrackTheme& th = *theme;
    track.Build(th);
    BuildTextures(font);
    Track& T = track;
    keepOut.clear(); padItems.clear(); glowItems.clear(); sights.clear();
    int n = (int)T.s.size();
    Rng rng(20261213);

    // ---------- рельеф ----------
    {
        const int N = high ? 260 : 150;
        const float size = 1040, cx = 10, cz = 40;
        float cell = size / N;
        std::vector<float> H((N + 1) * (N + 1)), L((N + 1) * (N + 1));
        for (int j = 0; j <= N; j++)
            for (int i = 0; i <= N; i++) {
                float x = cx - size / 2 + i * cell, z = cz - size / 2 + j * cell;
                TrackProj pr = T.Project({ x, 0, z });
                L[j * (N + 1) + i] = pr.lateral;
                float h = T.TerrainHeight(x, z);
                if (fabsf(pr.lateral) < T.wallOffset + 1.0f) h = T.RoadHeight(pr, pr.lateral) - 0.45f;
                if (!T.cuts.empty()) { float ch; if (T.CutDist(x, z, &ch) < T.cuts[0].half + 1.5f) h = fminf(h, ch - 0.45f); }
                // спад к морю по краям
                float r = sqrtf((x - cx) * (x - cx) + (z - cz) * (z - cz));
                float fall = Clamp((r - 430) / 70.0f, 0, 1);
                h = Lerp(h, -25.0f, fall * fall * (3 - 2 * fall));
                H[j * (N + 1) + i] = h;
            }
        auto hAt = [&](int i, int j) { i = Clamp(i, 0, N); j = Clamp(j, 0, N); return H[j * (N + 1) + i]; };
        auto vtx = [&](int i, int j, Vector3& p, Vector3& nr, Vector2& uv, Color& c) {
            float x = cx - size / 2 + i * cell, z = cz - size / 2 + j * cell;
            float h = hAt(i, j);
            p = { x, h, z };
            nr = Vector3Normalize({ hAt(i - 1, j) - hAt(i + 1, j), 2 * cell, hAt(i, j - 1) - hAt(i, j + 1) });
            uv = { x / 7.0f, z / 7.0f };
            float slope = 1 - nr.y;
            float g1 = Fbm(x * 0.025f, z * 0.025f, 3), g2 = Fbm(x * 0.006f + 11, z * 0.006f - 4, 3);
            Color grass = ColorLerp3(th.grassA, th.grassB, g1);
            grass = ColorLerp3(grass, th.grassC, Clamp((g2 - 0.45f) * 3, 0, 1));
            // поля: пшеница (Саразм), хлопок (Хульбук)
            if (th.landmark == LM_SARAZM || th.landmark == LM_HULBUK) {
                float fld = Fbm(x * 0.012f + 40, z * 0.012f - 13, 2);
                float stripe = 0.5f + 0.5f * sinf((x * 0.6f + z * 0.8f) * 0.9f);
                Color fc = th.landmark == LM_SARAZM ? Color{ 214, 186, 92, 255 } : Color{ 120, 150, 70, 255 };
                if (th.landmark == LM_HULBUK && stripe > 0.6f) fc = Color{ 226, 228, 220, 255 };
                grass = ColorLerp3(grass, fc, Clamp((fld - 0.55f) * 8, 0, 1) * (0.75f + 0.25f * stripe));
            }
            float lat = fabsf(L[j * (N + 1) + i]);
            if (lat < T.wallOffset + 6) grass = ColorLerp3(grass, ColorLerp3(th.shoulderA, th.shoulderB, 0.5f), 0.5f);
            Color sand = th.sand, rock = th.rock, cliff = th.cliff;
            c = grass;
            c = ColorLerp3(c, sand, Clamp((T.waterLevel + 2.5f - h) / 2.0f, 0, 1));
            c = ColorLerp3(c, ColorLerp3(rock, cliff, g1), Clamp((slope - 0.28f) * 4.0f, 0, 1));
            c = ColorLerp3(c, rock, Clamp((h - 50) / 25.0f, 0, 1) * 0.8f);
            c = ColorLerp3(c, Color{ 245, 248, 255, 255 }, Clamp((h - th.snowLine) / 15.0f, 0, 1) * Clamp(1.3f - slope * 1.6f, 0, 1));
        };
        MeshBuilder mb;
        for (int j = 0; j < N; j++)
            for (int i = 0; i < N; i++) {
                Vector3 p[4], nr[4]; Vector2 uv[4]; Color c[4];
                vtx(i, j, p[0], nr[0], uv[0], c[0]); vtx(i + 1, j, p[1], nr[1], uv[1], c[1]);
                vtx(i + 1, j + 1, p[2], nr[2], uv[2], c[2]); vtx(i, j + 1, p[3], nr[3], uv[3], c[3]);
                if (p[0].y < -24 && p[1].y < -24 && p[2].y < -24 && p[3].y < -24) continue;
                // обход против часовой при взгляде сверху: (0,3,2),(0,2,1)
                mb.Quad(p[0], p[3], p[2], p[1], nr[0], nr[3], nr[2], nr[1], uv[0], uv[3], uv[2], uv[1], c[0], c[3], c[2], c[1]);
            }
        Add(mb, texGrass, 0.04f, 0, 0.05f, true);
    }

    // ---------- дорога ----------
    {
        MeshBuilder mb;
        for (int i = 0; i < n; i++) {
            const TrackSample &A = T.At(i), &B = T.At(i + 1);
            float va = A.dist / 12.0f, vb = (i + 1 == n ? T.length : B.dist) / 12.0f;
            Vector3 a0 = T.PointAt(i, -T.halfWidth, 0.02f), a1 = T.PointAt(i, T.halfWidth, 0.02f);
            Vector3 b0 = T.PointAt(i + 1, -T.halfWidth, 0.02f), b1 = T.PointAt(i + 1, T.halfWidth, 0.02f);
            mb.Quad(a0, b0, b1, a1, A.up, B.up, B.up, A.up, { 0, va }, { 0, vb }, { 1, vb }, { 1, va }, WHITE, WHITE, WHITE, WHITE);
        }
        // порядок обхода проверим по первой нормали
        Vector3 g = Vector3CrossProduct(Vector3Subtract({ mb.pos[3], mb.pos[4], mb.pos[5] }, { mb.pos[0], mb.pos[1], mb.pos[2] }),
                                        Vector3Subtract({ mb.pos[6], mb.pos[7], mb.pos[8] }, { mb.pos[0], mb.pos[1], mb.pos[2] }));
        if (g.y < 0) for (size_t k = 0; k < mb.pos.size(); k += 9) { for (int q = 0; q < 3; q++) std::swap(mb.pos[k + 3 + q], mb.pos[k + 6 + q]);
            for (int q = 0; q < 3; q++) std::swap(mb.nrm[k + 3 + q], mb.nrm[k + 6 + q]);
            size_t t = k / 3 * 2; std::swap(mb.uv[t + 2], mb.uv[t + 4]); std::swap(mb.uv[t + 3], mb.uv[t + 5]); }
        Add(mb, texAsphalt, 0.22f, 0, 0.0f, false);
    }

    // ---------- поребрики и обочина ----------
    {
        MeshBuilder curb, shoulder;
        Color red = th.curbA, wht = th.curbB;
        for (int i = 0; i < n; i++) {
            const TrackSample &A = T.At(i), &B = T.At(i + 1);
            Color c = ((i / 2) % 2 == 0) ? red : wht;
            for (int side = -1; side <= 1; side += 2) {
                float in = side * T.halfWidth, out = side * (T.halfWidth + T.curbWidth);
                Vector3 a0 = T.PointAt(i, in, 0.05f), a1 = T.PointAt(i, out, 0.09f);
                Vector3 b0 = T.PointAt(i + 1, in, 0.05f), b1 = T.PointAt(i + 1, out, 0.09f);
                curb.QuadN(a0, b0, b1, a1, A.up, { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 }, c);
                // внешний скос поребрика
                Vector3 a2 = T.PointAt(i, out, -0.05f), b2 = T.PointAt(i + 1, out, -0.05f);
                Vector3 sn = Vector3Normalize(Vector3Add(Vector3Scale(A.right, (float)side), A.up));
                curb.QuadN(a1, b1, b2, a2, sn, { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 }, ColorScale(c, 0.85f));
                // травяная обочина до ограждения
                float w0 = side * (T.halfWidth + T.curbWidth), w1 = side * (T.wallOffset + 0.5f);
                Vector3 s0 = T.PointAt(i, w0, 0.0f), s1 = T.PointAt(i, w1, 0.0f);
                Vector3 t0 = T.PointAt(i + 1, w0, 0.0f), t1 = T.PointAt(i + 1, w1, 0.0f);
                float g = Fbm(s0.x * 0.05f, s0.z * 0.05f, 3);
                Color gc = ColorLerp3(th.shoulderA, th.shoulderB, g);
                Color gc2 = ColorLerp3(th.shoulderA, th.shoulderB, Fbm(t0.x * 0.05f, t0.z * 0.05f, 3));
                Vector3 nrm = Vector3Scale(A.up, 1);
                Vector3 geo = Vector3CrossProduct(Vector3Subtract(t0, s0), Vector3Subtract(t1, s0));
                Vector2 u0 = { s0.x / 7, s0.z / 7 }, u1 = { s1.x / 7, s1.z / 7 }, u2 = { t1.x / 7, t1.z / 7 }, u3 = { t0.x / 7, t0.z / 7 };
                if (Vector3DotProduct(geo, nrm) >= 0) shoulder.Quad(s0, t0, t1, s1, A.up, B.up, B.up, A.up, u0, u3, u2, u1, gc, gc2, gc2, gc);
                else shoulder.Quad(s0, s1, t1, t0, A.up, A.up, B.up, B.up, u0, u1, u2, u3, gc, gc, gc2, gc2);
            }
        }
        Add(curb, texNoise, 0.3f, 0, 0.05f, false);
        Add(shoulder, texGrass, 0.04f, 0, 0.05f, false);
    }

    // ---------- ограждения ----------
    {
        MeshBuilder mb;
        Color red = th.wallA, wht = th.wallB, blue = th.wallC;
        for (int i = 0; i < n; i++) {
            const TrackSample& A = T.At(i);
            bool curve = fabsf(A.curv) > 0.012f;
            Color c = ((i / 3) % 2 == 0) ? (curve ? red : blue) : wht;
            for (int side = -1; side <= 1; side += 2) {
                bool gap = false;
                for (const Shortcut& sc : T.cuts) if (sc.side == side && T.InGap(sc, i)) gap = true;
                if (gap) continue;
                float in = side * T.wallOffset, out = side * (T.wallOffset + 0.8f);
                Vector3 a0 = T.PointAt(i, in, -0.4f), a1 = T.PointAt(i, in, 1.05f);
                Vector3 b0 = T.PointAt(i + 1, in, -0.4f), b1 = T.PointAt(i + 1, in, 1.05f);
                Vector3 c0 = T.PointAt(i, out, 1.05f), c1 = T.PointAt(i + 1, out, 1.05f);
                Vector3 d0 = T.PointAt(i, out, -0.4f), d1 = T.PointAt(i + 1, out, -0.4f);
                Vector3 inN = Vector3Scale(A.right, (float)-side);
                mb.QuadN(a0, b0, b1, a1, inN, { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, c);
                mb.QuadN(a1, b1, c1, c0, A.up, { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, ColorScale(c, 0.92f));
                mb.QuadN(c0, c1, d1, d0, Vector3Negate(inN), { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, ColorScale(c, 0.8f));
            }
        }
        Add(mb, texNoise, 0.45f, 0, 0.12f, true);
    }

    // ---------- старт: клетчатая линия, арка с баннером, ускорители ----------
    {
        MeshBuilder line;
        const TrackSample& S = T.At(0);
        Vector3 f = S.fwd;
        Vector3 a0 = Vector3Add(T.PointAt(0, -T.halfWidth, 0.035f), Vector3Scale(f, -1.2f));
        Vector3 a1 = Vector3Add(T.PointAt(0, T.halfWidth, 0.035f), Vector3Scale(f, -1.2f));
        Vector3 b0 = Vector3Add(a0, Vector3Scale(f, 2.4f)), b1 = Vector3Add(a1, Vector3Scale(f, 2.4f));
        line.QuadN(a0, b0, b1, a1, S.up, { 0, 0 }, { 0, 1 }, { 8, 1 }, { 8, 0 }, WHITE);
        Add(line, texChecker, 0.2f, 0, 0, false);

        MeshBuilder arch;
        Mesh cube = GenMeshCube(1, 1, 1);
        float span = T.wallOffset + 1.6f;
        Vector3 r = Vector3Normalize({ S.right.x, 0, S.right.z });
        float yaw = atan2f(f.x, f.z);
        for (int side = -1; side <= 1; side += 2) {
            Vector3 p = Vector3Add(S.pos, Vector3Scale(r, side * span));
            arch.AddMesh(cube, TRS({ p.x, p.y + 4.5f, p.z }, { 0, yaw, 0 }, { 1.4f, 10.0f, 1.4f }), Color{ 240, 240, 245, 255 });
            arch.AddMesh(cube, TRS({ p.x, p.y + 0.4f, p.z }, { 0, yaw, 0 }, { 2.0f, 0.8f, 2.0f }), Color{ 40, 40, 50, 255 });
        }
        Vector3 top = Vector3Add(S.pos, { 0, 9.2f, 0 });
        arch.AddMesh(cube, TRS(top, { 0, yaw, 0 }, { 2 * span + 1.4f, 1.8f, 1.2f }), Color{ 30, 30, 40, 255 });
        Add(arch, texNoise, 0.5f, 0, 0.15f, true);
        UnloadMesh(cube);

        MeshBuilder ban;
        float hw = span - 0.2f;
        for (int face = -1; face <= 1; face += 2) {
            Vector3 c = Vector3Add(top, Vector3Scale(f, face * 0.62f));
            Vector3 nrm = Vector3Scale(f, (float)face);
            Vector3 L0 = Vector3Add(c, Vector3Scale(r, -hw)), R0 = Vector3Add(c, Vector3Scale(r, hw));
            Vector3 up = { 0, 0.75f, 0 };
            Vector3 tl = Vector3Add(L0, up), tr = Vector3Add(R0, up), bl = Vector3Subtract(L0, up), br = Vector3Subtract(R0, up);
            // лицевая к подъезжающим (face=-1): u растёт вдоль right
            if (face < 0) ban.QuadN(tl, tr, br, bl, nrm, { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, WHITE);
            else ban.QuadN(tr, tl, bl, br, nrm, { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, WHITE);
        }
        Add(ban, texBanner, 0.1f, 0.35f, 0, false);

        MeshBuilder pad;
        for (const BoostPad& bp : T.pads) {
            const TrackSample& P = T.At(bp.sample);
            Vector3 c = T.PointAt(bp.sample, bp.lateral, 0.04f);
            Vector3 rr = Vector3Scale(P.right, 1.5f), ff = Vector3Scale(P.fwd, 2.6f);
            Vector3 p0 = Vector3Subtract(Vector3Subtract(c, rr), ff), p1 = Vector3Subtract(Vector3Add(c, rr), ff);
            Vector3 p2 = Vector3Add(Vector3Add(c, rr), ff), p3 = Vector3Add(Vector3Subtract(c, rr), ff);
            pad.QuadN(p0, p1, p2, p3, P.up, { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 }, WHITE);
        }
        Add(pad, texPad, 0.6f, 1.2f, 0, false);
        padItems.push_back((int)items.size() - 1);
    }

    // ---------- трибуна со зрителями и флаги ----------
    {
        MeshBuilder mb;
        Mesh cube = GenMeshCube(1, 1, 1);
        Mesh ball = GenMeshSphere(1, 8, 10);
        int base = n - 22;
        Color tier = { 200, 200, 210, 255 };
        for (int k = 0; k < 20; k++) {
            int i = base + k;
            const TrackSample& A = T.At(i);
            Vector3 r = Vector3Normalize({ A.right.x, 0, A.right.z });
            float yaw = atan2f(A.fwd.x, A.fwd.z);
            for (int t = 0; t < 5; t++) {
                float lat = -(T.wallOffset + 3.0f + t * 1.6f);
                Vector3 p = Vector3Add(A.pos, Vector3Scale(r, lat));
                float h = 0.6f + t * 1.1f;
                mb.AddMesh(cube, TRS({ p.x, p.y + h / 2 - 0.3f, p.z }, { 0, yaw, 0 }, { 1.7f, h + 0.6f, 2.1f }), ColorScale(tier, 0.9f + 0.03f * t));
                // зрители
                for (int q = -1; q <= 1; q += 2) {
                    if (rng.f() < 0.15f) continue;
                    Color shirt = ColorFromHSV(rng.range(0, 360), 0.75f, 0.95f);
                    Vector3 sp = Vector3Add(p, Vector3Scale(A.fwd, q * 0.5f));
                    float bob = rng.range(0, 0.15f);
                    mb.AddMesh(ball, TRS({ sp.x, sp.y + h + 0.5f + bob, sp.z }, { 0, yaw, 0 }, { 0.3f, 0.42f, 0.24f }), shirt);
                    Color skin = ColorFromHSV(rng.range(20, 35), rng.range(0.25f, 0.6f), rng.range(0.45f, 0.95f));
                    mb.AddMesh(ball, TRS({ sp.x, sp.y + h + 1.08f + bob, sp.z }, { 0, yaw, 0 }, { 0.19f, 0.21f, 0.19f }), skin);
                    if (rng.f() < 0.5f) { // поднятые руки
                        Vector3 r2 = Vector3Scale(A.fwd, 0.25f);
                        mb.AddMesh(ball, TRS(Vector3Add({ sp.x, sp.y + h + 1.2f + bob, sp.z }, r2), { 0, yaw, 0 }, { 0.07f, 0.3f, 0.07f }), shirt);
                        mb.AddMesh(ball, TRS(Vector3Subtract({ sp.x, sp.y + h + 1.2f + bob, sp.z }, r2), { 0, yaw, 0 }, { 0.07f, 0.3f, 0.07f }), shirt);
                    }
                }
            }
            // крыша
            Vector3 rp = Vector3Add(A.pos, Vector3Scale(r, -(T.wallOffset + 6.2f)));
            mb.AddMesh(cube, TRS({ rp.x, rp.y + 8.2f, rp.z }, { 0.12f, yaw, 0 }, { 9.0f, 0.25f, 2.1f }), ((k / 2) % 2) ? Color{ 230, 50, 60, 255 } : Color{ 250, 250, 250, 255 });
            if (k % 5 == 0) {
                Vector3 pp = Vector3Add(A.pos, Vector3Scale(r, -(T.wallOffset + 10.5f)));
                mb.AddMesh(cube, TRS({ pp.x, pp.y + 4.0f, pp.z }, { 0, yaw, 0 }, { 0.3f, 8.5f, 0.3f }), Color{ 90, 90, 100, 255 });
            }
        }
        // флаги вдоль прямой старта
        for (int k = 0; k < 8; k++) {
            int i = 6 + k * 5;
            const TrackSample& A = T.At(i);
            Vector3 r = Vector3Normalize({ A.right.x, 0, A.right.z });
            float yaw = atan2f(A.fwd.x, A.fwd.z);
            for (int side = -1; side <= 1; side += 2) {
                Vector3 p = Vector3Add(A.pos, Vector3Scale(r, side * (T.wallOffset + 1.6f)));
                mb.AddMesh(cube, TRS({ p.x, p.y + 3.0f, p.z }, { 0, yaw, 0 }, { 0.15f, 6.5f, 0.15f }), Color{ 220, 220, 225, 255 });
                Color fc = ColorFromHSV(fmodf(k * 47.0f + side * 90, 360), 0.85f, 1.0f);
                mb.AddMesh(cube, TRS(Vector3Add({ p.x, p.y + 5.4f, p.z }, Vector3Scale(A.fwd, 0.8f)), { 0, yaw, 0 }, { 0.05f, 1.1f, 1.6f }), fc);
            }
        }
        Add(mb, texNoise, 0.25f, 0, 0.12f, true);
        UnloadMesh(cube); UnloadMesh(ball);
    }

    BuildShortcuts();
    BuildLandmarks(high);

    // ---------- растительность и камни ----------
    {
        MeshBuilder mb;
        Mesh sph = GenMeshSphere(1, high ? 8 : 6, high ? 10 : 8);
        Mesh cyl = GenMeshCylinder(1, 1, high ? 10 : 6);
        Mesh cone = GenMeshCone(1, 1, high ? 10 : 6);
        Mesh rockS = GenMeshSphere(1, 5, 7);
        int trees = high ? th.trees : th.trees / 3, rocks = high ? th.rocks : th.rocks / 3, bushes = high ? th.bushes : th.bushes / 3;
        auto place = [&](float minLat, Vector3& out, float& h, float maxR) {
            for (int tries = 0; tries < 40; tries++) {
                float a = rng.range(0, 2 * PI), r = sqrtf(rng.f()) * maxR;
                float x = 10 + cosf(a) * r, z = 40 + sinf(a) * r * 1.05f;
                TrackProj pr = T.Project({ x, 0, z });
                if (fabsf(pr.lateral) < minLat) continue;
                if (!T.cuts.empty() && T.CutDist(x, z) < T.cuts[0].wall + 2.5f) continue;
                if (!Free(x, z, 2.0f)) continue;
                h = T.TerrainHeight(x, z);
                if (h < T.waterLevel + 0.6f) continue;
                out = { x, h, z };
                return true;
            }
            return false;
        };
        auto tree = [&](Vector3 p, float h) {
            float s = rng.range(0.8f, 1.5f);
            bool sandy = h < T.waterLevel + 3.5f;
            // тип дерева по весам темы; на песке у моря — пальмы, высоко в горах — хвойные
            float wsum = 0;
            for (int q = 0; q < 6; q++) if (q != 2) wsum += th.treeW[q];
            float pick = rng.f() * wsum;
            int type = 0;
            for (int q = 0; q < 6; q++) { if (q == 2) continue; pick -= th.treeW[q]; if (pick <= 0) { type = q; break; } }
            if (sandy && th.treeW[2] > 0) type = 2;
            else if (h > 30 && th.treeW[1] > 0) type = 1;
            else if (h > 30 && th.treeW[4] > 0) type = 4;
            Color trunk = { 120, 82, 52, 255 };
            if (type == 3) { // тополь: высокий и узкий
                float th2 = 2.0f * s;
                mb.AddMesh(cyl, TRS({ p.x, p.y - 0.3f, p.z }, { 0, 0, 0 }, { 0.26f * s, th2 + 0.3f, 0.26f * s }), Color{ 150, 140, 120, 255 });
                Color leaf = ColorFromHSV(rng.range(78, 105), rng.range(0.5f, 0.7f), rng.range(0.5f, 0.72f));
                for (int q = 0; q < 3; q++)
                    mb.AddMesh(sph, TRS({ p.x, p.y + th2 + (2.2f + q * 2.6f) * s, p.z }, { 0, rng.f() * 3, 0 }, { (1.25f - q * 0.25f) * s, 2.4f * s, (1.25f - q * 0.25f) * s }), ColorScale(leaf, 0.92f + q * 0.06f));
                return;
            }
            if (type == 4) { // арча: низкая, тёмная, кривой ствол
                float lean = rng.range(-0.35f, 0.35f);
                mb.AddMesh(cyl, TRS({ p.x, p.y - 0.3f, p.z }, { lean, 0, lean * 0.5f }, { 0.36f * s, 2.2f * s, 0.36f * s }), Color{ 110, 84, 64, 255 });
                Color leaf = ColorFromHSV(rng.range(110, 150), 0.45f, rng.range(0.3f, 0.42f));
                for (int q = 0; q < 4; q++) {
                    float a = q * 1.7f + rng.f();
                    Vector3 c = { p.x + cosf(a) * 0.9f * s + lean * 1.6f * s, p.y + (1.8f + q * 0.5f) * s, p.z + sinf(a) * 0.9f * s };
                    mb.AddMesh(sph, TRS(c, { 0, a, 0 }, { 1.3f * s, 0.8f * s, 1.1f * s }), ColorScale(leaf, 0.9f + 0.07f * q));
                }
                return;
            }
            if (type == 5) { // цветущий абрикос
                float th2 = 1.8f * s;
                mb.AddMesh(cyl, TRS({ p.x, p.y - 0.3f, p.z }, { 0, 0, 0 }, { 0.28f * s, th2 + 0.3f, 0.28f * s }), Color{ 104, 76, 56, 255 });
                bool pink = rng.f() < 0.6f;
                for (int q = 0; q < 4; q++) {
                    float ang = q * 2.1f + rng.f(), rr = q == 0 ? 0 : 1.0f * s;
                    Vector3 c = { p.x + cosf(ang) * rr, p.y + th2 + 1.0f * s + (q == 0 ? 0.6f * s : 0), p.z + sinf(ang) * rr };
                    Color bl = pink ? Color{ 250, 196, 214, 255 } : Color{ 250, 246, 240, 255 };
                    if (q == 3) bl = Color{ 120, 168, 76, 255 };
                    mb.AddMesh(sph, TRS(c, { 0, ang, 0 }, { 1.4f * s, 1.1f * s, 1.4f * s }), ColorScale(bl, 0.94f + 0.03f * q));
                }
                return;
            }
            if (type == 0) { // лиственное «пушистое» дерево
                float th = 3.0f * s;
                mb.AddMesh(cyl, TRS({ p.x, p.y - 0.3f, p.z }, { 0, 0, 0 }, { 0.32f * s, th + 0.3f, 0.32f * s }), trunk);
                Color leaf = ColorFromHSV(rng.range(85, 125), rng.range(0.55f, 0.75f), rng.range(0.55f, 0.8f));
                for (int q = 0; q < 4; q++) {
                    float ang = q * 2.1f + rng.f(), rr = q == 0 ? 0 : 1.1f * s;
                    Vector3 c = { p.x + cosf(ang) * rr, p.y + th + 1.4f * s + (q == 0 ? 0.9f * s : 0), p.z + sinf(ang) * rr };
                    float fs = (q == 0 ? 2.0f : 1.5f) * s;
                    mb.AddMesh(sph, TRS(c, { 0, ang, 0 }, { fs, fs * 0.85f, fs }), ColorScale(leaf, 0.9f + 0.1f * q));
                }
            } else if (type == 1) { // ель
                float th = 1.6f * s;
                mb.AddMesh(cyl, TRS({ p.x, p.y - 0.3f, p.z }, { 0, 0, 0 }, { 0.3f * s, th + 0.3f, 0.3f * s }), trunk);
                Color leaf = ColorFromHSV(rng.range(120, 150), 0.6f, rng.range(0.35f, 0.5f));
                for (int q = 0; q < 3; q++) {
                    float cs = (2.4f - q * 0.6f) * s;
                    mb.AddMesh(cone, TRS({ p.x, p.y + th + q * 1.7f * s, p.z }, { 0, rng.f() * 3, 0 }, { cs, 3.0f * s, cs }), ColorScale(leaf, 1.0f + q * 0.08f));
                }
            } else { // пальма
                Vector3 c = p;
                float lean = rng.range(-0.25f, 0.25f), dir = rng.range(0, 2 * PI);
                for (int q = 0; q < 6; q++) {
                    Vector3 nx = { c.x + sinf(dir) * lean * q * 0.35f * s, c.y + 1.2f * s, c.z + cosf(dir) * lean * q * 0.35f * s };
                    mb.AddMesh(cyl, TRS(c, { lean * sinf(dir + PI / 2) * 0.5f, 0, lean * cosf(dir + PI / 2) * 0.5f }, { 0.28f * s - q * 0.02f, 1.3f * s, 0.28f * s - q * 0.02f }),
                               ColorScale(Color{ 150, 112, 70, 255 }, q % 2 ? 0.9f : 1.05f));
                    c = nx;
                }
                for (int q = 0; q < 7; q++) {
                    float a = q * (2 * PI / 7) + rng.f() * 0.3f;
                    Vector3 lp = { c.x + sinf(a) * 1.5f * s, c.y - 0.2f * s, c.z + cosf(a) * 1.5f * s };
                    mb.AddMesh(sph, TRS(lp, { 0.35f, a, 0 }, { 0.45f * s, 0.12f * s, 2.0f * s }), Color{ 60, 150, 50, 255 });
                }
                mb.AddMesh(sph, TRS(c, { 0, 0, 0 }, { 0.4f * s, 0.4f * s, 0.4f * s }), Color{ 110, 80, 40, 255 });
            }
        };
        for (int k = 0; k < trees; k++) {
            Vector3 p; float h;
            if (!place(T.wallOffset + 5, p, h, 400)) continue;
            if (h > 70) continue;
            tree(p, h);
        }
        // лес вдоль трассы — чтобы по бокам всегда было на что смотреть
        int near = high ? th.nearTrees : th.nearTrees / 3;
        for (int k = 0; k < near; k++) {
            int i = (int)(rng.f() * n);
            float side = rng.f() < 0.5f ? -1.0f : 1.0f;
            float lat = side * (T.wallOffset + rng.range(6.0f, 48.0f));
            Vector3 p = T.PointAt(i, lat);
            TrackProj pr = T.Project(p);
            if (fabsf(pr.lateral) < T.wallOffset + 5) continue;
            if (i > n - 30 && side < 0) continue; // место трибуны
            if (!T.cuts.empty() && T.CutDist(p.x, p.z) < T.cuts[0].wall + 2.5f) continue;
            if (!Free(p.x, p.z, 2.0f)) continue;
            float h = T.TerrainHeight(p.x, p.z);
            if (h < T.waterLevel + 0.6f) continue;
            tree({ p.x, h, p.z }, h);
        }
        for (int k = 0; k < bushes; k++) {
            Vector3 p; float h;
            if (!place(T.wallOffset + 2.0f, p, h, 330)) continue;
            Color leaf = ColorFromHSV(rng.range(80, 130), 0.65f, rng.range(0.45f, 0.7f));
            bool flowers = rng.f() < 0.4f;
            for (int q = 0; q < 3; q++) {
                float s = rng.range(0.6f, 1.1f);
                Vector3 c = { p.x + rng.range(-0.9f, 0.9f), p.y + 0.3f * s, p.z + rng.range(-0.9f, 0.9f) };
                mb.AddMesh(sph, TRS(c, { 0, 0, 0 }, { s, s * 0.7f, s }), leaf);
                if (flowers) {
                    Color fl = ColorFromHSV(rng.f() < 0.5f ? rng.range(330, 360) : rng.range(40, 60), 0.8f, 1.0f);
                    mb.AddMesh(sph, TRS({ c.x, c.y + s * 0.6f, c.z }, { 0, 0, 0 }, { 0.18f, 0.18f, 0.18f }), fl);
                }
            }
        }
        for (int k = 0; k < rocks; k++) {
            Vector3 p; float h;
            if (!place(T.wallOffset + 3, p, h, 420)) continue;
            float s = rng.range(0.8f, 3.2f);
            AddRock(mb, rockS, { p.x, p.y + 0.2f * s, p.z }, { s * rng.range(1.0f, 1.6f), s * rng.range(0.6f, 1.0f), s }, rng.range(0, 6), ColorLerp3(th.rock, Color{ 150, 142, 132, 255 }, 0.5f));
        }
        Add(mb, texNoise, 0.12f, 0, 0.3f, true);
        UnloadMesh(sph); UnloadMesh(cyl); UnloadMesh(cone); UnloadMesh(rockS);
    }

    // связать предметы с мешами
    for (size_t k = 0; k < items.size(); k++) items[k].mesh = &meshes[k];
}

void World::Unload() {
    for (Mesh& m : meshes) UnloadMesh(m);
    meshes.clear(); items.clear();
    padItems.clear(); glowItems.clear(); keepOut.clear();
    Texture2D* t[] = { &texAsphalt, &texGrass, &texNoise, &texChecker, &texPad, &texBanner, &texBrick, &texTile };
    for (Texture2D* x : t) { UnloadTexture(*x); *x = Texture2D{}; }
}

// ---------- тайные пути: грунтовая дорога, каменные стенки, фонари, арки ----------
void World::BuildShortcuts() {
    Track& T = track;
    const TrackTheme& th = *theme;
    MeshBuilder road, walls, glow, pad;
    Mesh cube = GenMeshCube(1, 1, 1), sph = GenMeshSphere(1, 8, 10);
    for (const Shortcut& c : T.cuts) {
        int m = (int)c.pts.size();
        auto rightAt = [&](int i) {
            Vector3 d = Vector3Subtract(c.pts[std::min(i + 1, m - 1)], c.pts[std::max(i - 1, 0)]);
            d.y = 0;
            return Vector3Normalize(Vector3CrossProduct(Vector3Normalize(d), { 0, 1, 0 }));
        };
        int hint = c.a;
        std::vector<bool> inMain(m);
        for (int i = 0; i < m; i++) {
            TrackProj pr = T.Project(c.pts[i], hint);
            hint = pr.i;
            inMain[i] = fabsf(pr.lateral) < T.wallOffset + 1.0f;
        }
        for (int i = 0; i + 1 < m; i++) {
            Vector3 r0 = rightAt(i), r1 = rightAt(i + 1);
            Vector3 a = c.pts[i], b = c.pts[i + 1];
            float lift = 0.07f;
            Vector3 a0 = Vector3Add(a, Vector3Add(Vector3Scale(r0, -c.half), { 0, lift, 0 })), a1 = Vector3Add(a, Vector3Add(Vector3Scale(r0, c.half), { 0, lift, 0 }));
            Vector3 b0 = Vector3Add(b, Vector3Add(Vector3Scale(r1, -c.half), { 0, lift, 0 })), b1 = Vector3Add(b, Vector3Add(Vector3Scale(r1, c.half), { 0, lift, 0 }));
            float va = c.dist[i] / 6.0f, vb = c.dist[i + 1] / 6.0f;
            Color rc = ColorScale(th.cutRoad, 0.92f + 0.16f * Fbm(a.x * 0.1f, a.z * 0.1f, 2));
            road.QuadN(a0, b0, b1, a1, { 0, 1, 0 }, { 0, va }, { 0, vb }, { 1, vb }, { 1, va }, rc);
            // стенки из камня; там, где путь идёт по трассе, их нет
            for (int sd = -1; sd <= 1; sd += 2) {
                if (inMain[i] || inMain[i + 1]) continue;
                Vector3 p0 = Vector3Add(a, Vector3Scale(r0, sd * c.wall)), p1 = Vector3Add(b, Vector3Scale(r1, sd * c.wall));
                Vector3 mid = Vector3Scale(Vector3Add(p0, p1), 0.5f);
                float len = Vector3Distance(p0, p1) + 0.3f;
                float yaw = atan2f(p1.x - p0.x, p1.z - p0.z);
                float hgt = 1.0f + 0.25f * Hash2(i, sd + 5);
                walls.AddMesh(cube, TRS({ mid.x, mid.y + hgt / 2 - 0.3f, mid.z }, { 0, yaw, 0 }, { 0.8f, hgt + 0.6f, len }), ColorScale(th.cutWall, 0.9f + 0.2f * Hash2(i, sd)));
                // фонари
                if (i % 8 == 4 && ((i / 8) % 2 == (sd > 0))) {
                    Vector3 lp = Vector3Add(mid, Vector3Scale(sd > 0 ? r0 : Vector3Negate(r0), -0.2f));
                    walls.AddMesh(cube, TRS({ lp.x, lp.y + 1.6f, lp.z }, { 0, yaw, 0 }, { 0.16f, 2.6f, 0.16f }), Color{ 70, 60, 50, 255 });
                    glow.AddMesh(sph, TRS({ lp.x, lp.y + 3.05f, lp.z }, { 0, 0, 0 }, { 0.3f, 0.36f, 0.3f }), Color{ 255, 196, 90, 255 });
                }
            }
        }
        // приметы съезда: два столбика с бирюзовыми огоньками
        for (int e = 0; e < 2; e++) {
            int i = e == 0 ? m / 9 : m - 1 - m / 9;
            Vector3 r = rightAt(i);
            for (int sd = -1; sd <= 1; sd += 2) {
                Vector3 p = Vector3Add(c.pts[i], Vector3Scale(r, sd * (c.half + 0.6f)));
                walls.AddMesh(cube, TRS({ p.x, p.y + 1.0f, p.z }, { 0, 0, 0 }, { 0.5f, 2.6f, 0.5f }), ColorScale(th.cutWall, 0.8f));
                glow.AddMesh(sph, TRS({ p.x, p.y + 2.55f, p.z }, { 0, 0, 0 }, { 0.42f, 0.42f, 0.42f }), Color{ 90, 240, 255, 255 });
            }
        }
        // арки посреди пути — будто проезд сквозь старые руины
        for (int q = 0; q < 3; q++) {
            int i = m / 2 + (q - 1) * 9;
            Vector3 r = rightAt(i), p = c.pts[i];
            float yaw = atan2f(r.x, r.z) + PI / 2;
            for (int sd = -1; sd <= 1; sd += 2) {
                Vector3 pp = Vector3Add(p, Vector3Scale(r, sd * (c.half + 0.5f)));
                walls.AddMesh(cube, TRS({ pp.x, pp.y + 2.2f, pp.z }, { 0, yaw, 0 }, { 1.2f, 5.6f, 1.2f }), th.cutWall);
            }
            walls.AddMesh(cube, TRS({ p.x, p.y + 5.4f, p.z }, { 0, yaw, 0 }, { 2 * c.half + 2.6f, 1.0f, 1.3f }), ColorScale(th.cutWall, 0.85f));
        }
        // ускоритель посередине — награда за найденный путь
        {
            int i = m / 2;
            Vector3 r = rightAt(i), p = Vector3Add(c.pts[i], { 0, 0.09f, 0 });
            Vector3 f = Vector3Normalize(Vector3Subtract(c.pts[i + 1], c.pts[i - 1]));
            Vector3 rr = Vector3Scale(r, 1.5f), ff = Vector3Scale(f, 2.6f);
            Vector3 p0 = Vector3Subtract(Vector3Subtract(p, rr), ff), p1 = Vector3Subtract(Vector3Add(p, rr), ff);
            Vector3 p2 = Vector3Add(Vector3Add(p, rr), ff), p3 = Vector3Add(Vector3Subtract(p, rr), ff);
            pad.QuadN(p0, p1, p2, p3, { 0, 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 }, WHITE);
        }
    }
    Add(road, texNoise, 0.08f, 0, 0.02f, false);
    Add(walls, texBrick, 0.15f, 0, 0.1f, true);
    Add(glow, texNoise, 0.2f, 2.0f, 0.2f, false);
    if (!glow.pos.empty()) glowItems.push_back((int)items.size() - 1);
    Add(pad, texPad, 0.6f, 1.2f, 0, false);
    if (!pad.pos.empty()) padItems.push_back((int)items.size() - 1);
    UnloadMesh(cube); UnloadMesh(sph);
}
