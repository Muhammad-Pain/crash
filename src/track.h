// Турбо Карт — трасса: сплайн, профиль дороги, окружение
#pragma once
#include "common.h"

struct TrackSample {
    Vector3 pos;    // центр дороги
    Vector3 fwd;    // направление движения
    Vector3 right;  // вправо (с учётом виража)
    Vector3 up;     // нормаль дороги
    float dist;     // расстояние от старта
    float curv;     // кривизна (рад/м, со знаком)
};

struct TrackProj {
    int i;          // ближайший сегмент
    float t;        // доля внутри сегмента
    float lateral;  // смещение от центра (+ вправо)
    float along;    // расстояние от старта
    Vector3 center, fwd, right, up;
};

struct BoostPad { int sample; float lateral; };

struct Track {
    std::vector<TrackSample> s;
    float length = 0;
    float halfWidth = 8.0f;    // половина ширины асфальта
    float curbWidth = 1.4f;    // поребрик
    float wallOffset = 13.0f;  // расстояние от центра до ограждения
    float waterLevel = -6.0f;
    std::vector<BoostPad> pads;

    void Build();
    TrackProj Project(Vector3 p, int hint = -1) const;
    const TrackSample& At(int i) const { int n = (int)s.size(); return s[((i % n) + n) % n]; }
    // высота поверхности дороги (и её продолжения до ограждения)
    float RoadHeight(const TrackProj& pr, float lateral) const { return pr.center.y + lateral * pr.right.y; }
    Vector3 PointAt(int i, float lateral, float lift = 0) const {
        const TrackSample& q = At(i);
        return Vector3Add(Vector3Add(q.pos, Vector3Scale(q.right, lateral)), Vector3Scale(q.up, lift));
    }
    // рельеф вокруг трассы
    float TerrainHeight(float x, float z) const;
};
