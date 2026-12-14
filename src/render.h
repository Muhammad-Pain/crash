// Турбо Карт — рендер: тени, HDR-сцена, небо, вода, пост-обработка
#pragma once
#include "common.h"
#include <functional>

struct DrawItem {
    const Mesh* mesh;
    Matrix xf;
    Color col;
    Texture2D tex;
    float spec;      // сила блика (и гладкость поверхности)
    float emissive;  // самосвечение
    float rim;       // подсветка контура
    bool shadow;     // отбрасывает тень
};

// Уровни графики
enum GfxQuality { GFX_LOW = 0, GFX_MEDIUM = 1, GFX_HIGH = 2 };

struct Renderer {
    int w = 1280, h = 720;     // выходная картинка (разрешение экрана, в ней же рисуется интерфейс)
    int rw = 1280, rh = 720;   // разрешение 3D-сцены (может быть меньше экрана)
    int quality = GFX_HIGH;
    float scale = 1.0f;        // доля разрешения экрана для 3D-сцены
    bool high = true;          // quality > LOW
    bool hdr = true;           // сцена в текстуре с плавающей точкой
    float hdrScale = 1.0f;     // запасной режим без HDR-текстур: яркость сжимается
    int shadowRes = 0;
    float shadowSize = 150.0f; // размер области теней, м

    Shader lit{}, depth{}, sky{}, water{}, particle{}, bright{}, blur{}, shafts{}, ssao{}, composite{}, fxaa{};
    Material litMat{}, depthMat{}, skyMat{}, waterMat{};
    RenderTexture2D shadowRT{}, sceneRT{}, bloom[4]{}, aoRT[2]{}, ldrRT{}, outRT{};
    Mesh skyMesh{}, waterMesh{};
    Texture2D white{};

    Vector3 sunDir{}, sunColor{}, skyColor{}, groundColor{}, fogColor{}, zenith{}, horizon{};
    float fogDensity = 0.0015f;
    Matrix lightVP{};
    float waterLevel = -6.0f;

    int litSpec = -1, litEmissive = -1, litRim = -1;

    void Init(int outWidth, int outHeight, float waterY);
    void Unload();
    // уровень графики и доля разрешения; текстуры пересоздаются, только если что-то изменилось
    void Configure(int q, float renderScale);
    void SetQuality(bool hi) { Configure(hi ? GFX_HIGH : GFX_LOW, hi ? 1.0f : scale); }
    // свет и небо трассы (цвета в sRGB)
    void SetEnvironment(Vector3 sunDirection, Color sun, float sunIntensity, Color zenithC, Color horizonC, float fog);

    void RenderFrame(const std::vector<DrawItem>& items, Camera3D cam, Vector3 shadowFocus, float time,
                     float boost, const std::function<void()>& drawParticles);
    void Present();
private:
    bool targetsReady = false;
    void CreateSceneTargets();
    void FreeSceneTargets();
    void ShadowPass(const std::vector<DrawItem>& items, Vector3 focus);
    void SetSceneUniforms(Camera3D cam, float time);
};
