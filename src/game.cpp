#include "game.h"
#include "audio.h"
#include "layout.h"
#include <algorithm>
#include <cmath>

namespace quansh {

const gfx::Color PLAYER_COLORS[4] = {{226, 34, 34}, {0, 200, 0}, {255, 230, 0}, {46, 87, 198}};

// ---------------------------------------------------------------------------------------------
// Hilfen
// ---------------------------------------------------------------------------------------------
static size_t utf8Count(const std::string& s) {
    size_t n = 0;
    for (unsigned char ch : s)
        if ((ch & 0xC0) != 0x80) n++;
    return n;
}
static void utf8PopBack(std::string& s) {
    while (!s.empty()) {
        unsigned char ch = (unsigned char)s.back();
        s.pop_back();
        if ((ch & 0xC0) != 0x80) break;
    }
}
static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t");
    return s.substr(a, b - a + 1);
}

Game::Game(uint32_t seed, bool sync) : rng(seed), syncAi(sync) {
    grid();
    // zufaellige Vorbelegung wie im Original: drei KI-Spieler, ein Mensch
    Mode modes[4] = {MODE_AI, MODE_AI, MODE_AI, MODE_HUM};
    rng.shuffle(modes, 4);
    for (int i = 0; i < 4; i++) core.mode[i] = modes[i];
    core.state = State::START_MENU;
    core.active.clear();
    for (int i = 0; i < 4; i++) core.active.push(i);
}

Game::~Game() { cancelAi(); }

int Game::nodeAt(float x, float y, float radius) const {
    const Grid& g = grid();
    for (int i = 0; i < NODE_COUNT; i++)
        if (std::hypot(g.x[i] - x, g.y[i] - y) < radius) return i;
    return -1;
}

std::string Game::generateRandomName() {
    static const char* prefixes[] = {"Adel", "Ber", "Diet", "Eber", "Fried", "Ger", "Hart", "Ingo", "Karl", "Lud", "Mein", "Otto", "Rein", "Sieg", "Ul", "Volk", "Wolf", "Wil", "Kun", "Gunt", "Hild", "Wal", "Burk", "Gijs", "Jan", "Piet", "Hend", "Bram", "Van", "Ter", "Vander", "Huub", "Joost", "Kees", "Wim", "Al", "Bar", "Clan", "Dor", "El", "Fen", "Gor", "Hal", "Jar", "Kel", "Len", "Mar", "Nor", "Pen", "Qu", "Ral", "St", "Tor", "Var", "Wen", "Zar", "Br", "Cr", "Dr", "Fr", "Gr", "Pr", "Tr", "Th", "Ch", "Sh", "Sl", "Sm", "Sn", "Sp", "Sw"};
    static const char* middles[] = {"an", "en", "in", "on", "un", "ar", "er", "ir", "or", "ur", "al", "el", "il", "ol", "ul", "am", "em", "im", "om", "um", "as", "es", "is", "os", "us", "ag", "eg", "ig", "og", "ug", "ak", "ek", "ik", "ok", "uk"};
    static const char* suffixes[] = {"son", "ly", "ton", "gard", "ia", "en", "or", "us", "is", "a", "o", "man", "land", "field", "wood", "stone", "born", "smith", "bridge", "ford", "ham", "wick", "bury", "den", "ley", "berg", "burg", "dorf", "heim", "bach", "wald", "thal", "ing", "ingen", "hoven", "loo", "dam", "voort", "daal", "hoff", "wich", "itz", "mann", "er", "rich", "hold", "wig", "horst"};
    static const char* cons[] = {"b", "c", "d", "f", "g", "h", "j", "k", "l", "m", "n", "p", "r", "s", "t", "v", "w", "z", "qu", "st", "sh", "ch", "dr", "gr", "br", "cr", "fr", "pr", "tr", "th", "ph", "sn", "sl", "sw"};
    static const char* vows[] = {"a", "e", "i", "o", "u", "y", "ai", "au", "ee", "ea", "oa", "oo", "ou", "ie", "ei", "ae", "eu", "ia", "io"};
    auto pick = [&](const char* const* arr, int n) { return std::string(arr[rng.randint(0, n - 1)]); };
#define PICK(a) pick(a, (int)(sizeof(a) / sizeof(a[0])))
    auto syllable = [&]() { return PICK(cons) + PICK(vows); };
    std::string name;
    if (rng.random() < 0.5) {
        switch (rng.randint(0, 7)) {
        case 0: name = PICK(prefixes) + PICK(suffixes); break;
        case 1: name = PICK(prefixes) + PICK(middles); break;
        case 2: name = PICK(prefixes) + PICK(middles) + PICK(suffixes); break;
        case 3: name = PICK(suffixes) + PICK(middles); break;
        case 4: name = syllable() + PICK(suffixes); break;
        case 5: name = PICK(middles) + syllable() + PICK(middles); break;
        case 6: name = syllable() + PICK(middles); break;
        default: name = PICK(prefixes) + syllable() + PICK(suffixes); break;
        }
    } else {
        int target = rng.randint(4, 10);
        while ((int)name.size() < target) name += syllable();
    }
#undef PICK
    if (name.size() > 10) name.resize(10);
    for (size_t i = 0; i < name.size(); i++)
        name[i] = (char)(i == 0 ? std::toupper((unsigned char)name[i]) : std::tolower((unsigned char)name[i]));
    return name;
}

