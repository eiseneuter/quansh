#include "core.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace quansh {

const int DIRS6[6][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, -1}, {-1, 1}};
const int DIRS3[3][2] = {{1, 0}, {0, 1}, {1, -1}};

static int sgn(int v) { return v > 0 ? 1 : (v < 0 ? -1 : 0); }

static Grid buildGrid() {
    Grid g;
    for (auto& row : g.idx)
        for (int& v : row) v = -1;
    const int cx = WIDTH / 2 + 100, cy = HEIGHT / 2;
    int n = 0;
    for (int q = -GRID_RADIUS; q <= GRID_RADIUS; q++) {
        for (int r = -GRID_RADIUS; r <= GRID_RADIUS; r++) {
            if (std::abs(q + r) > GRID_RADIUS) continue;
            if (std::abs(q) == GRID_RADIUS && std::abs(r) == GRID_RADIUS) continue;
            if (std::abs(q) == GRID_RADIUS && std::abs(q + r) == GRID_RADIUS) continue;
            if (std::abs(r) == GRID_RADIUS && std::abs(q + r) == GRID_RADIUS) continue;
            if (n >= NODE_COUNT) {
                std::fprintf(stderr, "Grid: zu viele Knoten\n");
                std::abort();
            }
            // volatile: exakt dieselben double-Zwischenschritte wie in Python (kein FMA-Zusammenziehen)
            volatile double s3 = std::sqrt(3.0);
            volatile double a = s3 / 2 * q;
            volatile double b = s3 * r;
            volatile double sum = a + b;
            volatile double yy = cy + GRID_SCALE * sum;
            double xx = cx + GRID_SCALE * (1.5 * q);
            g.q[n] = q;
            g.r[n] = r;
            g.x[n] = (int)xx;
            g.y[n] = (int)yy;
            g.edge[n] = std::abs(q) == GRID_RADIUS || std::abs(r) == GRID_RADIUS || std::abs(q + r) == GRID_RADIUS;
            g.idx[q + GRID_RADIUS][r + GRID_RADIUS] = n;
            n++;
        }
    }
    if (n != NODE_COUNT) {
        std::fprintf(stderr, "Grid: %d Knoten statt %d\n", n, NODE_COUNT);
        std::abort();
    }
    for (int i = 0; i < NODE_COUNT; i++) {
        for (int d = 0; d < 6; d++) g.nb[i][d] = g.at(g.q[i] + DIRS6[d][0], g.r[i] + DIRS6[d][1]);
        for (int d = 0; d < 3; d++) g.nb3[i][d] = g.at(g.q[i] + DIRS3[d][0], g.r[i] + DIRS3[d][1]);
        for (int j = 0; j < NODE_COUNT; j++)
            g.dist[i][j] = std::hypot((double)(g.x[i] - g.x[j]), (double)(g.y[i] - g.y[j]));
    }
    for (int i = 0; i < NODE_COUNT; i++) {
        for (int d = 0; d < 3; d++) {
            std::array<uint8_t, 5> w;
            bool ok = true;
            int edges = 0;
            for (int k = 0; k < 5; k++) {
                int c = g.at(g.q[i] + DIRS3[d][0] * k, g.r[i] + DIRS3[d][1] * k);
                if (c < 0) {
                    ok = false;
                    break;
                }
                w[k] = (uint8_t)c;
                if (g.edge[c]) edges++;
            }
            if (!ok) continue;
            g.windows.push_back(w);
            g.windowEdgeNodes.push_back((uint8_t)edges);
        }
    }
    if (g.windows.size() > 255) {
        std::fprintf(stderr, "Grid: zu viele Fenster\n");
        std::abort();
    }
    return g;
}

const Grid& grid() {
    static const Grid g = buildGrid();
    return g;
}

void Core::clearBoard() {
    for (int i = 0; i < NODE_COUNT; i++) {
        ring[i] = NONE;
        disk[i] = NONE;
    }
}

int Core::placementCount() const {
    int c = 0;
    for (int v : placement)
        if (v != 0) c++;
    return c;
}

// ---------------------------------------------------------------------------------------------
// Regeln
// ---------------------------------------------------------------------------------------------
void Core::validMoves(int start, MoveList& out) const {
    const Grid& g = grid();
    out.clear();
    for (int d = 0; d < 6; d++) {
        int node = g.nb[start][d];
        int st = 0; // 0 EMPTY_BEFORE, 1 JUMPING, 2 EMPTY_AFTER
        while (node >= 0) {
            if (ring[node] != NONE) break;
            if (st == 0) {
                if (disk[node] == NONE)
                    out.push(node);
                else
                    st = 1;
            } else if (st == 1) {
                if (disk[node] == NONE) {
                    out.push(node);
                    st = 2;
                }
            } else {
                if (disk[node] == NONE)
                    out.push(node);
                else
                    break;
            }
            node = g.nb[node][d];
        }
    }
}

bool Core::hasAnyMove(int p) const {
    MoveList ml;
    for (int i = 0; i < NODE_COUNT; i++) {
        if (ring[i] != p) continue;
        validMoves(i, ml);
        if (!ml.empty()) return true;
    }
    return false;
}

