// Турбо Карт — частицы: искры дрифта, пламя ускорения, дым, пыль
#pragma once
#include "common.h"

struct Particle {
    Vector3 p, v;
    float life, maxLife;
    float size0, size1;
    Color c0, c1;
    float drag, grav;
    bool additive;
};

struct Particles {
    std::vector<Particle> list;
    Texture2D soft{};
    Rng rng{ 99 };
    int maxCount = 3000;

    void Init();
    void Unload();
    void Emit(Vector3 p, Vector3 v, float life, float s0, float s1, Color c0, Color c1, float drag, float grav, bool add);
    void Update(float dt);
    void Draw(Camera3D cam, Shader shader);
};
