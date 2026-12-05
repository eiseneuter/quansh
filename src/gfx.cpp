#include "gfx.h"
#include <SDL3_image/SDL_image.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace gfx {
namespace {

SDL_Window* g_window = nullptr;
SDL_Renderer* g_renderer = nullptr;
float g_scale = 1.0f, g_ox = 0.0f, g_oy = 0.0f;
int g_outW = 0, g_outH = 0;
Uint64 g_frame = 0;

std::vector<SDL_Vertex> g_verts;
std::vector<int> g_idx;

struct FontDef {
    const char* file;
    float size;
};
const FontDef FONT_DEFS[F_COUNT] = {
    {"conthrax_sb.ttf", 14.0f}, {"conthrax_sb.ttf", 20.0f}, {"conthrax_sb.ttf", 35.0f},
    {"abnes.otf", 160.0f},      {"abnes.otf", 180.0f},
};
TTF_Font* g_fonts[F_COUNT] = {};
float g_fontScale = 0.0f;

struct TextEntry {
    SDL_Texture* tex = nullptr;
    int w = 0, h = 0;
    Uint64 lastUsed = 0;
};
std::unordered_map<std::string, TextEntry> g_textCache;
std::string g_capturePath;
bool g_captureOk = false;

inline float X(float lx) { return g_ox + lx * g_scale; }
inline float Y(float ly) { return g_oy + ly * g_scale; }

inline SDL_FColor fcol(Color c, float alphaMul = 1.0f) {
    return SDL_FColor{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f * alphaMul};
}

inline int addVert(float x, float y, const SDL_FColor& c) {
    SDL_Vertex v;
    v.position.x = x;
    v.position.y = y;
    v.color = c;
    v.tex_coord.x = 0;
    v.tex_coord.y = 0;
    g_verts.push_back(v);
    return (int)g_verts.size() - 1;
}
inline void tri(int a, int b, int c) {
    g_idx.push_back(a);
    g_idx.push_back(b);
    g_idx.push_back(c);
}

std::vector<SDL_FPoint> g_loopA, g_loopB, g_tmp;

// Band zwischen zwei geschlossenen Punktfolgen gleicher Laenge
void strip(const std::vector<SDL_FPoint>& a, const std::vector<SDL_FPoint>& b, const SDL_FColor& ca, const SDL_FColor& cb) {
    const int n = (int)a.size();
    if (n < 2 || (int)b.size() != n) return;
    int base = (int)g_verts.size();
    for (int i = 0; i < n; i++) {
        addVert(a[i].x, a[i].y, ca);
        addVert(b[i].x, b[i].y, cb);
    }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        int a0 = base + 2 * i, b0 = a0 + 1, a1 = base + 2 * j, b1 = a1 + 1;
        tri(a0, b0, a1);
        tri(a1, b0, b1);
    }
}
void fan(float cx, float cy, const std::vector<SDL_FPoint>& loop, const SDL_FColor& c) {
    const int n = (int)loop.size();
    if (n < 3) return;
    int center = addVert(cx, cy, c);
    int base = (int)g_verts.size();
    for (int i = 0; i < n; i++) addVert(loop[i].x, loop[i].y, c);
    for (int i = 0; i < n; i++) tri(center, base + i, base + (i + 1) % n);
}

int circleSegments(float rDev) { return std::clamp((int)(rDev * 0.9f) + 14, 14, 160); }

void circleLoop(float cx, float cy, float r, int segs, std::vector<SDL_FPoint>& out) {
    out.resize(segs);
    if (r < 0) r = 0;
    for (int i = 0; i < segs; i++) {
        float a = (float)i / (float)segs * 6.28318530718f;
        out[i].x = cx + std::cos(a) * r;
        out[i].y = cy + std::sin(a) * r;
    }
}

// Abgerundetes Rechteck (Geraetekoordinaten), um "inset" nach innen versetzt
void rrLoop(float x, float y, float w, float h, float r, float inset, int segs, std::vector<SDL_FPoint>& out) {
    out.clear();
    float x0 = x + inset, y0 = y + inset, x1 = x + w - inset, y1 = y + h - inset;
    if (x1 < x0) x0 = x1 = (x0 + x1) * 0.5f;
    if (y1 < y0) y0 = y1 = (y0 + y1) * 0.5f;
    float rr = std::max(0.0f, r - inset);
    rr = std::min(rr, std::min((x1 - x0) * 0.5f, (y1 - y0) * 0.5f));
    const float cxs[4] = {x1 - rr, x0 + rr, x0 + rr, x1 - rr};
    const float cys[4] = {y1 - rr, y1 - rr, y0 + rr, y0 + rr};
    for (int c = 0; c < 4; c++) {
        for (int i = 0; i <= segs; i++) {
            float a = (c + (float)i / (float)segs) * 1.57079632679f;
            out.push_back(SDL_FPoint{cxs[c] + std::cos(a) * rr, cys[c] + std::sin(a) * rr});
        }
    }
}