std::vector<Line> Core::checkLines(int length) const {
    const Grid& g = grid();
    std::vector<Line> found;
    for (int i = 0; i < NODE_COUNT; i++) {
        if (disk[i] == NONE || disk[i] == WHITE) continue;
        for (int d = 0; d < 3; d++) {
            Line line;
            line.push(i);
            int c = g.nb3[i][d];
            while (c >= 0 && disk[c] == disk[i]) {
                line.push(c);
                c = g.nb3[c][d];
            }
            if (line.size() >= length) found.push_back(line);
        }
    }
    return found;
}

// Zaehlt die Eintraege, die check_lines(5) je Besitzer liefern wuerde (ohne Listen aufzubauen).
static void realLineCounts(const Core& c, int counts[4]) {
    const Grid& g = grid();
    counts[0] = counts[1] = counts[2] = counts[3] = 0;
    for (int i = 0; i < NODE_COUNT; i++) {
        int8_t dk = c.disk[i];
        if (dk == NONE || dk == WHITE) continue;
        for (int d = 0; d < 3; d++) {
            int len = 1;
            int n = g.nb3[i][d];
            while (n >= 0 && c.disk[n] == dk) {
                len++;
                n = g.nb3[n][d];
            }
            if (len >= 5) counts[dk]++;
        }
    }
}

void Core::flipsBetween(int start, int end, MoveList& out) const {
    const Grid& g = grid();
    out.clear();
    int dq = sgn(g.q[end] - g.q[start]), dr = sgn(g.r[end] - g.r[start]);
    if (dq == 0 && dr == 0) return;
    int cq = g.q[start] + dq, cr = g.r[start] + dr;
    for (int guard = 0; guard < 2 * GRID_RADIUS + 2; guard++) {
        if (cq == g.q[end] && cr == g.r[end]) break;
        int n = g.at(cq, cr);
        if (n >= 0 && disk[n] != NONE) out.push(n);
        cq += dq;
        cr += dr;
    }
}

void Core::clearWhiteFromPending(int node) {
    for (auto& pl : pendingWhite) {
        auto it = std::find(pl.begin(), pl.end(), node);
        if (it != pl.end()) pl.erase(it);
    }
}

void Core::validFaces(SmallVec<6>& out) const {
    out.clear();
    for (int f = 0; f < 4; f++)
        if (active.contains(f)) out.push(f);
    out.push(FACE_A);
    out.push(FACE_G);
}

void Core::removePlayer(int p) {
    if (placement[p] == 0) placement[p] = placementCount() + 1;
    for (int i = 0; i < NODE_COUNT; i++) {
        if (ring[i] == p) ring[i] = NONE;
        if (disk[i] == p) disk[i] = NONE;
    }
    int idx = active.indexOf(p);
    if (idx >= 0) {
        active.removeAt(idx);
        if (active.size() <= 1) {
            if (active.size() == 1) {
                placement[active[0]] = placementCount() + 1;
                active.clear();
            }
            state = State::GAME_OVER;
        } else if (turn == p) {
            int len = active.size();
            turn = active[((idx - 1) % len + len) % len];
        }
    }
}

// ---------------------------------------------------------------------------------------------
// KI - Bewertung
// ---------------------------------------------------------------------------------------------
void Core::formations(int p, Forms& f) const {
    const Grid& g = grid();
    f.nLines = f.nRows = 0;
    const int nw = (int)g.windows.size();
    for (int w = 0; w < nw; w++) {
        const auto& seq = g.windows[w];
        int own = 0, opp = 0;
        bool ownRing = false;
        for (int k = 0; k < 5; k++) {
            int n = seq[k];
            if (disk[n] == p)
                own++;
            else if (ring[n] == p)
                ownRing = true;
            else if (disk[n] == NONE && ring[n] == NONE) {
                // frei
            } else
                opp++;
        }
        if (opp == 0) {
            if (own == 5)
                f.lines[f.nLines++] = (uint8_t)w;
            else if (own + (ownRing ? 1 : 0) >= 2)
                f.rows[f.nRows++] = Row{(uint8_t)w, (int8_t)own, ownRing};
        }
    }
}

