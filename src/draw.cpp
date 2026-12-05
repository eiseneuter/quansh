// Darstellung - entspricht draw() / draw_start_menu() des Originals.
#include "audio.h"
#include "game.h"
#include "layout.h"
#include <algorithm>
#include <cmath>

namespace quansh {
using gfx::Color;

static const Color WHITE_C(255, 255, 255), BLACK_C(65, 65, 65), GRAY_C(235, 245, 255), GOLD_C(255, 215, 0);
static const Color QUA_C(110, 110, 110), NSH_C(226, 226, 226);
static const Color BTN_C(93, 113, 168), BTN_ACTIVE_C(178, 207, 255), GREEN_C(0, 200, 0), RED_C(226, 34, 34);

static const double PI = 3.14159265358979323846;

static bool blink250(double ms) { return ((long long)(ms / 250.0)) % 2 == 0; }

static Color diskColor(int8_t d) { return d == WHITE ? WHITE_C : PLAYER_COLORS[d]; }

void Game::draw3dDisk(float x, float y, Color c, float radius) {
    auto dark = [](int v) { return (Uint8)std::max(0, v - 70); };
    auto light = [](int v) { return (Uint8)std::min(255, v + 90); };
    const float ir = std::floor(radius);
    gfx::circle(x + 2, y + 2, ir + 0.5f, Color(dark(c.r), dark(c.g), dark(c.b)));
    gfx::circle(x, y, ir + 0.5f, c);
    const float off = std::floor(ir / 2.5f);
    gfx::circle(x - off, y - off, std::floor(ir / 2.2f - 1e-4f) + 0.5f, Color(light(c.r), light(c.g), light(c.b)));
    const float off2 = std::floor(ir / 2.0f);
    gfx::circle(x - off2, y - off2, std::floor(ir / 5.0f) + 0.5f, WHITE_C);
    gfx::ring(x, y, ir + 0.5f, 1.0f, Color(30, 40, 60));
}

void Game::draw3dRing(float x, float y, Color c, float radius, float width) {
    gfx::ring(x, y, radius, width, c);
    gfx::ring(x, y, radius + 0.5f, 1.0f, BLACK_C);
    if (radius - width > 0) gfx::ring(x, y, radius - width + 0.5f, 1.0f, BLACK_C);
}

static void solidRing(float x, float y, Color c, float radius, float thickness) { gfx::ring(x, y, radius, thickness, c); }
static void aaCircle(float x, float y, float r, Color c, float width = 1.0f) { gfx::ring(x, y, r + 0.5f, width, c); }
static void aaFilled(float x, float y, float r, Color c) { gfx::circle(x, y, r + 0.5f, c); }
static void roundRect(const Rect& r, Color c, float radius) { gfx::roundRect((float)r.x, (float)r.y, (float)r.w, (float)r.h, radius, c); }
static void roundRectOutline(const Rect& r, Color c, float radius, float width) {
    gfx::roundRectOutline((float)r.x, (float)r.y, (float)r.w, (float)r.h, radius, width, c);
}
static void triangle(float x1, float y1, float x2, float y2, float x3, float y3, Color c) {
    float p[6] = {x1, y1, x2, y2, x3, y3};
    gfx::polygon(p, 3, c);
}

void Game::drawOutlinedName(const std::string& s, float x, float y, Color c) {
    static const int offs[8][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}, {0, -1}, {0, 1}, {-1, 0}, {1, 0}};
    const float px = std::max(1.0f, gfx::scale()) / gfx::scale(); // mindestens ein Bildschirmpixel
    for (auto& o : offs) gfx::text(gfx::F35, s, x + o[0] * px, y + o[1] * px, BLACK_C);
    gfx::text(gfx::F35, s, x, y, c);
}

static std::string ellipsize(const std::string& text, gfx::Font f, float maxW) {
    if (gfx::textWidth(f, text) <= maxW) return text;
    std::string t = text;
    while (!t.empty() && gfx::textWidth(f, t + "...") > maxW) {
        // ganzes UTF-8-Zeichen entfernen
        while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80) t.pop_back();
        if (!t.empty()) t.pop_back();
    }
    return t + "...";
}

