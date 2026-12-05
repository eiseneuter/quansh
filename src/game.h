// Quansh - Spielablauf, Eingabe, Tutorial und Darstellung.
// Die Logik laeuft in festen 60-Hz-Schritten (tick), unabhaengig von der Bildrate.
#pragma once
#include "core.h"
#include "gfx.h"
#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace quansh {

constexpr float ANIM_SPEED = 20.0f;   // Pixel je Logikschritt
constexpr double DRAW_PAUSE = 750.0;  // ms Pause vor automatischen KI-Zuegen
constexpr double TICK_MS = 1000.0 / 60.0;

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    constexpr Rect() = default;
    constexpr Rect(int x_, int y_, int w_, int h_) : x(x_), y(y_), w(w_), h(h_) {}
    bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    int right() const { return x + w; }
    int bottom() const { return y + h; }
    int cx() const { return x + w / 2; }
    int cy() const { return y + h / 2; }
    Rect inflated(int dx, int dy) const { return Rect(x - dx / 2, y - dy / 2, w + dx, h + dy); }
};

// Entspricht dem anim_data-dict des Originals
struct Anim {
    enum Type : uint8_t { NONE, MOVE, ROW_FLASH, RING_FLASH, ROW_SELECT, GOLD, RING_GLIDE };
    Type type = NONE;
    float x = 0, y = 0;   // MOVE / RING_GLIDE: aktuelle Position
    int target = -1;      // MOVE: Zielknoten
    float tx = 0, ty = 0; // RING_GLIDE: Ziel in der Seitenleiste
    MoveList flips;       // MOVE: zu ueberspringende Steine
    bool flipped[64] = {};
    int p = -1;           // MOVE: Spieler / RING_GLIDE: Besitzer des Rings
    Line line;            // ROW_FLASH (+ anschliessendes Abraeumen)
    Line fullLine;        // ROW_SELECT: Reihe mit mehr als 5 Steinen
    int resumeP = -1;     // Spieler, der nach der Wertung weitermacht (-1 = keiner)
    bool isGold = false;
    int glideIdx = 0;
    bool hasGlideP = false;
    float gx = 0, gy = 0;
    int node = -1; // RING_FLASH
    int res = -1;  // RING_FLASH / RING_GLIDE
};

struct Snapshot {
    Core core;
    Anim anim;
};

enum class TutReq { NONE, PLACE_ALT, STEP1_PLAYER, FIXED_MOVE, LINE_DUAL, JUMP_LINE, REMOVE_RING, GAP_MOVE, GAP_MOVE_WHITE, NEXT_STONE, REMOVE_LINE };

struct Tutorial {
    bool active = false;
    int step = 0;
    bool waitClick = false;
    double waitUntil = 0;
    int selected = -1;
    std::vector<int> blinkLine;
    int blinkCount = 0;
    double blinkTimer = 0;
    TutReq req = TutReq::NONE;
    int reqStart = -1, reqEnd = -1;
    std::vector<int> reqLine;
    int ringsPlaced = 0, qRingsPlaced = 0;
    bool pendingQPlace = false;
    double qPlaceAt = 0;
    int lineProg = 0, lineProgQ = 0;
    struct MoveAnim {
        int type = 0; // 0 nichts, 1 Zug, 2 Ring gleitet in die Seitenleiste
        int p = 0;
        float x = 0, y = 0;
        int start = -1, end = -1;
        MoveList flips;
        bool flipped[64] = {};
        float tx = 0, ty = 0;
    } anim;
    std::function<void()> animDone;
    bool blinkDashboard = false;
    struct {
        bool active = false;
        double end = 0, next = 0;
        int target = FACE_A;
    } dice;
    struct {
        bool active = false;
        std::vector<int> line;
        int idx = 0;
        bool hasPos = false;
        float x = 0, y = 0;
        std::function<void()> onDone;
    } rowGlide;
    struct {
        bool active = false;
        double at = 0;
        int node = -1, p = 0;
    } pendingRingGlide;
    struct {
        bool active = false;
        double at = 0;
        std::function<void()> fn;
    } delayed;
    int prevRingPos = -1;
    int8_t ownFlipTo = WHITE; // Farbe, die eigene uebersprungene Steine in diesem Schritt annehmen
    int wrongClicks = 0;
    std::string eng, ger;
    Mode savedModes[4] = {MODE_AI, MODE_AI, MODE_AI, MODE_HUM};
    std::string savedNames[4];
    bool savedMarkers = false;
};