void destroyTextCache() {
    for (auto& kv : g_textCache)
        if (kv.second.tex) SDL_DestroyTexture(kv.second.tex);
    g_textCache.clear();
}

void applyFontScale() {
    if (std::fabs(g_fontScale - g_scale) < 1e-4f) return;
    g_fontScale = g_scale;
    for (int i = 0; i < F_COUNT; i++)
        if (g_fonts[i]) TTF_SetFontSize(g_fonts[i], std::max(4.0f, FONT_DEFS[i].size * g_scale));
    destroyTextCache();
}

TextEntry* getText(Font f, const std::string& s, Color c) {
    if (s.empty() || !g_fonts[f]) return nullptr;
    char head[24];
    SDL_snprintf(head, sizeof(head), "%d:%02x%02x%02x%02x:", (int)f, c.r, c.g, c.b, c.a);
    std::string key = head + s;
    auto it = g_textCache.find(key);
    if (it != g_textCache.end()) {
        it->second.lastUsed = g_frame;
        return &it->second;
    }
    SDL_Color sc = {c.r, c.g, c.b, 255};
    SDL_Surface* surf = TTF_RenderText_Blended(g_fonts[f], s.c_str(), 0, sc);
    if (!surf) return nullptr;
    TextEntry e;
    e.tex = SDL_CreateTextureFromSurface(g_renderer, surf);
    e.w = surf->w;
    e.h = surf->h;
    e.lastUsed = g_frame;
    SDL_DestroySurface(surf);
    if (!e.tex) return nullptr;
    SDL_SetTextureScaleMode(e.tex, SDL_SCALEMODE_LINEAR);
    if (c.a != 255) SDL_SetTextureAlphaMod(e.tex, c.a);
    auto res = g_textCache.emplace(std::move(key), e);
    return &res.first->second;
}

void pruneTextCache() {
    if (g_textCache.size() < 400) return;
    for (auto it = g_textCache.begin(); it != g_textCache.end();) {
        if (g_frame - it->second.lastUsed > 600) {
            SDL_DestroyTexture(it->second.tex);
            it = g_textCache.erase(it);
        } else
            ++it;
    }
}

} // namespace

bool init(SDL_Window* window, SDL_Renderer* renderer, const std::string& assetDir, std::string& error) {
    g_window = window;
    g_renderer = renderer;
    if (!TTF_Init()) {
        error = std::string("TTF_Init: ") + SDL_GetError();
        return false;
    }
    for (int i = 0; i < F_COUNT; i++) {
        std::string p = assetDir + FONT_DEFS[i].file;
        g_fonts[i] = TTF_OpenFont(p.c_str(), FONT_DEFS[i].size);
        if (!g_fonts[i]) {
            error = "Schrift fehlt: " + p + " (" + SDL_GetError() + ")";
            return false;
        }
    }
    g_fontScale = 1.0f;
    SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);
    g_verts.reserve(1 << 15);
    g_idx.reserve(1 << 16);
    return true;
}

void shutdown() {
    destroyTextCache();
    for (auto& f : g_fonts) {
        if (f) TTF_CloseFont(f);
        f = nullptr;
    }
    TTF_Quit();
}

void beginFrame() {
    g_frame++;
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(g_renderer, &w, &h);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    g_outW = w;
    g_outH = h;
    g_scale = std::min((float)w / VIEW_W, (float)h / VIEW_H);
    if (g_scale < 0.05f) g_scale = 0.05f;
    g_ox = std::floor(((float)w - VIEW_W * g_scale) * 0.5f);
    g_oy = std::floor(((float)h - VIEW_H * g_scale) * 0.5f) - VIEW_TOP * g_scale;
    applyFontScale();
    g_verts.clear();
    g_idx.clear();
    SDL_SetRenderDrawColor(g_renderer, 100, 140, 190, 255);
    SDL_RenderClear(g_renderer);
}

