// Турбо Карт — рендер: тени, HDR-сцена, небо, вода, пост-обработка
#pragma once
#include "common.h"
#include <functional>

struct DrawItem {
    const Mesh* mesh;
    Matrix xf;
    Color col;
    Texture2D tex;
    float spec;      // сила блика
    float emissive;  // самосвечение
    float rim;       // подсветка контура
    bool shadow;     // отбрасывает тень
};

struct Renderer {
    int w = 1280, h = 720;
    bool high = true;          // высокое качество (тени, свечение, туман, сглаживание)
    int shadowRes = 2048;
    float shadowSize = 150.0f; // размер области теней, м

    Shader lit{}, depth{}, sky{}, water{}, particle{}, bright{}, blur{}, composite{}, fxaa{};
    Material litMat{}, depthMat{}, skyMat{}, waterMat{};
    RenderTexture2D shadowRT{}, sceneRT{}, bloom[4]{}, ldrRT{}, outRT{};
    Mesh skyMesh{}, waterMesh{};
    Texture2D white{};

    Vector3 sunDir{}, sunColor{}, skyColor{}, groundColor{}, fogColor{}, zenith{}, horizon{};
    float fogDensity = 0.0015f;
    Matrix lightVP{};
    float waterLevel = -6.0f;

    // кэш uniform-переменных
    int litSpec = -1, litEmissive = -1, litRim = -1;

    void Init(int width, int height, float waterY);
    void Unload();
    void SetQuality(bool hi);

    // полный кадр в outRT (без HUD)
    void RenderFrame(const std::vector<DrawItem>& items, Camera3D cam, Vector3 shadowFocus, float time,
                     float boost, const std::function<void()>& drawParticles);

    // вывести outRT на экран
    void Present();
private:
    void ShadowPass(const std::vector<DrawItem>& items, Vector3 focus);
    void SetSceneUniforms(Camera3D cam, float time);
};
