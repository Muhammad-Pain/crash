#include "particles.h"

void Particles::Init() {
    int S = 64;
    Color* px = (Color*)MemAlloc(S * S * sizeof(Color));
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S; x++) {
            float dx = (x + 0.5f) / S * 2 - 1, dy = (y + 0.5f) / S * 2 - 1;
            float d = sqrtf(dx * dx + dy * dy);
            float a = Clamp(1 - d, 0, 1);
            a = a * a * (3 - 2 * a);
            px[y * S + x] = Color{ 255, 255, 255, (unsigned char)(a * 255) };
        }
    Image img = { px, S, S, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
    soft = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(soft, TEXTURE_FILTER_BILINEAR);
    list.reserve(maxCount);
}

void Particles::Unload() { UnloadTexture(soft); }

void Particles::Emit(Vector3 p, Vector3 v, float life, float s0, float s1, Color c0, Color c1, float drag, float grav, bool add) {
    if ((int)list.size() >= maxCount) return;
    list.push_back({ p, v, life, life, s0, s1, c0, c1, drag, grav, add });
}

void Particles::Update(float dt) {
    for (size_t i = 0; i < list.size();) {
        Particle& q = list[i];
        q.life -= dt;
        if (q.life <= 0) { list[i] = list.back(); list.pop_back(); continue; }
        q.v = Vector3Scale(q.v, expf(-q.drag * dt));
        q.v.y -= q.grav * dt;
        q.p = Vector3Add(q.p, Vector3Scale(q.v, dt));
        i++;
    }
}

void Particles::Draw(Camera3D cam, Shader shader) {
    int loc = GetShaderLocation(shader, "intensity");
    rlDisableDepthMask();
    BeginShaderMode(shader);
    for (int pass = 0; pass < 2; pass++) {
        bool add = pass == 1;
        float inten = add ? 4.0f : 1.0f;
        rlDrawRenderBatchActive();
        SetShaderValue(shader, loc, &inten, SHADER_UNIFORM_FLOAT);
        BeginBlendMode(add ? BLEND_ADDITIVE : BLEND_ALPHA);
        for (const Particle& q : list) {
            if (q.additive != add) continue;
            float t = 1 - q.life / q.maxLife;
            Color c = ColorLerp3(q.c0, q.c1, t);
            c.a = (unsigned char)(c.a * Clamp(q.life / q.maxLife * 3.0f, 0, 1));
            float s = Lerp(q.size0, q.size1, t);
            DrawBillboard(cam, soft, q.p, s, c);
        }
        rlDrawRenderBatchActive();
        EndBlendMode();
    }
    EndShaderMode();
    rlEnableDepthMask();
}