void flush() {
    if (!g_idx.empty())
        SDL_RenderGeometry(g_renderer, nullptr, g_verts.data(), (int)g_verts.size(), g_idx.data(), (int)g_idx.size());
    g_verts.clear();
    g_idx.clear();
}

void endFrame() {
    flush();
    if (!g_capturePath.empty()) { // Bildschirmfoto VOR dem Present aus dem fertigen Bild lesen
        g_captureOk = screenshot(g_capturePath);
        g_capturePath.clear();
    }
    SDL_RenderPresent(g_renderer);
    pruneTextCache();
}

float scale() { return g_scale; }
float visLeft() { return -g_ox / g_scale; }
float visRight() { return ((float)g_outW - g_ox) / g_scale; }
float visTop() { return -g_oy / g_scale; }
float visBottom() { return ((float)g_outH - g_oy) / g_scale; }

void windowToLogical(float wx, float wy, float& lx, float& ly) {
    int ww = 0, wh = 0;
    SDL_GetWindowSize(g_window, &ww, &wh);
    float px = ww > 0 ? wx * (float)g_outW / (float)ww : wx;
    float py = wh > 0 ? wy * (float)g_outH / (float)wh : wy;
    lx = (px - g_ox) / g_scale;
    ly = (py - g_oy) / g_scale;
}

void rect(float x, float y, float w, float h, Color c) { gradientV(x, y, w, h, c, c); }

void gradientV(float x, float y, float w, float h, Color top, Color bottom) {
    float x0 = X(x), y0 = Y(y), x1 = X(x + w), y1 = Y(y + h);
    SDL_FColor ct = fcol(top), cb = fcol(bottom);
    int a = addVert(x0, y0, ct), b = addVert(x1, y0, ct), c = addVert(x1, y1, cb), d = addVert(x0, y1, cb);
    tri(a, b, c);
    tri(a, c, d);
}

void circle(float x, float y, float r, Color c) {
    float cx = X(x), cy = Y(y), rd = r * g_scale;
    float alpha = 1.0f;
    if (rd < 0.5f) {
        alpha = std::max(0.0f, rd * 2.0f);
        rd = 0.5f;
    }
    int segs = circleSegments(rd);
    circleLoop(cx, cy, rd - 0.5f, segs, g_loopA);
    circleLoop(cx, cy, rd + 0.5f, segs, g_loopB);
    SDL_FColor solid = fcol(c, alpha), clear = solid;
    clear.a = 0;
    fan(cx, cy, g_loopA, solid);
    strip(g_loopA, g_loopB, solid, clear);
}

void ring(float x, float y, float rOuter, float width, Color c) {
    float cx = X(x), cy = Y(y), ro = rOuter * g_scale, wd = width * g_scale;
    float alpha = 1.0f;
    if (wd < 1.0f) { // duenner als ein Pixel: Breite 1 px, dafuer durchsichtiger
        alpha = std::max(0.15f, wd);
        ro += (1.0f - wd) * 0.5f;
        wd = 1.0f;
    }
    float ri = ro - wd;
    if (ri <= 0.5f) {
        circle(x, y, rOuter, c);
        return;
    }
    int segs = circleSegments(ro);
    SDL_FColor solid = fcol(c, alpha), clear = solid;
    clear.a = 0;
    static std::vector<SDL_FPoint> l0, l1, l2, l3;
    circleLoop(cx, cy, ro + 0.5f, segs, l0);
    circleLoop(cx, cy, ro - 0.5f, segs, l1);
    circleLoop(cx, cy, ri + 0.5f, segs, l2);
    circleLoop(cx, cy, ri - 0.5f, segs, l3);
    if (ro - 0.5f <= ri + 0.5f) { // genau 1 px breit: nur zwei weiche Flanken
        circleLoop(cx, cy, (ro + ri) * 0.5f, segs, l1);
        strip(l0, l1, clear, solid);
        strip(l1, l3, solid, clear);
        return;
    }
    strip(l0, l1, clear, solid);
    strip(l1, l2, solid, solid);
    strip(l2, l3, solid, clear);
}

