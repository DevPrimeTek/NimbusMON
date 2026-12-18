#include "gfx.h"
#include "wordmark.h"

ID2D1Factory* Gfx::d2d = nullptr;
IDWriteFactory* Gfx::dw = nullptr;
ID2D1StrokeStyle* Gfx::roundCap = nullptr;

namespace {
const wchar_t* famText = T::font;
const wchar_t* famDisp = T::fontDisplay;
wchar_t locale[16] = L"ro-RO";
const float PI = 3.14159265f;

struct FmtEntry { float size; int weight; int font; IDWriteTextFormat* f; };
FmtEntry cache[64];
int cacheN = 0;

IDWriteTextFormat* fmt(float size, int weight, int font) {
    for (int i = 0; i < cacheN; i++)
        if (cache[i].size == size && cache[i].weight == weight && cache[i].font == font) return cache[i].f;
    const wchar_t* fam = font == FT_ICON ? T::fontIcons : font == FT_DISPLAY ? famDisp : famText;
    IDWriteTextFormat* f = nullptr;
    Gfx::dw->CreateTextFormat(fam, nullptr, (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                              size, locale, &f);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    if (font != FT_ICON) {
        IDWriteInlineObject* ell = nullptr;
        Gfx::dw->CreateEllipsisTrimmingSign(f, &ell);
        DWRITE_TRIMMING tr{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        f->SetTrimming(&tr, ell);
        if (ell) ell->Release();
    }
    if (cacheN < 64) cache[cacheN++] = {size, weight, font, f};
    return f;
}

bool hasFamily(const wchar_t* name) {
    IDWriteFontCollection* col = nullptr;
    if (FAILED(Gfx::dw->GetSystemFontCollection(&col))) return false;
    UINT32 idx; BOOL ex = FALSE;
    col->FindFamilyName(name, &idx, &ex);
    col->Release();
    return ex != FALSE;
}

ID2D1PathGeometry* poly(const D2D1_POINT_2F* p, int n, bool closed = true) {
    ID2D1PathGeometry* g = nullptr; ID2D1GeometrySink* s = nullptr;
    Gfx::d2d->CreatePathGeometry(&g); g->Open(&s);
    s->BeginFigure(p[0], closed ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
    for (int i = 1; i < n; i++) s->AddLine(p[i]);
    s->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    s->Close(); s->Release();
    return g;
}
ID2D1PathGeometry* arc(float cx, float cy, float r, float a0, float a1) {
    ID2D1PathGeometry* g = nullptr; ID2D1GeometrySink* s = nullptr;
    Gfx::d2d->CreatePathGeometry(&g); g->Open(&s);
    s->BeginFigure({cx + r * cosf(a0), cy + r * sinf(a0)}, D2D1_FIGURE_BEGIN_HOLLOW);
    s->AddArc(D2D1::ArcSegment({cx + r * cosf(a1), cy + r * sinf(a1)}, {r, r}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                               (a1 - a0) > PI ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
    s->EndFigure(D2D1_FIGURE_END_OPEN);
    s->Close(); s->Release();
    return g;
}
}  // namespace

wstring fmtVal(float v, ValFmt f) {
    if (std::isnan(v)) return L"—";
    switch (f) {
        case VF_PCT: return F(L"%.0f%%", v);
        case VF_DEG: return F(L"%.0f °C", v);
        case VF_RATE: return fmtRate(v);
        case VF_W: return F(L"%.0f W", v);
        case VF_MHZ: return F(L"%.0f MHz", v);
        case VF_MS: return v < 1 ? wstring(L"<1 ms") : F(L"%.0f ms", v);
    }
    return L"";
}

bool Gfx::init() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&dw))) return false;
    D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
    d2d->CreateStrokeStyle(sp, nullptr, 0, &roundCap);
    // Windows 10 nu are fonturile Windows 11
    if (!hasFamily(T::fontIcons)) T::fontIcons = L"Segoe MDL2 Assets";
    if (!hasFamily(famText)) famText = L"Segoe UI";
    if (!hasFamily(famDisp)) famDisp = L"Segoe UI";
    return true;
}
void Gfx::setLocale(const wchar_t* loc) {
    if (!wcscmp(loc, locale)) return;
    wcsncpy_s(locale, loc, _TRUNCATE);
    for (int i = 0; i < cacheN; i++) cache[i].f->Release();
    cacheN = 0;
}

void Gfx::bind(ID2D1RenderTarget* t) {
    if (rt == t) return;
    unbind();
    rt = t;
    rt->CreateSolidColorBrush(C(0), &br);
}
void Gfx::unbind() {
    if (br) br->Release();
    br = nullptr; rt = nullptr;
}

void Gfx::fill(float x, float y, float w, float h, D2D1_COLOR_F c, float r) {
    if (r > 0) rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), r, r), B(c));
    else rt->FillRectangle(D2D1::RectF(x, y, x + w, y + h), B(c));
}
void Gfx::stroke(float x, float y, float w, float h, D2D1_COLOR_F c, float r, float th) {
    float o = th / 2;
    if (r > 0) rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x + o, y + o, x + w - o, y + h - o), r, r), B(c), th);
    else rt->DrawRectangle(D2D1::RectF(x + o, y + o, x + w - o, y + h - o), B(c), th);
}
void Gfx::line(float x1, float y1, float x2, float y2, D2D1_COLOR_F c, float th) { rt->DrawLine({x1, y1}, {x2, y2}, B(c), th, roundCap); }
void Gfx::circle(float cx, float cy, float r, D2D1_COLOR_F c) { rt->FillEllipse(D2D1::Ellipse({cx, cy}, r, r), B(c)); }
void Gfx::circleStroke(float cx, float cy, float r, D2D1_COLOR_F c, float th) { rt->DrawEllipse(D2D1::Ellipse({cx, cy}, r, r), B(c), th); }

