// Турбо Карт — окружение: рельеф, дорога, ограждения, деревья, арка старта, трибуна, достопримечательности
#pragma once
#include "common.h"
#include "track.h"
#include "render.h"

struct World {
    Track track;
    int themeId = -1;
    const TrackTheme* theme = nullptr;
    Texture2D texAsphalt{}, texGrass{}, texNoise{}, texChecker{}, texPad{}, texBanner{}, texBrick{}, texTile{};
    std::vector<Mesh> meshes;
    std::vector<DrawItem> items;   // статичные объекты
    std::vector<int> padItems;     // индексы ускорителей (для пульсации)
    std::vector<int> glowItems;    // фонари тайных путей и водопад (мерцают)
    std::vector<Vector3> keepOut;  // x, z, радиус: здесь не сажать деревья
    std::vector<Vector3> sights;   // достопримечательности (для снимков с высоты)

    void Build(Font font, int themeId, bool high);
    void Unload();
    void Add(MeshBuilder& b, Texture2D tex, float spec, float emissive, float rim, bool shadow);
    bool Free(float x, float z, float r) const;   // место не занято постройками
private:
    void BuildTextures(Font font);
    void BuildShortcuts();
    void BuildLandmarks(bool high);
};
