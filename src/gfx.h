// Zeichenschicht: alle Aufrufe arbeiten in logischen Koordinaten (1920x1000 wie im Original).
// Formen werden als Geometrie direkt in Fensteraufloesung gerendert (mit 1 px weicher Kante),
// Texte in der passenden Pixelgroesse gesetzt - das Bild bleibt in jeder Fenstergroesse scharf.
#pragma once
#include <SDL3/SDL.h>
#include <string>

namespace gfx {

struct Color {
    Uint8 r, g, b, a;
    constexpr Color(Uint8 r_ = 0, Uint8 g_ = 0, Uint8 b_ = 0, Uint8 a_ = 255) : r(r_), g(g_), b(b_), a(a_) {}
};

enum Font { F14, F20, F35, F_VERT, F_HUGE, F_COUNT };
enum Anchor { TOP_LEFT, CENTER };

// Sichtbarer Bereich in logischen Koordinaten: mindestens x 0..1920, y -20..1020 (damit die Ringe der
// obersten/untersten Knoten nicht abgeschnitten werden); der Rest des Fensters wird mit Hintergrund gefuellt.
constexpr float VIEW_W = 1920.0f, VIEW_TOP = -20.0f, VIEW_H = 1040.0f;

bool init(SDL_Window* window, SDL_Renderer* renderer, const std::string& assetDir, std::string& error);
void shutdown();

void beginFrame(); // Fenstergroesse lesen, Transformation bestimmen, ggf. Schriftgroessen anpassen
void endFrame();   // Geometrie ausgeben + Present
void flush();

float scale();
float visLeft();
float visRight();
float visTop();
float visBottom();
// Fensterkoordinaten (wie in Mausereignissen) -> logische Koordinaten
void windowToLogical(float wx, float wy, float& lx, float& ly);

void rect(float x, float y, float w, float h, Color c);
void gradientV(float x, float y, float w, float h, Color top, Color bottom);
void circle(float x, float y, float r, Color c);
void ring(float x, float y, float rOuter, float width, Color c); // Kreisring rOuter-width .. rOuter
void line(float x1, float y1, float x2, float y2, Color c, float width = 1.0f);
void polyline(const float* xy, int n, Color c, float width = 1.0f);
void polygon(const float* xy, int n, Color c); // konvex
void roundRect(float x, float y, float w, float h, float radius, Color c);
void roundRectOutline(float x, float y, float w, float h, float radius, float width, Color c);

void text(Font f, const std::string& s, float x, float y, Color c, Anchor a = TOP_LEFT);
float textWidth(Font f, const std::string& s);
float textHeight(Font f);

SDL_Texture* loadImage(const std::string& path, int* w, int* h);
void image(SDL_Texture* tex, float x, float y, float w, float h);

bool screenshot(const std::string& path);          // sofort (aktueller Zeichenpuffer)
void captureNextFrame(const std::string& path); // beim naechsten endFrame() speichern (.png oder .bmp)
bool lastCaptureOk();

} // namespace gfx
