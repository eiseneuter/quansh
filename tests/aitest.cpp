// Rechnet die von tests/ai_diff.py geschriebenen Stellungen mit der C++-KI nach und vergleicht.
// Aufruf: aitest <stellungen.txt>      Rueckgabewert 0 = alles identisch.
#include "../src/core.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using namespace quansh;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Aufruf: aitest <datei>\n");
        return 2;
    }
    std::ifstream in(argv[1]);
    if (!in) {
        std::fprintf(stderr, "Kann %s nicht lesen\n", argv[1]);
        return 2;
    }
    const Grid& g = grid();
    std::string line;
    Core c;
    bool placement = false;
    int total = 0, bad = 0, nPlace = 0, nMove = 0;
    double seconds = 0;
    int preFailed[4];

    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tag;
        ss >> tag;
        if (tag == "G") {
            for (int i = 0; i < NODE_COUNT; i++) {
                int q, r, x, y;
                ss >> q >> r >> x >> y;
                if (q != g.q[i] || r != g.r[i] || x != g.x[i] || y != g.y[i]) {
                    std::printf("GEOMETRIE weicht ab bei Knoten %d: py (%d,%d)@(%d,%d)  c++ (%d,%d)@(%d,%d)\n", i, q, r, x,
                                y, g.q[i], g.r[i], g.x[i], g.y[i]);
                    bad++;
                }
            }
        } else if (tag == "S") {
            c = Core();
            int pl, two, na;
            ss >> pl >> c.turn >> two >> na;
            placement = pl != 0;
            c.twoPlayerStart = two != 0;
            c.active.clear();
            for (int i = 0; i < na; i++) {
                int a;
                ss >> a;
                c.active.push(a);
            }
            int v;
            for (int i = 0; i < 4; i++) ss >> c.ringsRemoved[i];
            for (int i = 0; i < 4; i++) ss >> c.ringsToPlace[i];
            for (int i = 0; i < 4; i++) ss >> v, c.behavior[i] = (uint8_t)v;
            for (int i = 0; i < 4; i++) ss >> v, c.tactic[i] = (uint8_t)v;
            for (int i = 0; i < 4; i++) ss >> c.edgeTarget[i];
            for (int i = 0; i < 4; i++) ss >> v, c.edgeFailed[i] = v != 0, preFailed[i] = v;
            for (int i = 0; i < 4; i++) ss >> c.edgeBuilder[i];
            for (int i = 0; i < 4; i++) ss >> v, c.hasEdgeDir[i] = v != 0;
            for (int i = 0; i < 4; i++) ss >> c.edgeDq[i];
            for (int i = 0; i < 4; i++) ss >> c.edgeDr[i];
        } else if (tag == "B") {
            for (int i = 0; i < NODE_COUNT; i++) {
                int rg, dk;
                ss >> rg >> dk;
                c.ring[i] = (int8_t)rg;
                c.disk[i] = (int8_t)dk;
            }
        } else if (tag == "E") {
            int eRing, eTarget, eFailed[4], eBuilder[4], eHas[4], eDq[4], eDr[4], eRemoval;
            double eScore, eMalus, eTotal;
            ss >> eRing >> eTarget >> eScore >> eMalus >> eTotal;
            for (int& v : eFailed) ss >> v;
            for (int& v : eBuilder) ss >> v;
            for (int& v : eHas) ss >> v;
            for (int& v : eDq) ss >> v;
            for (int& v : eDr) ss >> v;
            ss >> eRemoval;

            Core before = c;
            Rng rng(1);
            rng.fixed = true;
            const int p = c.turn;
            c.dbgScore[p] = c.dbgMalus[p] = c.dbgTotal[p] = 0;
            auto t0 = std::chrono::steady_clock::now();
            AiMove mv = c.aiMove(placement, rng);
            seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            int removal = c.aiRingRemoval(p);
            total++;
            (placement ? nPlace : nMove)++;

            bool ok = mv.ring == eRing && mv.target == eTarget;
            ok = ok && std::fabs(c.dbgScore[p] - eScore) < 1e-6 && std::fabs(c.dbgMalus[p] - eMalus) < 1e-6 &&
                 std::fabs(c.dbgTotal[p] - eTotal) < 1e-6;
            for (int i = 0; i < 4; i++) {
                ok = ok && (int)c.edgeFailed[i] == eFailed[i] && c.edgeBuilder[i] == eBuilder[i] &&
                     (int)c.hasEdgeDir[i] == eHas[i];
                if (eHas[i]) ok = ok && c.edgeDq[i] == eDq[i] && c.edgeDr[i] == eDr[i];
            }
            ok = ok && removal == eRemoval;
            for (int i = 0; i < NODE_COUNT; i++)
                ok = ok && c.ring[i] == before.ring[i] && c.disk[i] == before.disk[i];
            if (!ok) {
                bad++;
                if (bad <= 15)
                    std::printf("ABWEICHUNG #%d (%s, Spieler %d, Taktik %d): py %d->%d s=%.1f m=%.1f t=%.1f rem=%d | "
                                "c++ %d->%d s=%.1f m=%.1f t=%.1f rem=%d\n",
                                total, placement ? "Setzen" : "Ziehen", p, c.tactic[p], eRing, eTarget, eScore, eMalus,
                                eTotal, eRemoval, mv.ring, mv.target, c.dbgScore[p], c.dbgMalus[p], c.dbgTotal[p],
                                removal);
            }
        }
    }
    std::printf("%d Stellungen geprueft (%d Setzen, %d Ziehen), %d Abweichungen, C++-Rechenzeit gesamt %.3f s "
                "(%.3f ms/Stellung)\n",
                total, nPlace, nMove, bad, seconds, total ? seconds * 1000.0 / total : 0.0);
    return bad == 0 ? 0 : 1;
}