static void evaluateWithForms(const Core& c, int p, const Forms& forms, double& score, double& malus) {
    const Grid& g = grid();
    score = 0;
    malus = 0;

    // Absolute Prioritaet: echte Fuenferreihen
    int lineCounts[4];
    realLineCounts(c, lineCounts);
    if (lineCounts[p] > 0) score += 100000.0 * lineCounts[p];

    const bool offensiv = c.behavior[p] == OFFENSIV;

    for (int i = 0; i < forms.nRows; i++) {
        const Row& row = forms.rows[i];
        const auto& seq = g.windows[row.win];
        int cnt = row.count;
        int bonus = row.ring ? 2000 : 0;
        if (cnt == 4)
            score += offensiv ? (15000 + bonus) : (10000 + bonus);
        else if (cnt == 3)
            score += 4000 + bonus;
        else if (cnt == 2)
            score += 500 + bonus;

        // Freunde sollen das andere Ende einer wachsenden Reihe nicht blockieren
        if (row.ring) {
            int ends[2] = {seq[0], seq[4]};
            for (int e = 0; e < 2; e++) {
                if (c.ring[ends[e]] == p) {
                    int other = ends[1 - e];
                    if (c.ring[other] == p) malus += 5000;
                }
            }
        }
        // Malus fuer Reihen, die nur auf Randknoten liegen
        if (g.windowEdgeNodes[row.win] == 5) malus += 20000;
    }

    // Bedrohungen ("Todesangst")
    Forms oppForms;
    for (int opp : c.active) {
        if (opp == p) continue;
        if (lineCounts[opp] > 0) malus += 150000;
        c.formations(opp, oppForms);
        bool urgent = c.ringsRemoved[opp] >= 2;
        bool winning = c.ringsRemoved[p] >= 2;
        for (int i = 0; i < oppForms.nRows; i++) {
            if (oppForms.rows[i].count >= 4) {
                if (urgent)
                    malus += winning ? 20000 : 80000;
                else
                    malus += offensiv ? 500 : 2000;
            }
        }
    }

    // Zusammenarbeit der eigenen Ringe / Anti-Klumpen
    SmallVec<8> myRings;
    SmallVec<NODE_COUNT> myDisks;
    for (int i = 0; i < NODE_COUNT; i++) {
        if (c.ring[i] == p && myRings.size() < 8) myRings.push(i);
        if (c.disk[i] == p) myDisks.push(i);
    }

    // Dreiecks-Klumpen. Die Bedingung "Abstand < 1.5 * GRID_SCALE" stammt unveraendert aus dem
    // Original; da benachbarte Knoten ~104 px auseinander liegen, greift sie dort praktisch nie.
    std::vector<std::array<int, 3>> tris;
    for (int d1 : myDisks) {
        SmallVec<6> nbs;
        for (int d = 0; d < 6; d++) {
            int nn = g.nb[d1][d];
            if (nn >= 0 && c.disk[nn] == p) nbs.push(nn);
        }
        for (int d2 : nbs) {
            for (int d3 : nbs) {
                if (d2 == d3) continue;
                if (g.dist[d2][d3] < GRID_SCALE * 1.5) {
                    std::array<int, 3> tri = {d1, d2, d3};
                    std::sort(tri.begin(), tri.end());
                    if (std::find(tris.begin(), tris.end(), tri) == tris.end()) {
                        malus += 4000;
                        tris.push_back(tri);
                    }
                }
            }
        }
    }

    if (myRings.size() > 1) {
        for (int r : myRings) {
            double minD = 1e18;
            for (int f : myRings)
                if (f != r) minD = std::min(minD, g.dist[r][f]);
            if (minD > GRID_SCALE * 4)
                malus += 200;
            else if (minD < GRID_SCALE * 1.5)
                malus += 100;
        }
    }
}

void Core::evaluateState(int p, double& score, double& malus) const {
    Forms f;
    formations(p, f);
    evaluateWithForms(*this, p, f, score, malus);
}

// Farbe, die ein uebersprungener EIGENER Stein in der Vorausschau annimmt
static int8_t ownFlipColor(const Core& c, int p) {
    if (c.twoPlayerStart) {
        for (int op : c.active)
            if (op != p) return (int8_t)op;
        return WHITE;
    }
    return WHITE;
}

int Core::opponentMaxResponse(int p, int target, std::vector<uint8_t>* guaranteedLines) {
    int best = 0;
    Forms f;
    MoveList moves, flips;
    for (int opp : active) {
        if (opp == p) continue;

        // 1. Haben wir dem Gegner direkt eine Reihe geschenkt?
        formations(opp, f);
        if (f.nLines > 0) {
            best = std::max(best, 150000);
            if (guaranteedLines) guaranteedLines->insert(guaranteedLines->end(), f.lines, f.lines + f.nLines);
            continue;
        }

        // 2. Kann der Gegner im naechsten Zug gewinnen?
        for (int oring = 0; oring < NODE_COUNT; oring++) {
            if (ring[oring] != opp) continue;
            validMoves(oring, moves);
            for (int omove : moves) {
                flipsBetween(oring, omove, flips);
                int8_t origFlip[64];
                for (int i = 0; i < flips.size(); i++) origFlip[i] = disk[flips[i]];
                int8_t origRingDisk = disk[oring], origMoveDisk = disk[omove];

                int8_t ownTo = ownFlipColor(*this, opp);
                for (int n : flips) disk[n] = (disk[n] == opp) ? ownTo : (int8_t)opp;
                ring[omove] = (int8_t)opp;
                ring[oring] = NONE;
                disk[oring] = (int8_t)opp;

                formations(opp, f);
                if (f.nLines > 0) {
                    if (target >= 0 && target == omove)
                        best = std::max(best, 80000);
                    else {
                        best = std::max(best, 120000);
                        if (guaranteedLines)
                            guaranteedLines->insert(guaranteedLines->end(), f.lines, f.lines + f.nLines);
                    }
                } else {
                    for (int i = 0; i < f.nRows; i++)
                        if (f.rows[i].count >= 4) {
                            best = std::max(best, 10000);
                            break;
                        }
                }

                for (int i = 0; i < flips.size(); i++) disk[flips[i]] = origFlip[i];
                disk[oring] = origRingDisk;
                disk[omove] = origMoveDisk;
                ring[omove] = NONE;
                ring[oring] = (int8_t)opp;
            }
        }
    }
    return best;
}