class Game {
  public:
    Game(uint32_t seed, bool syncAi);
    ~Game();

    // --- Schnittstelle zur Hauptschleife ---
    void tick();
    void draw(double realMs);
    void mouseDown(float x, float y);
    void mouseMove(float x, float y);
    void mouseUp();
    void textInput(const char* utf8);
    void backspace();
    void cancelAi();

    bool running = true;
    bool wantToggleFullscreen = false; // von der Hauptschleife abgeholt
    std::string wantOpenUrl;
    bool settingsDirty = false;

    // --- Einstellungen ---
    int lang = 0; // 0 Eng, 1 Ger
    float volume = 0.5f;
    bool showAiGame = true, showMoveMarkers = false, automated = true;
    bool debugAiInfo = false;

    // --- Zustand ---
    Core core;
    Anim anim;
    Rng rng;
    std::deque<Snapshot> history;
    std::string playerNames[4];
    std::string finalNames[4] = {"Rot", "Grün", "Gelb", "Blau"};
    int focusedInput = -1;
    int selectedRing = -1;
    int neinTimer = 0;
    float neinX = 0, neinY = 0;
    int flashTimer = 0, dieRollTimer = 0;
    double aiWaitTimer = 0;
    int currentDieFace = FACE_RED, finalDieFace = FACE_NONE;
    double undoBlinkTimer = 0;
    int undoBlinkCount = 0;
    bool draggingVolume = false;
    float mouseX = -999, mouseY = -999;
    double clockMs = 0; // Logikzeit
    Uint64 tickCount = 0;
    SDL_Texture* bowlTex = nullptr;
    int bowlW = 0, bowlH = 0;
    Tutorial tut;

    // --- KI im Hintergrund (rechnet auf einer Kopie des Spielstands) ---
    struct AiJob {
        std::thread th;
        std::atomic<bool> cancel{false};
        std::atomic<bool> done{false};
        Core work;
        AiMove result;
        State stateAtStart = State::START_MENU;
        bool sim = false;
        Rng rng;
    };
    std::unique_ptr<AiJob> job;
    bool syncAi = false; // Tests: KI im selben Thread rechnen (deterministisch)

    // --- Ablauf (game.cpp) ---
    void reset();
    void saveState();
    void undo();
    void startMove(int start, int end);
    void performFlip(int n, int p);
    void postMoveCheck();
    void startDieRoll();
    void nextTurn();
    void startRingGlide(int node, int resP);
    void startAiJob(bool sim);
    void pollAiJob();
    void flashRow(const Line& line, int resumeP, bool gold);
    int nodeAt(float x, float y, float radius) const;
    std::string generateRandomName();
    std::string displayName(int p) const;
    void sidebarLayout(SmallVec<4>& list, int& startY) const;
    void volumeRects(Rect& prev, Rect& slider, Rect& next) const;
    void setVolumeFromX(float x);
    bool handleCommonButtons(float x, float y); // Schliessen, Vollbild, Lautstaerke, Sprache, Titelwahl
    void clickStartMenu(float x, float y);
    void clickInGame(float x, float y);
    std::string instructionText() const;

    // --- Tutorial (tutorial.cpp) ---
    void startTutorial();
    void endTutorial();
    void tutSetupStep(int step);
    void tutUpdate();
    void tutClick(float x, float y);
    void tutFinishStep(double delayMs = 0);
    void tutStartMove(int p, int start, int end, std::function<void()> onDone, bool placeDisk = true);
    void tutStartRingGlide(int node, int p, std::function<void()> onDone);
    bool tutBusy() const;
    bool tutSelectRing(int startNode, float x, float y, bool nopeOnMiss = true);
    void tutNope(float x, float y);

    // --- Darstellung (draw.cpp) ---
    void drawBackground(double realMs);
    void drawWater(double realMs);
    void drawTopButtons();
    void drawStartMenu();
    void drawBoardScreen();
    void drawGameOver();
    void draw3dDisk(float x, float y, gfx::Color c, float radius);
    void draw3dRing(float x, float y, gfx::Color c, float radius, float width);
    void drawOutlinedName(const std::string& s, float x, float y, gfx::Color c);
};

extern const gfx::Color PLAYER_COLORS[4];

} // namespace quansh