std::string Game::displayName(int p) const {
    if (tut.active) {
        if (p == 0) return "Quansh";
        if (p == 1) return lang == 0 ? "You" : "Du";
        if (p == 2) return lang == 0 ? "Yellow" : "Gelb";
    }
    return finalNames[p];
}

void Game::sidebarLayout(SmallVec<4>& list, int& startY) const {
    list.clear();
    for (int i = 0; i < 4; i++)
        if (core.mode[i] != MODE_NON) list.push(i);
    const int boxH = 148, spacing = 15;
    int n = list.size();
    int totalH = n * boxH + (n - 1) * spacing;
    // Python: (HEIGHT-80)//2 - total_h//2 + 40 (Ganzzahldivision rundet nach unten)
    startY = (HEIGHT - 80) / 2 - (int)std::floor(totalH / 2.0) + 40;
}

void Game::volumeRects(Rect& prev, Rect& slider, Rect& next) const {
    if (core.state == State::START_MENU) {
        prev = layout::VOL_PREV_TOP;
        slider = layout::VOL_SLIDER_TOP;
        next = layout::VOL_NEXT_TOP;
    } else {
        prev = layout::VOL_PREV_INGAME;
        slider = layout::VOL_SLIDER_INGAME;
        next = layout::VOL_NEXT_INGAME;
    }
}

void Game::setVolumeFromX(float x) {
    Rect p, s, n;
    volumeRects(p, s, n);
    if (s.w <= 0) return;
    volume = std::clamp((x - s.x) / (float)s.w, 0.0f, 1.0f);
    audio::setVolume(volume);
    settingsDirty = true;
}

// ---------------------------------------------------------------------------------------------
// Spielstart, Undo
// ---------------------------------------------------------------------------------------------
void Game::reset() {
    cancelAi();
    showAiGame = true;
    for (int i = 0; i < 4; i++) {
        std::string n = trim(playerNames[i]);
        finalNames[i] = n.empty() ? generateRandomName() : n;
    }
    core.active.clear();
    for (int i = 0; i < 4; i++)
        if (core.mode[i] != MODE_NON) core.active.push(i);
    if (core.active.empty()) {
        core.active.push(0);
        core.mode[0] = MODE_HUM;
    }
    core.twoPlayerStart = core.active.size() == 2;
    core.turn = core.active[rng.randint(0, core.active.size() - 1)];
    for (int i = 0; i < 4; i++) {
        core.ringsToPlace[i] = core.mode[i] != MODE_NON ? 4 : 0;
        core.ringsRemoved[i] = 0;
        core.placement[i] = 0;
        core.pendingWhite[i].clear();
        core.dice[i] = FACE_NONE;
    }
    core.state = State::PLACEMENT;
    history.clear();
    anim = Anim();
    core.clearBoard();
    selectedRing = -1;
    flashTimer = dieRollTimer = 0;
    neinTimer = 0;
    undoBlinkCount = 0;

    // KI-Charaktere auslosen
    for (int i = 0; i < 4; i++) {
        core.behavior[i] = (uint8_t)rng.randint(0, 1);
        core.tactic[i] = (uint8_t)rng.randint(0, 4);
        core.dbgScore[i] = core.dbgMalus[i] = core.dbgTotal[i] = 0;
        core.edgeFailed[i] = false;
        core.hasEdgeDir[i] = false;
        core.edgeDq[i] = core.edgeDr[i] = 0;
        core.edgeBuilder[i] = -1;
        core.edgeTarget[i] = rng.randint(1, 2);
    }
    aiWaitTimer = clockMs;
}