// ---------------------------------------------------------------------------------------------
// KI - Zugwahl
// ---------------------------------------------------------------------------------------------
// Sichtlinie n <-> f mit 1 bis 3 freien Knoten dazwischen (Taktiken LOS und Edge)
static bool losOk(const Core& c, int n, int f) {
    const Grid& g = grid();
    int nq = g.q[n], nr = g.r[n], fq = g.q[f], fr = g.r[f];
    if (!(nq == fq || nr == fr || nq + nr == fq + fr)) return false;
    int dist = std::max({std::abs(nq - fq), std::abs(nr - fr), std::abs((nq + nr) - (fq + fr))});
    if (dist < 2 || dist > 4) return false;
    int dq = sgn(nq - fq), dr = sgn(nr - fr);
    if (nq + nr == fq + fr) {
        dq = nq > fq ? 1 : -1;
        dr = -dq;
    }
    int cq = fq + dq, cr = fr + dr;
    for (int guard = 0; guard < 2 * GRID_RADIUS + 2 && !(cq == nq && cr == nr); guard++) {
        int pn = g.at(cq, cr);
        if (pn >= 0 && (c.ring[pn] != NONE || c.disk[pn] != NONE)) return false;
        cq += dq;
        cr += dr;
    }
    return true;
}

// Richtung, die ausschliesslich am Rand entlang laeuft (fuer Edge verboten)
static bool isEdgeDir(int start, int dq, int dr) {
    const Grid& g = grid();
    for (int i = 1; i < 5; i++) {
        int n = g.at(g.q[start] + dq * i, g.r[start] + dr * i);
        if (n >= 0 && !g.edge[n]) return false;
    }
    return true;
}

static bool enemyBlocks(const Core& c, int n, int p) {
    return (c.ring[n] != NONE && c.ring[n] != p) || (c.disk[n] != NONE && c.disk[n] != p && c.disk[n] != WHITE);
}

static int countDisks(const Core& c, int p) {
    int n = 0;
    for (int i = 0; i < NODE_COUNT; i++)
        if (c.disk[i] == p) n++;
    return n;
}

static bool cancelled(const std::atomic<bool>* cancel) { return cancel && cancel->load(std::memory_order_relaxed); }