static std::vector<std::string> wrapText(const std::string& text, gfx::Font f, float maxW) {
    std::vector<std::string> lines;
    std::string cur, word;
    auto flushWord = [&]() {
        if (word.empty()) return;
        std::string trial = cur.empty() ? word : cur + " " + word;
        if (!cur.empty() && gfx::textWidth(f, trial) > maxW) {
            lines.push_back(cur);
            cur = word;
        } else
            cur = trial;
        word.clear();
    };
    for (char ch : text) {
        if (ch == ' ')
            flushWord();
        else
            word.push_back(ch);
    }
    flushWord();
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

// ---------------------------------------------------------------------------------------------
// Hintergrund: Verlauf + Wellen. Fuellt das GESAMTE Fenster (keine schwarzen Balken).
// ---------------------------------------------------------------------------------------------
void Game::drawWater(double now) {
    const double t = now * 0.00025;
    const double cycle = std::fmod(now, 240000.0) / 240000.0;
    const double intensity = 1.0 + 0.4 * std::sin(cycle * PI * 2);
    const double shift = std::sin(cycle * PI * 4) * 0.2;
    const double horizon = 100;
    const double h = std::max((double)HEIGHT, (double)gfx::visBottom());
    const bool menu = core.state == State::START_MENU;
    const int startX = menu ? (int)std::floor(gfx::visLeft() / 60.0f) * 60 : layout::SIDEBAR_W;
    const int endX = (int)std::max((float)WIDTH, gfx::visRight()) + 60;
    static std::vector<float> pts;
    static std::vector<float> waves;

    for (int i = 0; i < 15; i++) {
        const double tl = i / 14.0;
        const double z = (i + 1) / 15.0;
        const double yBase = horizon + z * z * (h - horizon);
        const Color col((Uint8)(150 + (106 - 150) * tl), (Uint8)(200 + (150 - 200) * tl), (Uint8)(255 + (198 - 255) * tl));
        const double amp = z * 40 * intensity;
        const double freq = 0.005 + z * 0.01;
        pts.clear();
        waves.clear();
        for (int x = startX; x < endX; x += 60) {
            double w = std::sin(x * freq + t * (1.0 + shift + z)) * amp;
            w += std::sin(x * freq * 2.2 - t * (1.5 - shift)) * (amp * 0.4);
            w += std::sin(t * 0.7 + x * 0.003 + i) * (amp * 0.3);
            pts.push_back((float)x);
            pts.push_back((float)(yBase + w));
            waves.push_back((float)w);
        }
        const int n = (int)waves.size();
        if (n > 1) {
            gfx::polyline(pts.data(), n, col, 1.0f);
            const int alpha = (int)(15 + z * 60);
            for (int k = 0; k < n; k++) {
                if (waves[k] < -amp * 0.7) { // nur auf den Wellenkaemmen
                    double seed = pts[2 * k] * 0.123 + i * 0.77;
                    double pulse = std::sin(now * 0.001 + seed * 10);
                    if (pulse > 0.97) {
                        int s = std::max(1, (int)(z * 2.5));
                        gfx::circle(pts[2 * k], pts[2 * k + 1], s + 0.5f, Color(255, 255, 255, (Uint8)std::min(255, alpha + 150)));
                    }
                }
            }
        }
    }
}

void Game::drawBackground(double realMs) {
    const float l = gfx::visLeft(), r = gfx::visRight(), t = gfx::visTop(), b = gfx::visBottom();
    gfx::gradientV(l, t, r - l, b - t, Color(180, 210, 240), Color(100, 140, 190));
    drawWater(realMs);
    if (core.state != State::START_MENU)
        gfx::gradientV(l, t, layout::SIDEBAR_W - l, b - t, Color(130, 160, 200), Color(70, 100, 150));
}

// ---------------------------------------------------------------------------------------------
// Knoepfe oben links (Schliessen, Vollbild, Sprache, Lautstaerke, Titel)
// ---------------------------------------------------------------------------------------------
void Game::drawTopButtons() {
    roundRect(layout::CLOSE_BTN, BTN_C, 8);
    roundRect(layout::FULLSCREEN_BTN, BTN_C, 8);
    gfx::text(gfx::F20, "X", (float)layout::CLOSE_BTN.cx(), (float)layout::CLOSE_BTN.cy(), WHITE_C, gfx::CENTER);
    const Rect& f = layout::FULLSCREEN_BTN;
    const float ah = 10;
    const float tlx = f.x + 14.0f, tly = f.y + 10.0f, brx = f.x + f.w - 14.0f, bry = f.y + f.h - 10.0f;
    triangle(tlx, tly, tlx + ah, tly, tlx, tly + ah, WHITE_C);
    triangle(brx, bry, brx - ah, bry, brx, bry - ah, WHITE_C);
    triangle(brx, tly, brx - ah, tly, brx, tly + ah, WHITE_C);
    triangle(tlx, bry, tlx + ah, bry, tlx, bry - ah, WHITE_C);

    for (int i = 0; i < 2; i++) {
        const Rect& r = layout::LANG_BTNS[i];
        bool active = lang == i;
        roundRect(r, active ? BTN_ACTIVE_C : BTN_C, 8);
        if (active) roundRectOutline(r, BTN_C, 8, 1);
        gfx::text(gfx::F20, layout::LANG_CODES[i], (float)r.cx(), (float)r.cy(), active ? BLACK_C : WHITE_C, gfx::CENTER);
    }

    Rect prev, vol, next;
    volumeRects(prev, vol, next);
    roundRectOutline(vol, BTN_C, 6, 2);
    aaFilled((float)(vol.x + (int)(volume * vol.w)), (float)vol.cy(), (float)layout::VOLUME_KNOB_RADIUS, WHITE_C);
    triangle(prev.right() - 4.0f, prev.y + 2.0f, prev.x + 4.0f, (float)prev.cy(), prev.right() - 4.0f, prev.bottom() - 2.0f, BTN_C);
    triangle(next.x + 4.0f, next.y + 2.0f, next.right() - 4.0f, (float)next.cy(), next.x + 4.0f, next.bottom() - 2.0f, BTN_C);

    const std::string& track = audio::trackName();
    if (!track.empty()) {
        std::string name = core.state == State::START_MENU ? track : ellipsize(track, gfx::F14, 300.0f);
        gfx::text(gfx::F14, name, (float)layout::CLOSE_BTN.x, vol.bottom() + 8.0f, BLACK_C);
    }
}

// ---------------------------------------------------------------------------------------------
// Startmenue
// ---------------------------------------------------------------------------------------------
void Game::drawStartMenu() {
    const auto& tr = layout::TR[lang];
    const float qw = gfx::textWidth(gfx::F_HUGE, "QUA"), nw = gfx::textWidth(gfx::F_HUGE, "NSH");
    const float tw = qw + nw;
    gfx::text(gfx::F_HUGE, "QUA", WIDTH / 2 - tw / 2, 135, QUA_C);
    gfx::text(gfx::F_HUGE, "NSH", WIDTH / 2 - tw / 2 + qw, 135, NSH_C);

    drawTopButtons();

    static const char* modeNames[3] = {"AI", "Hum", "Non"};
    static const Mode modes[3] = {MODE_AI, MODE_HUM, MODE_NON};
    for (int i = 0; i < 4; i++) {
        const Rect rect = layout::menuInput(i);
        bool hovered = rect.contains(mouseX, mouseY), focused = focusedInput == i;
        roundRect(rect, PLAYER_COLORS[i], 10);
        std::string disp = playerNames[i];
        Color col = WHITE_C;
        bool placeholder = false;
        if (disp.empty() && !hovered && !focused) {
            disp = tr.name;
            col = Color(200, 200, 200);
            placeholder = true;
        }
        gfx::text(gfx::F20, disp, rect.x + 10.0f, rect.cy() - 15.0f, col);
        if ((hovered || focused) && ((long long)(clockMs / 500.0)) % 2 == 0) {
            float cw = placeholder ? 0.0f : gfx::textWidth(gfx::F20, disp);
            float cx = rect.x + 10.0f + cw + 2.0f;
            gfx::line(cx, rect.y + 15.0f, cx, rect.y + 45.0f, WHITE_C, 1.0f);
        }
        for (int j = 0; j < 3; j++) {
            const Rect btn = layout::menuModeBtn(i, j);
            bool active = core.mode[i] == modes[j];
            aaFilled((float)btn.cx(), (float)btn.cy(), 35, active ? BTN_ACTIVE_C : BTN_C);
            if (active) aaCircle((float)btn.cx(), (float)btn.cy(), 35, BTN_C, 1);
            gfx::text(gfx::F20, modeNames[j], (float)btn.cx(), (float)btn.cy(), active ? BLACK_C : WHITE_C, gfx::CENTER);
        }
    }

    roundRect(layout::TUTORIAL_BTN, BTN_C, 15);
    gfx::text(gfx::F20, tr.tutorial, (float)layout::TUTORIAL_BTN.cx(), (float)layout::TUTORIAL_BTN.cy(), WHITE_C, gfx::CENTER);
    roundRect(layout::START_BTN, BTN_C, 15);
    gfx::text(gfx::F20, tr.start, (float)layout::START_BTN.cx(), (float)layout::START_BTN.cy(), WHITE_C, gfx::CENTER);

    const std::string credit = "Quansh by Eisen © 2026 | Music by DICTVM / Eisen";
    const std::string yt = "youtube.com/@DictvmDub", web = "eisenvibe.vercel.app";
    const float h = gfx::textHeight(gfx::F14);
    const float creditW = gfx::textWidth(gfx::F14, credit), ytW = gfx::textWidth(gfx::F14, yt), webW = gfx::textWidth(gfx::F14, web);
    const float linkY = HEIGHT - h - 8;
    const float ytX = WIDTH - ytW - 10, webX = WIDTH - creditW - 10;
    gfx::text(gfx::F14, yt, ytX, linkY, BLACK_C);
    gfx::line(ytX, linkY + h - 2, ytX + ytW, linkY + h - 2, BLACK_C, 1.0f);
    gfx::text(gfx::F14, web, webX, linkY, BLACK_C);
    gfx::line(webX, linkY + h - 2, webX + webW, linkY + h - 2, BLACK_C, 1.0f);
    gfx::text(gfx::F14, credit, WIDTH - creditW - 10, linkY - h - 4, BLACK_C);
}

// ---------------------------------------------------------------------------------------------
// Spielbrett + Seitenleiste
// ---------------------------------------------------------------------------------------------
void Game::drawBoardScreen() {
    const Grid& g = grid();
    const auto& tr = layout::TR[lang];
    const State st = core.state;
    const double now = clockMs;

    drawTopButtons();
    roundRect(layout::INGAME_MENU, BTN_C, 8);
    gfx::text(gfx::F20, tr.menu, (float)layout::INGAME_MENU.cx(), (float)layout::INGAME_MENU.cy(), WHITE_C, gfx::CENTER);
    roundRect(layout::UNDO_BTN, BTN_C, 8);
    gfx::text(gfx::F20, tr.undo, (float)layout::UNDO_BTN.cx(), (float)layout::UNDO_BTN.cy(), WHITE_C, gfx::CENTER);

    // Optionen
    const char* labels[3] = {tr.ai, tr.mark, tr.conf};
    const bool states[3] = {showAiGame, showMoveMarkers, automated};
    for (int i = 0; i < 3; i++) {
        const Rect r = layout::optionRect(i);
        roundRect(r, BTN_C, 8);
        if (states[i]) roundRect(r.inflated(-4, -4), GREEN_C, 6);
        gfx::text(gfx::F20, labels[i], r.right() + 10.0f, r.y + 5.0f, BLACK_C);
        if (i == 2 && undoBlinkCount > 0 && undoBlinkCount % 2 != 0) {
            float tw = gfx::textWidth(gfx::F20, labels[i]);
            gfx::roundRectOutline(r.x - 5.0f, r.y - 5.0f, r.w + tw + 25.0f, r.h + 10.0f, 8, 3, WHITE_C);
        }
    }

    // Spielerkaesten
    SmallVec<4> list;
    int startY;
    sidebarLayout(list, startY);
    const int boxH = 148, spacing = 15;
    for (int idx = 0; idx < list.size(); idx++) {
        const int i = list[idx];
        const float y = (float)(startY + idx * (boxH + spacing));
        const Color col = PLAYER_COLORS[i];
        if (core.turn == i && st != State::GAME_OVER) gfx::roundRect(10, y - 10, 300, (float)boxH, 10, Color(255, 255, 255, 128));
        drawOutlinedName(displayName(i), 30, y, col);
        if (core.placement[i] != 0 && core.placement[i] <= 3) {
            static const Color medals[3] = {{255, 215, 0}, {192, 192, 192}, {205, 127, 50}};
            aaFilled(240, y + 85, 29, medals[core.placement[i] - 1]);
            aaCircle(240, y + 85, 29, BLACK_C, 2);
            gfx::text(gfx::F35, std::to_string(core.placement[i]), 240, y + 85, BLACK_C, gfx::CENTER);
        }
        if (debugAiInfo && core.mode[i] == MODE_AI) {
            static const char* tac[] = {"Chaos", "Front", "LOS", "Edge", "Harass"};
            static const char* beh[] = {"Offensiv", "Defensiv"};
            char buf[128];
            SDL_snprintf(buf, sizeof(buf), "Taktik: %s / %s", tac[core.tactic[i]], beh[core.behavior[i]]);
            gfx::text(gfx::F14, buf, 460, y, BLACK_C);
            SDL_snprintf(buf, sizeof(buf), "score: %.0f  malus: %.0f  total: %.0f", core.dbgScore[i], core.dbgMalus[i], core.dbgTotal[i]);
            gfx::text(gfx::F14, buf, 460, y + 18, BLACK_C);
        }
        for (int r = 0; r < 3; r++) {
            const float px = 70.0f + r * 85, py = y + 85;
            aaCircle(px, py, 35, WHITE_C);
            if (r < core.ringsRemoved[i]) {
                draw3dRing(px, py, col, RING_RADIUS, 8);
                if (tut.active && tut.blinkDashboard && i == 1 && blink250(now)) solidRing(px, py, WHITE_C, RING_RADIUS + 4, 3);
            }
        }
    }

    // Schale
    if (bowlTex)
        gfx::image(bowlTex, layout::BOWL_X - bowlW / 2, layout::BOWL_Y - bowlH / 2, (float)bowlW, (float)bowlH);

    // Schattierung der Dreiecke (Wuerfeloptik)
    {
        const Color shades[3] = {Color(255, 255, 255, 12), Color(0, 0, 0, 5), Color(0, 0, 0, 15)};
        for (int i = 0; i < NODE_COUNT; i++) {
            const int q = g.q[i], r = g.r[i];
            const int nr = g.at(q + 1, r), nd = g.at(q, r + 1), nur = g.at(q + 1, r - 1);
            if (nr >= 0 && nd >= 0) {
                int c = (((q - r) % 3) + 3) % 3;
                triangle((float)g.x[i], (float)g.y[i], (float)g.x[nr], (float)g.y[nr], (float)g.x[nd], (float)g.y[nd], shades[c]);
            }
            if (nr >= 0 && nur >= 0) {
                int c = (((q - r + 1) % 3) + 3) % 3;
                triangle((float)g.x[i], (float)g.y[i], (float)g.x[nr], (float)g.y[nr], (float)g.x[nur], (float)g.y[nur], shades[c]);
            }
        }
    }

    // Schriftzug rechts
    {
        static const char* chars[6] = {"Q", "U", "A", "N", "S", "H"};
        const int step = (HEIGHT - 200) / 5;
        for (int i = 0; i < 6; i++)
            gfx::text(gfx::F_VERT, chars[i], WIDTH - 200.0f, 100.0f + i * step, i < 3 ? QUA_C : NSH_C, gfx::CENTER);
    }

    // Gitterlinien
    for (int i = 0; i < NODE_COUNT; i++) {
        static const int d3[3][2] = {{1, 0}, {0, 1}, {-1, 1}};
        for (auto& d : d3) {
            int nb = g.at(g.q[i] + d[0], g.r[i] + d[1]);
            if (nb >= 0) gfx::line((float)g.x[i], (float)g.y[i], (float)g.x[nb], (float)g.y[nb], GRAY_C, 1.0f);
        }
    }

    // Zugmarkierungen
    auto marker = [&](int n) {
        aaFilled((float)g.x[n], (float)g.y[n], 10, WHITE_C);
        aaCircle((float)g.x[n], (float)g.y[n], 11, BLACK_C, 2);
    };
    if (showMoveMarkers && selectedRing >= 0 && st == State::MOVEMENT) {
        MoveList ml;
        core.validMoves(selectedRing, ml);
        for (int vm : ml) marker(vm);
    }
    if (tut.active && tut.selected >= 0 && tut.anim.type == 0) {
        if (tut.req == TutReq::STEP1_PLAYER) {
            for (int d = 0; d < 6; d++) {
                int n = g.nb[tut.selected][d];
                if (n >= 0 && core.ring[n] == NONE && core.disk[n] == NONE) marker(n);
            }
        } else if (tut.wrongClicks >= 2 && tut.reqEnd >= 0 && tut.req != TutReq::LINE_DUAL) {
            marker(tut.reqEnd); // Hilfestellung nach zwei Fehlklicks
        } else if (tut.wrongClicks >= 2 && tut.req == TutReq::LINE_DUAL) {
            int n = g.at(-2 + tut.lineProg + 1, 0);
            if (n >= 0) marker(n);
        }
    }

    // Knoten, Steine, Ringe
    const bool flashOn = (flashTimer / 10) % 2 == 0;
    for (int n = 0; n < NODE_COUNT; n++) {
        const float nx = (float)g.x[n], ny = (float)g.y[n];
        aaFilled(nx, ny, 8, Color(80, 120, 180));
        const int8_t dk = core.disk[n], rg = core.ring[n];
        if (dk != NONE) {
            bool gliding = st == State::ANIM_ROW_GLIDE && anim.type == Anim::ROW_FLASH && anim.glideIdx < anim.line.size() &&
                           anim.line[anim.glideIdx] == n;
            bool tutGliding = tut.active && tut.rowGlide.active && tut.rowGlide.hasPos && tut.rowGlide.idx < (int)tut.rowGlide.line.size() &&
                              tut.rowGlide.line[tut.rowGlide.idx] == n;
            if (!gliding && !tutGliding) draw3dDisk(nx, ny, diskColor(dk), DISK_RADIUS);
        }
        if (st == State::ANIM_FLASH && anim.type == Anim::ROW_FLASH && anim.line.contains(n) && flashOn)
            solidRing(nx, ny, WHITE_C, DISK_RADIUS + 8, 4);
        if (tut.active && !tut.blinkLine.empty() && std::find(tut.blinkLine.begin(), tut.blinkLine.end(), n) != tut.blinkLine.end() && blink250(now))
            solidRing(nx, ny, WHITE_C, DISK_RADIUS + 8, 3);
        if (st == State::ROW_SELECT && anim.type == Anim::ROW_SELECT && anim.fullLine.contains(n)) {
            solidRing(nx, ny, WHITE_C, DISK_RADIUS + 6, 2);
            if ((n == anim.fullLine[0] || n == anim.fullLine[anim.fullLine.size() - 1]) && blink250(now))
                solidRing(nx, ny, WHITE_C, DISK_RADIUS + 10, 4);
        }
        if (rg != NONE) {
            draw3dRing(nx, ny, PLAYER_COLORS[rg], RING_RADIUS, 8);
            if (st == State::REMOVE_RING && rg == core.turn && blink250(now)) solidRing(nx, ny, WHITE_C, RING_RADIUS + 4, 3);
            if (st == State::ANIM_FLASH && anim.type == Anim::RING_FLASH && anim.node == n && flashOn)
                solidRing(nx, ny, WHITE_C, RING_RADIUS + 4, 3);
            if (tut.active && !tutBusy() && !tut.waitClick && blink250(now)) {
                // Tutorial: den Ring hervorheben, der gewaehlt werden soll
                bool pick = tut.req == TutReq::REMOVE_RING && rg == 1;
                bool hint = tut.wrongClicks >= 2 && tut.selected < 0 && n == tut.reqStart;
                if (pick || hint) solidRing(nx, ny, WHITE_C, RING_RADIUS + 4, 3);
            }
        }
    }

    // Bewegte Teile
    if (tut.active && tut.anim.type != 0) draw3dRing(std::floor(tut.anim.x), std::floor(tut.anim.y), PLAYER_COLORS[tut.anim.p], RING_RADIUS, 8);
    if (tut.active && tut.rowGlide.active && tut.rowGlide.hasPos && tut.rowGlide.idx < (int)tut.rowGlide.line.size()) {
        int n = tut.rowGlide.line[tut.rowGlide.idx];
        if (core.disk[n] != NONE) draw3dDisk(tut.rowGlide.x, tut.rowGlide.y, diskColor(core.disk[n]), DISK_RADIUS);
    }
    if (st == State::ANIM_MOVE && anim.type == Anim::MOVE)
        draw3dRing(std::floor(anim.x), std::floor(anim.y), PLAYER_COLORS[anim.p], RING_RADIUS, 8);
    if (st == State::ANIM_RING_GLIDE && anim.type == Anim::RING_GLIDE)
        draw3dRing(std::floor(anim.x), std::floor(anim.y), PLAYER_COLORS[anim.p], RING_RADIUS, 8);
    if (st == State::ANIM_ROW_GLIDE && anim.type == Anim::ROW_FLASH && anim.glideIdx < anim.line.size() && anim.hasGlideP) {
        int n = anim.line[anim.glideIdx];
        if (core.disk[n] != NONE) draw3dDisk(anim.gx, anim.gy, diskColor(core.disk[n]), DISK_RADIUS);
    }

    // Wuerfel der Spieler
    for (int p = 0; p < 4; p++) {
        const int face = core.dice[p];
        const int li = list.indexOf(p);
        if (face == FACE_NONE || li < 0) continue;
        const float dx = 340, dy = (float)(startY + li * (boxH + spacing) + 25);
        gfx::roundRect(dx, dy, 100, 100, 15, Color(80, 120, 180));
        const float cx = dx + 50, cy = dy + 50;
        if (face < 4) {
            aaFilled(cx, cy, 35, PLAYER_COLORS[face]);
            aaCircle(cx, cy, 36, WHITE_C, 2);
        } else if (face == FACE_A) {
            aaFilled(cx, cy, 35, BLACK_C);
            gfx::text(gfx::F35, "A", cx, cy, WHITE_C, gfx::CENTER);
        } else {
            aaFilled(cx, cy, 35, GOLD_C);
            gfx::text(gfx::F20, "Gold", cx, cy, BLACK_C, gfx::CENTER);
        }
    }

    // Hinweiszeile unten
    {
        std::string text;
        int who = core.turn;
        if (tut.active) {
            text = lang == 0 ? tut.eng : tut.ger;
            if (tut.waitClick && clockMs >= tut.waitUntil && !tutBusy() && !text.empty()) text += tr.next;
            who = 0;
        } else
            text = instructionText();
        const float ix = 340;
        // Umbruch vor dem senkrechten Schriftzug rechts
        std::vector<std::string> lines = wrapText(text, gfx::F20, WIDTH - 310.0f - ix);
        const int extra = std::max(0, (int)lines.size() - 1);
        if (who >= 0 && who < 4) drawOutlinedName(displayName(who), ix, HEIGHT - 70.0f - extra * 26, PLAYER_COLORS[who]);
        for (size_t i = 0; i < lines.size(); i++)
            gfx::text(gfx::F20, lines[i], ix, HEIGHT - 32.0f - (extra - (int)i) * 26, BLACK_C);
    }

    if (st == State::GAME_OVER) drawGameOver();

    if (neinTimer > 0) gfx::text(gfx::F35, "Nope", neinX - 10, neinY - 40, RED_C);
}

void Game::drawGameOver() {
    const auto& tr = layout::TR[lang];
    const float l = gfx::visLeft(), t = gfx::visTop();
    gfx::rect(l, t, gfx::visRight() - l, gfx::visBottom() - t, Color(0, 0, 0, 180));
    const Color light(178, 207, 255);
    gfx::text(gfx::F_HUGE, tr.over, WIDTH / 2.0f, 300, light, gfx::CENTER);
    int row = 0;
    for (int place = 1; place <= 4; place++) {
        for (int p = 0; p < 4; p++) {
            if (core.placement[p] != place) continue;
            std::string s = std::to_string(place) + ". " + tr.rank + ": " + displayName(p);
            gfx::text(gfx::F35, s, WIDTH / 2.0f, 450.0f + row * 60, PLAYER_COLORS[p], gfx::CENTER);
            row++;
        }
    }
    gfx::text(gfx::F35, tr.restart, WIDTH / 2.0f, HEIGHT - 150.0f, light, gfx::CENTER);
}

void Game::draw(double realMs) {
    gfx::beginFrame();
    drawBackground(realMs);
    if (core.state == State::START_MENU)
        drawStartMenu();
    else
        drawBoardScreen();
    gfx::endFrame();
}

} // namespace quansh
