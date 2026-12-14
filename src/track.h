// Турбо Карт — трасса: сплайн, профиль дороги, тайные короткие пути, окружение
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

// Тайный короткий путь: узкая дорога, срезающая поворот. Боты по нему не ездят.
struct Shortcut {
    int side = 1;                 // с какой стороны трассы (+1 справа, -1 слева)
    int a = 0, b = 0;             // съезд и возврат: номера точек трассы
    int gapA0 = 0, gapA1 = 0, gapB0 = 0, gapB1 = 0;  // проёмы в ограждении трассы
    std::vector<Vector3> pts;     // осевая линия с шагом ~2 м
    std::vector<float> dist;      // расстояние от начала
    float length = 0;
    float half = 4.0f;            // половина ширины дороги
    float wall = 5.2f;            // ограждение от оси
    float arc = 0;                // длина той части трассы, которую он срезает
};

struct CutProj {
    int i; float t;               // сегмент и доля в нём
    float u;                      // 0..1 вдоль пути
    float lateral;
    Vector3 center, fwd, right;
};

// Внешний вид и форма трассы
struct Harm { float k, amp, phase; };
struct TrackTheme {
    const char* name;      // название в меню
    const char* banner;    // надпись на арке старта
    const char* about;     // одна строка о месте
    int shape;             // -1 — своя форма (остров), иначе форма из гармоник
    float R0, aspect, rot;
    Harm h[4];
    float height, hk, hPhase, hBase;
    // рельеф
    float hillAmp, mountAmp, waterLevel, snowLine, lakeDepth;
    // цвета земли
    Color grassA, grassB, grassC, sand, rock, cliff, shoulderA, shoulderB;
    Color curbA, curbB, wallA, wallB, wallC;
    Color cutRoad, cutWall;
    // растительность: доли типов деревьев (лиственное, ель, пальма, тополь, арча, цветущее)
    float treeW[6];
    int trees, nearTrees, bushes, rocks;
    // свет и небо
    Vector3 sunDir; Color sun; float sunI;
    Color zenith, horizon; float fog;
    int landmark;          // что строить у трассы
};

enum Landmark { LM_ISLAND = 0, LM_HISSAR, LM_SARAZM, LM_HULBUK, LM_ISKANDERKUL, LM_PAMIR };
extern const TrackTheme kThemes[];
extern const int kThemeCount;

struct Track {
    std::vector<TrackSample> s;
    float length = 0;
    float halfWidth = 8.0f;    // половина ширины асфальта
    float curbWidth = 1.4f;    // поребрик
    float wallOffset = 13.0f;  // расстояние от центра до ограждения
    float waterLevel = -6.0f;
    int insideSign = 1;        // с какой стороны лежит середина петли
    const TrackTheme* theme = nullptr;
    std::vector<BoostPad> pads;
    std::vector<Shortcut> cuts;

    void Build(const TrackTheme& th);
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
    float Hills(float x, float z) const;
    // короткие пути
    CutProj ProjectCut(int c, Vector3 p) const;
    float CutDist(float x, float z, float* height = nullptr) const;   // до ближайшего короткого пути (по горизонтали)
    bool InGap(const Shortcut& c, int i) const;                       // точка трассы i — в проёме ограждения
    // сколько точек от a вперёд до b по кругу
    int Ahead(int a, int b) const { int n = (int)s.size(); return ((b - a) % n + n) % n; }
private:
    void FindShortcuts();
    bool MakeShortcut(int a, int b, int side, Shortcut& out) const;
};