void Game::saveState() {
    history.push_back(Snapshot{core, anim});
    if (history.size() > 100) history.pop_front();
}

void Game::undo() {
    if (history.empty()) return;
    automated = false; // nach einem Undo laeuft die KI nur noch auf Klick weiter
    undoBlinkCount = 6;
    undoBlinkTimer = clockMs;
    cancelAi();
    core = history.back().core;
    anim = history.back().anim;
    history.pop_back();
    selectedRing = -1;
    flashTimer = 0;
    dieRollTimer = 0;
    neinTimer = 0;
}

// ---------------------------------------------------------------------------------------------
// KI-Auftraege
// ---------------------------------------------------------------------------------------------
void Game::cancelAi() {
    if (!job) return;
    job->cancel.store(true);
    if (job->th.joinable()) job->th.join();
    job.reset();
}

void Game::startAiJob(bool sim) {
    cancelAi();
    job = std::make_unique<AiJob>();
    job->work = core;
    job->stateAtStart = core.state;
    job->sim = sim;
    job->rng = Rng((uint32_t)rng.eng());
    AiJob* j = job.get();
    const bool placing = core.state == State::PLACEMENT;
    auto run = [j, placing, sim]() {
        if (sim)
            j->work.simulateAiGame(j->rng, &j->cancel);
        else
            j->result = j->work.aiMove(placing, j->rng, &j->cancel);
        j->done.store(true);
    };
    if (sim) core.state = State::SIMULATING;
    if (syncAi)
        run();
    else
        j->th = std::thread(run);
}

void Game::pollAiJob() {
    if (!job || !job->done.load()) return;
    if (job->th.joinable()) job->th.join();
    std::unique_ptr<AiJob> j = std::move(job);
    if (j->cancel.load()) return;

    if (j->sim) {
        core = j->work; // fertig gerechnete Partie uebernehmen (Zustand: GAME_OVER)
        core.state = State::GAME_OVER;
        anim = Anim();
        selectedRing = -1;
        return;
    }

    // Gedaechtnis der KI (Edge-Plan, Debugwerte) uebernehmen
    for (int i = 0; i < 4; i++) {
        core.edgeFailed[i] = j->work.edgeFailed[i];
        core.hasEdgeDir[i] = j->work.hasEdgeDir[i];
        core.edgeDq[i] = j->work.edgeDq[i];
        core.edgeDr[i] = j->work.edgeDr[i];
        core.edgeBuilder[i] = j->work.edgeBuilder[i];
        core.dbgScore[i] = j->work.dbgScore[i];
        core.dbgMalus[i] = j->work.dbgMalus[i];
        core.dbgTotal[i] = j->work.dbgTotal[i];
    }
    const AiMove mv = j->result;
    if (core.state == j->stateAtStart) {
        if (mv.target >= 0) {
            saveState();
            if (core.state == State::PLACEMENT) {
                core.ring[mv.target] = (int8_t)core.turn;
                core.ringsToPlace[core.turn]--;
                nextTurn();
            } else if (core.state == State::MOVEMENT && mv.ring >= 0) {
                startMove(mv.ring, mv.target);
            }
        } else if (core.state == State::MOVEMENT) {
            nextTurn(); // kein Zug moeglich (alle Ringe eingeschlossen): aussetzen statt haengen
        }
    }
    aiWaitTimer = clockMs;
}

// ---------------------------------------------------------------------------------------------
// Zugablauf (entspricht start_move / perform_flip / post_move_check / start_die_roll / next_turn)
// ---------------------------------------------------------------------------------------------
void Game::startMove(int start, int end) {
    if (start < 0 || end < 0) {
        core.state = State::MOVEMENT;
        return;
    }
    const Grid& g = grid();
    core.state = State::ANIM_MOVE;
    core.disk[start] = (int8_t)core.turn;
    anim = Anim();
    anim.type = Anim::MOVE;
    anim.x = (float)g.x[start];
    anim.y = (float)g.y[start];
    anim.target = end;
    anim.p = core.turn;
    core.flipsBetween(start, end, anim.flips);
    core.ring[start] = NONE;
}

