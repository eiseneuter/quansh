// Tutorial: die 17 Schritte (0-16) des Originals mit denselben Texten und Stellungen.
//
// Gegenueber dem Python-Stand behoben bzw. so umgesetzt, wie es dort erkennbar gedacht war:
//  - Zustand wird beim Start/Verlassen vollstaendig zurueckgesetzt (kein Haengen beim zweiten Durchlauf,
//    wenn man mitten in einer Animation ins Menue ging).
//  - Waehrend Animationen, Wuerfelwurf und Blinken werden Klicks ignoriert (kein doppeltes Starten
//    eines Zugs, kein Ueberspringen des Wuerfelergebnisses).
//  - Schritt 1 zeigt die erlaubten Zielfelder wirklich an (show_move_markers wurde gesetzt, aber im
//    Zustand TUTORIAL nie gezeichnet).
//  - Zweispieler-Schritt 9: der uebersprungene eigene Stein wird direkt zur Gegnerfarbe (kein weisses
//    Aufblitzen); ab Schritt 10 ("3-Spieler-Runde") erscheint der dritte Spieler auch in der Seitenleiste.
//  - Lange Texte werden umbrochen statt rechts abgeschnitten; "(Klick fuer Weiter)" zeigt an, wann ein
//    Klick erwartet wird; nach zwei Fehlklicks wird das gesuchte Feld markiert.
#include "game.h"
#include "layout.h"
#include <algorithm>
#include <cmath>

