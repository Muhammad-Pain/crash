// Турбо Карт — окружение: рельеф, дорога, ограждения, деревья, арка старта, трибуна
#pragma once
#include "common.h"
#include "track.h"
#include "render.h"

struct World {
    Track track;
    Texture2D texAsphalt{}, texGrass{}, texNoise{}, texChecker{}, texPad{}, texBanner{};
    std::vector<Mesh> meshes;
    std::vector<DrawItem> items;   // статичные объекты
    std::vector<int> padItems;     // индексы ускорителей (для пульсации)

    void Build(Font font, bool high);
    void Unload();
private:
    void BuildTextures(Font font);
    void Add(MeshBuilder& b, Texture2D tex, float spec, float emissive, float rim, bool shadow);
};
