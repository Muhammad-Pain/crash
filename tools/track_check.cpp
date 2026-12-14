// Проверка форм трасс: длина, крутизна поворотов, самопересечения, тайные пути
#include "../src/track.h"
#include <cstdio>
int main() {
    for (int t = 0; t < kThemeCount; t++) {
        Track T; T.Build(kThemes[t]);
        int n = (int)T.s.size();
        float maxc = 0; int mi = 0;
        for (int i = 0; i < n; i++) if (fabsf(T.s[i].curv) > maxc) { maxc = fabsf(T.s[i].curv); mi = i; }
        float minClear = 1e9; int ci = 0, cj = 0;
        for (int i = 0; i < n; i++) for (int j = i + 40; j < n; j++) {
            if (n - (j - i) < 40) continue;
            float d = Vector3Distance({ T.s[i].pos.x, 0, T.s[i].pos.z }, { T.s[j].pos.x, 0, T.s[j].pos.z });
            if (d < minClear) { minClear = d; ci = i; cj = j; }
        }
        float maxR = 0, miny = 1e9, maxy = -1e9, maxSlope = 0;
        for (int i = 0; i < n; i++) {
            Vector3 p = T.s[i].pos; float r = sqrtf((p.x - 10) * (p.x - 10) + (p.z - 40) * (p.z - 40));
            maxR = fmaxf(maxR, r); miny = fminf(miny, p.y); maxy = fmaxf(maxy, p.y);
            float sl = fabsf(T.At(i + 1).pos.y - p.y) / 2; if (sl > maxSlope) { maxSlope = sl; }
        }
        printf("%-22s len %5.0f  minR %5.1f m @%d  clear %5.1f (%d,%d)  maxR %4.0f  y %.1f..%.1f slope %.2f  water %.0f  cuts %d\n",
               kThemes[t].banner, T.length, 1 / maxc, mi, minClear, ci, cj, maxR, miny, maxy, maxSlope, T.waterLevel, (int)T.cuts.size());
        for (auto& c : T.cuts) printf("     cut side %d a %d b %d len %.0f arc %.0f gaps %d-%d %d-%d\n", c.side, c.a, c.b, c.length, c.arc, c.gapA0, c.gapA1, c.gapB0, c.gapB1);
    }
}