void polyline(const float* xy, int n, Color c, float width) {
    if (n < 2) return;
    float wd = width * g_scale;
    float alpha = 1.0f;
    if (wd < 1.0f) {
        alpha = std::max(0.25f, wd);
        wd = 1.0f;
    }
    const float half = wd * 0.5f;
    SDL_FColor solid = fcol(c, alpha), clear = solid;
    clear.a = 0;
    // je Punkt vier Stuetzstellen quer zur Linie: aussen (transparent), Kern, Kern, aussen
    int base = (int)g_verts.size();
    for (int i = 0; i < n; i++) {
        float px = X(xy[2 * i]), py = Y(xy[2 * i + 1]);
        float dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0;
        if (i > 0) {
            dx0 = px - X(xy[2 * (i - 1)]);
            dy0 = py - Y(xy[2 * (i - 1) + 1]);
        }
        if (i + 1 < n) {
            dx1 = X(xy[2 * (i + 1)]) - px;
            dy1 = Y(xy[2 * (i + 1) + 1]) - py;
        }
        float l0 = std::sqrt(dx0 * dx0 + dy0 * dy0), l1 = std::sqrt(dx1 * dx1 + dy1 * dy1);
        float nx = 0, ny = 0;
        if (l0 > 1e-6f) {
            nx += -dy0 / l0;
            ny += dx0 / l0;
        }
        if (l1 > 1e-6f) {
            nx += -dy1 / l1;
            ny += dx1 / l1;
        }
        float nl = std::sqrt(nx * nx + ny * ny);
        if (nl < 1e-6f) {
            nx = 0;
            ny = 1;
        } else {
            nx /= nl;
            ny /= nl;
        }
        // Gehrung: Normale so verlaengern, dass die Linienbreite an Knicken erhalten bleibt
        float miter = 1.0f;
        if (l0 > 1e-6f && l1 > 1e-6f) {
            float cosHalf = nx * (-dy0 / l0) + ny * (dx0 / l0);
            miter = 1.0f / std::max(0.35f, cosHalf);
        }
        float o = (half + 0.5f) * miter, k = std::max(0.0f, half - 0.5f) * miter;
        addVert(px + nx * o, py + ny * o, clear);
        addVert(px + nx * k, py + ny * k, solid);
        addVert(px - nx * k, py - ny * k, solid);
        addVert(px - nx * o, py - ny * o, clear);
    }
    for (int i = 0; i + 1 < n; i++) {
        int a = base + 4 * i, b = a + 4;
        for (int k = 0; k < 3; k++) {
            tri(a + k, a + k + 1, b + k);
            tri(b + k, a + k + 1, b + k + 1);
        }
    }
}

void line(float x1, float y1, float x2, float y2, Color c, float width) {
    float pts[4] = {x1, y1, x2, y2};
    polyline(pts, 2, c, width);
}

void polygon(const float* xy, int n, Color c) {
    if (n < 3) return;
    g_tmp.resize(n);
    float cx = 0, cy = 0, area = 0;
    for (int i = 0; i < n; i++) {
        g_tmp[i].x = X(xy[2 * i]);
        g_tmp[i].y = Y(xy[2 * i + 1]);
        cx += g_tmp[i].x;
        cy += g_tmp[i].y;
    }
    cx /= n;
    cy /= n;
    for (int i = 0; i < n; i++) {
        const SDL_FPoint& a = g_tmp[i];
        const SDL_FPoint& b = g_tmp[(i + 1) % n];
        area += a.x * b.y - b.x * a.y;
    }
    const float sign = area >= 0 ? 1.0f : -1.0f;
    g_loopA.resize(n);
    g_loopB.resize(n);
    for (int i = 0; i < n; i++) {
        const SDL_FPoint& prev = g_tmp[(i + n - 1) % n];
        const SDL_FPoint& cur = g_tmp[i];
        const SDL_FPoint& next = g_tmp[(i + 1) % n];
        float e0x = cur.x - prev.x, e0y = cur.y - prev.y, e1x = next.x - cur.x, e1y = next.y - cur.y;
        float l0 = std::sqrt(e0x * e0x + e0y * e0y), l1 = std::sqrt(e1x * e1x + e1y * e1y);
        float nx = 0, ny = 0;
        if (l0 > 1e-6f) {
            nx += e0y / l0 * sign;
            ny += -e0x / l0 * sign;
        }
        if (l1 > 1e-6f) {
            nx += e1y / l1 * sign;
            ny += -e1x / l1 * sign;
        }
        float nl = std::sqrt(nx * nx + ny * ny);
        if (nl > 1e-6f) {
            nx /= nl;
            ny /= nl;
        }
        g_loopA[i] = SDL_FPoint{cur.x - nx * 0.5f, cur.y - ny * 0.5f};
        g_loopB[i] = SDL_FPoint{cur.x + nx * 0.5f, cur.y + ny * 0.5f};
    }
    SDL_FColor solid = fcol(c), clear = solid;
    clear.a = 0;
    fan(cx, cy, g_loopA, solid);
    strip(g_loopA, g_loopB, solid, clear);
}

