#pragma once
#include "common.h"
#include "theme.h"
#include <d2d1.h>
#include <dwrite.h>

inline D2D1_COLOR_F C(uint32_t rgb, float a = 1.f) {
    return D2D1::ColorF(((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, a);
}
inline D2D1_COLOR_F level(float v, float w, float c) {
    if (std::isnan(v)) return C(T::muted);
    return C(v >= c ? T::bad : v >= w ? T::warn : T::ok);
}
inline uint32_t levelRgb(float v, float w, float c, uint32_t normal) {
    if (std::isnan(v)) return T::muted;
    return v >= c ? T::bad : v >= w ? T::warn : normal;
}

enum { AL_L = 0, AL_C = 1, AL_R = 2, TX_TOP = 4, TX_WRAP = 8, TX_BOTTOM = 16 };
enum { FT_TEXT = 0, FT_DISPLAY = 1, FT_ICON = 2 };
enum ValFmt { VF_PCT, VF_DEG, VF_RATE, VF_W, VF_MHZ, VF_MS };
wstring fmtVal(float v, ValFmt f);
wstring gbPair0(double used, double total);  // "31.3 / 63.4 GB" (sau TB)

// Wrapper subtire peste Direct2D: toate desenele aplicatiei trec pe aici.
// Stil plat (fara gradiente): doar culori solide si transparenta.
struct Gfx {
    static ID2D1Factory* d2d;
    static IDWriteFactory* dw;
    static ID2D1StrokeStyle* roundCap;
    static bool init();
    static void setLocale(const wchar_t* loc);  // limba pentru DirectWrite (reseteaza cache-ul de formate)

    ID2D1RenderTarget* rt = nullptr;
    ID2D1SolidColorBrush* br = nullptr;

    void bind(ID2D1RenderTarget* t);
    void unbind();
    ID2D1SolidColorBrush* B(D2D1_COLOR_F c) { br->SetColor(c); return br; }

    void fill(float x, float y, float w, float h, D2D1_COLOR_F c, float r = 0);
    void stroke(float x, float y, float w, float h, D2D1_COLOR_F c, float r = 0, float th = 1);
    void line(float x1, float y1, float x2, float y2, D2D1_COLOR_F c, float th = 1);
    void circle(float cx, float cy, float r, D2D1_COLOR_F c);
    void circleStroke(float cx, float cy, float r, D2D1_COLOR_F c, float th);
    void text(const wstring& s, float x, float y, float w, float h, float size, int weight, D2D1_COLOR_F c, int flags = AL_L, int font = FT_TEXT);
    void icon(wchar_t glyph, float x, float y, float w, float h, float size, D2D1_COLOR_F c, int flags = AL_C);
    float textW(const wstring& s, float size, int weight, int font = FT_TEXT);
    int textLines(const wstring& s, float w, float size, int weight, int font = FT_TEXT);  // randuri la rupere in latimea w
    void ring(float cx, float cy, float r, float th, float frac, D2D1_COLOR_F c, D2D1_COLOR_F bg);
    void bar(float x, float y, float w, float h, float frac, D2D1_COLOR_F c, D2D1_COLOR_F bg);
    // grafic linie cu zona semitransparenta; ymax <= 0 = autoscalare; span = esantioane pe latime
    float chart(float x, float y, float w, float h, const Ring* const* rs, const uint32_t* cols, int n, float ymax,
                bool area = true, int span = Ring::N, bool gridLines = true);
    void bars(float x, float y, float w, float h, const Ring& r, uint32_t col, float ymax, int span);
    // logo NimbusMON: "N" cu linia de puls turcoaz; gap = banda de culoarea fundalului in jurul pulsului
    void logo(float x, float y, float s, uint32_t nCol, bool gap = false, uint32_t gapCol = 0);
    float wordmark(float x, float y, float h, float size);  // inscriptia NimbusMON (vectoriala); intoarce latimea
    static float wordmarkW(float size);                     // latimea ei, fara desenare
    float wordmarkFit(float x, float cy, float w);          // inscriptia cu latimea w, centrata vertical pe cy; intoarce inaltimea
    static constexpr float WORDMARK_SCALE = 1.15f;          // inaltimea inscriptiei (cu linia curbata) fata de marimea fontului
    // ilustratii vectoriale
    void chipArt(float x, float y, float s);
    void gpuArt(float x, float y, float w, float h);
    void pcArt(float x, float y, float w, float h);
    void fanIcon(float cx, float cy, float r, D2D1_COLOR_F c);
    void winLogo(float x, float y, float s, D2D1_COLOR_F c);
};