void Gfx::text(const wstring& s, float x, float y, float w, float h, float size, int weight, D2D1_COLOR_F c, int flags, int font) {
    if (s.empty()) return;
    IDWriteTextFormat* f = fmt(size, weight, font);
    int al = flags & 3;
    f->SetTextAlignment(al == AL_C ? DWRITE_TEXT_ALIGNMENT_CENTER : al == AL_R ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
    f->SetParagraphAlignment((flags & TX_TOP) ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : (flags & TX_BOTTOM) ? DWRITE_PARAGRAPH_ALIGNMENT_FAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (flags & TX_WRAP) f->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    rt->DrawTextW(s.c_str(), (UINT32)s.size(), f, D2D1::RectF(x, y, x + w, y + h), B(c), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    if (flags & TX_WRAP) f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
}
void Gfx::icon(wchar_t g, float x, float y, float w, float h, float size, D2D1_COLOR_F c, int flags) {
    wchar_t s[2] = {g, 0};
    text(s, x, y, w, h, size, 400, c, flags, FT_ICON);
}
float Gfx::textW(const wstring& s, float size, int weight, int font) {
    IDWriteTextLayout* l = nullptr;
    IDWriteTextFormat* f = fmt(size, weight, font);
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    if (FAILED(dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 4000, 100, &l))) return 0;
    DWRITE_TEXT_METRICS m; l->GetMetrics(&m);
    l->Release();
    return m.widthIncludingTrailingWhitespace;
}

int Gfx::textLines(const wstring& s, float w, float size, int weight, int font) {
    IDWriteTextLayout* l = nullptr;
    IDWriteTextFormat* f = fmt(size, weight, font);
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    HRESULT hr = dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, std::max(1.f, w), 1000, &l);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);  // formatul e partajat: restul textului nu se rupe
    if (FAILED(hr)) return 1;
    DWRITE_TEXT_METRICS m; l->GetMetrics(&m);
    l->Release();
    return std::max(1, (int)m.lineCount);
}