void roundRect(float x, float y, float w, float h, float radius, Color c) {
    float dx = X(x), dy = Y(y), dw = w * g_scale, dh = h * g_scale, dr = radius * g_scale;
    dr = std::min(dr, std::min(dw, dh) * 0.5f);
    int segs = std::clamp((int)(dr * 0.4f) + 3, 3, 24);
    rrLoop(dx, dy, dw, dh, dr, 0.5f, segs, g_loopA);
    rrLoop(dx, dy, dw, dh, dr, -0.5f, segs, g_loopB);
    SDL_FColor solid = fcol(c), clear = solid;
    clear.a = 0;
    fan(dx + dw * 0.5f, dy + dh * 0.5f, g_loopA, solid);
    strip(g_loopA, g_loopB, solid, clear);
}

void roundRectOutline(float x, float y, float w, float h, float radius, float width, Color c) {
    float dx = X(x), dy = Y(y), dw = w * g_scale, dh = h * g_scale, dr = radius * g_scale;
    float wd = width * g_scale;
    float alpha = 1.0f;
    if (wd < 1.0f) {
        alpha = std::max(0.25f, wd);
        wd = 1.0f;
    }
    dr = std::min(dr, std::min(dw, dh) * 0.5f);
    int segs = std::clamp((int)(dr * 0.4f) + 3, 3, 24);
    static std::vector<SDL_FPoint> l0, l1, l2, l3;
    rrLoop(dx, dy, dw, dh, dr, -0.5f, segs, l0);
    rrLoop(dx, dy, dw, dh, dr, 0.5f, segs, l1);
    rrLoop(dx, dy, dw, dh, dr, std::max(0.5f, wd - 0.5f), segs, l2);
    rrLoop(dx, dy, dw, dh, dr, wd + 0.5f, segs, l3);
    SDL_FColor solid = fcol(c, alpha), clear = solid;
    clear.a = 0;
    strip(l0, l1, clear, solid);
    strip(l1, l2, solid, solid);
    strip(l2, l3, solid, clear);
}

void text(Font f, const std::string& s, float x, float y, Color c, Anchor a) {
    TextEntry* e = getText(f, s, c);
    if (!e) return;
    flush();
    SDL_FRect dst;
    dst.w = (float)e->w;
    dst.h = (float)e->h;
    if (a == CENTER) {
        dst.x = std::round(X(x) - dst.w * 0.5f);
        dst.y = std::round(Y(y) - dst.h * 0.5f);
    } else {
        dst.x = std::round(X(x));
        dst.y = std::round(Y(y));
    }
    SDL_RenderTexture(g_renderer, e->tex, nullptr, &dst);
}

float textWidth(Font f, const std::string& s) {
    if (s.empty() || !g_fonts[f]) return 0.0f;
    int w = 0, h = 0;
    if (!TTF_GetStringSize(g_fonts[f], s.c_str(), 0, &w, &h)) return 0.0f;
    return (float)w / g_scale;
}

float textHeight(Font f) {
    if (!g_fonts[f]) return 0.0f;
    return (float)TTF_GetFontHeight(g_fonts[f]) / g_scale;
}

SDL_Texture* loadImage(const std::string& path, int* w, int* h) {
    SDL_Texture* t = IMG_LoadTexture(g_renderer, path.c_str());
    if (!t) return nullptr;
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    float fw = 0, fh = 0;
    SDL_GetTextureSize(t, &fw, &fh);
    if (w) *w = (int)fw;
    if (h) *h = (int)fh;
    return t;
}

void image(SDL_Texture* tex, float x, float y, float w, float h) {
    if (!tex) return;
    flush();
    SDL_FRect dst = {X(x), Y(y), w * g_scale, h * g_scale};
    SDL_RenderTexture(g_renderer, tex, nullptr, &dst);
}

void captureNextFrame(const std::string& path) { g_capturePath = path; }
bool lastCaptureOk() { return g_captureOk; }

bool screenshot(const std::string& path) {
    flush();
    SDL_Surface* s = SDL_RenderReadPixels(g_renderer, nullptr);
    if (!s) return false;
    bool ok;
    if (path.size() > 4 && path.compare(path.size() - 4, 4, ".png") == 0)
        ok = SDL_SavePNG(s, path.c_str());
    else
        ok = SDL_SaveBMP(s, path.c_str());
    SDL_DestroySurface(s);
    return ok;
}

} // namespace gfx