static AiMove aiPlacement(Core& c, Rng& rng, const std::atomic<bool>* cancel) {
    const Grid& g = grid();
    const int p = c.turn;
    const int tactic = c.tactic[p];
    int best = -1;
    double maxTotal = -999999;

    int order[NODE_COUNT];
    for (int i = 0; i < NODE_COUNT; i++) order[i] = i;
    rng.shuffle(order, NODE_COUNT);

    for (int oi = 0; oi < NODE_COUNT; oi++) {
        if (cancelled(cancel)) return AiMove{};
        const int n = order[oi];
        if (c.ring[n] != NONE || c.disk[n] != NONE) continue;

        double pScore = 0, pMalus = 0;

        if (tactic == T_CHAOS) {
            pScore = rng.randint(0, 50);
        } else if (tactic == T_FRONT) {
            if (g.edge[n]) pMalus += 5000;
            SmallVec<8> friends;
            for (int i = 0; i < NODE_COUNT; i++)
                if (c.ring[i] == p && friends.size() < 8) friends.push(i);
            if (friends.empty()) {
                double dc = std::hypot((double)(g.x[n] - WIDTH / 2), (double)(g.y[n] - HEIGHT / 2));
                pScore = dc < GRID_SCALE * 3 ? 500 : 100;
            } else if (friends.size() == 1) {
                if (g.dist[n][friends[0]] < GRID_SCALE * 1.5)
                    pScore += 800;
                else
                    pMalus += 2000;
            } else {
                bool adjacent = false;
                for (int f : friends)
                    if (g.dist[n][f] < GRID_SCALE * 1.5) {
                        adjacent = true;
                        break;
                    }
                if (!adjacent) {
                    pMalus += 2000;
                } else {
                    bool formsLine = false;
                    for (int d = 0; d < 3; d++) {
                        int dq = DIRS3[d][0], dr = DIRS3[d][1];
                        int axis = 0;
                        for (int f : friends)
                            if ((g.q[n] - g.q[f]) * dr == (g.r[n] - g.r[f]) * dq) axis++;
                        if (axis == friends.size()) {
                            formsLine = true;
                            break;
                        }
                    }
                    if (formsLine)
                        pScore += 1500;
                    else
                        pMalus += 500;
                }
            }
        } else if (tactic == T_LOS) {
            bool any = false, valid = false;
            for (int f = 0; f < NODE_COUNT; f++) {
                if (c.ring[f] != p) continue;
                any = true;
                if (losOk(c, n, f)) {
                    valid = true;
                    pScore += 400;
                    break;
                }
            }
            if (any) {
                if (!valid) pMalus += 100;
            } else
                pScore = 100;
        } else if (tactic == T_EDGE) {
            int myRings = 0;
            for (int i = 0; i < NODE_COUNT; i++)
                if (c.ring[i] == p) myRings++;
            if (myRings < c.edgeTarget[p]) {
                if (g.edge[n]) {
                    double minE = 9999;
                    for (int e = 0; e < NODE_COUNT; e++)
                        if (c.ring[e] != NONE && c.ring[e] != p) minE = std::min(minE, g.dist[n][e]);
                    if (minE > GRID_SCALE * 3) pScore += 500;
                } else
                    pMalus += 5000;
            } else {
                if (g.edge[n]) {
                    pMalus += 5000;
                } else {
                    bool valid = false;
                    for (int f = 0; f < NODE_COUNT; f++) {
                        if (c.ring[f] != p || !g.edge[f]) continue;
                        if (losOk(c, n, f)) {
                            valid = true;
                            pScore += 800;
                            break;
                        }
                    }
                    if (!valid) pMalus += 2000;
                }
            }
        } else if (tactic == T_HARASS) {
            if (rng.random() < 0.65) {
                bool anyEnemy = false;
                double minE = 1e18;
                for (int e = 0; e < NODE_COUNT; e++)
                    if (c.ring[e] != NONE && c.ring[e] != p) {
                        anyEnemy = true;
                        minE = std::min(minE, g.dist[n][e]);
                    }
                if (anyEnemy) {
                    if (minE < GRID_SCALE * 2)
                        pScore += 500;
                    else
                        pMalus += 100;
                } else
                    pScore += rng.randint(0, 50);
            } else
                pScore += rng.randint(0, 50);
        }

        // Keine Randklumpen
        if (g.edge[n]) {
            int edgeNb = 0;
            for (int d = 0; d < 6; d++) {
                int nn = g.nb[n][d];
                if (nn >= 0 && g.edge[nn]) edgeNb++;
            }
            if (edgeNb >= 2) pMalus += 100;
        }

        // Bedrohungserkennung schon beim Setzen
        c.ring[n] = (int8_t)p;
        pMalus += c.opponentMaxResponse(p, n, nullptr);
        c.ring[n] = NONE;

        double total = pScore - pMalus;
        if (total > maxTotal) {
            maxTotal = total;
            best = n;
        }
    }

    // Baurichtung fuer die Edge-Taktik festlegen
    if (tactic == T_EDGE && best >= 0 && g.edge[best] && c.edgeBuilder[p] < 0) {
        c.edgeBuilder[p] = best;
        int bestDq = 0, bestDr = 0, bestDirScore = -9999;
        for (int d = 0; d < 6; d++) {
            int dq = DIRS6[d][0], dr = DIRS6[d][1];
            if (isEdgeDir(best, dq, dr)) continue;
            bool friendFound = false;
            int usable = 0;
            for (int i = 1; i < 5; i++) {
                int cn = g.at(g.q[best] + dq * i, g.r[best] + dr * i);
                if (cn < 0) break;
                if (enemyBlocks(c, cn, p)) break;
                if (c.ring[cn] == p || c.disk[cn] == p) friendFound = true;
                usable++;
            }
            int dirScore;
            if (usable < 4)
                dirScore = -5000 + usable;
            else if (friendFound)
                dirScore = 1000 + usable;
            else
                dirScore = 100 + usable;
            if (dirScore > bestDirScore) {
                bestDirScore = dirScore;
                bestDq = dq;
                bestDr = dr;
            }
        }
        if (bestDq == 0 && bestDr == 0) {
            bestDq = 1;
            bestDr = 0;
        }
        c.hasEdgeDir[p] = true;
        c.edgeDq[p] = bestDq;
        c.edgeDr[p] = bestDr;
    }

    c.dbgScore[p] = maxTotal;
    c.dbgMalus[p] = 0;
    c.dbgTotal[p] = maxTotal;
    AiMove m;
    m.target = best;
    return m;
}

