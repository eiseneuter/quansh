// Feste Positionen der Bedienelemente (logische 1920x1000-Koordinaten, Werte wie im Original)
// und die Texte beider Sprachen.
#pragma once
#include "game.h"

namespace quansh {
namespace layout {

constexpr Rect CLOSE_BTN(10, 10, 61, 50);
constexpr Rect FULLSCREEN_BTN(79, 10, 61, 50);
constexpr Rect LANG_BTNS[2] = {Rect(148, 10, 61, 50), Rect(217, 10, 61, 50)};
constexpr const char* LANG_CODES[2] = {"Eng", "Ger"};
constexpr Rect TUTORIAL_BTN(640, 809, 212, 80);
constexpr Rect START_BTN(867, 809, 303, 80);
constexpr Rect INGAME_MENU(10, 70, 129, 40);
constexpr Rect UNDO_BTN(149, 70, 129, 40);
constexpr Rect VOL_PREV_TOP(10, 70, 22, 12), VOL_SLIDER_TOP(38, 70, 212, 12), VOL_NEXT_TOP(256, 70, 22, 12);
constexpr Rect VOL_PREV_INGAME(10, 120, 22, 12), VOL_SLIDER_INGAME(38, 120, 212, 12), VOL_NEXT_INGAME(256, 120, 22, 12);
constexpr int VOLUME_KNOB_RADIUS = 10;
constexpr float BOWL_X = 160.0f, BOWL_Y = HEIGHT - 80.0f; // Schale: Ziel der abgeraeumten Steine
constexpr int SIDEBAR_W = 320;

constexpr Rect menuInput(int i) { return Rect(WIDTH / 2 - 320, 348 + i * 100, 220, 60); }
constexpr Rect menuModeBtn(int i, int j) { return Rect(WIDTH / 2 - 60 + j * 95, 353 + i * 100, 80, 50); }
constexpr Rect optionRect(int i) { return Rect(330, 10 + i * 40, 30, 30); }

struct Texts {
    const char *start, *tutorial, *menu, *undo, *ai, *mark, *conf, *over, *restart, *place, *move, *roll, *rem, *gold,
        *row, *proc, *next, *winner, *rank, *name;
};
constexpr Texts TR[2] = {
    {"START GAME", "TUTORIAL", "Menu", "Undo", "AI Battle", "Way points", "Automation", "GAME OVER", "Click to restart",
     "Place ring #", "Move a ring", "You have white stones! Click to roll.", "Select a ring to remove",
     "GOLD! Select an enemy 4-row or elsewhere to skip.", "Select start of your 5-row", "Processing...",
     " (Click for next)", "Winner", "Place", "Name"},
    {"SPIEL STARTEN", "TUTORIAL", "Menü", "Undo", "AI Spiel", "Markierung", "Automatisch", "SPIELENDE",
     "Klick für Neustart", "Setze den #. Ring", "Bewege einen Ring", "Du hast weiße Steine! Klick zum Würfeln.",
     "Wähle einen Ring zum Entfernen", "GOLD! Wähle eine 4er-Reihe oder woanders zum Überspringen.",
     "Wähle den Beginn deiner 5er-Reihe", "Verarbeitung...", " (Klick für Weiter)", "Gewinner", "Platz", "Name"},
};

} // namespace layout
} // namespace quansh