void Gfx::ring(float cx, float cy, float r, float th, float frac, D2D1_COLOR_F c, D2D1_COLOR_F bg) {
    rt->DrawEllipse(D2D1::Ellipse({cx, cy}, r, r), B(bg), th);
    if (std::isnan(frac) || frac <= 0.004f) return;
    frac = std::min(frac, 1.f);
    float a0 = -PI / 2, a1 = a0 + 2 * PI * std::min(frac, 0.9995f);
    ID2D1PathGeometry* g = arc(cx, cy, r, a0, a1);
    rt->DrawGeometry(g, B(c), th, roundCap);
    g->Release();
}

void Gfx::bar(float x, float y, float w, float h, float frac, D2D1_COLOR_F c, D2D1_COLOR_F bg) {
    fill(x, y, w, h, bg, h / 2);
    if (std::isnan(frac) || frac <= 0) return;
    fill(x, y, std::max(h, w * std::min(frac, 1.f)), h, c, h / 2);
}

float Gfx::chart(float x, float y, float w, float h, const Ring* const* rs, const uint32_t* cols, int n, float ymax, bool area,
                 int span, bool gridLines) {
    const int N = std::clamp(span, 2, Ring::N);
    if (ymax <= 0) {
        float m = 0;
        for (int k = 0; k < n; k++)
            for (int i = std::max(0, rs[k]->count - N); i < rs[k]->count; i++) { float v = rs[k]->at(i); if (!std::isnan(v)) m = std::max(m, v); }
        ymax = m <= 0 ? 1 : m * 1.18f;
    }
    if (gridLines) for (int i = 1; i < 4; i++) line(x, y + h * i / 4, x + w, y + h * i / 4, C(T::grid), 1);
    for (int k = 0; k < n; k++) {
        const Ring& r = *rs[k];
        if (r.count < 2) continue;
        int skip = std::max(0, r.count - N), cnt = r.count - skip;
        ID2D1PathGeometry *gl = nullptr, *ga = nullptr;
        ID2D1GeometrySink *sl = nullptr, *sa = nullptr;
        d2d->CreatePathGeometry(&gl); gl->Open(&sl);
        if (area) { d2d->CreatePathGeometry(&ga); ga->Open(&sa); }
        bool open = false; float lastX = 0, firstX = 0;
        auto close = [&]() {
            if (!open) return;
            sl->EndFigure(D2D1_FIGURE_END_OPEN);
            if (sa) { sa->AddLine({lastX, y + h}); sa->AddLine({firstX, y + h}); sa->EndFigure(D2D1_FIGURE_END_CLOSED); }
            open = false;
        };
        for (int i = 0; i < cnt; i++) {
            float v = r.at(skip + i);
            if (std::isnan(v)) { close(); continue; }
            float px = x + w * float(N - cnt + i) / float(N - 1);
            float py = y + h * (1 - std::min(v, ymax) / ymax);
            if (!open) {
                sl->BeginFigure({px, py}, D2D1_FIGURE_BEGIN_HOLLOW);
                if (sa) { sa->BeginFigure({px, y + h}, D2D1_FIGURE_BEGIN_FILLED); sa->AddLine({px, py}); }
                firstX = px; open = true;
            } else { sl->AddLine({px, py}); if (sa) sa->AddLine({px, py}); }
            lastX = px;
        }
        close();
        sl->Close(); sl->Release();
        if (sa) {
            sa->Close(); sa->Release();
            rt->FillGeometry(ga, B(C(cols[k], T::dark ? 0.16f : 0.12f)));
            ga->Release();
        }
        rt->DrawGeometry(gl, B(C(cols[k])), 2.f, roundCap);
        gl->Release();
    }
    return ymax;
}

