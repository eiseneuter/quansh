// Quansh - Programmstart, Fenster, Hauptschleife.
//
// Aufruf:  quansh [--windowed|--fullscreen] [--debug-ai]
// Tests:   quansh --script "befehl; befehl; ..."   (ohne Echtzeit, KI synchron - siehe README)
//          quansh --selftest N [seed]              (N komplette KI-Partien animiert + N im Schnelldurchlauf)
//          quansh --fuzz N [seed]                  (N zufaellige Klicks durch Menue, Spiel und Tutorial)
#include "audio.h"
#include "game.h"
#include "layout.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_image/SDL_image.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

using namespace quansh;

namespace {

SDL_Window* g_window = nullptr;
SDL_Renderer* g_renderer = nullptr;

std::string findAssets() {
    if (const char* env = SDL_getenv("QUANSH_ASSETS")) {
        std::string p = env;
        if (!p.empty() && p.back() != '/' && p.back() != '\\') p += '/';
        return p;
    }
    const char* base = SDL_GetBasePath();
    std::string b = base ? base : "./";
    const char* candidates[] = {"assets/", "../share/quansh/assets/", "../assets/"};
    for (const char* c : candidates) {
        std::string p = b + c;
        SDL_PathInfo info;
        if (SDL_GetPathInfo((p + "conthrax_sb.ttf").c_str(), &info)) return p;
    }
    return b + "assets/";
}

std::string settingsPath() {
    if (const char* env = SDL_getenv("QUANSH_CONFIG_DIR")) return std::string(env) + "/settings.ini";
    char* pref = SDL_GetPrefPath("Eisen", "Quansh");
    if (!pref) return "";
    std::string p = std::string(pref) + "settings.ini";
    SDL_free(pref);
    return p;
}

struct Settings {
    bool fullscreen = false;
    float volume = 0.5f;
    int lang = 0;
};

Settings loadSettings() {
    Settings s;
    std::string path = settingsPath();
    if (path.empty()) return s;
    size_t size = 0;
    char* data = (char*)SDL_LoadFile(path.c_str(), &size);
    if (!data) return s;
    std::istringstream in(std::string(data, size));
    SDL_free(data);
    std::string line;
    while (std::getline(in, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "fullscreen") s.fullscreen = std::atoi(v.c_str()) != 0;
        if (k == "volume") s.volume = SDL_clamp((float)std::atof(v.c_str()), 0.0f, 1.0f);
        if (k == "lang") s.lang = std::atoi(v.c_str()) == 1 ? 1 : 0;
    }
    return s;
}

void saveSettings(const Settings& s) {
    std::string path = settingsPath();
    if (path.empty()) return;
    char buf[128];
    int n = SDL_snprintf(buf, sizeof(buf), "fullscreen=%d\nvolume=%.3f\nlang=%d\n", s.fullscreen ? 1 : 0, s.volume, s.lang);
    SDL_SaveFile(path.c_str(), buf, (size_t)n);
}

bool isFullscreen() { return (SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN) != 0; }

void setFullscreen(bool on) {
    // Randloses Vollbild in der Desktop-Aufloesung des Bildschirms, auf dem das Fenster liegt.
    SDL_SetWindowFullscreenMode(g_window, nullptr);
    SDL_SetWindowFullscreen(g_window, on);
    SDL_SyncWindow(g_window);
}

void fatal(const std::string& msg) {
    SDL_Log("FEHLER: %s", msg.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Quansh", msg.c_str(), g_window);
}

const char* stateName(State s) {
    static const char* n[] = {"START_MENU", "PLACEMENT", "MOVEMENT", "MUST_ROLL", "REMOVE_RING", "GOLD_SELECT", "ROW_SELECT", "ANIM_MOVE",
                              "ANIM_FLASH", "ANIM_DIE", "ANIM_ROW_GLIDE", "ANIM_RING_GLIDE", "GAME_OVER", "TUTORIAL", "SIMULATING"};
    return n[(int)s];
}

void printState(const Game& g) {
    const Core& c = g.core;
    int rings = 0, disks = 0;
    for (int i = 0; i < NODE_COUNT; i++) {
        if (c.ring[i] != NONE) rings++;
        if (c.disk[i] != NONE) disks++;
    }
    std::printf("state=%s turn=%d active=%d removed=%d,%d,%d,%d place=%d,%d,%d,%d rings=%d disks=%d tut=%d step=%d wait=%d busy=%d hist=%d\n",
                stateName(c.state), c.turn, c.active.size(), c.ringsRemoved[0], c.ringsRemoved[1], c.ringsRemoved[2], c.ringsRemoved[3],
                c.placement[0], c.placement[1], c.placement[2], c.placement[3], rings, disks, g.tut.active ? 1 : 0, g.tut.step,
                g.tut.waitClick ? 1 : 0, g.tutBusy() ? 1 : 0, (int)g.history.size());
    std::fflush(stdout);
}

std::string trimStr(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\n");
    return s.substr(a, b - a + 1);
}

// ---------------------------------------------------------------------------------------------
// Skriptmodus fuer Tests ohne Echtzeit
// ---------------------------------------------------------------------------------------------
int runScript(Game& game, const std::string& script) {
    std::vector<std::string> cmds;
    std::string cur;
    for (char ch : script) {
        if (ch == ';') {
            cmds.push_back(trimStr(cur));
            cur.clear();
        } else
            cur.push_back(ch);
    }
    cmds.push_back(trimStr(cur));
    game.draw(0); // legt die Transformation fest
    for (const std::string& cmd : cmds) {
        if (cmd.empty()) continue;
        std::istringstream ss(cmd);
        std::string op;
        ss >> op;
        if (op == "wait") {
            int n = 1;
            ss >> n;
            for (int i = 0; i < n; i++) game.tick();
        } else if (op == "click") {
            float x = 0, y = 0;
            ss >> x >> y;
            game.mouseDown(x, y);
            game.mouseUp();
            game.tick();
        } else if (op == "node") { // Klick auf Brettknoten q r
            int q = 0, r = 0;
            ss >> q >> r;
            int n = grid().at(q, r);
            if (n >= 0) {
                game.mouseDown((float)grid().x[n], (float)grid().y[n]);
                game.mouseUp();
            }
            game.tick();
        } else if (op == "move") {
            float x = 0, y = 0;
            ss >> x >> y;
            game.mouseMove(x, y);
        } else if (op == "text") {
            std::string t;
            std::getline(ss, t);
            game.textInput(trimStr(t).c_str());
        } else if (op == "shot") {
            std::string path;
            ss >> path;
            gfx::captureNextFrame(path);
            game.draw(game.clockMs);
            if (!gfx::lastCaptureOk()) std::printf("shot fehlgeschlagen: %s (%s)\n", path.c_str(), SDL_GetError());
        } else if (op == "size") {
            int w = 1280, h = 720;
            ss >> w >> h;
            SDL_SetWindowSize(g_window, w, h);
            SDL_SyncWindow(g_window);
            game.draw(game.clockMs);
        } else if (op == "fullscreen") {
            setFullscreen(!isFullscreen());
            game.draw(game.clockMs);
        } else if (op == "lang") {
            ss >> game.lang;
        } else if (op == "mode") {
            int i = 0;
            std::string m;
            ss >> i >> m;
            if (i >= 0 && i < 4) game.core.mode[i] = m == "AI" ? MODE_AI : (m == "Hum" ? MODE_HUM : MODE_NON);
        } else if (op == "opt") {
            std::string name;
            int v = 0;
            ss >> name >> v;
            if (name == "ai") game.showAiGame = v != 0;
            if (name == "mark") game.showMoveMarkers = v != 0;
            if (name == "auto") game.automated = v != 0;
            if (name == "debug") game.debugAiInfo = v != 0;
        } else if (op == "until") { // until STATE maxTicks
            std::string name;
            int maxTicks = 100000;
            ss >> name >> maxTicks;
            int i = 0;
            while (i < maxTicks && name != stateName(game.core.state)) {
                game.tick();
                i++;
            }
            if (name != stateName(game.core.state)) std::printf("until %s: nicht erreicht\n", name.c_str());
        } else if (op == "print") {
            printState(game);
        } else if (op == "quit") {
            break;
        } else {
            std::printf("Unbekannter Skriptbefehl: %s\n", cmd.c_str());
            return 2;
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------------------------
// Selbsttest: komplette KI-Partien
// ---------------------------------------------------------------------------------------------
int runSelftest(int games, uint32_t seed, bool threaded) {
    Rng r(seed);
    int failures = 0, cappedGames = 0;
    long long totalTicks = 0;
    Uint64 t0 = SDL_GetTicksNS();
    for (int gIdx = 0; gIdx < games * 2; gIdx++) {
        const bool fast = gIdx >= games;
        Game game((uint32_t)r.eng(), !threaded);
        int players = r.randint(2, 4);
        Mode modes[4] = {MODE_NON, MODE_NON, MODE_NON, MODE_NON};
        for (int i = 0; i < players; i++) modes[i] = MODE_AI;
        r.shuffle(modes, 4);
        for (int i = 0; i < 4; i++) game.core.mode[i] = modes[i];
        game.reset();
        if (fast) {
            // "AI Battle" irgendwann abschalten: mal in der Setzphase, mal mitten im Spiel
            int after = r.randint(0, 3000);
            for (int i = 0; i < after && game.core.state != State::GAME_OVER; i++) game.tick();
            game.showAiGame = false;
        }
        const int limit = 3000000;
        int ticks = 0, disturbAt = -1;
        const void* lastJob = nullptr;
        while (game.core.state != State::GAME_OVER && ticks < limit) {
            game.tick();
            ticks++;
            // Mit KI-Thread: dem Rechenthread Zeit geben und bei etwa jedem zwoelften Auftrag mitten in
            // der Berechnung Undo druecken bzw. abbrechen (hoechstens einmal je Auftrag).
            if (threaded && game.job) {
                if (game.job.get() != lastJob) {
                    lastJob = game.job.get();
                    disturbAt = r.randint(0, 11) == 0 ? ticks + r.randint(1, 20) : -1;
                }
                if (ticks == disturbAt) {
                    if (r.randint(0, 1) == 0)
                        game.undo();
                    else
                        game.cancelAi();
                    game.automated = true;
                } else
                    SDL_DelayNS(50000);
            }
            if (!threaded && ticks % 5000 == 0) game.draw(game.clockMs);
        }
        totalTicks += ticks;
        if (!threaded) game.draw(game.clockMs);
        int placed = 0;
        for (int p : game.core.placement)
            if (p != 0) placed++;
        // Der Schnelldurchlauf bricht (wie im Original) nach 5000 Zuegen ohne Sieger ab - dann sind
        // nicht alle Plaetze vergeben. Das ist kein Fehler, wird aber mitgezaehlt.
        const bool capped = fast && placed < players && placed >= 1;
        if (capped) cappedGames++;
        bool ok = game.core.state == State::GAME_OVER && (placed == players || capped) && game.core.active.empty();
        if (!ok) {
            failures++;
            std::printf("Partie %d (%s, %d Spieler): NICHT sauber beendet nach %d Schritten: ", gIdx, fast ? "schnell" : "animiert", players, ticks);
            printState(game);
        }
    }
    double secs = (double)(SDL_GetTicksNS() - t0) / 1e9;
    std::printf("Selbsttest: %d Partien (%d animiert, %d Schnelldurchlauf, davon %d ohne Sieger nach 5000 Zuegen abgebrochen), %d Fehler, "
                "%lld Logikschritte, %.1f s\n",
                games * 2, games, games, cappedGames, failures, totalTicks, secs);
    return failures == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------------------------
// Fuzz: zufaellige Bedienung
// ---------------------------------------------------------------------------------------------
int runFuzz(int clicks, uint32_t seed, bool threaded) {
    Rng r(seed);
    Game game(seed, !threaded);
    game.draw(0);
    const Grid& g = grid();
    for (int i = 0; i < clicks; i++) {
        float x, y;
        int kind = r.randint(0, 99);
        if (kind < 55) { // Brettknoten (mit etwas Streuung)
            int n = r.randint(0, NODE_COUNT - 1);
            x = (float)g.x[n] + r.randint(-12, 12);
            y = (float)g.y[n] + r.randint(-12, 12);
        } else if (kind < 70) { // Bedienleiste oben links / Optionen
            x = (float)r.randint(0, 560);
            y = (float)r.randint(0, 140);
        } else if (kind < 85) { // Menuebereich
            x = (float)r.randint(600, 1200);
            y = (float)r.randint(330, 900);
        } else {
            x = (float)r.randint(-50, WIDTH + 50);
            y = (float)r.randint(-50, HEIGHT + 50);
        }
        // Schliessen-Knopf wuerde den Lauf sofort beenden
        if (layout::CLOSE_BTN.contains(x, y)) continue;
        game.mouseMove(x, y);
        game.mouseDown(x, y);
        if (r.randint(0, 3) == 0) game.mouseMove(x + r.randint(-80, 80), y);
        game.mouseUp();
        if (r.randint(0, 30) == 0) game.textInput("Zoë");
        if (r.randint(0, 40) == 0) game.backspace();
        if (r.randint(0, 60) == 0) game.lang = 1 - game.lang;
        game.wantToggleFullscreen = false;
        game.wantOpenUrl.clear();
        int ticks = r.randint(0, 6) == 0 ? r.randint(50, 600) : r.randint(0, 25);
        for (int t = 0; t < ticks; t++) game.tick();
        if (i % 7 == 0) game.draw(game.clockMs);
        game.running = true;
        // Konsistenz: jeder Ring/Stein gehoert einem gueltigen Spieler
        for (int n = 0; n < NODE_COUNT; n++) {
            int8_t rg = game.core.ring[n], dk = game.core.disk[n];
            if (!(rg == NONE || (rg >= 0 && rg < 4)) || !(dk == NONE || dk == WHITE || (dk >= 0 && dk < 4))) {
                std::printf("Fuzz: ungueltiger Brettinhalt bei Klick %d\n", i);
                return 1;
            }
        }
        if (game.core.turn < 0 || game.core.turn > 3) {
            std::printf("Fuzz: ungueltiger Spieler am Zug bei Klick %d\n", i);
            return 1;
        }
    }
    std::printf("Fuzz: %d Klicks ohne Fehler (Endzustand: ", clicks);
    printState(game);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    std::string script;
    bool haveScript = false, forceWindowed = false, forceFullscreen = false, debugAi = false, threaded = false;
    int selftest = 0, fuzz = 0;
    uint32_t seed = 0;
    bool haveSeed = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--script" && i + 1 < argc) {
            script = argv[++i];
            haveScript = true;
        } else if (a == "--selftest" && i + 1 < argc) {
            selftest = std::atoi(argv[++i]);
        } else if (a == "--fuzz" && i + 1 < argc) {
            fuzz = std::atoi(argv[++i]);
        } else if (a == "--seed" && i + 1 < argc) {
            seed = (uint32_t)std::strtoul(argv[++i], nullptr, 10);
            haveSeed = true;
        } else if (a == "--windowed")
            forceWindowed = true;
        else if (a == "--fullscreen")
            forceFullscreen = true;
        else if (a == "--debug-ai")
            debugAi = true;
        else if (a == "--threaded") // Tests mit echtem KI-Thread statt synchroner Berechnung
            threaded = true;
        else if (a == "--help" || a == "-h") {
            std::printf("Quansh\n  --windowed | --fullscreen   Startmodus erzwingen\n  --debug-ai                  KI-Bewertung einblenden\n"
                        "  --script \"...\"  --selftest N  --fuzz N  --seed N   (Tests, siehe README)\n");
            return 0;
        }
    }
    const bool testMode = haveScript || selftest > 0 || fuzz > 0;

    SDL_SetAppMetadata("Quansh", "2.0", "quansh");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fatal(std::string("SDL_Init fehlgeschlagen: ") + SDL_GetError());
        return 1;
    }

    Settings settings;
    if (!testMode) settings = loadSettings();
    if (forceWindowed) settings.fullscreen = false;
    if (forceFullscreen) settings.fullscreen = true;

    // Fenstergroesse an den Bildschirm anpassen (Seitenverhaeltnis der Spielflaeche)
    int winW = 1920, winH = 1040;
    if (!testMode) {
        SDL_Rect ub;
        SDL_DisplayID disp = SDL_GetPrimaryDisplay();
        if (disp && SDL_GetDisplayUsableBounds(disp, &ub) && ub.w > 0 && ub.h > 0) {
            float s = SDL_min(1.0f, SDL_min(0.92f * ub.w / gfx::VIEW_W, 0.90f * ub.h / gfx::VIEW_H));
            winW = (int)(gfx::VIEW_W * s);
            winH = (int)(gfx::VIEW_H * s);
        }
    }
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (settings.fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
    g_window = SDL_CreateWindow("Quansh", winW, winH, flags);
    if (!g_window) {
        fatal(std::string("Fenster konnte nicht erstellt werden: ") + SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(g_window, 640, 347);
    g_renderer = SDL_CreateRenderer(g_window, nullptr);
    if (!g_renderer) {
        fatal(std::string("Renderer konnte nicht erstellt werden: ") + SDL_GetError());
        SDL_DestroyWindow(g_window);
        SDL_Quit();
        return 1;
    }
    bool vsync = !testMode && SDL_SetRenderVSync(g_renderer, 1);

    const std::string assets = findAssets();
    std::string err;
    if (!gfx::init(g_window, g_renderer, assets, err)) {
        fatal(err);
        SDL_DestroyRenderer(g_renderer);
        SDL_DestroyWindow(g_window);
        SDL_Quit();
        return 1;
    }
    if (SDL_Surface* icon = IMG_Load((assets + "icon.png").c_str())) {
        SDL_SetWindowIcon(g_window, icon);
        SDL_DestroySurface(icon);
    }

    if (!haveSeed) seed = (uint32_t)(SDL_GetPerformanceCounter() ^ (SDL_GetTicksNS() << 7));
    int rc = 0;

    if (selftest > 0) {
        rc = runSelftest(selftest, haveSeed ? seed : 1, threaded);
    } else if (fuzz > 0) {
        rc = runFuzz(fuzz, haveSeed ? seed : 1, threaded);
    } else {
        Game game(haveScript && !haveSeed ? 1u : seed, haveScript);
        game.lang = settings.lang;
        game.volume = settings.volume;
        game.debugAiInfo = debugAi;
        game.bowlTex = gfx::loadImage(assets + "schale.png", &game.bowlW, &game.bowlH);

        if (haveScript) {
            rc = runScript(game, script);
        } else {
            if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
                audio::init(assets + "soundtrack/", seed);
                audio::setVolume(game.volume);
            } else
                SDL_Log("Audio nicht verfuegbar: %s", SDL_GetError());
            SDL_StartTextInput(g_window);

            game.draw((double)SDL_GetTicks());
            Uint64 prev = SDL_GetTicksNS();
            double acc = 0;
            while (game.running) {
                const Uint64 frameStart = SDL_GetTicksNS();
                SDL_Event e;
                while (SDL_PollEvent(&e)) {
                    switch (e.type) {
                    case SDL_EVENT_QUIT: game.running = false; break;
                    case SDL_EVENT_KEY_DOWN:
                        if (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT))) {
                            if (!e.key.repeat) game.wantToggleFullscreen = true;
                        } else if (e.key.key == SDLK_ESCAPE) {
                            if (isFullscreen()) game.wantToggleFullscreen = true;
                        } else if (e.key.key == SDLK_BACKSPACE)
                            game.backspace();
                        break;
                    case SDL_EVENT_TEXT_INPUT: game.textInput(e.text.text); break;
                    case SDL_EVENT_MOUSE_BUTTON_DOWN:
                        if (e.button.button == SDL_BUTTON_LEFT) {
                            float lx, ly;
                            gfx::windowToLogical(e.button.x, e.button.y, lx, ly);
                            game.mouseDown(lx, ly);
                        }
                        break;
                    case SDL_EVENT_MOUSE_BUTTON_UP:
                        if (e.button.button == SDL_BUTTON_LEFT) game.mouseUp();
                        break;
                    case SDL_EVENT_MOUSE_MOTION: {
                        float lx, ly;
                        gfx::windowToLogical(e.motion.x, e.motion.y, lx, ly);
                        game.mouseMove(lx, ly);
                        break;
                    }
                    default: break;
                    }
                    if (game.wantToggleFullscreen) {
                        game.wantToggleFullscreen = false;
                        setFullscreen(!isFullscreen());
                        game.settingsDirty = true;
                        game.mouseUp();
                    }
                    if (!game.wantOpenUrl.empty()) {
                        SDL_OpenURL(game.wantOpenUrl.c_str());
                        game.wantOpenUrl.clear();
                    }
                }

                const Uint64 now = SDL_GetTicksNS();
                double dt = (double)(now - prev) / 1e6;
                prev = now;
                if (dt > 250.0) dt = 250.0; // nach Haengern/Standby nicht aufholen
                acc += dt;
                int steps = 0;
                while (acc >= TICK_MS && steps < 8) {
                    game.tick();
                    acc -= TICK_MS;
                    steps++;
                }
                if (steps == 8) acc = 0;
                audio::update();

                const bool hidden = (SDL_GetWindowFlags(g_window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) != 0;
                if (hidden) {
                    SDL_Delay(30);
                    continue;
                }
                game.draw((double)SDL_GetTicks());

                // Ohne (wirksames) VSync nicht ungebremst rendern
                const Uint64 frameNs = SDL_GetTicksNS() - frameStart;
                const Uint64 minFrame = vsync ? 3000000ull : 8333333ull;
                if (frameNs < minFrame) SDL_DelayNS(minFrame - frameNs);
            }
            game.cancelAi();
            settings.lang = game.lang;
            settings.volume = game.volume;
            settings.fullscreen = isFullscreen();
            if (game.settingsDirty) saveSettings(settings);
            audio::shutdown();
        }
        if (game.bowlTex) SDL_DestroyTexture(game.bowlTex);
    }

    gfx::shutdown();
    SDL_DestroyRenderer(g_renderer);
    SDL_DestroyWindow(g_window);
    SDL_Quit();
    return rc;
}