void Game::performFlip(int n, int p) {
    if (core.disk[n] == p) {
        int other = -1;
        if (core.twoPlayerStart)
            for (int op : core.active)
                if (op != p) {
                    other = op;
                    break;
                }
        if (other >= 0)
            core.disk[n] = (int8_t)other;
        else {
            core.disk[n] = WHITE;
            core.pendingWhite[p].push_back(n);
        }
    } else {
        if (core.disk[n] == WHITE) {
            core.clearWhiteFromPending(n);
            for (int pid = 0; pid < 4; pid++)
                if (core.pendingWhite[pid].empty()) core.dice[pid] = FACE_NONE;
        }
        core.disk[n] = (int8_t)p;
    }
}

void Game::flashRow(const Line& line, int resumeP, bool gold) {
    core.state = State::ANIM_FLASH;
    flashTimer = 0;
    anim = Anim();
    anim.type = Anim::ROW_FLASH;
    anim.line = line;
    anim.resumeP = resumeP;
    anim.isGold = gold;
}

static Line subLine(const Line& l, int from) {
    Line s;
    for (int i = from; i < from + 5 && i < l.size(); i++) s.push(l[i]);
    return s;
}

void Game::postMoveCheck() {
    if (core.active.empty()) { // Partie ist bereits entschieden
        core.state = State::GAME_OVER;
        anim = Anim();
        return;
    }
    std::vector<Line> lines = core.checkLines(5);
    if (lines.empty()) {
        if (!core.pendingWhite[core.turn].empty())
            startDieRoll();
        else
            nextTurn();
        return;
    }
    const Line* mine = nullptr;
    for (const Line& l : lines)
        if (core.disk[l[0]] == core.turn) {
            mine = &l;
            break;
        }
    int resume = -1;
    Line line;
    if (mine)
        line = *mine;
    else {
        // Reihe eines Gegners: er wertet sie, danach geht es beim ziehenden Spieler weiter
        line = lines[0];
        resume = core.turn;
        core.turn = core.disk[line[0]];
    }
    if (line.size() == 5) {
        flashRow(line, resume, false);
    } else if (core.mode[core.turn] == MODE_HUM) {
        core.state = State::ROW_SELECT;
        anim = Anim();
        anim.type = Anim::ROW_SELECT;
        anim.fullLine = line;
        anim.resumeP = resume;
    } else {
        int startIdx = rng.randint(0, line.size() - 5);
        flashRow(subLine(line, startIdx), resume, false);
    }
}

void Game::startDieRoll() {
    const int t = core.turn;
    if (core.twoPlayerStart) {
        int opp = -1;
        for (int p : core.active)
            if (p != t) {
                opp = p;
                break;
            }
        if (core.active.size() < 2 || opp < 0) {
            core.pendingWhite[t].clear();
            core.dice[t] = FACE_NONE;
            nextTurn();
            return;
        }
        for (int n : core.pendingWhite[t]) core.disk[n] = (int8_t)opp;
        core.pendingWhite[t].clear();
        core.dice[t] = FACE_NONE;
        postMoveCheck();
        return;
    }
    core.state = State::ANIM_DIE;
    dieRollTimer = 0;
    SmallVec<6> faces;
    core.validFaces(faces);
    finalDieFace = faces[rng.randint(0, faces.size() - 1)];
}

void Game::nextTurn() {
    if (core.active.size() <= 1) {
        if (core.active.size() == 1) {
            core.placement[core.active[0]] = core.placementCount() + 1;
            core.active.clear();
        }
        core.state = State::GAME_OVER;
        return;
    }
    bool anyHuman = false;
    for (int p : core.active)
        if (core.mode[p] == MODE_HUM) anyHuman = true;
    if (!anyHuman && !showAiGame) {
        anim = Anim();
        startAiJob(true);
        return;
    }
    const int n = core.active.size();
    for (int tries = 0; tries < n; tries++) {
        int idx = core.active.indexOf(core.turn);
        core.turn = core.active[(idx + 1) % n];
        if (core.pendingWhite[core.turn].empty()) core.dice[core.turn] = FACE_NONE;
        int toPlace = core.ringsToPlace[0] + core.ringsToPlace[1] + core.ringsToPlace[2] + core.ringsToPlace[3];
        core.state = toPlace == 0 ? State::MOVEMENT : State::PLACEMENT;
        if (!core.pendingWhite[core.turn].empty()) core.state = State::MUST_ROLL;
        // Sind alle Ringe eines Spielers eingeschlossen, setzt er aus (das Original blieb hier haengen).
        if (core.state == State::MOVEMENT && !core.hasAnyMove(core.turn)) {
            if (tries == n - 1) {
                // Niemand kann mehr ziehen (Brett blockiert): Partie beenden statt endlos auszusetzen.
                // Reihenfolge der Verbliebenen nach bereits entfernten Ringen.
                while (!core.active.empty()) {
                    int bestI = 0;
                    for (int i = 1; i < core.active.size(); i++)
                        if (core.ringsRemoved[core.active[i]] > core.ringsRemoved[core.active[bestI]]) bestI = i;
                    core.placement[core.active[bestI]] = core.placementCount() + 1;
                    core.active.removeAt(bestI);
                }
                core.state = State::GAME_OVER;
                anim = Anim();
                return;
            }
            continue;
        }
        break;
    }
    aiWaitTimer = clockMs;
}