void Gfx::bars(float x, float y, float w, float h, const Ring& r, uint32_t col, float ymax, int span) {
    int skip = std::max(0, r.count - span), cnt = r.count - skip;
    if (ymax <= 0) { for (int i = 0; i < cnt; i++) { float v = r.at(skip + i); if (!std::isnan(v)) ymax = std::max(ymax, v); } ymax = std::max(1.f, ymax * 1.1f); }
    float bw = w / span;
    for (int i = 0; i < cnt; i++) {
        float v = r.at(skip + i);
        if (std::isnan(v)) continue;
        float bh = std::max(1.f, h * std::min(v, ymax) / ymax);
        fill(x + (span - cnt + i) * bw + bw * 0.15f, y + h - bh, bw * 0.7f, bh, C(col, 0.85f));
    }
}

// ------------------------------------------------------------------ logo
void Gfx::logo(float x, float y, float s, uint32_t nCol, bool gap, uint32_t gapCol) {
    // "N" simetric (arata la fel rotit cu 180°): doua bare de 22/72 din latura si o diagonala de aceeasi grosime
    // perpendiculara; pulsul trece exact prin mijloc, cu varfurile simetrice fata de centru (mon-logo.svg, viewBox 100)
    float bw = s * 22 / 72, dw = s * 26.8f / 72;
    fill(x, y, bw, s, C(nCol), 0);
    fill(x + s - bw, y, bw, s, C(nCol), 0);
    D2D1_POINT_2F d[4] = {{x, y}, {x + dw, y}, {x + s, y + s}, {x + s - dw, y + s}};
    auto g = poly(d, 4); rt->FillGeometry(g, B(C(nCol))); g->Release();
    float th = std::max(1.5f, s * 8.5f / 72), gw = th + s * 10 / 72;
    static const float pu[6][2] = {{-0.1667f, 0.5f}, {0.3194f, 0.5f}, {0.4167f, 0.1806f}, {0.5833f, 0.8194f}, {0.6806f, 0.5f}, {1.1667f, 0.5f}};
    D2D1_POINT_2F p[6];
    for (int i = 0; i < 6; i++) p[i] = {x + pu[i][0] * s, y + pu[i][1] * s};
    auto pl = poly(p, 6, false);
    if (gap) rt->DrawGeometry(pl, B(C(gapCol)), gw, roundCap);
    rt->DrawGeometry(pl, B(C(T::brand)), th, roundCap);
    pl->Release();
}
// inscriptia vectoriala din imaginea de brand (wordmark.cpp), centrata vertical in [y, y+h];
// size = marimea fontului pe care o inlocuieste (literele au cam aceeasi inaltime)
float Gfx::wordmark(float x, float y, float h, float size) {
    float wh = size * WORDMARK_SCALE;
    return wordmarkDraw(rt, WM_NIMBUSMON, x, y + (h - wh) / 2, wh, C(T::text), C(WM_COLOR_MON), wh >= 18);
}
float Gfx::wordmarkW(float size) { return wordmarkWidth(WM_NIMBUSMON, size * WORDMARK_SCALE); }
float Gfx::wordmarkFit(float x, float cy, float w) {
    float h = w / wordmarkWidth(WM_NIMBUSMON, 1);
    wordmarkDraw(rt, WM_NIMBUSMON, x, cy - h / 2, h, C(T::text), C(WM_COLOR_MON), h >= 18);
    return h;
}

// ------------------------------------------------------------------ ilustratii (plate)
void Gfx::chipArt(float x, float y, float s) {
    float p = s * 0.14f;
    for (int i = 0; i < 6; i++) {  // pini
        float o = p + 4 + i * (s - 2 * p - 8) / 5;
        line(x + o, y, x + o, y + p, C(T::accent, 0.8f), 2);
        line(x + o, y + s - p, x + o, y + s, C(T::accent, 0.8f), 2);
        line(x, y + o, x + p, y + o, C(T::accent, 0.8f), 2);
        line(x + s - p, y + o, x + s, y + o, C(T::accent, 0.8f), 2);
    }
    fill(x + p, y + p, s - 2 * p, s - 2 * p, C(T::dark ? 0x13203A : 0xE3E9F2), 6);
    stroke(x + p, y + p, s - 2 * p, s - 2 * p, C(T::accent, 0.7f), 6, 1.5f);
    float q = s * 0.3f;
    fill(x + q, y + q, s - 2 * q, s - 2 * q, C(T::accent), 4);
}