namespace quansh {

static int N(int q, int r) { return grid().at(q, r); }

static void setRing(Core& c, int p, int q, int r) {
    int n = N(q, r);
    if (n >= 0) c.ring[n] = (int8_t)p;
}
static void setDisk(Core& c, int p, int q, int r) {
    int n = N(q, r);
    if (n >= 0) c.disk[n] = (int8_t)p;
}

void Game::startTutorial() {
    cancelAi();
    Tutorial fresh;
    for (int i = 0; i < 4; i++) {
        fresh.savedModes[i] = core.mode[i];
        fresh.savedNames[i] = playerNames[i];
    }
    fresh.savedMarkers = showMoveMarkers;
    tut = std::move(fresh);
    tut.active = true;

    core.state = State::TUTORIAL;
    core.mode[0] = core.mode[1] = MODE_HUM;
    core.mode[2] = core.mode[3] = MODE_NON;
    core.active.clear();
    core.active.push(0);
    core.active.push(1);
    core.turn = 1;
    core.twoPlayerStart = true;
    for (int i = 0; i < 4; i++) {
        core.ringsToPlace[i] = i < 2 ? 4 : 0;
        core.ringsRemoved[i] = 0;
        core.placement[i] = 0;
        core.pendingWhite[i].clear();
        core.dice[i] = FACE_NONE;
    }
    core.clearBoard();
    anim = Anim();
    history.clear();
    selectedRing = -1;
    showMoveMarkers = false;
    neinTimer = 0;
    focusedInput = -1;
    tutSetupStep(0);
}

void Game::endTutorial() {
    for (int i = 0; i < 4; i++) {
        core.mode[i] = tut.savedModes[i];
        playerNames[i] = tut.savedNames[i];
        core.ringsRemoved[i] = 0;
        core.pendingWhite[i].clear();
        core.dice[i] = FACE_NONE;
    }
    showMoveMarkers = tut.savedMarkers;
    tut = Tutorial();
    core.clearBoard();
    core.state = State::START_MENU;
    neinTimer = 0;
}

bool Game::tutBusy() const {
    return tut.anim.type != 0 || tut.dice.active || tut.blinkCount > 0 || tut.rowGlide.active ||
           tut.pendingRingGlide.active || tut.delayed.active || tut.pendingQPlace;
}

void Game::tutFinishStep(double delayMs) {
    tut.waitClick = true;
    tut.waitUntil = delayMs > 0 ? clockMs + delayMs : 0;
}

void Game::tutNope(float x, float y) {
    neinTimer = 40;
    neinX = x;
    neinY = y;
    tut.wrongClicks++;
}

void Game::tutStartMove(int p, int start, int end, std::function<void()> onDone, bool placeDisk) {
    if (start < 0 || end < 0 || start == end) return;
    const Grid& g = grid();
    if (placeDisk) core.disk[start] = (int8_t)p;
    Tutorial::MoveAnim a;
    a.type = 1;
    a.p = p;
    a.x = (float)g.x[start];
    a.y = (float)g.y[start];
    a.start = start;
    a.end = end;
    core.flipsBetween(start, end, a.flips);
    tut.anim = a;
    tut.animDone = std::move(onDone);
    core.ring[start] = NONE;
}

void Game::tutStartRingGlide(int node, int p, std::function<void()> onDone) {
    if (node < 0) return;
    const Grid& g = grid();
    SmallVec<4> list;
    int startY;
    sidebarLayout(list, startY);
    int idx = std::max(0, list.indexOf(p));
    Tutorial::MoveAnim a;
    a.type = 2;
    a.p = p;
    a.x = (float)g.x[node];
    a.y = (float)g.y[node];
    a.tx = (float)(70 + core.ringsRemoved[p] * 85);
    a.ty = (float)(startY + idx * (148 + 15) + 85);
    tut.anim = a;
    tut.animDone = std::move(onDone);
    core.ring[node] = NONE;
}

// ---------------------------------------------------------------------------------------------
// Schritte
// ---------------------------------------------------------------------------------------------
void Game::tutSetupStep(int step) {
    Tutorial& t = tut;
    t.step = step;
    t.waitClick = false;
    t.waitUntil = 0;
    t.req = TutReq::NONE;
    t.reqStart = t.reqEnd = -1;
    t.reqLine.clear();
    t.selected = -1;
    t.lineProg = 0;
    t.blinkLine.clear();
    t.blinkCount = 0;
    t.anim = Tutorial::MoveAnim();
    t.animDone = nullptr;
    t.blinkDashboard = false;
    t.dice.active = false;
    t.rowGlide.active = false;
    t.rowGlide.onDone = nullptr;
    t.pendingRingGlide.active = false;
    t.delayed.active = false;
    t.delayed.fn = nullptr;
    t.pendingQPlace = false;
    t.ownFlipTo = WHITE;
    t.wrongClicks = 0;
    for (int i = 0; i < 4; i++) {
        core.dice[i] = FACE_NONE;
        core.pendingWhite[i].clear();
    }
    core.mode[2] = step >= 10 ? MODE_AI : MODE_NON; // ab der "3-Spieler-Runde" dritten Spieler zeigen

    auto text = [&](const char* eng, const char* ger) {
        t.eng = eng;
        t.ger = ger;
    };
    auto ownStonesGap = [&]() {
        core.clearBoard();
        setRing(core, 1, -2, -1);
        setDisk(core, 1, -1, -1);
        setDisk(core, 1, 1, -1);
    };

    switch (step) {
    case 0:
        core.clearBoard();
        t.ringsPlaced = t.qRingsPlaced = 0;
        text("We will place our 4 rings one after another on the board. You can move with any ring.",
             "Wir platzieren nacheinander alle unsere 4 Ringe auf dem Spielfeld. Du kannst mit jedem Ring ziehen.");
        t.req = TutReq::PLACE_ALT;
        break;
    case 1:
        core.clearBoard();
        setRing(core, 0, -2, 3);
        setRing(core, 1, -2, 0);
        text("Place a stone in one of your rings and move the ring in any direction.",
             "Lege einen Stein in einen der Ringe und ziehe mit dem Ring in eine beliebige Richtung.");
        // Quansh macht es zuerst vor
        t.delayed.active = true;
        t.delayed.at = clockMs + 700;
        t.delayed.fn = [this]() { tutStartMove(0, N(-2, 3), N(-1, 3), nullptr); };
        t.req = TutReq::STEP1_PLAYER;
        t.reqStart = N(-2, 0);
        break;
    case 2:
        core.clearBoard();
        setRing(core, 0, 2, 0);
        setRing(core, 1, -2, 0);
        text("You can also move further for tactical reasons. But rings block your path. Jump directly in front of my ring.",
             "Du kannst auch taktisch weiter ziehen. Aber Ringe blockieren deinen Weg. Springe direkt an meinen Ring.");
        t.req = TutReq::FIXED_MOVE;
        t.reqStart = N(-2, 0);
        t.reqEnd = N(1, 0);
        break;
    case 3:
        core.clearBoard();
        setRing(core, 0, 2, 3);
        setRing(core, 1, -2, 0);
        text("We try to place 5 stones in a row. That is our goal.",
             "Wir versuchen 5 Steine in einer Reihe zu platzieren. Das ist unser Ziel.");
        t.req = TutReq::LINE_DUAL;
        t.reqStart = N(-2, 0);
        t.lineProg = t.lineProgQ = 0;
        break;
    case 4: {
        core.clearBoard();
        setRing(core, 0, -2, 3);
        setRing(core, 1, 2, 0);
        for (int q = -2; q <= 2; q++) setDisk(core, 0, q, 3);
        for (int q = -2; q <= 1; q++) setDisk(core, 1, q, 0);
        text("You should prevent other players from completing their row. I jumped over one of your stones.",
             "Du solltest verhindern, dass andere Spieler Ihre Reihe vollmachen. Ich habe einen deiner Steine übersprungen.");
        // Quansh kreuzt die Reihe des Spielers und vollendet dabei die eigene
        t.delayed.active = true;
        t.delayed.at = clockMs + 900;
        t.delayed.fn = [this]() {
            auto after = [this]() {
                int cross = N(1, 0);
                if (cross >= 0) core.disk[cross] = 0;
                std::vector<int> line;
                for (int q = 2; q >= -2; q--) line.push_back(N(q, 3));
                tut.blinkLine = line;
                tut.blinkCount = 6;
                tut.blinkTimer = clockMs;
                tut.rowGlide.active = true;
                tut.rowGlide.line = line;
                tut.rowGlide.idx = 0;
                tut.rowGlide.hasPos = false;
                tut.rowGlide.onDone = [this]() {
                    int ringNode = N(2, -1);
                    if (ringNode >= 0 && core.ring[ringNode] == 0) {
                        tut.pendingRingGlide.active = true;
                        tut.pendingRingGlide.at = clockMs + 1200;
                        tut.pendingRingGlide.node = ringNode;
                        tut.pendingRingGlide.p = 0;
                    } else
                        tutFinishStep();
                };
            };
            tutStartMove(0, N(-2, 3), N(2, -1), after, false);
        };
        break;
    }
    case 5:
        core.clearBoard();
        setRing(core, 1, -3, 0);
        for (int q = -2; q <= 1; q++) setDisk(core, 0, q, 0);
        text("You can also steal whole rows. This is good to get stones faster. Jump over my stones.",
             "Du kannst auch ganze Reihen klauen. Das ist gut um schneller an Steine zu kommen. Springe über meine Steine.");
        t.req = TutReq::JUMP_LINE;
        t.reqStart = N(-3, 0);
        t.reqEnd = N(2, 0);
        break;
    case 6:
        core.clearBoard();
        if (t.prevRingPos < 0) t.prevRingPos = N(2, 0);
        core.ring[t.prevRingPos] = 1;
        text("You completed a 5-row, now you must remove a ring of your choice from the board.",
             "Du hast eine 5-er Reihe voll, nun musst du einen Ring deiner Wahl vom Spielfeld entfernen.");
        t.req = TutReq::REMOVE_RING;
        break;
    case 7:
        text("The first to remove 3 rings wins.", "Wer als erstes 3 Ringe aus dem Spiel entfernt hat, hat gewonnen.");
        t.blinkDashboard = true;
        t.waitClick = true;
        break;
    case 8:
        ownStonesGap();
        text("Sometimes you must jump over your own stones. In a 2-player game those stones turn to the opponent's color.",
             "Manchmal musst du über deine eigenen Steine springen. Im Zweispielermodus werden diese Steine zur Gegnerfarbe.");
        t.waitClick = true;
        break;
    case 9:
        ownStonesGap();
        text("Jump over your own stone. Important: you can only jump into the first gap.",
             "Springe über deinen eigenen Stein. Wichtig: man kann immer nur in die erste Lücke springen.");
        t.req = TutReq::GAP_MOVE;
        t.reqStart = N(-2, -1);
        t.reqEnd = N(0, -1);
        t.ownFlipTo = 0; // Zweispielermodus: eigener Stein wird zur Gegnerfarbe
        break;
    case 10:
        ownStonesGap();
        setRing(core, 0, 3, 2);
        setRing(core, 2, -3, 2);
        text("Now we are in a three-player game, jump over your own stone again.",
             "Jetzt sind wir in einer 3-Spieler Runde, springe noch einmal über dein eigenen Stein.");
        t.req = TutReq::GAP_MOVE_WHITE;
        t.reqStart = N(-2, -1);
        t.reqEnd = N(0, -1);
        break;
    case 11:
        text("The dice rolls the color for the white place holders. It shows 'A', this means you have to skip.",
             "Der Würfel würfelt die Farbe für die weißen Platzhalter. Er zeigt 'A', das bedeutet Aussetzen.");
        t.dice.active = true;
        t.dice.end = clockMs + 2000;
        t.dice.next = clockMs;
        t.dice.target = FACE_A;
        t.waitClick = true;
        t.waitUntil = t.dice.end;
        break;
    case 12:
        text("You cannot place while you have white stones. Click to roll again, when it's your turn.",
             "Du kannst nicht setzen, solang es weiße Steine von Dir gibt. Klick um noch einmal zu würfeln, wenn du dran bist.");
        core.dice[1] = FACE_A;
        t.waitClick = true;
        break;
    case 13: {
        setRing(core, 1, 0, -1);
        setDisk(core, 1, -2, -1);
        setDisk(core, 1, 1, -1);
        int qr = N(3, 2);
        if (qr >= 0) core.ring[qr] = NONE;
        int wn = N(-1, -1);
        if (wn >= 0) {
            core.disk[wn] = WHITE;
            core.pendingWhite[1].push_back(wn);
        }
        setRing(core, 0, -3, 3);
        for (int q = -2; q <= 1; q++) setDisk(core, 0, q, 3);
        text("You were lucky, your own color was rolled. Jump over your next stone.",
             "Glück gehabt, deine eigene Farbe wurde gewürfelt. Springe über deinen nächsten Stein.");
        t.dice.active = true;
        t.dice.end = clockMs + 2000;
        t.dice.next = clockMs;
        t.dice.target = FACE_GREEN;
        t.req = TutReq::NEXT_STONE;
        t.reqStart = N(0, -1);
        t.reqEnd = N(2, -1);
        break;
    }
    case 14:
        text("Gold means you can (but do not have to) remove an opponent's 4-row. Try it on mine.",
             "Gold bedeutet, du kannst (aber musst nicht) eine 4-er Reihe eines Gegners entfernen. Probiere es bei meiner.");
        setRing(core, 0, -3, 3);
        for (int q = -2; q <= 1; q++) {
            setDisk(core, 0, q, 3);
            t.reqLine.push_back(N(q, 3));
        }
        core.dice[1] = FACE_G;
        t.req = TutReq::REMOVE_LINE;
        break;
    case 15:
        text("That's basically it. You must anticipate your opponent's possible moves and constantly adapt your tactics.",
             "Das ist eigentlich alles. Du musst mögliche Züge deiner Gegner voraussehen und deine Taktik ständig anpassen.");
        t.waitClick = true;
        break;
    default:
        text("Try to shield your lines with your rings or block opponents. Have fun!",
             "Versuche auch deine Linien mit deinen Ringen abzuschirmen oder Gegner zu blocken. Viel Spaß!");
        t.waitClick = true;
        break;
    }
}

// ---------------------------------------------------------------------------------------------
// Ablauf je Logikschritt
// ---------------------------------------------------------------------------------------------
void Game::tutUpdate() {
    const Grid& g = grid();
    Tutorial& t = tut;
    const double now = clockMs;

    if (t.anim.type == 1) {
        auto& d = t.anim;
        float tx = (float)g.x[d.end], ty = (float)g.y[d.end];
        float dx = tx - d.x, dy = ty - d.y;
        float dist = std::hypot(dx, dy);
        for (int i = 0; i < d.flips.size(); i++) {
            if (d.flipped[i]) continue;
            int n = d.flips[i];
            float nodeDist = std::hypot(tx - g.x[n], ty - g.y[n]);
            if (dist <= nodeDist + 5) {
                if (core.disk[n] == d.p) {
                    core.disk[n] = t.ownFlipTo;
                    if (t.ownFlipTo == WHITE) core.pendingWhite[d.p].push_back(n);
                } else {
                    if (core.disk[n] == WHITE) core.clearWhiteFromPending(n);
                    core.disk[n] = (int8_t)d.p;
                }
                d.flipped[i] = true;
            }
        }
        if (dist < ANIM_SPEED) {
            core.disk[d.end] = NONE;
            core.ring[d.end] = (int8_t)d.p;
            d.type = 0;
            if (t.animDone) {
                auto cb = std::move(t.animDone);
                t.animDone = nullptr;
                cb();
            }
        } else {
            d.x += dx / dist * ANIM_SPEED;
            d.y += dy / dist * ANIM_SPEED;
        }
        return;
    }
    if (t.anim.type == 2) {
        auto& d = t.anim;
        float dx = d.tx - d.x, dy = d.ty - d.y;
        float dist = std::hypot(dx, dy);
        if (dist < ANIM_SPEED) {
            core.ringsRemoved[d.p]++;
            d.type = 0;
            if (t.animDone) {
                auto cb = std::move(t.animDone);
                t.animDone = nullptr;
                cb();
            }
        } else {
            d.x += dx / dist * ANIM_SPEED;
            d.y += dy / dist * ANIM_SPEED;
        }
        return;
    }

    if (t.delayed.active) {
        if (now >= t.delayed.at) {
            t.delayed.active = false;
            auto fn = std::move(t.delayed.fn);
            t.delayed.fn = nullptr;
            if (fn) fn();
        }
        return;
    }

    if (t.dice.active) {
        if (now >= t.dice.end) {
            core.dice[1] = (int8_t)t.dice.target;
            if (t.dice.target == FACE_GREEN) {
                for (int n : core.pendingWhite[1]) core.disk[n] = 1;
                core.pendingWhite[1].clear();
            }
            t.dice.active = false;
        } else if (now >= t.dice.next) {
            core.dice[1] = (int8_t)rng.randint(0, 5);
            t.dice.next = now + 120;
        }
        return;
    }

    if (t.blinkCount > 0) {
        if (now - t.blinkTimer > 250) {
            t.blinkTimer = now;
            t.blinkCount--;
            if (t.blinkCount <= 0) t.blinkLine.clear();
        }
        return;
    }

    if (t.rowGlide.active) {
        auto& d = t.rowGlide;
        if (d.idx >= (int)d.line.size()) {
            d.active = false;
            if (d.onDone) {
                auto cb = std::move(d.onDone);
                d.onDone = nullptr;
                cb();
            } else
                tutFinishStep();
            return;
        }
        int cur = d.line[d.idx];
        if (cur < 0 || core.disk[cur] == NONE) {
            d.idx++;
            d.hasPos = false;
            return;
        }
        if (!d.hasPos) {
            d.x = (float)g.x[cur];
            d.y = (float)g.y[cur];
            d.hasPos = true;
        }
        float dx = layout::BOWL_X - d.x, dy = layout::BOWL_Y - d.y;
        float dist = std::hypot(dx, dy);
        const float spd = ANIM_SPEED * 2.5f;
        if (dist < spd) {
            core.disk[cur] = NONE;
            d.hasPos = false;
            d.idx++;
        } else {
            d.x += dx / dist * spd;
            d.y += dy / dist * spd;
        }
        return;
    }

    if (t.pendingRingGlide.active) {
        if (now >= t.pendingRingGlide.at) {
            t.pendingRingGlide.active = false;
            tutStartRingGlide(t.pendingRingGlide.node, t.pendingRingGlide.p, [this]() { tutFinishStep(); });
        }
        return;
    }

    if (t.pendingQPlace) {
        if (now >= t.qPlaceAt) {
            SmallVec<NODE_COUNT> empties;
            for (int i = 0; i < NODE_COUNT; i++)
                if (core.ring[i] == NONE && core.disk[i] == NONE) empties.push(i);
            if (!empties.empty()) {
                core.ring[empties[rng.randint(0, empties.size() - 1)]] = 0;
                t.qRingsPlaced++;
            }
            t.pendingQPlace = false;
            if (t.ringsPlaced >= 4 && t.qRingsPlaced >= 4) tutFinishStep();
        }
        return;
    }
}

// ---------------------------------------------------------------------------------------------
// Klicks
// ---------------------------------------------------------------------------------------------
// Ring des Spielers waehlen (legt den Stein hinein). true = gewaehlt.
bool Game::tutSelectRing(int startNode, float x, float y, bool nopeOnMiss) {
    const Grid& g = grid();
    if (startNode >= 0 && core.ring[startNode] == 1 && std::hypot(g.x[startNode] - x, g.y[startNode] - y) < RING_RADIUS) {
        core.disk[startNode] = 1;
        tut.selected = startNode;
        return true;
    }
    if (nopeOnMiss) {
        int clicked = nodeAt(x, y, RING_RADIUS);
        if (!(clicked >= 0 && core.ring[clicked] == 1)) tutNope(x, y);
    }
    return false;
}

void Game::tutClick(float x, float y) {
    const Grid& g = grid();
    Tutorial& t = tut;
    if (x < layout::SIDEBAR_W) return;

    if (t.waitClick) {
        if (clockMs < t.waitUntil || tutBusy()) return;
        t.waitClick = false;
        t.waitUntil = 0;
        if (t.step >= 16) {
            endTutorial();
            return;
        }
        tutSetupStep(t.step + 1);
        return;
    }
    if (tutBusy()) return;

    auto isEmpty = [&](int n) { return n >= 0 && core.ring[n] == NONE && core.disk[n] == NONE; };
    auto hits = [&](int n, float radius) { return n >= 0 && std::hypot(g.x[n] - x, g.y[n] - y) < radius; };

    switch (t.req) {
    case TutReq::PLACE_ALT: {
        int node = nodeAt(x, y, NODE_RADIUS);
        if (isEmpty(node) && t.ringsPlaced < 4) {
            core.ring[node] = 1;
            t.ringsPlaced++;
            if (t.qRingsPlaced < 4) {
                t.pendingQPlace = true;
                t.qPlaceAt = clockMs + 1000;
            } else if (t.ringsPlaced >= 4)
                tutFinishStep();
        } else
            tutNope(x, y);
        break;
    }
    case TutReq::STEP1_PLAYER: {
        if (t.selected < 0) {
            tutSelectRing(t.reqStart, x, y);
            break;
        }
        int target = nodeAt(x, y, NODE_RADIUS);
        bool allowed = false;
        for (int d = 0; d < 6; d++)
            if (g.nb[t.selected][d] == target && isEmpty(target)) allowed = true;
        if (allowed)
            tutStartMove(1, t.selected, target, [this]() {
                tut.selected = -1;
                tutFinishStep();
            });
        else
            tutNope(x, y);
        break;
    }
    case TutReq::FIXED_MOVE:
    case TutReq::GAP_MOVE:
    case TutReq::GAP_MOVE_WHITE:
    case TutReq::NEXT_STONE: {
        if (t.selected < 0) {
            tutSelectRing(t.reqStart, x, y);
            break;
        }
        if (!(isEmpty(t.reqEnd) && hits(t.reqEnd, NODE_RADIUS))) {
            tutNope(x, y);
            break;
        }
        const TutReq req = t.req;
        const int start = t.reqStart, end = t.reqEnd;
        tutStartMove(1, start, end, [this, req, start, end]() {
            const Grid& gg = grid();
            tut.selected = -1;
            if (req == TutReq::GAP_MOVE) {
                int n = N(-1, -1);
                if (n >= 0) core.disk[n] = 0;
                core.pendingWhite[1].clear();
                tutFinishStep();
            } else if (req == TutReq::GAP_MOVE_WHITE) {
                int n = N(-1, -1);
                core.pendingWhite[1].clear();
                if (n >= 0) {
                    core.disk[n] = WHITE;
                    core.pendingWhite[1].push_back(n);
                }
                tutFinishStep();
            } else if (req == TutReq::NEXT_STONE) {
                int dq = gg.q[end] > gg.q[start] ? 1 : (gg.q[end] < gg.q[start] ? -1 : 0);
                int dr = gg.r[end] > gg.r[start] ? 1 : (gg.r[end] < gg.r[start] ? -1 : 0);
                int jumped = gg.at(gg.q[start] + dq, gg.r[start] + dr);
                core.pendingWhite[1].clear();
                if (jumped >= 0) {
                    core.disk[jumped] = WHITE;
                    core.pendingWhite[1].push_back(jumped);
                }
                tut.dice.active = true;
                tut.dice.end = clockMs + 2000;
                tut.dice.next = clockMs;
                tut.dice.target = FACE_G;
                tutFinishStep(2000);
            } else
                tutFinishStep();
        });
        break;
    }
    case TutReq::LINE_DUAL: {
        if (t.lineProg >= 4) {
            if (t.lineProgQ >= 4) tutFinishStep();
            break;
        }
        const int start = N(-2 + t.lineProg, 0), end = N(-2 + t.lineProg + 1, 0);
        if (t.selected < 0) {
            tutSelectRing(start, x, y);
            break;
        }
        if (!hits(end, NODE_RADIUS)) {
            tutNope(x, y);
            break;
        }
        tutStartMove(1, start, end, [this]() {
            tut.lineProg++;
            tut.selected = -1;
            tut.wrongClicks = 0;
            tut.reqStart = N(-2 + std::min(tut.lineProg, 4), 0);
            if (tut.lineProgQ < 4) {
                // Quansh baut seine Reihe im Gegenzug weiter
                int qs = N(2 - tut.lineProgQ, 3), qe = N(2 - tut.lineProgQ - 1, 3);
                tutStartMove(0, qs, qe, [this]() {
                    tut.lineProgQ++;
                    if (tut.lineProg >= 4 && tut.lineProgQ >= 4) tutFinishStep();
                });
            } else if (tut.lineProg >= 4)
                tutFinishStep();
        });
        break;
    }
    case TutReq::JUMP_LINE: {
        if (t.selected < 0) {
            tutSelectRing(t.reqStart, x, y);
            break;
        }
        int target = nodeAt(x, y, NODE_RADIUS);
        if (target < 0 || target != t.reqEnd || !isEmpty(target)) {
            tutNope(x, y);
            break;
        }
        tutStartMove(1, t.reqStart, target, [this, target]() {
            std::vector<int> line;
            for (int q = -3; q <= 1; q++) {
                int n = N(q, 0);
                if (n >= 0) {
                    core.disk[n] = 1;
                    line.push_back(n);
                }
            }
            core.disk[target] = NONE;
            tut.blinkLine = line;
            tut.blinkCount = 6;
            tut.blinkTimer = clockMs;
            tut.rowGlide.active = true;
            tut.rowGlide.line = line;
            tut.rowGlide.idx = 0;
            tut.rowGlide.hasPos = false;
            tut.rowGlide.onDone = nullptr;
            tut.prevRingPos = target;
            tut.selected = -1;
        });
        break;
    }
    case TutReq::REMOVE_RING: {
        int node = nodeAt(x, y, RING_RADIUS);
        if (node >= 0 && core.ring[node] == 1)
            tutStartRingGlide(node, 1, [this]() { tutFinishStep(); });
        else
            tutNope(x, y);
        break;
    }
    case TutReq::REMOVE_LINE: {
        int node = nodeAt(x, y, NODE_RADIUS);
        if (node >= 0 && std::find(t.reqLine.begin(), t.reqLine.end(), node) != t.reqLine.end()) {
            // wie im Spiel: Reihe blinkt kurz und wandert dann in die Schale
            t.blinkLine = t.reqLine;
            t.blinkCount = 4;
            t.blinkTimer = clockMs;
            t.rowGlide.active = true;
            t.rowGlide.line = t.reqLine;
            t.rowGlide.idx = 0;
            t.rowGlide.hasPos = false;
            t.rowGlide.onDone = nullptr;
            t.req = TutReq::NONE;
        } else {
            tutNope(x, y);
            if (t.wrongClicks >= 2) t.blinkLine = t.reqLine; // Hilfestellung
        }
        break;
    }
    default: break;
    }
}

} // namespace quansh
