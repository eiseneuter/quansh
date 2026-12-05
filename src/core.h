// Quansh - Spielkern: Brett, Regeln und KI. Kein SDL, keine Grafik.
//
// Die KI ist eine 1:1-Uebertragung der Bewertungsregeln aus quansh_game.py (gleiche Punkte,
// gleiche Reihenfolge der Kandidaten, gleiche Vergleichsoperatoren). tests/ai_diff.py prueft
// das gegen das Python-Original. Schneller wird sie allein durch die Datenstrukturen:
// feste Arrays statt dict-Lookups, vorberechnete Nachbarn/Fuenferfenster/Abstaende.
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace quansh {

constexpr int WIDTH = 1920, HEIGHT = 1000; // logische Zeichenflaeche (wie im Original)
constexpr int GRID_SCALE = 60;
constexpr int GRID_RADIUS = 5;
constexpr int NODE_COUNT = 85;
constexpr int NODE_RADIUS = 26, RING_RADIUS = 42, DISK_RADIUS = 22;

constexpr int8_t NONE = -2;  // kein Ring / kein Stein
constexpr int8_t WHITE = -1; // weisser (neutraler) Stein

enum Mode : uint8_t { MODE_AI, MODE_HUM, MODE_NON };
enum Behavior : uint8_t { OFFENSIV, DEFENSIV };
enum Tactic : uint8_t { T_CHAOS, T_FRONT, T_LOS, T_EDGE, T_HARASS };
enum Face : int8_t { FACE_NONE = -1, FACE_RED = 0, FACE_GREEN, FACE_YELLOW, FACE_BLUE, FACE_A, FACE_G };

enum class State : uint8_t {
    START_MENU,
    PLACEMENT,
    MOVEMENT,
    MUST_ROLL,
    REMOVE_RING,
    GOLD_SELECT,
    ROW_SELECT,
    ANIM_MOVE,
    ANIM_FLASH,
    ANIM_DIE,
    ANIM_ROW_GLIDE,
    ANIM_RING_GLIDE,
    GAME_OVER,
    TUTORIAL,
    SIMULATING, // "AI Battle" aus: Partie wird im Hintergrund zu Ende gerechnet
};

extern const int DIRS6[6][2]; // (1,0) (-1,0) (0,1) (0,-1) (1,-1) (-1,1)
extern const int DIRS3[3][2]; // (1,0) (0,1) (1,-1)

template <int N> struct SmallVec {
    int n = 0;
    int v[N];
    void push(int x) { v[n++] = x; }
    void clear() { n = 0; }
    bool empty() const { return n == 0; }
    int size() const { return n; }
    int operator[](int i) const { return v[i]; }
    int& operator[](int i) { return v[i]; }
    const int* begin() const { return v; }
    const int* end() const { return v + n; }
    bool contains(int x) const {
        for (int i = 0; i < n; i++)
            if (v[i] == x) return true;
        return false;
    }
    int indexOf(int x) const {
        for (int i = 0; i < n; i++)
            if (v[i] == x) return i;
        return -1;
    }
    void removeAt(int i) {
        for (int k = i; k + 1 < n; k++) v[k] = v[k + 1];
        n--;
    }
};
using MoveList = SmallVec<64>;
using Line = SmallVec<12>;

// Unveraenderliche Brettgeometrie. Knotenreihenfolge = Einfuegereihenfolge des Python-dicts.
struct Grid {
    int q[NODE_COUNT], r[NODE_COUNT];
    int x[NODE_COUNT], y[NODE_COUNT]; // ganzzahlige Pixelposition auf der 1920x1000-Flaeche
    bool edge[NODE_COUNT];
    int nb[NODE_COUNT][6];  // Nachbar je DIRS6-Richtung oder -1
    int nb3[NODE_COUNT][3]; // Nachbar je DIRS3-Richtung oder -1
    int idx[2 * GRID_RADIUS + 1][2 * GRID_RADIUS + 1];
    double dist[NODE_COUNT][NODE_COUNT]; // Pixelabstand (math.hypot im Original)
    std::vector<std::array<uint8_t, 5>> windows; // alle Fuenferfenster, Reihenfolge wie im Original
    std::vector<uint8_t> windowEdgeNodes;        // Anzahl Randknoten je Fenster
    int at(int qq, int rr) const {
        if (qq < -GRID_RADIUS || qq > GRID_RADIUS || rr < -GRID_RADIUS || rr > GRID_RADIUS) return -1;
        return idx[qq + GRID_RADIUS][rr + GRID_RADIUS];
    }
};
const Grid& grid();

struct Rng {
    std::mt19937 eng;
    bool fixed = false; // nur fuer den Vergleichstest: randint->a, random->0, shuffle->nichts
    explicit Rng(uint32_t seed = 1) : eng(seed) {}
    int randint(int a, int b) {
        if (fixed) return a;
        return std::uniform_int_distribution<int>(a, b)(eng);
    }
    double random() {
        if (fixed) return 0.0;
        return std::uniform_real_distribution<double>(0.0, 1.0)(eng);
    }
    template <class V> void shuffle(V& v, int n) {
        if (fixed) return;
        for (int i = n - 1; i > 0; i--) std::swap(v[i], v[randint(0, i)]);
    }
};

struct Row {
    uint8_t win;
    int8_t count;
    bool ring;
};
struct Forms {
    int nLines = 0, nRows = 0;
    uint8_t lines[256];
    Row rows[256];
};

struct AiMove {
    int ring = -1;   // Startknoten (-1 in der Setzphase)
    int target = -1; // Zielknoten (-1 = kein Zug moeglich / abgebrochen)
};

struct Core {
    int8_t ring[NODE_COUNT];
    int8_t disk[NODE_COUNT];
    State state = State::START_MENU;
    int turn = 0;
    int ringsToPlace[4] = {4, 4, 4, 4};
    int ringsRemoved[4] = {0, 0, 0, 0};
    SmallVec<4> active;
    int placement[4] = {0, 0, 0, 0}; // 0 = noch nicht platziert, sonst Rang
    std::vector<int> pendingWhite[4];
    Mode mode[4] = {MODE_AI, MODE_AI, MODE_AI, MODE_HUM};
    bool twoPlayerStart = false;
    int8_t dice[4] = {FACE_NONE, FACE_NONE, FACE_NONE, FACE_NONE};

    // KI-Zustand
    uint8_t behavior[4] = {OFFENSIV, OFFENSIV, OFFENSIV, OFFENSIV};
    uint8_t tactic[4] = {T_CHAOS, T_CHAOS, T_CHAOS, T_CHAOS};
    bool edgeFailed[4] = {false, false, false, false};
    bool hasEdgeDir[4] = {false, false, false, false};
    int edgeDq[4] = {0, 0, 0, 0}, edgeDr[4] = {0, 0, 0, 0};
    int edgeTarget[4] = {1, 1, 1, 1};
    int edgeBuilder[4] = {-1, -1, -1, -1};
    double dbgScore[4] = {0, 0, 0, 0}, dbgMalus[4] = {0, 0, 0, 0}, dbgTotal[4] = {0, 0, 0, 0};

    Core() { clearBoard(); }
    void clearBoard();
    int placementCount() const;
    bool isActive(int p) const { return active.contains(p); }
    bool isAiTurn() const { return mode[turn] == MODE_AI || placement[turn] != 0; }

    // --- Regeln ---
    void validMoves(int start, MoveList& out) const;
    bool hasAnyMove(int p) const;
    std::vector<Line> checkLines(int length) const;
    void flipsBetween(int start, int end, MoveList& out) const; // alle Steine zwischen start und end
    void removePlayer(int p);
    void validFaces(SmallVec<6>& out) const;
    void clearWhiteFromPending(int node);

    // --- KI (entspricht get_formations / evaluate_state / get_opponent_max_response / get_ai_move) ---
    void formations(int p, Forms& f) const;
    void evaluateState(int p, double& score, double& malus) const;
    int opponentMaxResponse(int p, int target, std::vector<uint8_t>* guaranteedLines);
    AiMove aiMove(bool placementPhase, Rng& rng, const std::atomic<bool>* cancel = nullptr);
    int aiRingRemoval(int p) const;

    // Rechnet eine reine KI-Partie ohne Animation zu Ende ("AI Battle" aus).
    void simulateAiGame(Rng& rng, const std::atomic<bool>* cancel = nullptr);
};

} // namespace quansh