void Gfx::fanIcon(float cx, float cy, float r, D2D1_COLOR_F c) {
    D2D1_MATRIX_3X2_F old; rt->GetTransform(&old);
    for (int i = 0; i < 3; i++) {
        rt->SetTransform(D2D1::Matrix3x2F::Rotation(i * 120.f + 20.f, {cx, cy}) * old);
        rt->DrawEllipse(D2D1::Ellipse({cx, cy - r * 0.5f}, r * 0.32f, r * 0.5f), B(c), 1.6f);
    }
    rt->SetTransform(old);
    circle(cx, cy, r * 0.16f, c);
}

void Gfx::gpuArt(float x, float y, float w, float h) {
    fill(x, y + h * 0.1f, w * 0.05f, h * 0.8f, C(0xA8B3C7), 2);  // bracket
    fill(x + w * 0.05f, y, w * 0.95f, h, C(T::dark ? 0x1B2335 : 0x2B3345), 10);
    stroke(x + w * 0.05f, y, w * 0.95f, h, C(0xFFFFFF, 0.12f), 10, 1);
    fill(x + w * 0.05f + 10, y + h - 6, w * 0.95f - 20, 3, C(T::accent));
    float fr = std::min(h * 0.36f, w * 0.14f);
    for (int i = 0; i < 3; i++) {
        float fx = x + w * 0.05f + w * 0.95f * (i + 0.5f) / 3, fy = y + h * 0.47f;
        circle(fx, fy, fr + 3, C(0x0A0D14));
        circleStroke(fx, fy, fr + 3, C(0xFFFFFF, 0.15f), 1);
        for (int b = 0; b < 9; b++) {
            float a = b * 2 * PI / 9;
            line(fx + cosf(a) * fr * 0.25f, fy + sinf(a) * fr * 0.25f, fx + cosf(a + 0.6f) * fr * 0.95f, fy + sinf(a + 0.6f) * fr * 0.95f, C(0x3A4255), 3);
        }
        circle(fx, fy, fr * 0.25f, C(0x1A1F2B));
        circleStroke(fx, fy, fr * 0.25f, C(T::accent, 0.7f), 1);
    }
}

void Gfx::pcArt(float x, float y, float w, float h) {
    fill(x, y, w, h, C(T::dark ? 0x141C2E : 0xE6EBF2), 10);
    stroke(x, y, w, h, C(T::dark ? 0xFFFFFF : 0x8C9AB5, 0.18f), 10, 1.2f);
    fill(x + w * 0.08f, y + h * 0.05f, w * 0.84f, h * 0.9f, C(T::dark ? 0x05070D : 0x1B2233, 0.9f), 6);
    float fr = std::min(w * 0.22f, h * 0.12f);
    for (int i = 0; i < 3; i++) {
        float fx = x + w * 0.72f, fy = y + h * (0.22f + i * 0.27f);
        circle(fx, fy, fr, C(T::accent, 0.10f));
        circleStroke(fx, fy, fr, C(T::accent), 3);
        circleStroke(fx, fy, fr * 0.55f, C(T::accent, 0.4f), 1.5f);
    }
    fill(x + w * 0.14f, y + h * 0.55f, w * 0.38f, h * 0.06f, C(0x6B7280), 2);  // GPU in carcasa
    fill(x + w * 0.16f, y + h * 0.18f, w * 0.22f, w * 0.22f, C(0x374151), 3);  // cooler CPU
}

void Gfx::winLogo(float x, float y, float s, D2D1_COLOR_F c) {
    float g = s * 0.08f, q = (s - g) / 2;
    fill(x, y, q, q, c); fill(x + q + g, y, q, q, c); fill(x, y + q + g, q, q, c); fill(x + q + g, y + q + g, q, q, c);
}