static AiMove aiMovement(Core& c, const std::atomic<bool>* cancel) {
    const Grid& g = grid();
    const int p = c.turn;
    const int tactic = c.tactic[p];
    AiMove bestMove;
    double maxTotal = -999999;

    const int bs = c.edgeBuilder[p];
    bool haveBuilder = bs >= 0 && c.hasEdgeDir[p];
    int bdq = c.edgeDq[p], bdr = c.edgeDr[p];

    // Ist der Edge-Plan gescheitert?
    if (tactic == T_EDGE && haveBuilder && !c.edgeFailed[p]) {
        bool blocked = false;
        for (int i = 1; i < 5; i++) {
            int n = g.at(g.q[bs] + bdq * i, g.r[bs] + bdr * i);
            if (n < 0) {
                blocked = true;
                break;
            }
            if (c.ring[n] != NONE && c.ring[n] != p) {
                blocked = true;
                break;
            }
        }
        if (blocked) {
            if (countDisks(c, p) == 0) {
                // Noch nichts gebaut: neue Richtung suchen
                int newDq = bdq, newDr = bdr, newScore = -9999;
                for (int d = 0; d < 6; d++) {
                    int ndq = DIRS6[d][0], ndr = DIRS6[d][1];
                    if (isEdgeDir(bs, ndq, ndr)) continue;
                    int usable = 0;
                    for (int i = 1; i < 5; i++) {
                        int cn = g.at(g.q[bs] + ndq * i, g.r[bs] + ndr * i);
                        if (cn < 0 || enemyBlocks(c, cn, p)) break;
                        usable++;
                    }
                    if (usable >= 4 && usable > newScore) {
                        newScore = usable;
                        newDq = ndq;
                        newDr = ndr;
                    }
                }
                if (newScore > -9999) {
                    c.edgeDq[p] = bdq = newDq;
                    c.edgeDr[p] = bdr = newDr;
                    c.edgeFailed[p] = false;
                } else
                    c.edgeFailed[p] = true;
            } else
                c.edgeFailed[p] = true;
        }
        // Wurde die bereits gebaute Reihe von einem Gegnerstein gestoert?
        if (!c.edgeFailed[p]) {
            for (int i = 1; i < 5; i++) {
                int n = g.at(g.q[bs] + bdq * i, g.r[bs] + bdr * i);
                if (n < 0) break;
                if (c.disk[n] == NONE && c.ring[n] == NONE) break;
                if (c.disk[n] != NONE && c.disk[n] != p && c.disk[n] != WHITE) {
                    c.edgeFailed[p] = true;
                    break;
                }
            }
        }
    }

    MoveList moves, flips, future;
    Forms forms;
    std::vector<uint8_t> guaranteed;

    for (int ringNode = 0; ringNode < NODE_COUNT; ringNode++) {
        if (c.ring[ringNode] != p) continue;
        if (cancelled(cancel)) return AiMove{};
        c.validMoves(ringNode, moves);
        for (int move : moves) {
            double mScore = 0, mMalus = 0;

            if (tactic == T_EDGE) {
                // Satelliten duerfen die Runde nicht eroeffnen
                if (countDisks(c, p) == 0 && !g.edge[ringNode]) mMalus += 500000;
            }

            if (tactic == T_EDGE && !c.edgeFailed[p] && haveBuilder) {
                int vq = g.q[move] - g.q[bs], vr = g.r[move] - g.r[bs];
                int k = -1;
                if (bdq != 0)
                    k = vq / bdq;
                else if (bdr != 0)
                    k = vr / bdr;
                bool inRow = k > 0 && vq == k * bdq && vr == k * bdr;

                if (inRow) {
                    // Bauen, nicht springen
                    int solid = 0;
                    for (int i = 1; i < 5; i++) {
                        int cn = g.at(g.q[bs] + bdq * i, g.r[bs] + bdr * i);
                        if (cn >= 0 && (c.disk[cn] == p || c.ring[cn] == p))
                            solid = i;
                        else
                            break;
                    }
                    if (k == solid + 1) {
                        int aq = g.q[bs] + bdq * solid, ar = g.r[bs] + bdr * solid;
                        if (g.q[ringNode] == aq && g.r[ringNode] == ar)
                            mScore += 250000;
                        else if (solid == 0)
                            mMalus += 350000;
                        else
                            mScore += 150000;
                    } else
                        mMalus += 200000;
                } else {
                    bool onRow = ringNode == bs;
                    for (int i = 0; i < 5 && !onRow; i++)
                        if (g.q[ringNode] == g.q[bs] + bdq * i && g.r[ringNode] == g.r[bs] + bdr * i) onRow = true;
                    if (onRow)
                        mMalus += 250000; // Randreihe nicht verlassen
                    else
                        mMalus += 300000; // Satelliten bleiben stehen, solange gebaut wird
                }
            }

            // --- Zug simulieren ---
            c.flipsBetween(ringNode, move, flips);
            int8_t origFlip[64];
            for (int i = 0; i < flips.size(); i++) origFlip[i] = c.disk[flips[i]];
            const int8_t origRingDisk = c.disk[ringNode], origMoveDisk = c.disk[move];

            const int8_t ownTo = ownFlipColor(c, p);
            for (int n : flips) c.disk[n] = (c.disk[n] == p) ? ownTo : (int8_t)p;
            c.ring[move] = (int8_t)p;
            c.ring[ringNode] = NONE;
            c.disk[ringNode] = (int8_t)p;

            // Formationen des Spielers gelten fuer den gesamten simulierten Zustand (das Original
            // berechnet sie mehrfach neu - mit identischem Ergebnis).
            c.formations(p, forms);
            double s, m;
            evaluateWithForms(c, p, forms, s, m);
            mScore += s;
            mMalus += m;

            // Eigene Steine ueberspringen: nur als Opfer fuer eine fertige Reihe
            int ownJumped = 0;
            for (int i = 0; i < flips.size(); i++)
                if (origFlip[i] == p) ownJumped++;
            if (ownJumped > 0) {
                if (forms.nLines > 0)
                    mScore += 150000;
                else
                    mMalus += 30000.0 * ownJumped;
            }

            // Gegnerische Reihen uebernehmen
            int oppJumped = 0, firstOppFlip = -1;
            for (int i = 0; i < flips.size(); i++)
                if (origFlip[i] != NONE && origFlip[i] != p && origFlip[i] != WHITE) {
                    if (firstOppFlip < 0) firstOppFlip = flips[i];
                    oppJumped++;
                }
            if (oppJumped > 0) {
                if (tactic == T_HARASS)
                    mScore += 150.0 * oppJumped;
                else if (oppJumped >= 4)
                    mScore += 80000;
                else if (oppJumped == 3)
                    mScore += 15000;
                else if (oppJumped == 2)
                    mScore += 3000;
                else {
                    bool isolated = true;
                    for (int d = 0; d < 6; d++) {
                        int nn = g.nb[firstOppFlip][d];
                        if (nn >= 0 && c.disk[nn] != NONE) {
                            isolated = false;
                            break;
                        }
                    }
                    if (isolated)
                        mMalus += 3000;
                    else
                        mScore += 10;
                }
            }

            // Offensive Vorausschau: was liesse sich von hier aus als Naechstes ueberspringen?
            c.validMoves(move, future);
            int maxFuture = 0;
            for (int fm : future) {
                int cnt = 0;
                int fdq = sgn(g.q[fm] - g.q[move]), fdr = sgn(g.r[fm] - g.r[move]);
                int fq = g.q[move] + fdq, fr = g.r[move] + fdr;
                for (int guard = 0; guard < 2 * GRID_RADIUS + 2 && !(fq == g.q[fm] && fr == g.r[fm]); guard++) {
                    int fn = g.at(fq, fr);
                    if (fn >= 0 && c.disk[fn] != NONE && c.disk[fn] != p && c.disk[fn] != WHITE) cnt++;
                    fq += fdq;
                    fr += fdr;
                }
                if (cnt > maxFuture) maxFuture = cnt;
            }
            if (maxFuture >= 4)
                mScore += 60000;
            else if (maxFuture == 3)
                mScore += 10000;
            else if (maxFuture == 2)
                mScore += 1500;

            // Zwei-Zug-Vorausschau: beste Antwort der Gegner
            guaranteed.clear();
            int oppBest = c.opponentMaxResponse(p, move, &guaranteed);
            mMalus += oppBest;

            if (!guaranteed.empty() && oppBest >= 120000) {
                // Gegnerische Reihe nicht zu verhindern: Brett nach deren Entfernung bewerten
                const auto& line = g.windows[guaranteed[0]];
                int8_t od[5];
                for (int k = 0; k < 5; k++) {
                    od[k] = c.disk[line[k]];
                    c.disk[line[k]] = NONE;
                }
                double ps, pm;
                c.evaluateState(p, ps, pm);
                mScore += ps * 0.5;
                for (int k = 0; k < 5; k++) c.disk[line[k]] = od[k];
            }

            // Reihentreue: Malus fuer das Verlassen einer 3er-/4er-Reihe
            int valuable = -1;
            for (int i = 0; i < forms.nRows; i++) {
                const Row& r = forms.rows[i];
                if (r.count < 3) continue;
                const auto& seq = g.windows[r.win];
                bool has = false;
                for (int k = 0; k < 5; k++)
                    if (seq[k] == ringNode) has = true;
                if (has) {
                    valuable = r.win;
                    break;
                }
            }
            if (valuable >= 0) {
                int lc[4];
                realLineCounts(c, lc);
                if (lc[p] == 0) {
                    const auto& seq = g.windows[valuable];
                    bool targetIn = false;
                    int ownInSeq = 0;
                    for (int k = 0; k < 5; k++) {
                        if (seq[k] == move) targetIn = true;
                        if (c.disk[seq[k]] == p) ownInSeq++;
                    }
                    bool is4 = ownInSeq >= 3;
                    if (!targetIn) {
                        bool adjacent = false;
                        for (int k = 0; k < 5; k++)
                            if (g.dist[move][seq[k]] < GRID_SCALE * 1.5) {
                                adjacent = true;
                                break;
                            }
                        if (adjacent)
                            mScore += is4 ? 15000 : 1000;
                        else
                            mMalus += 25000;
                    } else
                        mScore += is4 ? 25000 : 5000;
                }
            } else {
                for (int i = 0; i < forms.nRows; i++) {
                    const Row& r = forms.rows[i];
                    if (r.count == 4 && !r.ring) {
                        const auto& seq = g.windows[r.win];
                        bool adjacent = false;
                        for (int k = 0; k < 5; k++)
                            if (g.dist[move][seq[k]] < GRID_SCALE * 1.5) {
                                adjacent = true;
                                break;
                            }
                        if (adjacent) {
                            mScore += 15000;
                            break;
                        }
                    }
                }
            }

            double total = mScore - mMalus;
            if (total > maxTotal) {
                maxTotal = total;
                bestMove.ring = ringNode;
                bestMove.target = move;
                c.dbgScore[p] = mScore;
                c.dbgMalus[p] = mMalus;
                c.dbgTotal[p] = total;
            }

            // Brett wiederherstellen
            for (int i = 0; i < flips.size(); i++) c.disk[flips[i]] = origFlip[i];
            c.disk[ringNode] = origRingDisk;
            c.disk[move] = origMoveDisk;
            c.ring[move] = NONE;
            c.ring[ringNode] = (int8_t)p;
        }
    }
    return bestMove;
}