void Game::startRingGlide(int node, int resP) {
    const Grid& g = grid();
    const int p = core.turn;
    core.state = State::ANIM_RING_GLIDE;
    SmallVec<4> list;
    int startY;
    sidebarLayout(list, startY);
    int idx = std::max(0, list.indexOf(p));
    Anim a;
    a.type = Anim::RING_GLIDE;
    a.x = (float)g.x[node];
    a.y = (float)g.y[node];
    a.tx = (float)(70 + core.ringsRemoved[p] * 85);
    a.ty = (float)(startY + idx * (148 + 15) + 85);
    a.p = p;
    a.res = resP;
    anim = a;
    core.ring[node] = NONE;
}

// ---------------------------------------------------------------------------------------------
// Ein Logikschritt (60 Hz) - entspricht update() des Originals
// ---------------------------------------------------------------------------------------------
void Game::tick() {
    clockMs += TICK_MS;
    tickCount++;
    if (neinTimer > 0) neinTimer--;

    if (undoBlinkCount > 0 && clockMs - undoBlinkTimer > 250) {
        undoBlinkCount--;
        undoBlinkTimer = clockMs;
    }

    if (tut.active) {
        tutUpdate();
        return;
    }

    pollAiJob();

    const Grid& g = grid();
    State st = core.state;
    if (st == State::PLACEMENT || st == State::MOVEMENT || st == State::MUST_ROLL) {
        if (core.isAiTurn() && !job && automated && clockMs - aiWaitTimer > DRAW_PAUSE) {
            if (st == State::MUST_ROLL) {
                saveState();
                startDieRoll();
                aiWaitTimer = clockMs;
            } else
                startAiJob(false);
        }
    }

    st = core.state;
    if (st == State::ANIM_MOVE) {
        if (anim.type != Anim::MOVE) {
            core.state = State::MOVEMENT;
            return;
        }
        float tx = (float)g.x[anim.target], ty = (float)g.y[anim.target];
        float dx = tx - anim.x, dy = ty - anim.y;
        float dist = std::hypot(dx, dy);
        // Steine einzeln umdrehen, sobald der Ring sie passiert
        for (int i = 0; i < anim.flips.size(); i++) {
            if (anim.flipped[i]) continue;
            int n = anim.flips[i];
            float nodeDist = std::hypot(tx - g.x[n], ty - g.y[n]);
            if (dist <= nodeDist + 5) {
                performFlip(n, anim.p);
                anim.flipped[i] = true;
            }
        }
        if (dist < ANIM_SPEED) {
            core.ring[anim.target] = (int8_t)anim.p;
            anim = Anim();
            postMoveCheck();
        } else {
            anim.x += dx / dist * ANIM_SPEED;
            anim.y += dy / dist * ANIM_SPEED;
        }
    } else if (st == State::ANIM_FLASH) {
        if (anim.type != Anim::ROW_FLASH && anim.type != Anim::RING_FLASH) {
            core.state = State::MOVEMENT;
            return;
        }
        flashTimer++;
        if (flashTimer > 60) {
            if (anim.type == Anim::ROW_FLASH) {
                core.state = State::ANIM_ROW_GLIDE;
                anim.glideIdx = 0;
                anim.hasGlideP = false;
            } else {
                saveState();
                startRingGlide(anim.node, anim.res);
            }
        }
    } else if (st == State::ANIM_ROW_GLIDE) {
        if (anim.type != Anim::ROW_FLASH) {
            core.state = State::MOVEMENT;
            return;
        }
        if (anim.glideIdx >= anim.line.size()) {
            if (anim.isGold)
                nextTurn();
            else if (core.isAiTurn()) {
                int rNode = core.aiRingRemoval(core.turn);
                int res = anim.resumeP;
                if (rNode >= 0)
                    startRingGlide(rNode, res);
                else {
                    if (res >= 0) core.turn = res;
                    anim = Anim();
                    postMoveCheck();
                }
            } else
                core.state = State::REMOVE_RING;
            return;
        }
        int cur = anim.line[anim.glideIdx];
        if (!anim.hasGlideP) {
            anim.gx = (float)g.x[cur];
            anim.gy = (float)g.y[cur];
            anim.hasGlideP = true;
        }
        float dx = layout::BOWL_X - anim.gx, dy = layout::BOWL_Y - anim.gy;
        float dist = std::hypot(dx, dy);
        const float spd = ANIM_SPEED * 2.5f;
        if (dist < spd) {
            core.disk[cur] = NONE;
            anim.glideIdx++;
            anim.hasGlideP = false;
        } else {
            anim.gx += dx / dist * spd;
            anim.gy += dy / dist * spd;
        }
    } else if (st == State::ANIM_RING_GLIDE) {
        if (anim.type != Anim::RING_GLIDE) {
            core.state = State::MOVEMENT;
            return;
        }
        float dx = anim.tx - anim.x, dy = anim.ty - anim.y;
        float dist = std::hypot(dx, dy);
        if (dist < ANIM_SPEED) {
            int p = anim.p, res = anim.res;
            core.ringsRemoved[p]++;
            if (core.ringsRemoved[p] >= 3) core.removePlayer(p);
            if (res >= 0) core.turn = res;
            anim = Anim();
            postMoveCheck();
        } else {
            anim.x += dx / dist * ANIM_SPEED;
            anim.y += dy / dist * ANIM_SPEED;
        }
    } else if (st == State::ANIM_DIE) {
        dieRollTimer++;
        SmallVec<6> faces;
        core.validFaces(faces);
        const int t = core.turn;
        if (dieRollTimer % 5 == 0) {
            currentDieFace = faces[rng.randint(0, faces.size() - 1)];
            core.dice[t] = (int8_t)currentDieFace;
        }
        if (dieRollTimer > 90) {
            currentDieFace = finalDieFace;
            core.dice[t] = (int8_t)finalDieFace;
            if (currentDieFace >= 0 && currentDieFace < 4) {
                for (int n : core.pendingWhite[t]) core.disk[n] = (int8_t)currentDieFace;
                core.pendingWhite[t].clear();
                postMoveCheck();
            } else if (currentDieFace == FACE_G) {
                std::vector<Line> fours = core.checkLines(4);
                if (!fours.empty()) {
                    if (core.mode[t] == MODE_HUM) {
                        core.state = State::GOLD_SELECT;
                        anim = Anim();
                        anim.type = Anim::GOLD;
                        anim.isGold = true;
                    } else {
                        const Line* enemy = nullptr;
                        for (const Line& l : fours)
                            if (core.disk[l[0]] != t) {
                                enemy = &l;
                                break;
                            }
                        if (enemy)
                            flashRow(*enemy, -1, true);
                        else
                            nextTurn();
                    }
                } else
                    nextTurn();
            } else
                nextTurn();
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Eingabe
// ---------------------------------------------------------------------------------------------
bool Game::handleCommonButtons(float x, float y) {
    Rect prev, slider, next;
    volumeRects(prev, slider, next);
    if (prev.contains(x, y)) {
        audio::prev();
        return true;
    }
    if (next.contains(x, y)) {
        audio::next();
        return true;
    }
    if (layout::CLOSE_BTN.contains(x, y)) {
        running = false;
        return true;
    }
    if (layout::FULLSCREEN_BTN.contains(x, y)) {
        wantToggleFullscreen = true;
        return true;
    }
    if (slider.inflated(0, 20).contains(x, y)) {
        draggingVolume = true;
        setVolumeFromX(x);
        return true;
    }
    for (int i = 0; i < 2; i++)
        if (layout::LANG_BTNS[i].contains(x, y)) {
            lang = i;
            settingsDirty = true;
            return true;
        }
    return false;
}

void Game::mouseDown(float x, float y) {
    mouseX = x;
    mouseY = y;
    if (tut.active) {
        if (layout::INGAME_MENU.contains(x, y)) {
            endTutorial();
            return;
        }
        if (handleCommonButtons(x, y)) return;
        tutClick(x, y);
        return;
    }
    if (core.state == State::START_MENU)
        clickStartMenu(x, y);
    else
        clickInGame(x, y);
}

void Game::clickStartMenu(float x, float y) {
    focusedInput = -1;
    if (handleCommonButtons(x, y)) return;
    static const Mode modes[3] = {MODE_AI, MODE_HUM, MODE_NON};
    for (int i = 0; i < 4; i++) {
        if (layout::menuInput(i).contains(x, y)) focusedInput = i;
        for (int j = 0; j < 3; j++)
            if (layout::menuModeBtn(i, j).contains(x, y)) core.mode[i] = modes[j];
    }
    if (layout::TUTORIAL_BTN.contains(x, y))
        startTutorial();
    else if (layout::START_BTN.contains(x, y))
        reset();
    else {
        // Links unten rechts (Rechtecke entsprechen der Darstellung in drawStartMenu)
        const std::string credit = "Quansh by Eisen © 2026 | Music by DICTVM / Eisen";
        const std::string yt = "youtube.com/@DictvmDub", web = "eisenvibe.vercel.app";
        float h = gfx::textHeight(gfx::F14);
        float linkY = HEIGHT - h - 8;
        float ytW = gfx::textWidth(gfx::F14, yt), webW = gfx::textWidth(gfx::F14, web);
        float webX = WIDTH - gfx::textWidth(gfx::F14, credit) - 10;
        if (y >= linkY && y < linkY + h) {
            if (x >= webX && x < webX + webW)
                wantOpenUrl = "https://eisenvibe.vercel.app/";
            else if (x >= WIDTH - ytW - 10 && x < WIDTH - 10)
                wantOpenUrl = "https://www.youtube.com/@DictvmDub";
        }
    }
}

void Game::clickInGame(float x, float y) {
    const Grid& g = grid();
    if (layout::INGAME_MENU.contains(x, y)) {
        cancelAi();
        core.state = State::START_MENU;
        selectedRing = -1;
        return;
    }
    if (layout::UNDO_BTN.contains(x, y)) {
        undo();
        return;
    }
    if (handleCommonButtons(x, y)) return;
    for (int i = 0; i < 3; i++) {
        if (layout::optionRect(i).contains(x, y)) {
            if (i == 0)
                showAiGame = !showAiGame;
            else if (i == 1)
                showMoveMarkers = !showMoveMarkers;
            else
                automated = !automated;
            return;
        }
    }

    const State st = core.state;
    const int t = core.turn;
    const float detect = (st == State::MOVEMENT || st == State::REMOVE_RING) ? RING_RADIUS : NODE_RADIUS;
    const int clicked = nodeAt(x, y, detect);

    if (st == State::SIMULATING) return;
    if (st == State::GAME_OVER) {
        core.state = State::START_MENU;
    } else if (st == State::MUST_ROLL) {
        saveState();
        startDieRoll();
    } else if (st == State::REMOVE_RING && core.mode[t] == MODE_HUM) {
        if (clicked >= 0 && core.ring[clicked] == t) {
            int res = anim.type != Anim::NONE ? anim.resumeP : t;
            saveState();
            core.state = State::ANIM_FLASH;
            flashTimer = 0;
            anim = Anim();
            anim.type = Anim::RING_FLASH;
            anim.node = clicked;
            anim.res = res;
        }
    } else if (st == State::ROW_SELECT && core.mode[t] == MODE_HUM) {
        if (anim.type == Anim::ROW_SELECT && anim.fullLine.size() >= 5) {
            const Line f = anim.fullLine;
            const int resume = anim.resumeP;
            if (clicked == f[0]) {
                saveState();
                flashRow(subLine(f, 0), resume, false);
            } else if (clicked == f[f.size() - 1]) {
                saveState();
                flashRow(subLine(f, f.size() - 5), resume, false);
            }
        }
    } else if (st == State::GOLD_SELECT && core.mode[t] == MODE_HUM) {
        bool handled = false;
        if (clicked >= 0 && core.disk[clicked] != NONE) {
            for (const Line& l : core.checkLines(4)) {
                if (l.contains(clicked)) {
                    saveState();
                    flashRow(l, -1, true);
                    handled = true;
                    break;
                }
            }
        }
        if (!handled) {
            saveState();
            nextTurn();
        }
    } else if (core.mode[t] == MODE_HUM && core.placement[t] == 0) {
        if (st == State::PLACEMENT) {
            if (clicked >= 0 && core.ring[clicked] == NONE) {
                saveState();
                core.ring[clicked] = (int8_t)t;
                core.ringsToPlace[t]--;
                nextTurn();
            }
        } else if (st == State::MOVEMENT) {
            int ringNode = nodeAt(x, y, RING_RADIUS);
            if (ringNode >= 0 && core.ring[ringNode] == t) {
                if (selectedRing != ringNode) {
                    saveState();
                    if (selectedRing >= 0) core.disk[selectedRing] = NONE;
                    selectedRing = ringNode;
                    core.disk[ringNode] = (int8_t)t;
                }
            } else if (selectedRing >= 0 && clicked >= 0) {
                MoveList ml;
                core.validMoves(selectedRing, ml);
                if (ml.contains(clicked)) {
                    saveState();
                    int from = selectedRing;
                    selectedRing = -1;
                    startMove(from, clicked);
                } else {
                    neinTimer = 40;
                    neinX = x;
                    neinY = y;
                }
            }
        }
    } else if (core.isAiTurn() && (st == State::PLACEMENT || st == State::MOVEMENT)) {
        if (!job) startAiJob(false); // manueller Modus: Klick loest den naechsten KI-Zug aus
    }
    (void)g;
}

void Game::mouseMove(float x, float y) {
    mouseX = x;
    mouseY = y;
    if (draggingVolume) {
        setVolumeFromX(x);
        return;
    }
    if (core.state == State::START_MENU && !tut.active) {
        for (int i = 0; i < 4; i++)
            if (layout::menuInput(i).contains(x, y)) {
                focusedInput = i;
                break;
            }
    }
}

void Game::mouseUp() { draggingVolume = false; }

void Game::textInput(const char* utf8) {
    if (core.state != State::START_MENU || tut.active || focusedInput < 0 || !utf8) return;
    std::string& name = playerNames[focusedInput];
    const unsigned char* s = (const unsigned char*)utf8;
    while (*s) {
        int len = 1;
        if ((*s & 0xE0) == 0xC0)
            len = 2;
        else if ((*s & 0xF0) == 0xE0)
            len = 3;
        else if ((*s & 0xF8) == 0xF0)
            len = 4;
        if (utf8Count(name) >= 9) break;
        bool printable = *s >= 0x20 && *s != 0x7F;
        std::string cp;
        for (int i = 0; i < len && s[i]; i++) cp.push_back((char)s[i]);
        if (printable && (int)cp.size() == len) name += cp;
        s += cp.size();
    }
}

void Game::backspace() {
    if (core.state != State::START_MENU || tut.active || focusedInput < 0) return;
    utf8PopBack(playerNames[focusedInput]);
}

// ---------------------------------------------------------------------------------------------
// Hinweistext unten (update_instructions)
// ---------------------------------------------------------------------------------------------
std::string Game::instructionText() const {
    const auto& tr = layout::TR[lang];
    std::string s;
    switch (core.state) {
    case State::GAME_OVER: s = std::string(tr.over) + ". " + tr.restart; break;
    case State::PLACEMENT: {
        s = tr.place;
        size_t pos = s.find('#');
        if (pos != std::string::npos) s.replace(pos, 1, std::to_string(5 - core.ringsToPlace[core.turn]));
        break;
    }
    case State::MOVEMENT: s = tr.move; break;
    case State::MUST_ROLL: s = tr.roll; break;
    case State::REMOVE_RING: s = tr.rem; break;
    case State::GOLD_SELECT: s = tr.gold; break;
    case State::ROW_SELECT: s = tr.row; break;
    case State::ANIM_MOVE:
    case State::ANIM_FLASH:
    case State::ANIM_DIE:
    case State::ANIM_ROW_GLIDE:
    case State::ANIM_RING_GLIDE:
    case State::SIMULATING: s = tr.proc; break;
    default: break;
    }
    if ((core.state == State::PLACEMENT || core.state == State::MOVEMENT || core.state == State::MUST_ROLL) &&
        core.isAiTurn() && !automated)
        s += tr.next;
    return s;
}

} // namespace quansh