AiMove Core::aiMove(bool placementPhase, Rng& rng, const std::atomic<bool>* cancel) {
    if (placementPhase) return aiPlacement(*this, rng, cancel);
    return aiMovement(*this, cancel);
}

int Core::aiRingRemoval(int p) const {
    const Grid& g = grid();
    Forms forms;
    formations(p, forms);
    int best = -1, bestScore = 0;
    for (int r = 0; r < NODE_COUNT; r++) {
        if (ring[r] != p) continue;
        int score = 0;
        for (int i = 0; i < forms.nRows; i++) {
            if (forms.rows[i].count < 3) continue;
            const auto& seq = g.windows[forms.rows[i].win];
            bool in = false;
            for (int k = 0; k < 5; k++)
                if (seq[k] == r) in = true;
            if (in) {
                score += 500;
                break;
            }
        }
        if (g.edge[r]) score -= 100;
        if (best < 0 || score < bestScore) {
            best = r;
            bestScore = score;
        }
    }
    return best;
}

// ---------------------------------------------------------------------------------------------
// Schnelldurchlauf einer reinen KI-Partie
// ---------------------------------------------------------------------------------------------
void Core::simulateAiGame(Rng& rng, const std::atomic<bool>* cancel) {
    const int maxMoves = 5000;
    int movesDone = 0;
    MoveList flips;
    while (active.size() > 1 && movesDone < maxMoves) {
        if (cancelled(cancel)) return;
        movesDone++;
        if (!pendingWhite[turn].empty()) {
            if (twoPlayerStart) {
                int opp = active[1] == turn ? active[0] : active[1];
                for (int n : pendingWhite[turn]) disk[n] = (int8_t)opp;
            } else {
                SmallVec<6> faces;
                validFaces(faces);
                int face = faces[rng.randint(0, faces.size() - 1)];
                if (face < 4) {
                    for (int n : pendingWhite[turn]) disk[n] = (int8_t)face;
                } else if (face == FACE_G) {
                    auto fours = checkLines(4);
                    for (const Line& l : fours)
                        if (disk[l[0]] != turn) {
                            for (int n : l) disk[n] = NONE;
                            break;
                        }
                }
            }
            pendingWhite[turn].clear();
        }

        // Phase aus den noch zu setzenden Ringen bestimmen. (Das Original fragte hier self.state ab,
        // das im Schnelldurchlauf nie weitergeschaltet wurde: in der Setzphase gestartet, setzte es
        // bis zum Abbruch nach 5000 Runden nur Ringe.)
        int toPlace = ringsToPlace[0] + ringsToPlace[1] + ringsToPlace[2] + ringsToPlace[3];
        bool placing = toPlace > 0 && ringsToPlace[turn] > 0;
        AiMove mv = aiMove(placing, rng, cancel);
        if (cancelled(cancel)) return;
        if (mv.target >= 0) {
            if (mv.ring < 0) {
                ring[mv.target] = (int8_t)turn;
                ringsToPlace[turn]--;
            } else {
                disk[mv.ring] = (int8_t)turn;
                flipsBetween(mv.ring, mv.target, flips);
                for (int n : flips) {
                    if (disk[n] == turn) {
                        disk[n] = WHITE;
                        pendingWhite[turn].push_back(n);
                    } else {
                        if (disk[n] == WHITE) clearWhiteFromPending(n);
                        disk[n] = (int8_t)turn;
                    }
                }
                ring[mv.target] = (int8_t)turn;
                ring[mv.ring] = NONE;
            }
        }
        while (true) {
            auto lines = checkLines(5);
            if (lines.empty()) break;
            const Line& line = lines[0];
            int who = disk[line[0]];
            for (int n : line) disk[n] = NONE;
            // Der Besitzer der Reihe gibt einen SEINER Ringe ab. (Das Original nahm hier den Ring
            // des Spielers am Zug, auch wenn die Reihe einem anderen gehoerte.)
            int rem = aiRingRemoval(who);
            if (rem >= 0) {
                ring[rem] = NONE;
                ringsRemoved[who]++;
                if (ringsRemoved[who] >= 3) {
                    removePlayer(who);
                    if (active.size() <= 1) break;
                }
            }
        }
        if (active.size() > 1) {
            int idx = active.indexOf(turn);
            if (idx >= 0) turn = active[(idx + 1) % active.size()];
        }
    }
    if (active.size() >= 1) {
        placement[active[0]] = placementCount() + 1;
        active.clear();
    }
    state = State::GAME_OVER;
}

} // namespace quansh
