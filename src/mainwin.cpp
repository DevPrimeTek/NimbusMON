// Fereastra principala NimbusMON: fara rama Windows (bara de titlu e desenata de aplicatie),
// UI "immediate mode" desenat integral cu Direct2D. Se deseneaza doar cand e vizibila;
// cand e inchisa, render target-ul este eliberat.
#include <memory>
#include "app.h"
#include "gfx.h"
#include "lang.h"
#include "sensors.h"
#include "actions.h"
#include <windowsx.h>
#include <psapi.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <commdlg.h>
#include <map>

HWND g_main = nullptr;

bool writeReport(const wstring& path);  // report.cpp

namespace {
ID2D1HwndRenderTarget* rt = nullptr;
Gfx g;
float dpi = 96, W = 0, H = 0;

struct Hit { D2D1_RECT_F r; std::function<void()> fn; };
std::vector<Hit> hits;
// glisoarele desenate in cadrul curent; cel tras cu mouse-ul se aplica in timp real
struct Slider { D2D1_RECT_F r; int* v; int lo, hi; };
std::vector<Slider> sliders;
Slider drag{}; bool dragOn = false; uint64_t dragTick = 0;
int hoverHit = -1;
// eticheta (tooltip) desenata de aplicatie: zonele se strang la desen; apare dupa 400 ms peste aceeasi zona
struct TipZone { D2D1_RECT_F r; wstring t; };
std::vector<TipZone> tipZones;
int tipZone = -1;           // zona de sub mouse
bool tipShown = false;      // a trecut intarzierea
bool tipSuppressed = false; // ascunsa dupa clic, pana iese mouse-ul din zona
const UINT_PTR TIP_TIMER = 7;
void tipAdd(float x, float y, float w, float h, const wstring& t) {
    if (!t.empty()) tipZones.push_back({D2D1::RectF(x, y, x + w, y + h), t});
}
int tipAt(float x, float y) {
    for (int i = (int)tipZones.size() - 1; i >= 0; i--) {
        auto& r = tipZones[i].r;
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return i;
    }
    return -1;
}
float mx = -1, my = -1;
// graficele: zonele lor (mouse-ul deasupra redeseneaza la fiecare miscare) si cardul cu valorile de sub mouse
std::vector<D2D1_RECT_F> chartZones;
bool overChart = false;
struct ChartTip { bool on = false; float x = 0, y = 0; wstring head; std::vector<std::pair<wstring, uint32_t>> rows; size_t nVals = 0; } chartTip;
bool inChartZone(float x, float y) {
    for (auto& r : chartZones) if (x >= r.left && x <= r.right && y >= r.top && y < r.bottom) return true;
    return false;
}
float clipT = 0, clipB = 1e9f;

// Optimizarea si programele de la pornire s-au mutat in NimbusCHK
enum Tab { TB_OVERVIEW, TB_CPU, TB_GPU, TB_STOR, TB_NET, TB_SENS, TB_PROC, TB_SYS, TB_SET, TB_COUNT };
static_assert(TB_SET == TAB_SETTINGS, "TAB_SETTINGS din app.h trebuie sa indice tabul Setari");
static_assert(TB_NET == TAB_NET, "TAB_NET din app.h trebuie sa indice tabul Retea");
const wchar_t* TABS[TB_COUNT] = {L"Prezentare", L"CPU & RAM", L"GPU", L"Stocare", L"Rețea", L"Senzori", L"Procese", L"Sistem", L"Setări"};
const wchar_t TAB_ICON[TB_COUNT] = {T::I::home, T::I::chip, T::I::gpu, T::I::disk, T::I::wifi, T::I::thermo, T::I::tasks, T::I::monitor, T::I::gear};
int tab = TB_OVERVIEW;
float scrollY[TB_COUNT] = {};
float maxScroll = 0;

wstring procFilter;
int procSort = 2; bool procDesc = true; DWORD selPid = 0;
int histRange = 0;  // graficele: 0 = 5 minute, 1 = 24 de ore, 2 = 7 zile

// consumul propriu al aplicatiei
float selfCpu = 0; uint64_t selfMem = 0, selfWs = 0, selfPrevCpu = 0, selfPrevTick = 0;

const float PAD = T::pad, GAP = T::gap, TOP = T::titleH;
const float CONTENT_TOP = 112;  // la fel ca in NimbusCHK

// ------------------------------------------------------------------ primitive UI
bool visible(float y, float h) { return y + h >= clipT && y <= clipB; }

bool region(float x, float y, float w, float h, std::function<void()> fn) {
    float t = std::max(y, clipT), b = std::min(y + h, clipB);
    if (b <= t) return false;
    hits.push_back({D2D1::RectF(x, t, x + w, b), std::move(fn)});
    return mx >= x && mx < x + w && my >= t && my < b;
}
enum { BT_NORMAL, BT_ACCENT, BT_DANGER, BT_SELECTED, BT_GHOST, BT_OUTLINE, BT_CHOICE, BT_CHOICE_ON };
void button(float x, float y, float w, float h, const wstring& t, std::function<void()> fn, int style = BT_NORMAL, bool enabled = true,
            wchar_t ic = 0) {
    bool hv = enabled && region(x, y, w, h, std::move(fn));
    float a = enabled ? 1.f : 0.45f;
    uint32_t tc = T::text;
    switch (style) {
        case BT_ACCENT: case BT_SELECTED:
            g.fill(x, y, w, h, C(T::accent, a), 9);
            if (hv) g.fill(x, y, w, h, C(0xFFFFFF, 0.12f), 9);
            tc = T::onAccent;
            break;
        case BT_DANGER:
            g.fill(x, y, w, h, C(T::bad, hv ? 0.22f : 0.12f * a), 9);
            g.stroke(x + .5f, y + .5f, w - 1, h - 1, C(T::bad, 0.5f * a), 9, 1);
            tc = T::dark ? T::dangerText : T::bad;
            break;
        case BT_OUTLINE:  // la fel ca butonul obisnuit: o singura forma de buton in aplicatie
            g.fill(x, y, w, h, C(hv ? T::hover : T::panel2, a), 9);
            g.stroke(x + .5f, y + .5f, w - 1, h - 1, C(hv ? T::muted : T::border, hv ? 0.7f : a), 9, 1);
            break;
        case BT_GHOST:
            if (hv) g.fill(x, y, w, h, C(T::hover), 9);
            tc = T::muted;
            break;
        case BT_CHOICE_ON:  // alegerea curenta: chenar si fundal discret in accent (ca placile din Setari)
            g.fill(x, y, w, h, C(T::accent, (T::dark ? 0.12f : 0.10f) * a), 9);
            g.stroke(x + .5f, y + .5f, w - 1, h - 1, C(T::accent, a), 9, 1);
            break;
        case BT_CHOICE:
            g.fill(x, y, w, h, C(T::panel2, a), 9);
            g.stroke(x + .5f, y + .5f, w - 1, h - 1, hv ? C(T::muted, 0.7f) : C(T::border, a), 9, 1);
            break;
        default:
            g.fill(x, y, w, h, C(hv ? T::hover : T::panel2, a), 9);
            g.stroke(x + .5f, y + .5f, w - 1, h - 1, C(hv ? T::muted : T::border, hv ? 0.7f : a), 9, 1);
    }
    if (ic) {
        float tw = g.textW(t, T::fsBody, 600) + 24;
        float sx = x + (w - tw) / 2;
        g.icon(ic, sx, y, 16, h, 15, C(tc, enabled ? 1.f : 0.5f));
        g.text(t, sx + 24, y, w - (sx - x) - 24, h, T::fsBody, 600, C(tc, enabled ? 1.f : 0.5f));
    } else
        g.text(t, x + 6, y, w - 12, h, T::fsBody, 600, C(tc, enabled ? 1.f : 0.5f), AL_C);
}
// butonul de actiune (34 px): latimea dupa eticheta si iconita
float btnW(const wstring& t, wchar_t ic) { return g.textW(t, T::fsBody, 600) + 32 + (ic ? 24 : 0); }
float actBtn(float x, float y, const wstring& t, wchar_t ic, std::function<void()> fn, int style = BT_NORMAL) {
    float w = btnW(t, ic);
    button(x, y, w, 34, t, std::move(fn), style, true, ic);
    return x + w;
}
// steag mic (18 x 12), desenat vectorial: emoji-urile de steag nu apar in Windows. 0 RO, 1 EN, 2 RU (ordinea din LANG_NAMES)
void drawFlag(float x, float y, int lang) {
    const float w = 18, h = 12;
    ID2D1RoundedRectangleGeometry* geo = nullptr;
    ID2D1Layer* layer = nullptr;
    Gfx::d2d->CreateRoundedRectangleGeometry(D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), 2.5f, 2.5f), &geo);
    rt->CreateLayer(&layer);
    if (geo && layer) rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), geo), layer);
    if (lang == 0) {
        const uint32_t c[3] = {0x002B7F, 0xFCD116, 0xCE1126};
        for (int i = 0; i < 3; i++) g.fill(x + i * w / 3, y, w / 3 + (i < 2 ? .5f : 0), h, C(c[i]));
    } else if (lang == 2) {
        const uint32_t c[3] = {0xFFFFFF, 0x0039A6, 0xD52B1E};
        for (int i = 0; i < 3; i++) g.fill(x, y + i * h / 3, w, h / 3 + (i < 2 ? .5f : 0), C(c[i]));
    } else {  // Union Jack simplificat
        g.fill(x, y, w, h, C(0x012169));
        g.line(x, y, x + w, y + h, C(0xFFFFFF), 2.6f);
        g.line(x, y + h, x + w, y, C(0xFFFFFF), 2.6f);
        g.line(x, y, x + w, y + h, C(0xC8102E), 0.9f);
        g.line(x, y + h, x + w, y, C(0xC8102E), 0.9f);
        g.fill(x, y + h / 2 - 2.1f, w, 4.2f, C(0xFFFFFF));
        g.fill(x + w / 2 - 2.1f, y, 4.2f, h, C(0xFFFFFF));
        g.fill(x, y + h / 2 - 1.05f, w, 2.1f, C(0xC8102E));
        g.fill(x + w / 2 - 1.05f, y, 2.1f, h, C(0xC8102E));
    }
    if (geo && layer) rt->PopLayer();
    if (layer) layer->Release();
    if (geo) geo->Release();
    g.stroke(x, y, w, h, C(T::dark ? 0xFFFFFF : 0x000000, 0.22f), 2.5f, 0.8f);
}
// bara de selectoare: o singura bara (34 px) cu segmente iconita + eticheta; cel ales e plin in accent.
// Folosita pentru toate alegerile din aplicatie (tema, limba, stil, interval, prag, perioada graficelor);
// la alegerea multipla (widget-urile separate) pot fi pline mai multe segmente.
const float SEG_H = 34;
struct SegItem { wstring t; wchar_t ic; int flag; bool sel; std::function<void()> fn; bool enabled = true; };
float segW(const SegItem& i) { return 24 + (i.ic || i.flag >= 0 ? (i.flag >= 0 ? 18 : 15) + 6 : 0) + g.textW(i.t, T::fsBody, 600); }
float segBarW(const std::vector<SegItem>& it) {
    float s = 6;
    for (auto& i : it) s += segW(i) + 2;
    return s - 2;
}
// fw > 0: bara umple exact fw, cu segmente egale (sau, daca un text nu incape, lungimea naturala + o parte egala din rest);
// daca nici asa nu incape, renunta la iconite (steagurile raman)
float segBar(float x, float y, const std::vector<SegItem>& it, float fw = 0) {
    size_t n = it.size();
    bool icons = true;
    std::vector<float> nat(n), ws(n);
    auto natural = [&](bool ic) {
        float s = 0;
        for (size_t k = 0; k < n; k++) {
            nat[k] = ic ? segW(it[k]) : 24 + (it[k].flag >= 0 ? 24 : 0) + g.textW(it[k].t, T::fsBody, 600);
            s += nat[k];
        }
        return s;
    };
    float sum = natural(true), inner = fw - 6 - 2 * float(n - 1);
    if (fw > 0 && sum > inner) { icons = false; sum = natural(false); }
    ws = nat;
    float w = sum + 6 + 2 * float(n - 1);
    if (fw > 0) {
        float eq = inner / float(n);
        bool eqOk = true;
        for (float v : nat) if (v > eq) eqOk = false;
        for (size_t k = 0; k < n; k++) ws[k] = eqOk ? eq : nat[k] + std::max(0.f, (inner - sum) / float(n));
        w = fw;
    }
    g.fill(x, y, w, SEG_H, T::dark ? C(0x000000, 0.22f) : C(0x1A2440, 0.06f), 9);
    g.stroke(x + .5f, y + .5f, w - 1, SEG_H - 1, C(T::border), 9, 1);
    float sx = x + 3;
    for (size_t k = 0; k < n; k++) {
        auto& i = it[k];
        float sw2 = ws[k], da = i.enabled ? 1.f : 0.45f;
        bool hv = i.enabled && region(sx, y + 3, sw2, 28, i.fn);
        if (i.sel) g.fill(sx, y + 3, sw2, 28, C(T::accent, da), 7);
        else if (hv) g.fill(sx, y + 3, sw2, 28, C(T::hover), 7);
        uint32_t c = i.sel ? T::onAccent : T::text;
        float a = (i.sel || hv ? 1.f : 0.85f) * da, tx = sx + std::floor((sw2 - nat[k]) / 2) + 12;
        if (i.flag >= 0) { drawFlag(std::round(tx), std::round(y + 11), i.flag); tx += 24; }
        else if (i.ic && icons) { g.icon(i.ic, tx, y + 3, 15, 28, 15, C(c, a)); tx += 21; }
        g.text(i.t, tx, y + 3, sx + sw2 - tx - 4, 28, T::fsBody, 600, C(c, a));
        sx += sw2 + 2;
    }
    return x + w;
}
// glisor cu procent (pista 4 px, maner rotund); se trage cu mouse-ul sau se misca cu rotita (±5)
void slider(float x, float y, float w, float h, int& v, int lo, int hi) {
    region(x - 10, y, w + 20, h, [] {});  // cursor mana; apasarea e tratata in WM_LBUTTONDOWN
    sliders.push_back({D2D1::RectF(x, y, x + w, y + h), &v, lo, hi});
    float cy = y + h / 2, tx = x + w * float(std::clamp(v, lo, hi) - lo) / (hi - lo);
    bool active = (mx >= x - 10 && mx < x + w + 10 && my >= y && my < y + h) || (dragOn && drag.v == &v);
    g.fill(x, cy - 2, w, 4, C(T::track), 2);
    g.fill(x, cy - 2, tx - x, 4, C(T::accent), 2);
    if (active) g.circle(tx, cy, 12, C(T::accent, 0.18f));
    g.circle(tx, cy, 8, C(T::accent));
    g.text(F(L"%d%%", v), x + w + 10, y, 48, h, T::fsBody, 600, C(T::text), AL_R);
}
void sliderSet(float px) {
    float f = std::clamp((px - drag.r.left) / (drag.r.right - drag.r.left), 0.f, 1.f);
    int nv = drag.lo + (int)std::lround(f * (drag.hi - drag.lo));
    if (nv == *drag.v) return;
    *drag.v = nv;
    uint64_t now = GetTickCount64();
    if (now - dragTick >= 33) { dragTick = now; widgetsUpdate(); }  // ~30 actualizari pe secunda
    InvalidateRect(g_main, nullptr, FALSE);
}
void toggle(float x, float y, bool on, std::function<void()> fn, bool enabled = true) {
    bool hv = enabled && region(x, y, 46, 26, std::move(fn));
    if (on) g.fill(x, y, 46, 26, C(T::accent, enabled ? 1.f : .4f), 13);
    else { g.fill(x, y, 46, 26, C(hv ? T::hover : T::track), 13); g.stroke(x, y, 46, 26, C(T::border), 13, 1); }
    g.circle(on ? x + 33 : x + 13, y + 13, 9, C(on ? T::onAccent : 0xFFFFFF, enabled ? 1.f : .5f));
}
void card(float x, float y, float w, float h) {
    if (!visible(y, h)) return;
    if (!T::dark) g.fill(x, y + 3, w, h, C(0x2A4080, 0.06f), T::radius + 1);
    g.fill(x, y, w, h, C(T::panel, T::panelA), T::radius);
    g.stroke(x, y, w, h, C(T::border, T::dark ? 0.85f : 1.f), T::radius, 1);
}
void cardTitle(float x, float y, float w, const wstring& t) { g.text(t, x + PAD, y + PAD - 2, w - 2 * PAD, 22, T::fsTitle, 700, C(T::text)); }
void iconBadge(float x, float y, float s, wchar_t ic, uint32_t col) {
    g.fill(x, y, s, s, C(col, T::dark ? 0.16f : 0.12f), s * 0.28f);
    g.icon(ic, x, y, s, s, s * 0.48f, C(col));
}

float kvCard(float x, float y, float w, const std::vector<std::pair<wstring, wstring>>& kv, int cols, const wchar_t* title = nullptr,
             float minH = 0) {
    int rows = ((int)kv.size() + cols - 1) / cols;
    float top = title ? 42.f : PAD, rh = 28;
    float h = std::max(minH, top + rows * rh + PAD - 4);
    card(x, y, w, h);
    if (!visible(y, h)) return h;
    if (title) cardTitle(x, y, w, title);
    float cw = (w - 2 * PAD) / cols, lw = 0;
    for (auto& p : kv) lw = std::max(lw, g.textW(p.first, T::fsSmall, 400) + 12);
    lw = std::min(lw, cw * 0.6f);
    for (size_t i = 0; i < kv.size(); i++) {
        int r = (int)i / cols, c = (int)i % cols;
        float xx = x + PAD + c * cw, yy = y + top + r * rh;
        g.text(kv[i].first, xx, yy, lw, rh, T::fsSmall, 400, C(T::muted));
        g.text(kv[i].second, xx + lw, yy, cw - lw - 12, rh, T::fsBody, 600, C(T::text));
    }
    return h;
}

// card cu perechi pe coloane, eticheta mica deasupra valorii (randuri de 40 px)
void kvGrid(float x, float y, float w, const std::vector<std::pair<wstring, wstring>>& kv, int cols, const wchar_t* title, float h) {
    card(x, y, w, h);
    if (!visible(y, h)) return;
    cardTitle(x, y, w, title);
    float cw = (w - 2 * PAD) / cols;
    for (size_t i = 0; i < kv.size(); i++) {
        float xx = x + PAD + (i % cols) * cw, yy = y + 42 + (i / cols) * 40;
        g.text(kv[i].first, xx, yy, cw - 10, 17, T::fsSmall, 400, C(T::muted));
        g.text(kv[i].second, xx, yy + 17, cw - 10, 20, T::fsBody, 600, C(T::text));
    }
}

// ------------------------------------------------------------------ liste cu derulare proprie
// Paginile se incadreaza in fereastra; doar listele (procese, senzori etc.) se deruleaza, fiecare separat.
enum { LS_SENS, LS_PROC, LS_PARTS, LS_DISKS, LS_GAMES, LS_COUNT };
struct ListSc { float y = 0, max = 0; D2D1_RECT_F r{}; bool on = false; };
ListSc lists[LS_COUNT];
float lsT = 0, lsB = 0;

// deschide zona listei: intoarce y-ul primului rand (deja decalat cu derularea)
float listBegin(int id, float x, float y, float w, float h) {
    auto& l = lists[id];
    lsT = clipT; lsB = clipB;
    clipT = std::max(clipT, y); clipB = std::max(clipT, std::min(clipB, y + h));
    l.r = D2D1::RectF(x, clipT, x + w, clipB); l.on = true;
    rt->PushAxisAlignedClip(l.r, D2D1_ANTIALIAS_MODE_ALIASED);
    return y - l.y;
}
void listEnd(int id, float y, float h, float contentH) {
    auto& l = lists[id];
    rt->PopAxisAlignedClip();
    clipT = lsT; clipB = lsB;
    l.max = std::max(0.f, contentH - h);
    if (l.y > l.max) { l.y = l.max; InvalidateRect(g_main, nullptr, FALSE); }
    if (l.max > 0) {
        float th = std::max(28.f, h * h / contentH), tp = y + (h - th) * (l.y / l.max);
        g.fill(l.r.right - 6, tp, 4, th, C(T::muted, 0.45f), 2);
    }
}
bool listWheel(float x, float y, float d) {
    for (auto& l : lists)
        if (l.on && l.max > 0 && x >= l.r.left && x < l.r.right && y >= l.r.top && y < l.r.bottom) {
            l.y = std::clamp(l.y + d, 0.f, l.max);
            return true;
        }
    return false;
}

// mouse-ul pe grafic: linie verticala, punctele seriilor si un card cu ora, valorile si "vinovatii" din acel interval
// (programul care a folosit cel mai mult procesorul, memoria, discul, reteaua; vezi culprits.cpp)
void chartHover(float ax, float ay, float aw, float ah, float top, const Ring* const* rs, const uint32_t* cs, const wchar_t* const* ls, int n,
                ValFmt vf, const ValFmt* vfs, std::initializer_list<int> culs) {
    float t = std::max(ay, clipT), b = std::min(ay + ah, clipB);
    if (b <= t || !n) return;
    chartZones.push_back(D2D1::RectF(ax, t, ax + aw, b));
    if (mx < ax || mx > ax + aw || my < t || my >= b) return;
    const int N = Ring::N;
    int p = std::clamp(int(std::lround((mx - ax) / aw * (N - 1))), 0, N - 1);
    float px = ax + aw * p / (N - 1);
    g.line(px, ay, px, ay + ah, C(T::muted, 0.7f), 1);
    ChartTip ct;
    ct.on = true;
    for (int i = 0; i < n; i++) {
        const Ring& r = *rs[i];
        int idx = p - (N - r.count);
        float v = idx >= 0 && idx < r.count ? r.at(idx) : NAN;
        if (!std::isnan(v) && top > 0) g.circle(px, ay + ah * (1 - std::min(v, top) / top), 4, C(cs[i]));
        ct.rows.push_back({wstring(ls[i]) + L"  " + fmtVal(v, vfs ? vfs[i] : vf), cs[i]});
    }
    ct.nVals = ct.rows.size();
    // intervalul de sub mouse, in minute de la 1.1.1970
    __time64_t now = _time64(nullptr);
    uint32_t from, to;
    tm a{}, z{};
    if (histRange == 0) {  // o valoare pe secunda
        __time64_t ts = now - (N - 1 - p) * (g_sens.intervalMs.load() / 1000);
        from = uint32_t(ts / 60); to = from + 1;
        _localtime64_s(&a, &ts);
        ct.head = F(L"%02d:%02d:%02d", a.tm_hour, a.tm_min, a.tm_sec);
    } else {
        uint32_t minutes = histRange == 1 ? 24 * 60 : 7 * 24 * 60, nowMin = uint32_t(now / 60), start = nowMin - minutes + 1;
        from = start + uint32_t((int64_t)p * minutes / N); to = start + uint32_t((int64_t)(p + 1) * minutes / N);
        if (to <= from) to = from + 1;
        __time64_t s1 = __time64_t(from) * 60, s2 = __time64_t(to) * 60;
        _localtime64_s(&a, &s1); _localtime64_s(&z, &s2);
        ct.head = F(L"%02d.%02d, %02d:%02d – %02d:%02d", a.tm_mday, a.tm_mon + 1, a.tm_hour, a.tm_min, z.tm_hour, z.tm_min);
    }
    bool first = true;
    for (int k : culs) {
        wstring nm; float v; uint32_t m;
        if (!g_sens.culprits.best(k, from, to, nm, v, m)) continue;
        static const float MINV[CU_N] = {1, 1048576, 1048576, 10240};  // sub atat nu e un vinovat
        if (v < MINV[k]) continue;
        if (first) { ct.rows.push_back({tr(L"Cine a folosit cel mai mult"), 0}); first = false; }
        const wchar_t* kn = k == CU_CPU ? L"CPU" : k == CU_RAM ? L"RAM" : k == CU_DISK ? tr(L"Fișiere") : tr(L"Rețea");  // citiri+scrieri ale programului, si din cache: nu doar discul fizic
        wstring val = k == CU_CPU ? F(v < 10 ? L"%.1f%%" : L"%.0f%%", v) : k == CU_RAM ? fmtBytes(v) : fmtRate(v);
        wstring r = wstring(kn) + L": " + nm + L"  ·  " + val;
        if (to - from > 1) { __time64_t ms = __time64_t(m) * 60; tm mt{}; _localtime64_s(&mt, &ms); r += F(L"  ·  %02d:%02d", mt.tm_hour, mt.tm_min); }
        ct.rows.push_back({r, 1});
    }
    ct.x = px; ct.y = my;
    chartTip = std::move(ct);
}

void chartCard(float x, float y, float w, float h, const wchar_t* title, std::initializer_list<int> ids,
               std::initializer_list<uint32_t> cols, std::initializer_list<const wchar_t*> labels, float ymax, ValFmt vf,
               const ValFmt* vfs = nullptr, std::initializer_list<int> culs = {}) {
    card(x, y, w, h);
    if (!visible(y, h)) return;
    float tw0 = std::min(w * 0.4f, g.textW(title, T::fsTitle, 700) + 4);
    g.text(title, x + PAD, y + PAD - 2, tw0, 22, T::fsTitle, 700, C(T::text));
    // perioada graficului: 5 minute (o valoare pe secunda) sau istoricul salvat pe disc (o valoare pe minut)
    static const wchar_t* rl[] = {L"5 min", L"24 h", nullptr};
    std::vector<SegItem> rr;
    for (int r = 0; r < 3; r++) rr.push_back({r == 2 ? wstring(tr(L"7 zile")) : wstring(rl[r]), 0, -1, histRange == r, [r] { histRange = r; }});
    float sx = segBar(x + PAD + tw0 + 12, y + 8, rr);
    const Ring* rs[6]; const Ring* live[6]; uint32_t cs[6]; const wchar_t* ls[6];
    static Ring longR[6];
    int n = 0;
    for (int id : ids) {
        live[n] = &g_sens.hist[id];
        if (histRange) { g_sens.longHist.bucket(id, histRange == 1 ? 24 * 60 : 7 * 24 * 60, false, longR[n]); rs[n] = &longR[n]; }
        else rs[n] = live[n];
        n++;
    }
    n = 0; for (auto c : cols) cs[n++] = c;
    n = 0; for (auto l : labels) ls[n++] = l;
    float lx = x + w - PAD;
    for (int i = n - 1; i >= 0; i--) {
        wstring t = wstring(ls[i]) + L"  " + fmtVal(live[i]->last(), vfs ? vfs[i] : vf);  // legenda arata mereu valoarea de acum
        float tw = g.textW(t, T::fsSmall, 600);
        if (lx - tw - 18 < sx) break;  // card ingust: legenda nu intra peste butoane
        g.text(t, lx - tw, y + PAD - 2, tw + 2, 22, T::fsSmall, 600, C(cs[i]));
        g.circle(lx - tw - 9, y + PAD + 9, 4, C(cs[i]));
        lx -= tw + 26;
    }
    float ax = x + PAD + 52, ay = y + PAD + 36, aw = w - 2 * PAD - 52, ah = h - 2 * PAD - 38;
    float top = g.chart(ax, ay, aw, ah, rs, cs, n, ymax, true, Ring::N, true);
    int gl = ah < 110 ? 2 : 4;  // grafic mic: mai putine etichete
    for (int i = 0; i <= gl; i++) {
        float v = top * (1 - float(i) / gl);
        wstring t = vfs ? F(L"%.0f", v) : vf == VF_RATE ? fmtRate(v) : vf == VF_PCT ? F(L"%.0f%%", v) : vf == VF_DEG ? F(L"%.0f°", v) : vf == VF_W ? F(L"%.0f W", v) : vf == VF_MS ? F(L"%.0f ms", v) : F(L"%.0f", v);
        g.text(t, x + 4, ay + ah * i / gl - 9, 44 + PAD, 18, T::fsTiny, 400, C(T::muted), AL_R);
    }
    g.line(ax, ay + ah, ax + aw, ay + ah, C(T::grid), 1);
    chartHover(ax, ay, aw, ah, top, rs, cs, ls, n, vf, vfs, culs);
    // capetele axei de timp
    const wchar_t* from = histRange == 0 ? L"−5 min" : histRange == 1 ? L"−24 h" : tr(L"−7 zile");
    g.text(from, ax, ay + ah + 1, 120, 16, T::fsTiny, 400, C(T::muted));
    g.text(tr(L"acum"), ax + aw - 120, ay + ah + 1, 120, 16, T::fsTiny, 400, C(T::muted), AL_R);
    if (histRange && n) {  // pauzele = minute in care aplicatia nu a rulat
        bool any = false;
        for (int i = 0; i < n && !any; i++) for (int k = 0; k < rs[i]->count && !any; k++) any = !std::isnan(rs[i]->at(k));
        if (!any) g.text(tr(L"Istoricul se strânge cât timp rulează NimbusMON."), ax, ay, aw, ah, T::fsSmall, 400, C(T::muted), AL_C);
    }
}

// card cu valoare mare si grafic mic (sparkline) in dreapta
void metricCard(float x, float y, float w, float h, const wchar_t* title, const wstring& val, uint32_t vc, const wstring& sub,
                int id, uint32_t col, float ymax, bool barsMode = false) {
    card(x, y, w, h);
    if (!visible(y, h)) return;
    g.text(title, x + PAD, y + PAD - 2, w * 0.5f, 20, T::fsBody, 700, C(T::text));
    g.text(val, x + PAD, y + h - PAD - 36 - (sub.empty() ? 0 : 14), w * 0.55f, 36, T::fsBig, 700, C(vc), 0, FT_DISPLAY);
    if (!sub.empty()) g.text(sub, x + PAD, y + h - PAD - 18, w * 0.55f, 18, T::fsSmall, 400, C(T::muted));
    float cx = x + w * 0.46f, cw = x + w - PAD - cx, cy = y + PAD + 12, ch = h - 2 * PAD - 12;
    if (barsMode) g.bars(cx, cy, cw, ch, g_sens.hist[id], col, ymax, 30);
    else { const Ring* rs[1] = {&g_sens.hist[id]}; uint32_t cs[1] = {col}; g.chart(cx, cy, cw, ch, rs, cs, 1, ymax, true, 90, false); }
}

void gauge(float cx, float cy, float r, float th, float pct, uint32_t col, const wchar_t* label, float vs) {
    g.ring(cx, cy, r, th, pct / 100, C(col), C(T::track));
    g.text(label, cx - r, cy - r * 0.62f, 2 * r, 18, T::fsSmall, 700, C(T::muted), AL_C);
    g.text(std::isnan(pct) ? L"—" : F(L"%.0f%%", pct), cx - r, cy - r * 0.3f, 2 * r, r * 0.8f, vs, 700, C(col), AL_C, FT_DISPLAY);
}

wstring fanText(const GpuInfo& g) {
    if (!std::isnan(g.fanRpm) && g.fanRpm > 0) return F(L"%.0f RPM", g.fanRpm);
    if (!std::isnan(g.fan)) return F(L"%.0f%%", g.fan);
    if (g.fanKnown) return tr(L"oprit");  // sursa sigura (ASUS) spune 0 RPM
    if (g.name.find(L"Laptop") != wstring::npos) return tr(L"controlat de laptop");
    return g.fanRpm == 0 ? tr(L"oprit") : L"—";
}
wstring powerText(const GpuInfo& g) {
    if (!std::isnan(g.powerW)) return F(g.powerEst ? L"~%.0f W" : L"%.0f W", g.powerW);
    if (!std::isnan(g.powerPct)) return F(L"%.0f%% TGP", g.powerPct);
    return L"—";
}
wstring gbPair(double used, double total) { return F(L"%.1f / %.1f GB", used / 1073741824.0, total / 1073741824.0); }
uint32_t loadCol(float v, uint32_t base) { return levelRgb(v, 75, 92, base); }
// bateria: textul de stare ("se incarca · 45 W", "2 h 10 m ramase · 18 W", "conectat la priza")
wstring batStatus(const BatteryInfo& b, bool shortForm = false) {
    wstring w = std::isnan(b.rateW) || std::fabs(b.rateW) < 0.5f ? wstring() : F(L"  ·  %.0f W", std::fabs(b.rateW));
    if (b.charging) return tr(L"se încarcă") + w;
    if (b.ac) return tr(L"conectat la priză");
    if (b.minutesLeft >= 0) return (shortForm ? fmtDur(b.minutesLeft * 60ull) : F(tr(L"%s rămase"), fmtDur(b.minutesLeft * 60ull).c_str())) + w;
    return tr(L"pe baterie") + w;
}
uint32_t batCol(const BatteryInfo& b) { return std::isnan(b.pct) || b.ac ? T::ok : b.pct <= 10 ? T::bad : b.pct <= 20 ? T::warn : T::ok; }

void openShell(const wchar_t* what) { ShellExecuteW(nullptr, L"open", what, nullptr, nullptr, SW_SHOWNORMAL); }
// butonul de actualizare (Setari si Despre): textul si ce face, dupa stare
wstring updLabel() {
    int us = g_updState.load();
    wstring v = updVerText(g_updVer);
    switch (us) {
        case UPD_CHECKING: return tr(L"Se verifică…");
        case UPD_LATEST: return tr(L"Ai ultima versiune");
        case UPD_NEWER: return F(updInstalled() ? tr(L"Actualizează la %s") : tr(L"Descarcă %s"), v.c_str());
        case UPD_ERROR: return tr(L"Nu s-a putut verifica");
        case UPD_DOWNLOADING: return F(tr(L"Se descarcă… %d%%"), g_updProg.load());
        case UPD_INSTALLING: return tr(L"Se instalează…");
        case UPD_DLFAIL: return tr(L"N-a reușit, deschide pagina");
    }
    return tr(L"Verifică acum");
}
void updAction(int us) {
    if (us == UPD_NEWER) updInstall();
    else if (us == UPD_DLFAIL) openShell(updPageUrl().c_str());
    else updStart(true);
}

// ------------------------------------------------------------------ verificari si sfaturi
// Folosite de cardul "Starea sistemului" din Prezentare si de pagina "Ce poți optimiza".
// Fiecare sfat are, cand se poate face ceva, un buton care chiar face acel lucru.
bool diagOpen = false;
bool gamesOpen = false;
float avgLast(int id, int n) {
    auto& r = g_sens.hist[id];
    double s = 0; int k = 0;
    for (int i = std::max(0, r.count - n); i < r.count; i++) { float v = r.at(i); if (!std::isnan(v)) { s += v; k++; } }
    return k ? float(s / k) : NAN;
}

std::atomic<int> ramState{0};  // 0 nimic, 1 ruleaza, 2 gata
RamCleanResult ramRes;
uint64_t ramDoneTick = 0;
void startFreeRam() {
    if (ramState == 1) return;
    // protejate: programul din prim-plan, cele care lucreaza (CPU >= 1% sau placa video) si cele mari (>= 1 GB privat)
    std::vector<DWORD> prot;
    DWORD fg = 0;
    if (HWND w = GetForegroundWindow()) GetWindowThreadProcessId(w, &fg);
    if (fg) prot.push_back(fg);
    {
        Sensors::Shared s(g_sens);
        for (auto& p : g_sens.procs) if (p.cpu >= 1.f || p.mem >= (1ull << 30)) prot.push_back(p.pid);
        for (auto& gp : g_sens.gpuProcs) if (gp.util > 0) prot.push_back(gp.pid);
    }
    ramState = 1;
    auto* arg = new std::vector<DWORD>(std::move(prot));
    HANDLE t = CreateThread(nullptr, 0, [](void* a) -> DWORD {
        auto* v = (std::vector<DWORD>*)a;
        ramRes = freeRam(*v);
        delete v;
        ramDoneTick = GetTickCount64();
        ramState = 2;
        return 0;
    }, arg, 0, nullptr);
    if (t) CloseHandle(t); else { delete arg; ramState = 0; }
}

enum { A_NONE, A_RAM, A_PROC_CPU, A_PROC_GPU, A_SENS, A_GPU, A_STOR, A_SYS, A_NET };
// extra: verificari pe care lista de probleme din senzori nu le are (sunt adaugate in cardul din Prezentare)
struct Chk { int lvl; wchar_t ic; wstring title, detail, advice; int act = A_NONE; DWORD pid = 0; bool extra = false; wstring brief; };

wstring actLabel(int a) {
    switch (a) {
    case A_RAM: return ramState == 1 ? tr(L"Se eliberează…") : tr(L"Eliberează RAM");
    case A_PROC_CPU: case A_PROC_GPU: return tr(L"Vezi în Procese");
    case A_SENS: return tr(L"Deschide Senzori");
    case A_GPU: return tr(L"Deschide GPU");
    case A_STOR: return tr(L"Deschide Stocare");
    case A_SYS: return tr(L"Deschide Sistem");
    case A_NET: return tr(L"Deschide Rețea");
    }
    return L"";
}
void runAct(int a, DWORD pid) {
    switch (a) {
    case A_RAM: startFreeRam(); return;
    case A_PROC_CPU: tab = TB_PROC; procSort = 2; procDesc = true; if (pid) selPid = pid; break;
    case A_PROC_GPU: tab = TB_PROC; procSort = 3; procDesc = true; break;
    case A_SENS: tab = TB_SENS; break;
    case A_GPU: tab = TB_GPU; gamesOpen = false; break;
    case A_STOR: tab = TB_STOR; break;
    case A_SYS: tab = TB_SYS; break;
    case A_NET: tab = TB_NET; break;
    default: return;
    }
    diagOpen = false;
    scrollY[tab] = 0;
}
// varianta scurta, pentru cardul din Prezentare: doar numele tabului spre care duce
wstring actShort(int a) {
    switch (a) {
    case A_PROC_CPU: case A_PROC_GPU: return wstring(tr(TABS[TB_PROC])) + L" ›";
    case A_SENS: return wstring(tr(TABS[TB_SENS])) + L" ›";
    case A_GPU: return wstring(tr(TABS[TB_GPU])) + L" ›";
    case A_STOR: return wstring(tr(TABS[TB_STOR])) + L" ›";
    case A_SYS: return wstring(tr(TABS[TB_SYS])) + L" ›";
    case A_NET: return wstring(tr(TABS[TB_NET])) + L" ›";
    }
    return actLabel(a);
}
void actButton(float x, float y, float w, float h, int a, DWORD pid, bool shortLbl = false) {
    button(x, y, w, h, shortLbl ? actShort(a) : actLabel(a), [a, pid] { runAct(a, pid); }, BT_OUTLINE, !(a == A_RAM && ramState == 1));
}

std::vector<Chk> buildChecks() {
    auto& L = g_sens.live; auto& gp = L.gpu;
    std::vector<Chk> ck;
    auto procs = g_sens.procs;
    const ProcRow* topCpu = nullptr; const ProcRow* topMem = nullptr;
    for (auto& p : procs) {
        if (p.pid == 0 || p.name == L"Idle" || p.name == L"System Idle Process") continue;
        if (!topCpu || p.cpu > topCpu->cpu) topCpu = &p;
        if (!topMem || p.mem > topMem->mem) topMem = &p;
    }
    // procesor
    float ca = avgLast(H_CPU, 30);
    int lv = ca >= 85 ? 2 : ca >= 60 ? 1 : 0;
    ck.push_back({lv, T::I::chip, tr(L"Procesor"),
                  F(tr(L"Încărcare medie %.0f%% în ultimul minut"), ca) + (topCpu && topCpu->cpu >= 5 ? F(tr(L"  ·  cel mai mult: %s (%.0f%%)"), topCpu->name.c_str(), topCpu->cpu) : wstring()),
                  lv ? (topCpu ? F(tr(L"Închide %s dacă nu ai nevoie de el acum sau așteaptă să termine."), topCpu->name.c_str()) : wstring())
                     : wstring(tr(L"Procesorul are destulă rezervă."))});
    ck.back().act = lv ? A_PROC_CPU : A_NONE; ck.back().pid = topCpu ? topCpu->pid : 0; ck.back().extra = true;
    ck.back().brief = F(tr(L"Procesor ocupat %.0f%%"), ca);
    // memorie
    float mp = L.memPct();
    lv = mp >= 95 ? 2 : mp >= 85 ? 1 : 0;  // aceleasi praguri ca lista de probleme
    ck.push_back({lv, T::I::ram, tr(L"Memorie (RAM)"),
                  F(tr(L"Folosită %.0f%% (%s din %s)"), mp, fmtBytes(double(L.memTotal - L.memAvail)).c_str(), fmtBytes((double)L.memTotal).c_str()) +
                      (topMem ? F(tr(L"  ·  cel mai mult: %s (%s)"), topMem->name.c_str(), fmtBytes((double)topMem->mem).c_str()) : wstring()),
                  lv ? wstring(tr(L"Închide programe sau file din browser pe care nu le folosești.")) +
                           (L.memTotal < 8ull * 1073741824ull ? tr(L" Cu mai puțin de 8 GB, mai multă RAM ajută mult.") : L"")
                     : wstring(tr(L"Memoria nu e o problemă acum."))});
    ck.back().act = lv ? A_RAM : A_NONE;
    // activitatea discului
    int nSsd = 0;
    for (auto& d : g_sens.disks) if (d.ssd || d.nvme) nSsd++;
    float da = avgLast(H_DACT, 30);
    lv = da >= 90 ? 2 : da >= 60 ? 1 : 0;
    ck.push_back({lv, T::I::disk, tr(L"Activitatea discului"),
                  F(tr(L"Activ %.0f%% din timp  ·  citire %s, scriere %s"), da, fmtRate(L.diskR).c_str(), fmtRate(L.diskW).c_str()),
                  lv ? wstring(tr(L"Ceva citește sau scrie mult (actualizări, antivirus, sincronizare în cloud). De obicei trece singur.")) +
                           (g_sens.disksReady && !nSsd ? tr(L" Un SSD ar face PC-ul mult mai rapid.") : L"")
                     : wstring(tr(L"Discul nu e ocupat."))});
    ck.back().act = lv ? A_STOR : A_NONE; ck.back().extra = true;
    ck.back().brief = F(tr(L"Disc ocupat %.0f%% din timp"), da);
    // spatiu pe discul de sistem
    wchar_t wd[MAX_PATH] = {}; GetWindowsDirectoryW(wd, MAX_PATH);
    wstring sysRoot = wstring(wd).substr(0, 3);
    for (auto& p : g_sens.parts) {
        if (_wcsicmp(p.root.c_str(), sysRoot.c_str()) || !p.total) continue;
        float pct = 100.f * (p.total - p.free) / p.total;
        lv = pct >= 95 ? 2 : pct >= 90 ? 1 : 0;
        ck.push_back({lv, T::I::disk, tr(L"Spațiu pe discul Windows"), F(tr(L"%s plin %.0f%%, liber %s"), p.root.substr(0, 2).c_str(), pct, fmtBytes((double)p.free).c_str()),
                      lv ? wstring(tr(L"Windows încetinește când discul e aproape plin. Șterge fișiere mari sau curăță cu NimbusCHK."))
                         : wstring(tr(L"Spațiu liber suficient."))});
        ck.back().act = lv ? A_STOR : A_NONE;
    }
    // temperaturi si limitarea frecventei
    float ct = L.tempSrc >= 2 ? L.cpuTemp : NAN;
    bool thr = gp.ok && (gp.throttle & (0x40 | 0x08));
    lv = (!std::isnan(gp.temp) && gp.temp >= 87) || (!std::isnan(ct) && ct >= 90) ? 2
       : (!std::isnan(gp.temp) && gp.temp >= 80) || (!std::isnan(ct) && ct >= 80) || thr ? 1 : 0;
    wstring td = L"CPU " + (std::isnan(ct) ? wstring(L"—") : F(L"%.0f °C", ct)) + L"  ·  GPU " + fmtVal(gp.temp, VF_DEG);
    if (thr) td += tr(L"  ·  placa video își reduce frecvența");
    ck.push_back({lv, T::I::thermo, tr(L"Temperaturi"), td,
                  lv ? wstring(tr(L"Când se încinge, PC-ul își reduce viteza. Curăță praful, verifică ventilatoarele, nu bloca aerisirile."))
                     : wstring(tr(L"Temperaturile sunt în regulă."))});
    ck.back().act = lv ? A_SENS : A_NONE;
    // placa video
    if (gp.ok) {
        float ga = avgLast(H_GPU, 30);
        lv = ga >= 95 ? 1 : 0;
        ck.push_back({lv, T::I::gpu, tr(L"Placa video"), F(tr(L"Încărcare medie %.0f%% în ultimul minut"), ga),
                      lv ? wstring(tr(L"E la maxim: normal într-un joc. Altfel, vezi ce o folosește (browser cu video, minare)."))
                         : wstring(tr(L"Placa video are rezervă."))});
        ck.back().act = lv ? A_PROC_GPU : A_NONE; ck.back().extra = true;
        ck.back().brief = F(tr(L"Placa video la maxim (%.0f%%)"), ga);
    }
    // sanatatea discurilor
    if (g_sens.disksReady) {
        wstring bad, worn;
        for (auto& d : g_sens.disks) {
            if (d.critWarn > 0) bad += (bad.empty() ? L"" : L", ") + d.model;
            else if (d.wear >= 90) worn += (worn.empty() ? L"" : L", ") + d.model;
        }
        lv = !bad.empty() ? 2 : !worn.empty() ? 1 : 0;
        ck.push_back({lv, T::I::shield, tr(L"Sănătatea discurilor"),
                      !bad.empty() ? F(tr(L"Problemă critică: %s"), bad.c_str()) : !worn.empty() ? F(tr(L"Aproape uzat: %s"), worn.c_str()) : wstring(tr(L"Niciun disc nu raportează probleme")),
                      lv ? wstring(tr(L"Fă acum o copie de siguranță a datelor importante. Un disc care cedează face PC-ul lent și instabil."))
                         : wstring(tr(L"Discurile sunt sănătoase."))});
        ck.back().act = lv ? A_STOR : A_NONE;
    }
    // reteaua: ping si pachete pierdute in ultimul minut; spune unde e problema (intre PC si router sau dupa router)
    {
        auto& pn = g_sens.pingNet; auto& pg = g_sens.pingGw; auto& cn = g_sens.conn;
        if (g_sens.pingTarget.load() && pn.sent >= 30) {
            bool slow = !std::isnan(pn.avg) && pn.avg >= 150;
            lv = pn.loss >= 10 ? 2 : pn.loss >= 2 || slow ? 1 : 0;
            bool home = pg.sent >= 10 && (pg.loss >= std::max(1.f, pn.loss * 0.5f) || (!std::isnan(pg.avg) && pg.avg >= 50));
            wstring d = F(tr(L"Ping %s, pachete pierdute %.0f%% în ultimul minut"), fmtVal(pn.avg, VF_MS).c_str(), pn.loss);
            if (cn.wifi && cn.signal >= 0) d += F(tr(L"  ·  semnal Wi-Fi %d%%"), cn.signal);
            wstring adv = !lv ? wstring(tr(L"Conexiunea la internet e stabilă."))
                        : home ? wstring(cn.wifi ? tr(L"Problema e între PC și router. Apropie-te de router, ridică-l mai sus sau folosește cablu ori banda de 5 GHz.")
                                                 : tr(L"Problema e între PC și router: verifică cablul și repornește routerul."))
                               : wstring(tr(L"Routerul răspunde bine, deci problema e la furnizorul de internet. Repornește routerul; dacă se repetă, anunță furnizorul."));
            ck.push_back({lv, T::I::wifi, tr(L"Rețea"), d, adv});
            ck.back().act = lv ? A_NET : A_NONE; ck.back().extra = true;
            ck.back().brief = pn.loss >= 2 ? F(tr(L"Conexiune instabilă: %.0f%% pachete pierdute"), pn.loss) : F(tr(L"Ping mare: %s"), fmtVal(pn.avg, VF_MS).c_str());
        }
    }
    // repornire
    lv = L.uptimeSec >= 7 * 86400ull ? 1 : 0;
    ck.push_back({lv, T::I::power, tr(L"Ultima repornire"), F(tr(L"Pornit de %s"), fmtDur(L.uptimeSec).c_str()),
                  lv ? wstring(tr(L"Repornește PC-ul: eliberează memoria și termină actualizările în așteptare."))
                     : wstring(tr(L"Repornit de curând."))});
    ck.back().extra = true; ck.back().brief = F(tr(L"Repornește PC-ul (pornit de %s)"), fmtDur(L.uptimeSec).c_str());
    // stabilitate: opriri neasteptate, ecrane albastre, driverul video cazut (ultimele 7 zile, din jurnalul Windows)
    if (g_sens.eventsReady) {
        FILETIME now; GetSystemTimeAsFileTime(&now);
        uint64_t lim = (((uint64_t)now.dwHighDateTime << 32) | now.dwLowDateTime) - 7ull * 86400 * 10000000;
        int nCrash = 0, nBsod = 0, nGpu = 0, nHw = 0;
        wstring lastCode;
        for (auto& e : g_sens.events) {
            if (e.time < lim) continue;
            if (e.kind == EV_CRASH) nCrash++;
            if (e.kind == EV_BSOD) { if (!nBsod) lastCode = e.detail; nBsod++; }
            if (e.kind == EV_GPU) nGpu++;
            if (e.kind == EV_HW) nHw++;
        }
        lv = nBsod || nHw || nCrash >= 2 ? 2 : nCrash || nGpu ? 1 : 0;
        wstring d;
        auto add = [&](int n, const wchar_t* t) { if (n) d += (d.empty() ? L"" : L"  ·  ") + F(t, n); };
        add(nBsod, tr(L"ecrane albastre: %d")); add(nCrash, tr(L"opriri neașteptate: %d"));
        add(nGpu, tr(L"driverul video a căzut: %d")); add(nHw, tr(L"erori hardware: %d"));
        if (d.empty()) d = tr(L"Nicio oprire neașteptată în ultimele 7 zile");
        wstring adv = nBsod && lastCode.find(L"0x116") == 0 ? wstring(tr(L"Ecranul albastru vine de la placa video: actualizează driverul plăcii video și verifică temperatura ei."))
                    : nBsod || nHw ? wstring(tr(L"Actualizează driverele (mai ales chipset și placa video) și BIOS-ul. Dacă se repetă, testează memoria RAM cu „Diagnosticare memorie Windows”."))
                    : nCrash ? wstring(tr(L"Dacă nu s-a luat curentul și nu ai ținut apăsat butonul de pornire, PC-ul s-a blocat: verifică temperaturile și sursa de alimentare."))
                    : nGpu ? wstring(tr(L"Actualizează driverul plăcii video; dacă se repetă în jocuri, verifică temperatura și consumul plăcii."))
                           : wstring(tr(L"Windows a pornit și s-a oprit normal. Detalii în tabul Sistem."));
        ck.push_back({lv, T::I::shield, tr(L"Stabilitate"), d, adv});
        ck.back().act = lv ? A_SYS : A_NONE; ck.back().extra = true; ck.back().brief = tr(L"Opriri neașteptate în ultimele 7 zile");
    }
    // bateria
    if (L.bat.present) {
        float hl = L.bat.health();
        lv = !L.bat.ac || (!std::isnan(hl) && hl < 70) ? 1 : 0;
        ck.push_back({lv, T::I::battery, tr(L"Baterie"),
                      batStatus(L.bat) + (std::isnan(hl) ? wstring() : F(tr(L"  ·  sănătate %.0f%%"), hl)),
                      !L.bat.ac ? wstring(tr(L"Pe baterie, Windows și laptopul reduc performanța ca să economisească energie. Conectează încărcătorul."))
                      : lv ? wstring(tr(L"Bateria e uzată: ține mai puțin, dar nu încetinește PC-ul cât e la priză."))
                           : wstring(tr(L"Laptopul e la priză."))});
    }
    std::stable_sort(ck.begin(), ck.end(), [](const Chk& a, const Chk& b) { return a.lvl > b.lvl; });
    return ck;
}

// ------------------------------------------------------------------ taburi
// Fiecare tab primeste inaltimea disponibila (h) si isi imparte spatiul: elementele elastice
// (graficele) iau ce ramane, listele lungi se deruleaza in interiorul cardului lor.
int topNet = 0;  // cardul de jos din Prezentare generala: 0 = programele dupa CPU, 1 = dupa retea
float drawOverview(float x, float y, float w, float h) {
    auto& L = g_sens.live;
    auto& gp = L.gpu;
    float h1 = std::clamp(h * 0.24f, 150.f, 196.f), h2 = 78, h4 = std::clamp(h * 0.34f, 190.f, 290.f);
    float hc = std::max(90.f, h - h1 - h2 - h4 - 3 * GAP);
    float c4 = (w - 3 * GAP) / 4;
    float r = std::min(58.f, std::min(c4, h1 - 46) / 2 - 10);
    bool cpuOk = g_sens.hist[H_CPU].count > 0;  // prima citire a venit (inainte: "—", nu 0%)
    struct G { const wchar_t* t; float v; uint32_t c; wstring sub; } gs[4] = {
        {L"CPU", cpuOk ? L.cpu : NAN, loadCol(L.cpu, T::cCpu), Fv(L"%.2f GHz", L.freq / 1000)},
        {L"RAM", L.memTotal ? L.memPct() : NAN, loadCol(L.memPct(), T::cRam), L.memTotal ? gbPair(double(L.memTotal - L.memAvail), (double)L.memTotal) : wstring(L"—")},
        {L"GPU", gp.util, loadCol(gp.util, T::cGpu), gp.ok ? gp.name.substr(gp.name.find(L"RTX") != wstring::npos ? gp.name.find(L"RTX") : 0) : wstring(cpuOk ? tr(L"nedetectat") : L"—")},
        {tr(L"Disc"), cpuOk ? L.diskAct : NAN, loadCol(L.diskAct, T::cDisk), cpuOk ? fmtRate(L.diskR + L.diskW) : wstring(L"—")}};
    for (int i = 0; i < 4; i++) {
        float cx = x + i * (c4 + GAP);
        card(cx, y, c4, h1);
        gauge(cx + c4 / 2, y + 16 + r + 6, r, 10, gs[i].v, gs[i].c, gs[i].t, r > 50 ? 30.f : 24.f);
        g.text(gs[i].sub, cx + 8, y + h1 - 38, c4 - 16, 24, T::fsSmall, 500, C(T::muted), AL_C);
    }
    y += h1 + GAP;

    // temperaturi si consum (+ bateria pe laptopuri)
    float c3 = (w - 2 * GAP) / 3;
    int nP = L.bat.present ? 4 : 3;
    float cP = (w - (nP - 1) * GAP) / nP;
        wstring cpuFan = std::isnan(L.cpuFanRpm) ? wstring() : L.cpuFanRpm > 0 ? F(L"%.0f RPM", L.cpuFanRpm) : wstring(tr(L"ventilator oprit"));
    // subShort: varianta scurta a subtitlului, folosita cand cardul e prea ingust pentru cea lunga
    struct P { wchar_t ic; uint32_t ic_c; const wchar_t* t; wstring v; uint32_t vc; wstring sub, subShort; } ps[4] = {
        {T::I::chip, T::cTempCpu, L"CPU", fmtVal(L.cpuTemp, VF_DEG), levelRgb(L.tempSrc >= 2 ? L.cpuTemp : NAN, 80, 90, T::cTempCpu),
         wstring(L.tempSrc == 3 ? tr(L"senzor ASUS") : L.tempSrc == 2 ? tr(L"senzor nucleu") : L.tempSrc == 1 ? tr(L"zonă ACPI") : tr(L"indisponibil")) +
             (cpuFan.empty() ? wstring() : L"  ·  " + cpuFan), cpuFan},
        {T::I::gpu, T::cTempGpu, L"GPU", fmtVal(gp.temp, VF_DEG), levelRgb(gp.temp, 80, 87, T::cWrite), gp.ok ? tr(L"ventilator ") + fanText(gp) : wstring()},
        {T::I::bolt, T::cPower, tr(L"Consum"), powerText(gp), T::cPower,
         !std::isnan(gp.powerLimitW) ? F(tr(L"limită %.0f W"), gp.powerLimitW) : wstring(tr(L"placa video"))},
        {T::I::battery, batCol(L.bat), tr(L"Baterie"), std::isnan(L.bat.pct) ? wstring(L"—") : F(L"%.0f%%", L.bat.pct), batCol(L.bat), batStatus(L.bat, true)}};
    for (int i = 0; i < nP; i++) {
        float c3 = cP, px = x + i * (cP + GAP);
        card(px, y, c3, h2);
        iconBadge(px + PAD, y + 17, 44, ps[i].ic, ps[i].ic_c);
        g.text(ps[i].t, px + PAD + 58, y + 14, 120, 22, T::fsBody, 600, C(T::text));
        // subtitlul ia tot ce lasa valoarea mare; daca nici asa nu incape, valoarea se micsoreaza (pana la 55% din card pentru subtitlu)
        wstring sub = ps[i].sub;
        if (!ps[i].subShort.empty() &&
            g.textW(sub, T::fsSmall, 400) + 4 > c3 - 2 * PAD - 58 - g.textW(ps[i].v, T::fsHuge - 8, 700, FT_DISPLAY) - 16) sub = ps[i].subShort;
        float subW = std::min(g.textW(sub, T::fsSmall, 400) + 4, c3 * 0.55f);
        // valoarea mare se micsoreaza pe ferestre inguste ca sa nu acopere subtitlul
        float vfs = T::fsHuge;
        while (vfs > 18 && g.textW(ps[i].v, vfs, 700, FT_DISPLAY) > c3 - 2 * PAD - 58 - std::max(subW, 60.f) - 16) vfs -= 2;
        g.text(sub, px + PAD + 58, y + 38, c3 - 2 * PAD - 58 - g.textW(ps[i].v, vfs, 700, FT_DISPLAY) - 16, 22, T::fsSmall, 400, C(T::muted));
        g.text(ps[i].v, px + c3 * 0.3f, y, c3 * 0.7f - PAD, h2, vfs, 700, C(ps[i].vc), AL_R, FT_DISPLAY);
    }
    y += h2 + GAP;

    chartCard(x, y, w, hc, tr(L"Încărcare"), {H_CPU, H_GPU, H_RAM}, {T::cCpu, T::cGpu, T::cRam}, {L"CPU", L"GPU", L"RAM"}, 100, VF_PCT, nullptr, {CU_CPU, CU_RAM, CU_DISK, CU_NET});
    y += hc + GAP;

    // statistici sesiune / alerte / top procese
    card(x, y, c3, h4);
    cardTitle(x, y, c3, tr(L"Statistici sesiune"));
    const struct { const wchar_t* n; int id; ValFmt f; } rows[] = {
        {L"CPU", H_CPU, VF_PCT}, {L"RAM", H_RAM, VF_PCT}, {tr(L"Temp. CPU"), H_CPUT, VF_DEG}, {L"GPU", H_GPU, VF_PCT},
        {tr(L"Temp. GPU"), H_GPUT, VF_DEG}, {tr(L"Consum GPU"), H_GPUW, VF_W}, {L"VRAM", H_VRAM, VF_PCT}};
    // coloanele se potrivesc continutului: eticheta cat cea mai lunga, "acum" cu unitatea (cat valoarea cea mai lata),
    // min / medie / max doar cifre (unitatea e deja in "acum"), impartite egal in ce ramane
    float lw = 0, aw = g.textW(tr(L"acum"), T::fsTiny, 600);
    for (auto& rw : rows) {
        lw = std::max(lw, g.textW(rw.n, T::fsSmall, 500));
        aw = std::max(aw, g.textW(fmtVal(g_sens.hist[rw.id].last(), rw.f), T::fsSmall, 700));
    }
    lw += 10; aw += 8;
    float cw = (c3 - 2 * PAD - lw - aw) / 3, yy = y + 42;
    float srh = std::min(30.f, (h4 - 42 - 22 - 10) / 7);
    auto colX = [&](int i) { return i == 0 ? x + PAD + lw : x + PAD + lw + aw + (i - 1) * cw; };
    auto colW = [&](int i) { return i == 0 ? aw : cw; };
    const wchar_t* hd[] = {tr(L"acum"), tr(L"min"), tr(L"medie"), tr(L"max")};
    for (int i = 0; i < 4; i++) g.text(hd[i], colX(i), yy, colW(i), 20, T::fsTiny, 600, C(T::muted), AL_R);
    yy += 22;
    for (auto& rw : rows) {
        auto& st = g_sens.stat[rw.id];
        g.text(rw.n, x + PAD, yy, lw, srh, T::fsSmall, 500, C(T::text));
        float v[4] = {g_sens.hist[rw.id].last(), st.n ? st.mn : NAN, st.avg(), st.n ? st.mx : NAN};
        for (int i = 0; i < 4; i++) {
            wstring s = i == 0 || std::isnan(v[i]) ? fmtVal(v[i], rw.f) : F(L"%.0f", v[i]);
            g.text(s, colX(i), yy, colW(i), srh, T::fsSmall, i == 0 ? 700 : 400, C(i == 0 ? T::text : T::muted), AL_R);
        }
        yy += srh;
    }

    float ax = x + c3 + GAP;
    card(ax, y, c3, h4);
    cardTitle(ax, y, c3, tr(L"Starea sistemului"));
    {   // lista completa, in dreapta titlului
        wstring t = tr(L"Detalii") + wstring(L" ›");
        float lw = g.textW(t, T::fsSmall, 600) + 24;
        if (g.textW(tr(L"Starea sistemului"), T::fsTitle, 700) + lw + 8 > c3 - 2 * PAD) { t = L"›"; lw = 30; }  // card ingust: doar sageata
        button(ax + c3 - PAD + 6 - lw, y + 10, lw, 28, t, [] { diagOpen = true; }, BT_GHOST);
    }
    struct Tip { int lvl; wstring msg; int act; DWORD pid; };
    std::vector<Tip> tips;
    {
        std::vector<Sensors::Issue> iss;
        g_sens.issueList(iss);
        static const int kAct[] = {A_SENS, A_NONE, A_GPU, A_RAM, A_STOR, A_STOR};  // dupa Sensors::IssueKind
        for (auto& i : iss) tips.push_back({i.lvl, i.msg, kAct[i.kind], 0});
        for (auto& c : buildChecks()) if (c.extra && c.lvl) tips.push_back({c.lvl, c.brief, c.act, c.pid});
        std::stable_sort(tips.begin(), tips.end(), [](const Tip& a, const Tip& b) { return a.lvl > b.lvl; });
    }
    int nBad = 0, nWarn = 0;
    for (auto& r : tips) (r.lvl == 2 ? nBad : nWarn)++;
    wstring hs = nBad ? F(tr(L"%zu problemă(e) critice"), (size_t)nBad) : nWarn ? F(tr(L"%zu avertisment(e)"), (size_t)nWarn) : tr(L"Totul în parametri");
    uint32_t stc = nBad ? T::bad : nWarn ? T::warn : T::ok;
    yy = y + 46;
    g.icon(nBad || nWarn ? T::I::warning : T::I::checkCircle, ax + PAD, yy, 18, 24, 15, C(stc));
    g.text(hs, ax + PAD + 26, yy, c3 - 2 * PAD - 26, 24, T::fsBody, 700, C(stc));
    yy += 32;
    if (L.tempSrc < 2) tips.push_back({0, tr(L"Temperatura reală a procesorului"), A_SENS, 0});
    const float rh = 38, bottom = y + h4 - 10;
    for (size_t i = 0; i < tips.size(); i++) {
        auto& r = tips[i];
        if (yy + rh > bottom || (i + 1 < tips.size() && yy + 2 * rh > bottom)) {  // nu mai incap: trimite la lista completa
            g.text(F(tr(L"încă %zu în Detalii"), tips.size() - i), ax + PAD, yy, c3 - 2 * PAD, rh, T::fsSmall, 400, C(T::muted));
            yy += rh;
            break;
        }
        uint32_t c = r.lvl == 2 ? T::bad : r.lvl == 1 ? T::warn : T::muted;
        float bw = r.act ? std::min(c3 * 0.42f, g.textW(actShort(r.act), T::fsSmall, 600) + 26) : 0;
        g.icon(r.lvl ? T::I::warning : T::I::info, ax + PAD, yy, 18, rh, 13, C(c));
        g.text(r.msg, ax + PAD + 26, yy, c3 - 2 * PAD - 26 - (bw ? bw + 8 : 0), rh, T::fsSmall, 600, C(r.lvl ? c : T::text), TX_WRAP);
        if (r.act) actButton(ax + c3 - PAD - bw, yy + 5, bw, rh - 10, r.act, r.pid, true);
        yy += rh;
    }
    yy += 4;
    if (yy + 20 <= bottom) {
        g.icon(T::I::clock, ax + PAD, yy, 18, 20, 13, C(T::muted));
        g.text(tr(L"Pornit de ") + fmtDur(L.uptimeSec), ax + PAD + 26, yy, c3 - 2 * PAD, 20, T::fsSmall, 400, C(T::muted)); yy += 24;
    }
    if (yy + 20 <= bottom) {
        g.icon(T::I::pulse, ax + PAD, yy, 18, 20, 13, C(T::muted));
        g.text(tr(L"Monitorizare de ") + fmtDur((GetTickCount64() - g_sens.startedTick) / 1000), ax + PAD + 26, yy, c3 - 2 * PAD, 20, T::fsSmall, 400, C(T::muted));
    }

    float px = ax + c3 + GAP;
    card(px, y, c3, h4);
    cardTitle(px, y, c3, tr(L"Top procese"));
    {   // comutator CPU | Retea in dreapta titlului (fara iconite cand cardul e ingust)
        auto set = [](int v) { topNet = v; g_sens.wantNetUi = v == 1; };
        std::vector<SegItem> it{{L"CPU", T::I::chip, -1, topNet == 0, [set] { set(0); }}, {tr(L"Rețea"), T::I::wifi, -1, topNet == 1, [set] { set(1); }}};
        float room = c3 - 2 * PAD - g.textW(tr(L"Top procese"), T::fsTitle, 700) - 12;
        if (segBarW(it) > room) for (auto& i : it) i.ic = 0;
        segBar(px + c3 - PAD - segBarW(it), y + 8, it);
    }
    auto pr = g_sens.procs;
    float prh = 30;
    yy = y + 48;
    if (topNet == 0) {
        size_t np = std::min<size_t>(pr.size(), (size_t)std::max(1.f, (h4 - 50 - 8) / prh));  // cate incap
        std::partial_sort(pr.begin(), pr.begin() + np, pr.end(), [](auto& a, auto& b) { return a.cpu > b.cpu; });
        for (size_t i = 0; i < np; i++) {
            g.text(pr[i].name, px + PAD, yy, c3 - 2 * PAD - 150, prh, T::fsSmall, 500, C(T::text));
            g.text(F(L"%.1f%%", pr[i].cpu), px + c3 - PAD - 150, yy, 60, prh, T::fsSmall, 700, C(T::cCpu), AL_R);
            g.text(fmtBytes((double)pr[i].mem), px + c3 - PAD - 86, yy, 86, prh, T::fsSmall, 400, C(T::muted), AL_R);
            yy += prh;
        }
        if (pr.empty()) g.text(tr(L"se colectează…"), px + PAD, yy, c3, 24, T::fsSmall, 400, C(T::muted));
    } else if (!isAdmin()) {
        g.text(kStore ? tr(L"Traficul pe program are nevoie de drepturi de administrator; versiunea din Microsoft Store rulează fără ele.") : tr(L"Traficul pe program se vede doar când NimbusMON rulează ca administrator."),
               px + PAD, yy, c3 - 2 * PAD, 60, T::fsSmall, 400, C(T::muted), TX_WRAP);
    } else {
        // programele care folosesc reteaua acum, dupa viteza totala; coloane descarcat / incarcat
        pr.erase(std::remove_if(pr.begin(), pr.end(), [](const ProcRow& p) { return std::isnan(p.netRx) || p.netRx + p.netTx < 1024; }), pr.end());
        size_t np = std::min<size_t>(pr.size(), (size_t)std::max(1.f, (h4 - 50 - 8) / prh));
        std::partial_sort(pr.begin(), pr.begin() + np, pr.end(), [](auto& a, auto& b) { return a.netRx + a.netTx > b.netRx + b.netTx; });
        float cwr = std::min(96.f, (c3 - 2 * PAD) * 0.3f);
        for (size_t i = 0; i < np; i++) {
            g.text(pr[i].name, px + PAD, yy, c3 - 2 * PAD - 2 * cwr, prh, T::fsSmall, 500, C(T::text));
            g.text(L"↓ " + fmtRate(pr[i].netRx), px + c3 - PAD - 2 * cwr, yy, cwr, prh, T::fsSmall, 700, C(T::cDown), AL_R);
            g.text(L"↑ " + fmtRate(pr[i].netTx), px + c3 - PAD - cwr, yy, cwr, prh, T::fsSmall, 700, C(T::cUp), AL_R);
            yy += prh;
        }
        if (pr.empty())
            g.text(g_sens.netProcsOk ? tr(L"Niciun program nu folosește rețeaua acum.") : tr(L"se colectează…"), px + PAD, yy, c3 - 2 * PAD, 24, T::fsSmall, 400, C(T::muted));
    }
    return y + h4;
}

// ------------------------------------------------------------------ "Ce ocupa memoria" + "Elibereaza RAM"

void drawRamTop(float x, float y, float w, float h) {
    card(x, y, w, h);
    cardTitle(x, y, w, tr(L"Ce ocupă memoria"));
    if (!visible(y, h)) return;
    auto& L = g_sens.live;
    float lw = (w - GAP) * 0.58f, rx = x + lw + GAP, rw = w - lw - GAP - PAD;
    // primele 5 programe dupa memoria privata
    std::vector<ProcRow> top = g_sens.procs;
    size_t nTop = h < 150 ? 4 : 5;  // cate randuri incap
    std::partial_sort(top.begin(), top.begin() + std::min<size_t>(nTop, top.size()), top.end(),
                      [](const ProcRow& a, const ProcRow& b) { return a.mem > b.mem; });
    if (top.size() > nTop) top.resize(nTop);
    float yy = y + 44, rh = 20, nw = lw * 0.36f, bw = lw - PAD - nw - 90;
    for (auto& p : top) {
        float frac = L.memTotal ? float(p.mem) / L.memTotal : 0;
        g.text(p.name, x + PAD, yy, nw - 8, rh, T::fsSmall, 600, C(T::text));
        g.fill(x + PAD + nw, yy + 7, bw, 6, C(T::track), 3);
        g.fill(x + PAD + nw, yy + 7, std::max(3.f, bw * std::min(frac, 1.f)), 6, C(T::cRam), 3);
        g.text(fmtBytes((double)p.mem) + F(L"  %.0f%%", frac * 100), x + PAD + nw + bw, yy, 90, rh, T::fsSmall, 700, level(frac * 100, 25, 50), AL_R);
        yy += rh;
    }
    if (top.empty()) g.text(tr(L"Se citesc procesele…"), x + PAD, yy, lw, rh, T::fsSmall, 400, C(T::muted));

    int st = ramState;
    button(rx, y + 12, std::min(240.f, rw), 34, st == 1 ? tr(L"Se eliberează…") : tr(L"Eliberează RAM"), [] { startFreeRam(); }, BT_ACCENT, st != 1, T::I::bolt);
    wstring msg; uint32_t col = T::muted;
    if (st == 2 && GetTickCount64() - ramDoneTick < 60000) {
        msg = F(tr(L"Eliberat %s. %d programe din fundal golite, %d protejate."), fmtBytes((double)ramRes.freed).c_str(), ramRes.trimmed, ramRes.skipped);
        if (ramRes.cachePurged) msg += wstring(L" ") + tr(L"Cache-ul din memorie a fost golit.");
        col = T::ok;
    } else {
        msg = tr(L"Golește memoria nefolosită a programelor din fundal. Programul activ, jocurile și programele mari care lucrează nu sunt atinse.");
        if (!isAdmin() && !kStore) msg += wstring(L" ") + tr(L"Ca administrator golește și cache-ul din memorie.");
    }
    g.text(msg, rx, y + 56, rw, h - 56 - 10, T::fsSmall, 400, C(col), AL_L | TX_WRAP | TX_TOP);
}

float drawCpu(float x, float y, float w, float h) {
    auto& L = g_sens.live; auto& S = g_sens.sys;
    float hh = 130, mh = h < 700 ? 104.f : 120.f, hk = 166;
    float rmh = 152;  // "Ce ocupa memoria"
    // pagina nu se deruleaza: cand nu e loc, dispare intai randul cu cele trei mini-grafice (valorile sunt si in antet),
    // apoi cardurile de detalii trec pe mai multe coloane (mai joase)
    bool metric = h >= hh + 130 + mh + rmh + hk + 4 * GAP;
    bool compact = !metric && h < hh + 130 + rmh + hk + 3 * GAP;
    if (compact) { hk = 130; rmh = 132; }  // "Ce ocupa memoria" cu 4 programe in loc de 5
    float ch = std::max(compact ? 110.f : 130.f, h - hh - (metric ? mh + GAP : 0) - hk - rmh - 3 * GAP);
    // antet cu procesorul
    card(x, y, w, hh);
    g.chipArt(x + 22, y + 22, 86);
    float tx = x + 134, tw = w - 134 - PAD;
    g.text(S.cpu.empty() ? tr(L"Procesor") : S.cpu, tx, y + 18, tw, 28, T::fsTitle + 3, 700, C(T::text));
    struct KV { const wchar_t* k; wstring v; uint32_t c; } kv[] = {
        {tr(L"Nuclee / fire"), F(L"%d / %d", S.cores, S.threads), T::text},
        {tr(L"Frecvență"), Fv(L"%.0f MHz", L.freq), T::text},
        {tr(L"Frecvență de bază"), Fv(L"%.0f MHz", L.baseFreq), T::text},
        {tr(L"Frecvență max"), Fv(L"%.0f MHz", g_sens.stat[H_FREQ].n ? g_sens.stat[H_FREQ].mx : NAN), T::text},
        {tr(L"Temperatură"), L.tempSrc ? F(L"%.0f °C", L.cpuTemp) : wstring(L"—"), T::text},
        {tr(L"Încărcare"), F(L"%.1f%%", L.cpu), T::ok}};
    float kw = tw / 6;
    for (int i = 0; i < 6; i++) {
        g.text(kv[i].k, tx + i * kw, y + 62, kw - 8, 18, T::fsSmall, 400, C(T::muted));
        g.text(kv[i].v, tx + i * kw, y + 82, kw - 8, 28, T::fsTitle + 1, 700, C(kv[i].c));
    }
    y += hh + GAP;

    // incarcare pe nucleu: coloane verticale segmentate (inaltime elastica)
    int n = (int)L.cores.size();
    card(x, y, w, ch);
    cardTitle(x, y, w, tr(L"Încărcare pe nucleu (fir de execuție)"));
    if (n > 0 && visible(y, ch)) {
        float ax = x + PAD + 4, aw = w - 2 * PAD - 8, ay = y + 50, ah = ch - 50 - 36;
        float cwid = aw / n, bw = std::min(26.f, cwid * 0.62f);
        for (int i = 0; i < n; i++) {
            float bx = ax + i * cwid + (cwid - bw) / 2, v = L.cores[i];
            g.fill(bx, ay, bw, ah, C(T::track), 3);
            float fh = std::max(3.f, ah * std::min(v, 100.f) / 100);
            uint32_t c = levelRgb(v, 75, 92, T::ok);
            g.fill(bx, ay + ah - fh, bw, fh, C(c), 3);
        }
        for (float sy = ay + 7; sy < ay + ah; sy += 7) g.line(ax, sy, ax + aw, sy, C(T::panel, 0.9f), 1.6f);  // segmente
        for (int i = 0; i < n; i++)
            if ((i + 1) % 4 == 0 || i == 0)
                g.text(std::to_wstring(i + 1), ax + i * cwid, ay + ah + 6, cwid, 18, T::fsTiny, 600, C(T::muted), AL_C);
        g.text(F(tr(L"cel mai încărcat: #%d  %.0f%%"), int(std::max_element(L.cores.begin(), L.cores.end()) - L.cores.begin()) + 1,
                 *std::max_element(L.cores.begin(), L.cores.end())), x + w - PAD - 300, y + PAD - 2, 300, 22, T::fsSmall, 600, C(T::muted), AL_R);
    }
    y += ch + GAP;

    if (metric) {
        float c3 = (w - 2 * GAP) / 3;
        metricCard(x, y, c3, mh, L"CPU", F(L"%.0f%%", L.cpu), T::cCpu, L"", H_CPU, T::cCpu, 100);
        metricCard(x + c3 + GAP, y, c3, mh, tr(L"Frecvență"), Fv(L"%.0f MHz", L.freq), T::text, L"", H_FREQ, T::accent, 0, true);
        metricCard(x + 2 * (c3 + GAP), y, c3, mh, L"RAM", F(L"%.0f%%", L.memPct()), T::cRam, L"", H_RAM, T::cRam, 100);
        y += mh + GAP;
    }
    drawRamTop(x, y, w, rmh);
    y += rmh + GAP;

    // detalii procesor si memorie, alaturate
    std::vector<std::pair<wstring, wstring>> kvP = {
        {tr(L"Procese / fire"), F(L"%lu / %lu", L.procs, L.threads)}, {L"Cache L2 / L3", F(L"%u MB / %u MB", S.l2KB / 1024, S.l3KB / 1024)},
        {tr(L"Sursă temperatură"), L.tempSrc == 3 ? tr(L"senzor ASUS (controlerul laptopului)") : L.tempSrc == 2 ? tr(L"senzor nucleu (LibreHardwareMonitor)") : L.tempSrc == 1 ? tr(L"zonă ACPI placă de bază") : tr(L"indisponibilă")},
        {tr(L"Pornit de"), fmtDur(L.uptimeSec)}};
    wstring mods; uint32_t sp = 0;
    for (auto& m : S.ram) { mods += (mods.empty() ? L"" : L" + ") + F(L"%u GB", m.mb / 1024); sp = m.cfgSpeed; }
    std::vector<std::pair<wstring, wstring>> kvM = {
        {tr(L"RAM totală"), fmtBytes((double)L.memTotal)}, {tr(L"Folosită"), fmtBytes(double(L.memTotal - L.memAvail)) + F(L"  (%.0f%%)", L.memPct())},
        {tr(L"Disponibilă"), fmtBytes((double)L.memAvail)}, {tr(L"Memorie alocată"), fmtBytes((double)L.commit) + L" / " + fmtBytes((double)L.commitLimit)},
        {tr(L"Module"), mods.empty() ? L"—" : mods}, {tr(L"Frecvență RAM"), sp ? F(L"%u MT/s", sp) : wstring(L"—")}};
    if (compact) {  // fereastra joasa: un singur card pe toata latimea, 5 coloane cu eticheta deasupra valorii
        kvP.insert(kvP.end(), kvM.begin(), kvM.end());
        kvGrid(x, y, w, kvP, 5, tr(L"Procesor și memorie"), hk);
        return y + hk;
    }
    float w1 = (w - GAP) * 0.40f, w2 = w - GAP - w1;
    kvCard(x, y, w1, kvP, 1, tr(L"Detalii procesor"), hk);
    kvCard(x + w1 + GAP, y, w2, kvM, 2, tr(L"Memorie"), hk);
    return y + hk;
}

// min / medie / max pe ultimele 5 minute (aceeasi fereastra ca graficul)
wstring statLine(int id, ValFmt vf) {
    auto& r = g_sens.hist[id];
    float mn = INFINITY, mx = -INFINITY; double s = 0; int k = 0;
    for (int i = 0; i < r.count; i++) {
        float v = r.at(i);
        if (std::isnan(v)) continue;
        mn = std::min(mn, v); mx = std::max(mx, v); s += v; k++;
    }
    return k ? F(tr(L"min %s · medie %s · max %s"), fmtVal(mn, vf).c_str(), fmtVal(float(s / k), vf).c_str(), fmtVal(mx, vf).c_str()) : wstring(L"—");
}

// card cu o valoare: titlu, valoarea mare, o bara (frac NaN = fara bara) si pana la doua randuri de detalii
void valCard(float x, float y, float w, float h, const wstring& title, const wstring& val, uint32_t vc, const wstring& side,
             float frac, uint32_t barCol, const wstring& l1, const wstring& l2) {
    card(x, y, w, h);
    if (!visible(y, h)) return;
    g.text(title, x + PAD, y + PAD - 2, w - 2 * PAD, 20, T::fsBody, 700, C(T::text));
    g.text(val, x + PAD, y + PAD + 22, w * 0.6f, 40, T::fsBig, 700, C(vc), 0, FT_DISPLAY);
    if (!side.empty()) g.text(side, x + w * 0.4f, y + PAD + 22, w * 0.6f - PAD, 40, T::fsSmall, 400, C(T::muted), AL_R);
    float ly = y + PAD + 72;
    if (!std::isnan(frac)) { g.bar(x + PAD, ly, w - 2 * PAD, 8, std::clamp(frac, 0.f, 1.f), C(barCol), C(T::track)); ly += 22; }
    if (!l1.empty()) { g.text(l1, x + PAD, ly, w - 2 * PAD, 20, T::fsSmall, 600, C(T::text)); ly += 24; }
    if (!l2.empty()) g.text(l2, x + PAD, ly, w - 2 * PAD, 20, T::fsSmall, 600, C(T::muted));
}
// tipul motorului folosit de un program (din contoarele Windows "GPU Engine")
wstring engineName(const wstring& e) {
    if (e == L"3D") return L"3D";
    if (e.rfind(L"VideoDecode", 0) == 0) return tr(L"decodare video");
    if (e.rfind(L"VideoEncode", 0) == 0) return tr(L"codare video");
    if (e.rfind(L"Compute", 0) == 0) return tr(L"calcul");
    if (e.rfind(L"Copy", 0) == 0) return tr(L"copiere");
    return e;
}

// de ce placa video nu merge la frecventa maxima, explicat simplu (motivele vin de la driverul NVIDIA)
struct Why { int lvl; wstring head, body; };
Why gpuSpeedWhy(const GpuInfo& gp) {
    auto t = gp.throttle;
    float tc = gp.temp, u = gp.util;
    bool idle = (t & 0x1) || (!std::isnan(u) && u < 30);
    if (!gp.detailed) {
        if (idle) return {0, tr(L"În repaus"), tr(L"Are puțin de lucru, așa că își scade singură frecvența și consumul. E normal și economisește energie.")};
        return {0, tr(L"Lucrează"), tr(L"Motivele exacte pentru care își reduce frecvența le dă doar driverul NVIDIA; se încarcă în câteva secunde.")};
    }
    if (t & (0x8 | 0x80))
        return {2, tr(L"Încetinire de urgență"), tr(L"Placa video și-a redus brusc frecvența la semnalul plăcii de bază sau al sursei. Verifică alimentatorul, cablurile de alimentare și temperatura.")};
    bool hot = !std::isnan(tc) && tc >= 80;
    if ((t & 0x40) || ((t & 0x20) && hot))
        return {!std::isnan(tc) && tc >= 87 ? 2 : 1, tr(L"Limitată de temperatură"),
                F(tr(L"La %.0f °C își reduce frecvența ca să nu se supraîncălzească. Curăță praful, verifică ventilatoarele și nu bloca aerisirile."), tc)};
    if (idle)
        return {0, tr(L"În repaus"), tr(L"Are puțin de lucru, așa că își scade singură frecvența și consumul. E normal și economisește energie.") +
                                         wstring((t & 0x20) ? tr(L" Limita termică raportată de driver e doar preventivă la această temperatură.") : L"")};
    if (t & 0x4)
        return {0, tr(L"Limitată de consum"), (std::isnan(gp.powerLimitW) ? wstring(tr(L"Folosește tot consumul permis.")) : F(tr(L"Folosește tot consumul permis (%.0f W)."), gp.powerLimitW)) +
                                                  tr(L" E normal sub sarcină. Pe laptop, modul de performanță al producătorului poate permite mai mult.")};
    if (t & 0x20)
        return {0, tr(L"Limită termică preventivă"), F(tr(L"Driverul ține frecvența puțin mai jos, deși placa are doar %.0f °C. Nu e o problemă."), tc)};
    return {0, tr(L"Merge la viteză maximă"), tr(L"Nimic nu o limitează acum.")};
}

float drawGpu(float x, float y, float w, float h) {
    auto& gp = g_sens.live.gpu;
    if (!gp.ok) {
        card(x, y, w, 80);
        g.text(tr(L"Nu a fost găsită o placă video dedicată. Pentru alte plăci, folosește tabul Senzori cu LibreHardwareMonitor."),
               x + PAD, y, w - 2 * PAD, 80, T::fsBody, 400, C(T::muted));
        return y + 80;
    }
    wstring thr; throttleText(gp.throttle, thr);
    // pagina nu se deruleaza: graficul apare doar cand are loc; pe ecrane joase antetul si incarcarea se strang
    float hh = 168, r1 = 196, r2 = 206, rowH = 34, kvH = 27;
    bool chart = h >= hh + r1 + r2 + 3 * GAP + 110;
    if (h < hh + r1 + r2 + 2 * GAP) { hh = 152; r2 = 176; rowH = 30; kvH = 25; }
    card(x, y, w, hh);
    g.gpuArt(x + 20, y + 34, 220, 100);
    float tx = x + 270, tw = w - 270 - PAD;
    g.text(gp.name, tx, y + 16, tw, 28, T::fsTitle + 3, 700, C(T::text));
    std::pair<const wchar_t*, wstring> kv[] = {
        {L"Driver", gp.driver.empty() ? L"—" : gp.driver},
        {L"VRAM", F(L"%.1f / %.1f GB", gp.memUsedMB / 1024, gp.memTotalMB / 1024)},
        {tr(L"Limită consum"), fmtVal(gp.powerLimitW, VF_W)},
        {L"PCIe", gp.pcieGen ? F(L"Gen %d x%d", gp.pcieGen, gp.pcieWidth) : wstring(L"—")},
        {tr(L"Frecvență nucleu"), Fv(L"%.0f MHz", gp.clockGr)},
        {tr(L"Ventilator"), fanText(gp) + (std::isnan(gp.fan) || std::isnan(gp.fanRpm) ? L"" : F(L" (%.0f%%)", gp.fan))},
        {tr(L"Stare energie"), gp.pstate >= 0 ? F(L"P%d", gp.pstate) : wstring(L"—")},
        {tr(L"Limitare frecvență"), thr}};
    float cw = tw / 2, kw = 0;
    for (auto& k : kv) kw = std::max(kw, g.textW(k.first, T::fsSmall, 400) + 12);
    kw = std::min(kw, cw * 0.5f);
    for (int i = 0; i < 8; i++) {
        float kx = tx + (i % 2) * cw, ky = y + 52 + (i / 2) * kvH;
        g.text(kv[i].first, kx, ky, kw - 6, 24, T::fsSmall, 400, C(T::muted));
        g.text(kv[i].second, kx + kw, ky, cw - kw - 10, 24, T::fsBody, 600, C(T::text));
    }
    if (!gp.detailed) g.text(tr(L"Se încarcă detaliile NVIDIA (driver, PCIe, limitări)…"), tx, y + hh - 26, tw, 18, T::fsTiny, 400, C(T::muted));
    y += hh + GAP;

    // rand 1: viteza, temperatura, consum
    float hc = h - hh - r1 - r2 - 3 * GAP;
    float c3 = (w - 2 * GAP) / 3;
    {   // viteza: frecventa acum fata de maxim si de ce nu merge la maxim, in cuvinte simple
        card(x, y, c3, r1);
        g.text(tr(L"Viteza plăcii video"), x + PAD, y + PAD - 2, c3 - 2 * PAD, 20, T::fsBody, 700, C(T::text));
        bool hasClk = !std::isnan(gp.clockGr) && gp.clockGrMax > 0;
        g.text(std::isnan(gp.clockGr) ? wstring(L"—") : Fv(L"%.0f MHz", gp.clockGr), x + PAD, y + PAD + 22, c3 * 0.6f, 40, T::fsBig, 700, C(T::cGpu), 0, FT_DISPLAY);
        if (hasClk) {
            g.text(Fv(tr(L"din %.0f MHz"), gp.clockGrMax), x + c3 * 0.4f, y + PAD + 22, c3 * 0.6f - PAD, 40, T::fsSmall, 400, C(T::muted), AL_R);
            g.bar(x + PAD, y + PAD + 72, c3 - 2 * PAD, 8, std::min(1.f, gp.clockGr / gp.clockGrMax), C(T::cGpu), C(T::track));
        }
        Why why = gpuSpeedWhy(gp);
        uint32_t col = why.lvl == 2 ? T::bad : why.lvl == 1 ? T::warn : T::ok;
        float wy = y + PAD + 92;
        g.icon(why.lvl ? T::I::warning : T::I::checkCircle, x + PAD, wy, 20, 20, 14, C(col));
        g.text(why.head, x + PAD + 26, wy, c3 - 2 * PAD - 26, 20, T::fsSmall, 700, C(col));
        g.text(why.body, x + PAD, wy + 24, c3 - 2 * PAD, y + r1 - PAD - wy - 24, T::fsSmall, 400, C(T::muted), TX_WRAP | TX_TOP);
    }
    valCard(x + c3 + GAP, y, c3, r1, tr(L"Temperatură"), fmtVal(gp.temp, VF_DEG), levelRgb(gp.temp, 80, 87, T::cWrite), L"",
            std::isnan(gp.temp) ? NAN : gp.temp / 100, levelRgb(gp.temp, 80, 87, T::cWrite), tr(L"ventilator ") + fanText(gp), statLine(H_GPUT, VF_DEG));
    valCard(x + 2 * (c3 + GAP), y, c3, r1, tr(L"Consum"), powerText(gp), T::cPower,
            std::isnan(gp.powerLimitW) ? wstring() : F(tr(L"din %.0f W"), gp.powerLimitW),
            std::isnan(gp.powerW) || std::isnan(gp.powerLimitW) || gp.powerLimitW <= 0 ? NAN : gp.powerW / gp.powerLimitW, T::cPower,
            std::isnan(gp.powerW) || std::isnan(gp.powerLimitW) || gp.powerLimitW <= 0 ? wstring() : F(tr(L"%.0f%% din limită"), 100 * gp.powerW / gp.powerLimitW),
            statLine(H_GPUW, VF_W));
    y += r1 + GAP;

    // rand 2, pe toata latimea, in doua jumatati egale: incarcarea totala (stanga), incarcarea pe parti ale placii (dreapta)
    card(x, y, w, r2);
    float hw = w / 2;
    // un rand: eticheta, bara si valoarea din dreapta
    auto loadRow = [&](float rx, float ry, float rw, const wstring& label, float frac, uint32_t col, const wstring& val) {
        float lbw = std::min(170.f, rw * 0.36f), vw = 120;
        g.text(label, rx, ry, lbw - 8, 24, T::fsBody, 600, C(T::text));
        g.bar(rx + lbw, ry + 8, rw - lbw - vw - 10, 8, std::isnan(frac) ? 0 : std::clamp(frac, 0.f, 1.f), C(col), C(T::track));
        g.text(val, rx + rw - vw, ry, vw, 24, T::fsBody, 700, C(std::isnan(frac) ? T::muted : col), AL_R);
    };
    const float ry0 = y + PAD + 32;
    float lx = x + PAD, lw2 = hw - 2 * PAD;
    g.text(tr(L"Încărcare"), lx, y + PAD - 2, lw2, 20, T::fsBody, 700, C(T::text));
    loadRow(lx, ry0, lw2, tr(L"Placa video"), gp.util / 100, loadCol(gp.util, T::cGpu), fmtVal(gp.util, VF_PCT));
    loadRow(lx, ry0 + rowH, lw2, tr(L"Controler memorie"), gp.memUtil / 100, T::cRam, fmtVal(gp.memUtil, VF_PCT));
    loadRow(lx, ry0 + 2 * rowH, lw2, tr(L"Memorie video"), gp.memTotalMB > 0 ? gp.memUsedMB / gp.memTotalMB : NAN, T::cVram,
            F(L"%.1f / %.0f GB", gp.memUsedMB / 1024, gp.memTotalMB / 1024));
    g.text(statLine(H_GPU, VF_PCT), lx, ry0 + 3 * rowH + 6, lw2, 20, T::fsSmall, 600, C(T::muted));
    g.line(x + hw, y + PAD, x + hw, y + r2 - PAD, C(T::grid), 1);

    float rx2 = x + hw + PAD, rw2 = hw - 2 * PAD;
    g.text(tr(L"Părțile plăcii video"), rx2, y + PAD - 2, rw2, 20, T::fsBody, 700, C(T::text));
    static const wchar_t* engLabel[GPU_ENG_COUNT] = {L"3D", L"CUDA / AI", L"Video", L"Copiere"};
    static const uint32_t engCol[GPU_ENG_COUNT] = {T::cGpu, T::cPower, T::cWrite, T::cRam};
    int shown = 0;
    for (int k = 0; k < GPU_ENG_COUNT; k++) {
        float u = g_sens.gpuEng[k];
        if (std::isnan(u)) continue;  // partea nu exista pe aceasta placa
        // pe NVIDIA, CUDA si AI ruleaza pe aceeasi parte ca 3D cand Windows nu raporteaza o parte "Compute" separata
        wstring lbl = k == GPU_ENG_COPY ? wstring(tr(engLabel[k]))
                    : k == GPU_ENG_3D && std::isnan(g_sens.gpuEng[GPU_ENG_COMPUTE]) ? wstring(L"3D / CUDA") : wstring(engLabel[k]);
        loadRow(rx2, ry0 + shown * rowH, rw2, lbl, u / 100, engCol[k], F(L"%.0f%%", u));
        shown++;
    }
    if (!shown)
        g.text(g_sens.gpuProcsOk ? tr(L"Se citește încărcarea pe părți…") : tr(L"Windows nu raportează încărcarea pe părți ale plăcii video."),
               rx2, ry0, rw2, 24, T::fsSmall, 400, C(T::muted));
    if (!chart) return y + r2;
    y += r2 + GAP;

    // rand 3: graficul pe ultimele 5 minute
    static const ValFmt vfs[] = {VF_PCT, VF_PCT, VF_DEG};
    chartCard(x, y, w, hc, tr(L"Istoric"), {H_GPU, H_VRAM, H_GPUT}, {T::cGpu, T::cVram, T::cWrite}, {L"GPU", L"VRAM", tr(L"Temp")}, 100, VF_PCT, vfs);
    return y + hc;
}

float drawStorage(float x, float y, float w, float h) {
    auto& parts = g_sens.parts;
    auto& disks = g_sens.disks;
    auto& L = g_sens.live;
    const float prh = 46, drh = 46, hk = 82, chartMin = 140;
    // spatiul se imparte: partitii + discuri (liste) si graficul (elastic)
    float P = 48 + std::max<size_t>(1, parts.size()) * prh + 8;
    float D = 74 + std::max<size_t>(1, disks.size()) * drh + 8;
    float R = h - hk - 3 * GAP, hp = P, hd = D;
    if (P + D + chartMin > R) {
        float avail = std::max(240.f, R - chartMin);
        hp = std::min(P, std::max(48 + prh + 8, avail * P / (P + D)));
        hd = std::max(74 + drh + 8, avail - hp);
    }
    float hc = std::max(110.f, R - hp - hd);

    card(x, y, w, hp);
    cardTitle(x, y, w, tr(L"Partiții"));
    float ly = y + 46, lh = hp - 46 - 6;
    float yy = listBegin(LS_PARTS, x, ly, w, lh), y0 = yy;
    for (auto& p : parts) {
        if (visible(yy, prh)) {
            float pct = p.total ? 100.f * (p.total - p.free) / p.total : 0;
            iconBadge(x + PAD, yy + 6, 34, T::I::disk, T::accent);
            g.text(p.root + L"  " + p.label, x + PAD + 48, yy, 220, prh, T::fsBody, 700, C(T::text));
            g.text(p.fs, x + PAD + 270, yy, 60, prh, T::fsSmall, 400, C(T::muted));
            g.text(fmtBytes((double)p.total), x + PAD + 320, yy, 90, prh, T::fsBody, 600, C(T::text), AL_R);
            g.bar(x + PAD + 440, yy + 18, w - 2 * PAD - 440 - 290, 10, pct / 100, C(levelRgb(pct, 85, 95, T::ok)), C(T::track));
            g.text(F(tr(L"%.0f%%  (%s folosit, %s liber)"), pct, fmtBytes(double(p.total - p.free)).c_str(), fmtBytes((double)p.free).c_str()),
                   x + w - PAD - 280, yy, 270, prh, T::fsSmall, 500, C(T::muted), AL_R);
        }
        yy += prh;
    }
    listEnd(LS_PARTS, ly, lh, yy - y0);
    y += hp + GAP;

    // sanatate discuri (S.M.A.R.T. / NVMe); butonul si nota stau in randul titlului
    card(x, y, w, hd);
    const wchar_t* st0 = tr(L"Sănătate discuri (S.M.A.R.T.)");
    cardTitle(x, y, w, st0);
    button(x + w - PAD - 170, y + 8, 170, 34, tr(L"Reîmprospătează"), [] { g_sens.requestSlow(); }, BT_OUTLINE, true, T::I::refresh);
    bool anyHealth = false;
    for (auto& d : disks) anyHealth |= d.healthRead;
    if (g_sens.disksReady && !anyHealth) {
        float tw0 = g.textW(st0, T::fsTitle, 700);
        g.text(kStore ? tr(L"Uzura și orele de funcționare au nevoie de drepturi de administrator; versiunea din Microsoft Store rulează fără ele. HDD-urile SATA arată doar temperatura.")
                      : tr(L"Uzura și orele de funcționare se citesc doar ca Administrator. HDD-urile SATA arată doar temperatura."),
               x + PAD + tw0 + 18, y + PAD - 2, w - 2 * PAD - tw0 - 18 - 186, 22, T::fsSmall, 400, C(T::warn));
    }
    float iw = w - 2 * PAD - 48;
    float cx[] = {0, 0.27f, 0.37f, 0.48f, 0.58f, 0.69f, 0.80f, 1.f};
    const wchar_t* hd0[] = {tr(L"Model"), tr(L"Capacitate"), tr(L"Temperatură"), tr(L"Viață rămasă"), tr(L"Ore funcționare"), tr(L"Scris total"), tr(L"Stare")};
    for (int i = 0; i < 7; i++) {
        float cwi = (cx[i + 1] - cx[i]) * iw - 8;
        float fs = g.textW(hd0[i], T::fsSmall, 700) > cwi ? T::fsTiny : T::fsSmall;  // antetul lung (RU) intra pe doua randuri, mai mic
        g.text(hd0[i], x + PAD + 48 + cx[i] * iw, y + 40, cwi, 32, fs, 700, C(T::muted), TX_WRAP);
    }
    ly = y + 72; lh = hd - 72 - 6;
    yy = listBegin(LS_DISKS, x, ly, w, lh); y0 = yy;
    for (auto& d : disks) {
        if (visible(yy, drh)) {
            iconBadge(x + PAD, yy + 6, 34, d.ssd ? T::I::chip : T::I::disk, d.nvme ? T::accent : T::cGpu);
            float life = d.wear >= 0 ? 100.f - d.wear : NAN;
            g.text(d.model, x + PAD + 48, yy + 4, cx[1] * iw - 10, 22, T::fsBody, 700, C(T::text));
            g.text(wstring(d.ssd ? L"SSD " : L"HDD ") + d.bus, x + PAD + 48, yy + 24, cx[1] * iw - 10, 18, T::fsTiny, 400, C(T::muted));
            wstring v[] = {fmtBytes((double)d.size), fmtVal(d.temp, VF_DEG), std::isnan(life) ? wstring(L"—") : F(L"%.0f%%", life),
                           d.hours >= 0 ? F(L"%lld h", d.hours) : wstring(L"—"), d.writtenTB >= 0 ? F(L"%.1f TB", d.writtenTB) : wstring(L"—")};
            uint32_t vc[] = {T::text, levelRgb(d.temp, 60, 70, T::text), std::isnan(life) ? T::muted : levelRgb(100 - life, 80, 95, T::ok), T::text, T::text};
            for (int i = 0; i < 5; i++) g.text(v[i], x + PAD + 48 + cx[i + 1] * iw, yy, (cx[i + 2] - cx[i + 1]) * iw - 8, drh, T::fsBody, 600, C(vc[i]));
            bool bad = d.critWarn > 0 || d.mediaErrors > 0 || d.wear >= 95;
            bool warn = !bad && (d.wear >= 80 || (!std::isnan(d.temp) && d.temp >= 70));
            const wchar_t* st = bad ? tr(L"Atenție") : warn ? tr(L"Uzat / cald") : d.healthRead ? tr(L"Sănătos") : !std::isnan(d.temp) ? tr(L"OK (doar temp.)") : tr(L"Fără date");
            uint32_t sc = bad ? T::bad : warn ? T::warn : d.healthRead ? T::ok : T::muted;
            float sx = x + PAD + 48 + cx[6] * iw;
            g.icon(bad || warn ? T::I::warning : d.healthRead ? T::I::checkCircle : T::I::info, sx, yy, 18, drh, 14, C(sc));
            g.text(st, sx + 24, yy, (1 - cx[6]) * iw - 24, drh, T::fsBody, 600, C(sc));
            wstring tt = diskTrend(d);
            if (!tt.empty()) tipAdd(x + PAD, yy, w - 2 * PAD, drh, tt);
        }
        yy += drh;
    }
    if (disks.empty()) g.text(g_sens.disksReady ? tr(L"Niciun disc detectat.") : tr(L"Se citesc discurile…"), x + PAD, yy, w, drh, T::fsSmall, 400, C(T::muted));
    listEnd(LS_DISKS, ly, lh, yy - y0);
    y += hd + GAP;

    chartCard(x, y, w, hc, tr(L"Activitate disc"), {H_DR, H_DW}, {T::cRead, T::cWrite}, {tr(L"Citire"), tr(L"Scriere")}, 0, VF_RATE, nullptr, {CU_DISK});
    y += hc + GAP;
    kvCard(x, y, w, {{tr(L"Disc citit"), fmtBytes(L.diskRTot)}, {tr(L"Disc scris"), fmtBytes(L.diskWTot)}}, 2, tr(L"Total de la pornire"));
    return y + hk;
}

// ------------------------------------------------------------------ Retea
// Calitatea conexiunii: ping la internet si la router, pachete pierdute, Wi-Fi, traficul si adaptorul folosit.
// Comparand cele doua ping-uri, pagina spune unde e problema: intre PC si router (Wi-Fi, cablu) sau dupa router (furnizorul).
wstring linkText(uint64_t bps) {
    if (!bps) return L"—";
    if (bps >= 1000000000ull) { double g = bps / 1e9; return std::fabs(g - std::round(g)) < 0.05 ? F(L"%.0f Gbps", g) : F(L"%.1f Gbps", g); }
    return F(L"%.0f Mbps", bps / 1e6);
}

float drawNet(float x, float y, float w, float h) {
    auto& L = g_sens.live; auto& cn = g_sens.conn; auto& pn = g_sens.pingNet; auto& pg = g_sens.pingGw;
    int tg = g_sens.pingTarget.load();
    const float h1 = 118, hk = 210;
    float hc = std::max(150.f, h - h1 - hk - 2 * GAP);
    float c4 = (w - 3 * GAP) / 4;

    // ---- rand 1: ping internet, ping router, pachete pierdute, Wi-Fi / cablu
    auto pingCol = [](float v, uint32_t base) { return levelRgb(v, 80, 150, base); };
    metricCard(x, y, c4, h1, tr(L"Ping internet"), tg ? fmtVal(pn.last, VF_MS) : wstring(tr(L"oprit")), tg ? pingCol(pn.avg, T::text) : T::muted,
               tg && !std::isnan(pn.avg) ? F(tr(L"medie %s"), fmtVal(pn.avg, VF_MS).c_str()) : wstring(), H_PING, T::accent, 0);
    metricCard(x + c4 + GAP, y, c4, h1, tr(L"Ping router"), tg && !cn.gateway.empty() ? fmtVal(pg.last, VF_MS) : wstring(L"—"), tg ? pingCol(pg.avg * 3, T::text) : T::muted,
               tg && !std::isnan(pg.avg) ? F(tr(L"medie %s"), fmtVal(pg.avg, VF_MS).c_str()) : wstring(), H_PINGGW, T::cGpu, 0);
    {
        float lv = pn.sent ? pn.loss : NAN;
        metricCard(x + 2 * (c4 + GAP), y, c4, h1, tr(L"Pachete pierdute"), tg && !std::isnan(lv) ? F(lv > 0 && lv < 10 ? L"%.1f%%" : L"%.0f%%", lv) : wstring(L"—"),
                   std::isnan(lv) ? T::muted : levelRgb(lv, 2, 10, T::text), tr(L"în ultimul minut"), H_LOSS, T::warn, 0, true);
    }
    {
        float wx = x + 3 * (c4 + GAP);
        card(wx, y, c4, h1);
        wstring t = cn.wifi ? wstring(L"Wi-Fi") : cn.ok ? wstring(L"Ethernet") : wstring(tr(L"Fără rețea"));
        g.text(t, wx + PAD, y + PAD - 2, c4 - 2 * PAD, 20, T::fsBody, 700, C(T::text));
        bool sig = cn.wifi && cn.signal >= 0;
        uint32_t sc = sig ? (cn.signal < 30 ? T::bad : cn.signal < 55 ? T::warn : T::ok) : T::text;
        wstring v = sig ? F(L"%d%%", cn.signal) : cn.ok ? linkText(cn.linkBps) : wstring(L"—");
        wstring sub;
        if (sig) {
            if (cn.rssi) sub = F(L"%d dBm", cn.rssi);
            if (cn.ghz > 0) sub += (sub.empty() ? L"" : L"  ·  ") + (cn.ghz < 3 ? wstring(L"2,4 GHz") : F(L"%.0f GHz", cn.ghz));
        } else if (cn.wifiDenied) sub = tr(L"semnal ascuns de Windows");
        else if (cn.ok) sub = tr(L"legătură prin cablu");
        g.text(v, wx + PAD, y + h1 - PAD - 50, c4 * 0.6f, 36, T::fsBig, 700, C(sc), 0, FT_DISPLAY);
        if (!sub.empty()) g.text(sub, wx + PAD, y + h1 - PAD - 18, c4 - 2 * PAD, 18, T::fsSmall, 400, C(cn.wifiDenied && !sig ? T::warn : T::muted));
        float bx = wx + c4 - PAD - 4 * 9, by = y + PAD + 6, bh = 44;
        if (cn.wifi) {  // patru bare de semnal
            int nOn = !sig ? 0 : cn.signal >= 75 ? 4 : cn.signal >= 50 ? 3 : cn.signal >= 25 ? 2 : cn.signal > 0 ? 1 : 0;
            for (int i = 0; i < 4; i++) {
                float hh = bh * (i + 1) / 4;
                g.fill(bx + i * 9, by + bh - hh, 6, hh, i < nOn ? C(sc) : C(T::track), 2);
            }
        } else iconBadge(wx + c4 - PAD - 40, y + PAD - 2, 40, cn.ok ? (wchar_t)0xE839 : T::I::warning, cn.ok ? T::accent : T::muted);
        if (cn.wifiDenied && !sig)
            tipAdd(wx, y, c4, h1, tr(L"Din Windows 11 24H2, numele rețelei Wi-Fi și semnalul se dau programelor doar dacă e permisă locația pentru aplicațiile desktop."));
    }
    y += h1 + GAP;

    // ---- rand 2: ping (internet si router) | trafic
    float cw2 = (w - GAP) / 2;
    static const wchar_t* SRV[] = {L"", L"1.1.1.1", L"8.8.8.8", L"9.9.9.9"};
    chartCard(x, y, cw2, hc, tr(L"Ping"), {H_PING, H_PINGGW}, {T::accent, T::cGpu}, {tr(L"Internet"), tr(L"Router")}, 0, VF_MS);
    chartCard(x + cw2 + GAP, y, cw2, hc, tr(L"Trafic"), {H_RX, H_TX}, {T::cDown, T::cUp}, {L"↓", L"↑"}, 0, VF_RATE, nullptr, {CU_NET});
    y += hc + GAP;

    // ---- rand 3: Conexiune (verdict + adaptor) | total de la pornire
    float kw = std::floor(w * 0.66f), tw = w - kw - GAP;
    card(x, y, kw, hk);
    cardTitle(x, y, kw, tr(L"Conexiune"));
    {   // serverul la care se trimite ping-ul, in dreapta titlului
        std::vector<SegItem> it;
        for (int k = 0; k < 4; k++)
            it.push_back({k ? wstring(SRV[k]) : wstring(tr(L"Oprit")), 0, -1, tg == k, [k] { g_sens.pingTarget = k; saveSettings(); }});
        float sbw = segBarW(it);
        wstring lbl = tr(L"Ping la");
        float lw = g.textW(lbl, T::fsSmall, 500) + 10;
        float sx = x + kw - PAD + 6 - sbw;
        if (sx - lw > x + PAD + g.textW(tr(L"Conexiune"), T::fsTitle, 700) + 12) g.text(lbl, sx - lw, y + 8, lw, SEG_H, T::fsSmall, 500, C(T::muted));
        segBar(sx, y + 8, it);
        tipAdd(sx, y + 8, sbw, SEG_H, tr(L"O dată pe secundă, un pachet mic spre acest server (Cloudflare, Google sau Quad9) și spre router. Oprit = nu se trimite nimic."));
    }
    // verdictul: unde e problema
    {
        int lv = 0; wstring vt;
        bool slow = !std::isnan(pn.avg) && pn.avg >= 150;
        bool home = pg.sent >= 10 && (pg.loss >= std::max(1.f, pn.loss * 0.5f) || (!std::isnan(pg.avg) && pg.avg >= 50));
        if (!cn.ok) { lv = 2; vt = tr(L"Nu ești conectat la nicio rețea."); }
        else if (!tg) { lv = -1; vt = tr(L"Ping-ul e oprit. Alege un server ca să vezi calitatea conexiunii."); }
        else if (pn.sent < 10) { lv = -1; vt = tr(L"Se măsoară conexiunea…"); }
        else if (pn.loss >= 2 || slow) {
            lv = pn.loss >= 10 ? 2 : 1;
            vt = home ? wstring(cn.wifi ? tr(L"Probleme și până la router: e de la Wi-Fi (semnal, distanță, interferențe) sau de la router.")
                                        : tr(L"Probleme și până la router: verifică cablul și routerul."))
                      : wstring(tr(L"Routerul răspunde bine: problema e după el, la furnizorul de internet."));
        } else vt = pn.loss > 0 ? F(tr(L"Conexiune bună: ping mediu %s, %.1f%% pachete pierdute în ultimul minut."), fmtVal(pn.avg, VF_MS).c_str(), pn.loss)
                                : F(tr(L"Conexiune bună: ping mediu %s, niciun pachet pierdut în ultimul minut."), fmtVal(pn.avg, VF_MS).c_str());
        uint32_t c = lv == 2 ? T::bad : lv == 1 ? T::warn : lv == 0 ? T::ok : T::muted;
        float vy = y + 50;
        g.icon(lv > 0 ? T::I::warning : lv == 0 ? T::I::checkCircle : T::I::info, x + PAD, vy, 18, 24, 15, C(c));
        g.text(vt, x + PAD + 26, vy, kw - 2 * PAD - 26, 24, T::fsBody, 600, C(lv >= 0 ? c : T::text));
    }
    std::vector<std::pair<wstring, wstring>> kv;
    if (cn.wifi && !cn.wifiDenied) {
        kv.push_back({tr(L"Rețea Wi-Fi"), cn.ssid.empty() ? wstring(L"—") : cn.ssid});
        wstring std_ = cn.wifiGen ? F(L"Wi-Fi %d", cn.wifiGen) : wstring();
        if (cn.ghz > 0) std_ += (std_.empty() ? L"" : L"  ·  ") + (cn.ghz < 3 ? wstring(L"2,4 GHz") : F(L"%.0f GHz", cn.ghz));
        kv.push_back({tr(L"Standard"), std_.empty() ? wstring(L"—") : std_});
        kv.push_back({tr(L"Canal"), cn.channel ? F(L"%d", cn.channel) : wstring(L"—")});
    }
    kv.push_back({tr(L"Adaptor"), cn.adapter.empty() ? wstring(L"—") : cn.adapter});
    kv.push_back({tr(L"Viteza legăturii"), linkText(cn.linkBps)});
    kv.push_back({tr(L"IP local"), cn.ip.empty() ? wstring(L"—") : cn.ip});
    kv.push_back({tr(L"Router"), cn.gateway.empty() ? wstring(L"—") : cn.gateway});
    kv.push_back({L"DNS", cn.dns.empty() ? wstring(L"—") : cn.dns});
    {
        float cw = (kw - 2 * PAD) / 3;
        for (size_t i = 0; i < kv.size(); i++) {
            float xx = x + PAD + (i % 3) * cw, yy = y + 86 + (i / 3) * 40;
            g.text(kv[i].first, xx, yy, cw - 10, 17, T::fsSmall, 400, C(T::muted));
            g.text(kv[i].second, xx, yy + 17, cw - 10, 20, T::fsBody, 600, C(T::text));
            if (g.textW(kv[i].second, T::fsBody, 600) > cw - 10) tipAdd(xx, yy, cw - 10, 37, kv[i].second);
        }
        if (cn.wifiDenied) {  // in locul datelor Wi-Fi lipsa: de unde se pornesc
            size_t i = kv.size();
            float xx = x + PAD + (i % 3) * cw, yy = y + 86 + (i / 3) * 40;
            wstring bt = tr(L"Permite locația");
            wchar_t bic = btnW(bt, T::I::wifi) <= cw - 10 ? T::I::wifi : 0;  // fara iconita daca textul nu incape altfel
            float bw = std::min(cw - 10, btnW(bt, bic));
            button(xx, yy + 3, bw, 32, bt, [] { ShellExecuteW(nullptr, L"open", L"ms-settings:privacy-location", nullptr, nullptr, SW_SHOWNORMAL); }, BT_OUTLINE, true, bic);
            tipAdd(xx, yy + 3, bw, 32, tr(L"Din Windows 11 24H2, numele rețelei Wi-Fi și semnalul se dau programelor doar dacă e permisă locația pentru aplicațiile desktop."));
        }
    }
    // total de la pornire si cine foloseste reteaua acum
    float tx = x + kw + GAP;
    card(tx, y, tw, hk);
    cardTitle(tx, y, tw, tr(L"Total de la pornire"));
    {
        float yy = y + 48;
        auto row = [&](const wstring& arrow, uint32_t col, const wstring& k, const wstring& v) {
            g.text(arrow, tx + PAD, yy, 20, 26, T::fsTitle, 700, C(col));
            g.text(k, tx + PAD + 22, yy, tw - 2 * PAD - 22, 26, T::fsSmall, 400, C(T::muted));
            g.text(v, tx + PAD, yy, tw - 2 * PAD, 26, T::fsBody, 700, C(T::text), AL_R);
            yy += 30;
        };
        row(L"↓", T::cDown, tr(L"Descărcat"), fmtBytes((double)L.netRxTot));
        row(L"↑", T::cUp, tr(L"Încărcat"), fmtBytes((double)L.netTxTot));
        yy += 8;
        g.line(tx + PAD, yy, tx + tw - PAD, yy, C(T::border), 1);
        yy += 10;
        g.text(tr(L"Cel mai mult acum"), tx + PAD, yy, tw - 2 * PAD, 18, T::fsSmall, 400, C(T::muted));
        yy += 20;
        wstring who = !g_sens.netTopName.empty() ? g_sens.netTopName + L"  ·  " + fmtRate(g_sens.netTopRate)
                    : isAdmin() ? wstring(tr(L"nimic important")) : kStore ? wstring(L"—") : wstring(tr(L"doar ca administrator"));
        g.text(who, tx + PAD, yy, tw - 2 * PAD, 22, T::fsBody, 600, C(g_sens.netTopName.empty() ? T::muted : T::text));
    }
    return y + hk;
}

float drawSensors(float x, float y, float w, float h) {
    float yEnd = y + h;
    if (!g_sens.lhmOk) {
        float ih = 150;
        card(x, y, w, ih);
        iconBadge(x + PAD, y + PAD, 40, T::I::thermo, T::accent);
        g.text(tr(L"Senzori completi (opțional)"), x + PAD + 54, y + PAD, w, 40, T::fsTitle, 700, C(T::text));
        g.text(wstring(tr(L"Windows nu oferă temperatura reală a nucleelor procesorului, turațiile ventilatoarelor și tensiunile fără un driver dedicat. ")) + tr(L"Instalează gratuit LibreHardwareMonitor (librehardwaremonitor.org), pornește-l ca Administrator și activează ") + tr(L"Options → Remote Web Server (port 8085). NimbusMON îl detectează automat și afișează aici toți senzorii."),
               x + PAD, y + 66, w - 2 * PAD, ih - 72, T::fsBody, 400, C(T::muted), TX_TOP | TX_WRAP);
        y += ih + GAP;
    }
    std::vector<LhmRow> rows = g_sens.lhm;
    if (!g_sens.lhmOk) {
        rows.clear();
        auto& L = g_sens.live; auto& gp = L.gpu;
        if (!std::isnan(L.acpiTemp)) rows.push_back({tr(L"Placă de bază"), tr(L"Temperaturi"), tr(L"Zonă termică ACPI"), fmtVal(L.acpiTemp, VF_DEG), L"", L""});
        if (!std::isnan(L.cpuFanRpm)) rows.push_back({tr(L"Placă de bază"), tr(L"Ventilatoare"), L"CPU Fan", L.cpuFanRpm > 0 ? F(L"%.0f RPM", L.cpuFanRpm) : wstring(tr(L"oprit")), L"", L""});
        if (gp.ok) {
            rows.push_back({gp.name, tr(L"Temperaturi"), L"GPU Core", fmtVal(gp.temp, VF_DEG), L"", L""});
            rows.push_back({gp.name, tr(L"Ventilatoare"), L"GPU Fan", fanText(gp), L"", L""});
            rows.push_back({gp.name, tr(L"Putere"), L"GPU Power", powerText(gp), L"", L""});
            rows.push_back({gp.name, tr(L"Frecvențe"), L"GPU Memory", Fv(L"%.0f MHz", gp.clockMem), L"", L""});
            rows.push_back({gp.name, tr(L"Frecvențe"), L"GPU Core", Fv(L"%.0f MHz", gp.clockGr), L"", L""});
        }
        for (auto& d : g_sens.disks)
            if (!std::isnan(d.temp)) rows.push_back({d.model, tr(L"Temperaturi"), tr(L"Disc"), fmtVal(d.temp, VF_DEG), L"", L""});
    }
    float rh = 30, want = 46 + std::max<size_t>(1, rows.size()) * rh + 10;
    float th = std::min(want, std::max(160.f, yEnd - y));  // tabelul nu creste peste fereastra
    card(x, y, w, th);
    bool mm = false;  // minim/maxim exista doar cu LibreHardwareMonitor; altfel coloanele goale nu se arata
    for (auto& r : rows) mm |= !r.mn.empty() || !r.mx.empty();
    const int nc = mm ? 6 : 4;
    float cx[] = {0, 0.28f, 0.42f, 0.66f, 0.78f, 0.89f};
    float colw[] = {0.27f, 0.13f, 0.23f, 0.11f, 0.10f, 0.11f};
    if (!mm) {
        const float c4[] = {0, 0.36f, 0.54f, 0.80f}, w4[] = {0.35f, 0.17f, 0.25f, 0.20f};
        for (int i = 0; i < 4; i++) { cx[i] = c4[i]; colw[i] = w4[i]; }
    }
    const wchar_t* hd[] = {tr(L"Componentă"), tr(L"Grup"), tr(L"Senzor"), tr(L"Valoare"), tr(L"Minim"), tr(L"Maxim")};
    float iw = w - 2 * PAD - 8;
    for (int i = 0; i < nc; i++) g.text(hd[i], x + PAD + cx[i] * iw, y + 12, colw[i] * iw - 6, 28, T::fsSmall, 700, C(T::muted), i >= 3 ? AL_R : AL_L);
    float ly = y + 44, lh = th - 44 - 8;
    float yy = listBegin(LS_SENS, x, ly, w, lh), y0 = yy;
    wstring lastHw;
    for (auto& r : rows) {
        if (visible(yy, rh)) {
            const wstring* v[] = {&r.hw, &r.group, &r.name, &r.value, &r.mn, &r.mx};
            for (int i = 0; i < nc; i++) {
                if (i == 0 && r.hw == lastHw) continue;
                g.text(*v[i], x + PAD + cx[i] * iw, yy, colw[i] * iw - 6, rh, T::fsSmall, i == 3 || i == 0 ? 700 : 400,
                       C(i == 3 || i == 0 ? T::text : T::muted), i >= 3 ? AL_R : AL_L);
            }
        }
        lastHw = r.hw;
        yy += rh;
    }
    listEnd(LS_SENS, ly, lh, yy - y0);
    return y + th;
}

// incarcarea pe placa video a unui proces (din contoarele "GPU Engine"; 0 = nu o foloseste)
std::map<DWORD, float> gpuByPid;
float gpuOf(DWORD pid) { auto it = gpuByPid.find(pid); return it == gpuByPid.end() ? 0.f : it->second; }

// traficul de retea al unui proces (primit + trimis, octeti/s); 0 cand nu se stie
float netOf(const ProcRow& p) { return std::isnan(p.netRx) ? 0.f : p.netRx + p.netTx; }

float drawProcs(float x, float y, float w, float h) {
    gpuByPid.clear();
    for (auto& gp : g_sens.gpuProcs) gpuByPid[gp.pid] = gp.util;
    float yEnd = y + h;
    card(x, y, w, 60);
    g.fill(x + PAD, y + 12, 360, 36, C(T::panel2), T::radiusSm);
    g.stroke(x + PAD, y + 12, 360, 36, C(T::border), T::radiusSm, 1);
    g.icon(T::I::search, x + PAD + 8, y + 12, 24, 36, 14, C(T::muted));
    g.text(procFilter.empty() ? tr(L"Caută după nume sau PID…") : procFilter + L"▏", x + PAD + 38, y + 12, 310, 36, T::fsBody, 400,
           C(procFilter.empty() ? T::muted : T::text));
    if (!procFilter.empty()) button(x + PAD + 370, y + 13, 80, 34, tr(L"Șterge"), [] { procFilter.clear(); }, BT_GHOST);
    auto procs = g_sens.procs;
    wstring selName;
    for (auto& p : procs) if (p.pid == selPid) selName = p.name;
    button(x + w - PAD - 250, y + 13, 250, 34, selName.empty() ? tr(L"Selectează un proces") : tr(L"Închide ") + selName,
           [] {
               wstring name;
               { Sensors::Shared s(g_sens); for (auto& p : g_sens.procs) if (p.pid == selPid) name = p.name; }
               if (name.empty()) return;
               if (MessageBoxW(g_main, F(tr(L"Sigur închizi „%s” (PID %lu)?\nDatele nesalvate din acel program se pierd."), name.c_str(), selPid).c_str(),
                               tr(L"Închide procesul"), MB_YESNO | MB_ICONWARNING) != IDYES) return;
               wstring err;
               if (!killProcess(selPid, err)) MessageBoxW(g_main, (tr(L"Nu s-a putut închide: ") + err).c_str(), tr(L"Închide procesul"), MB_ICONERROR);
           },
           BT_DANGER, !selName.empty());
    g.text(F(tr(L"%zu procese"), procs.size()), x + w - PAD - 400, y, 130, 60, T::fsSmall, 400, C(T::muted), AL_R);
    y += 60 + GAP;

    wstring f = procFilter;
    std::transform(f.begin(), f.end(), f.begin(), ::towlower);
    if (!f.empty())
        procs.erase(std::remove_if(procs.begin(), procs.end(), [&](const ProcRow& p) {
            wstring n = p.name; std::transform(n.begin(), n.end(), n.begin(), ::towlower);
            return n.find(f) == wstring::npos && std::to_wstring(p.pid) != f;
        }), procs.end());
    std::sort(procs.begin(), procs.end(), [](const ProcRow& a, const ProcRow& b) {
        int r = 0;
        switch (procSort) {
            case 0: r = a.pid < b.pid ? -1 : a.pid > b.pid; break;
            case 1: r = _wcsicmp(a.name.c_str(), b.name.c_str()); break;
            case 2: r = a.cpu < b.cpu ? -1 : a.cpu > b.cpu; break;
            case 3: { float ga = gpuOf(a.pid), gb = gpuOf(b.pid); r = ga < gb ? -1 : ga > gb; break; }
            case 4: { float na = netOf(a), nb = netOf(b); r = na < nb ? -1 : na > nb; break; }
            case 5: r = a.mem < b.mem ? -1 : a.mem > b.mem; break;
            case 6: r = a.threads < b.threads ? -1 : a.threads > b.threads; break;
        }
        return procDesc ? r > 0 : r < 0;
    });
    float rh = 30, th = std::max(200.f, yEnd - y);
    card(x, y, w, th);
    float iw = w - 2 * PAD - 8;
    float cx[] = {0, 0.10f, 0.43f, 0.53f, 0.63f, 0.79f, 0.92f}, cwid[] = {0.09f, 0.32f, 0.09f, 0.09f, 0.15f, 0.12f, 0.08f};
    bool netOk = g_sens.netProcsOk;
    wstring netHd = tr(L"Rețea");
    const wchar_t* hd[] = {L"PID", tr(L"Nume"), L"CPU", L"GPU", netHd.c_str(), tr(L"Memorie privată"), tr(L"Fire")};
    for (int i = 0; i < 7; i++) {
        wstring t = hd[i];
        if (procSort == i) t += procDesc ? L"  ▼" : L"  ▲";
        float hx = x + PAD + cx[i] * iw;
        bool hv = region(hx, y + 8, cwid[i] * iw, 32, [i] { if (procSort == i) procDesc = !procDesc; else { procSort = i; procDesc = i >= 2; } });
        g.text(t, hx, y + 8, cwid[i] * iw, 32, T::fsSmall, 700, C(hv || procSort == i ? T::text : T::muted), i == 1 ? AL_L : AL_R);
        if (i == 4 && !netOk) {  // fara administrator: iconita langa "Retea", explicatia la mouse (nu incape in antet in RU)
            float tw = g.textW(t, T::fsSmall, 700);
            g.icon(T::I::info, hx + cwid[i] * iw - tw - 20, y + 8, 16, 32, 12, C(T::warn));
            tipAdd(hx, y + 8, cwid[i] * iw, 32, kStore ? tr(L"Traficul pe program are nevoie de drepturi de administrator; versiunea din Microsoft Store rulează fără ele.") : tr(L"Traficul pe program se vede doar când NimbusMON rulează ca administrator."));
        }
    }
    float ly = y + 44, lh = th - 44 - 8;
    float yy = listBegin(LS_PROC, x, ly, w, lh), y0 = yy;
    for (auto& p : procs) {
        if (visible(yy, rh)) {
            DWORD pid = p.pid;
            bool hv = region(x + 6, yy, w - 20, rh, [pid] { selPid = pid; });
            if (pid == selPid) g.fill(x + 6, yy, w - 20, rh, C(T::accent, 0.22f), 6);
            else if (hv) g.fill(x + 6, yy, w - 20, rh, C(T::hover), 6);
            g.text(std::to_wstring(p.pid), x + PAD, yy, cwid[0] * iw, rh, T::fsSmall, 400, C(T::muted), AL_R);
            g.text(p.name, x + PAD + cx[1] * iw, yy, cwid[1] * iw, rh, T::fsSmall, 600, C(T::text));
            g.text(F(L"%.1f%%", p.cpu), x + PAD + cx[2] * iw, yy, cwid[2] * iw, rh, T::fsSmall, 700, level(p.cpu, 25, 60), AL_R);
            float gu = gpuOf(p.pid);  // gol = nu foloseste placa video
            if (gu > 0) g.text(F(gu < 10 ? L"%.1f%%" : L"%.0f%%", gu), x + PAD + cx[3] * iw, yy, cwid[3] * iw, rh, T::fsSmall, 700, level(gu, 25, 60), AL_R);
            float nt = netOf(p);  // gol = fara trafic (sau necunoscut, fara drepturi de administrator)
            if (nt >= 1) g.text(fmtRate(nt), x + PAD + cx[4] * iw, yy, cwid[4] * iw, rh, T::fsSmall, 700, level(nt / 1048576.f, 5, 50), AL_R);
            g.text(fmtBytes((double)p.mem), x + PAD + cx[5] * iw, yy, cwid[5] * iw, rh, T::fsSmall, 400, C(T::text), AL_R);
            g.text(std::to_wstring(p.threads), x + PAD + cx[6] * iw, yy, cwid[6] * iw, rh, T::fsSmall, 400, C(T::muted), AL_R);
        }
        yy += rh;
    }
    listEnd(LS_PROC, ly, lh, yy - y0);
    return y + th;
}

// ------------------------------------------------------------------ "Sesiuni de joc" (subpagina din tabul GPU)
wstring gameName(const GameSession& s) {
    if (s.exe.empty()) return tr(L"Joc necunoscut");
    wstring n = s.exe;
    if (n.size() > 4 && !_wcsicmp(n.c_str() + n.size() - 4, L".exe")) n.resize(n.size() - 4);
    return n;
}
float gameCard(float x, float y, float w, const GameSession& s, bool live) {
    const float h = 176;
    card(x, y, w, h);
    if (!visible(y, h)) return y + h;
    g.icon(T::I::gpu, x + PAD, y + 14, 24, 28, 18, C(live ? T::accent : T::cGpu));
    g.text(gameName(s), x + PAD + 32, y + 14, w * 0.5f, 28, T::fsTitle, 700, C(T::text));
    tm lt{}; __time64_t st = s.start; _localtime64_s(&lt, &st);
    wstring when = live ? F(tr(L"în desfășurare  ·  de %s"), fmtDur((uint64_t)s.dur).c_str())
                        : F(L"%02d.%02d.%04d, %02d:%02d  ·  %s", lt.tm_mday, lt.tm_mon + 1, lt.tm_year + 1900, lt.tm_hour, lt.tm_min, fmtDur((uint64_t)s.dur).c_str());
    g.text(when, x + w * 0.4f, y + 14, w * 0.6f - PAD, 28, T::fsSmall, live ? 700 : 400, C(live ? T::accent : T::muted), AL_R);
    // valorile: medie si maxim
    struct M { const wchar_t* k; int id; const wchar_t* fmt; float w, c; } ms[] = {
        {L"CPU", GS_CPU, L"%.0f%%", 85, 95}, {L"GPU", GS_GPU, L"%.0f%%", 101, 101}, {tr(L"Temp. CPU"), GS_CPUT, L"%.0f °C", 85, 95},
        {tr(L"Temp. GPU"), GS_GPUT, L"%.0f °C", 80, 87}, {tr(L"Consum GPU"), GS_GPUW, L"%.0f W", 1e9f, 1e9f}, {L"VRAM", GS_VRAM, L"%.0f%%", 90, 97}};
    // latimi diferite: CPU si GPU au valori scurte, consumul are eticheta cea mai lunga
    static const float wt[7] = {1.0f, 0.82f, 0.82f, 1.02f, 1.02f, 1.32f, 1.0f};  // suma 7
    float cw = (w - 2 * PAD) / 7, my = y + 52, colX[8] = {x + PAD};
    for (int i = 0; i < 7; i++) colX[i + 1] = colX[i] + wt[i] * cw;
    // primul: cadrele pe secunda (media si 1% low; in desfasurare, si cele de acum)
    {
        float fx = x + PAD, fn = live ? g_sens.fpsNow : NAN;
        g.text(std::isnan(fn) ? wstring(L"FPS") : F(tr(L"FPS · acum %.0f"), fn), fx, my, cw - 8, 18, T::fsSmall, 400, C(T::muted));
        uint32_t fc = std::isnan(s.fpsAvg) ? T::muted : s.fpsAvg < 30 ? T::bad : s.fpsAvg < 50 ? T::warn : T::text;
        g.text(std::isnan(s.fpsAvg) ? wstring(L"—") : F(L"%.0f", s.fpsAvg), fx, my + 18, cw - 8, 30, T::fsBig - 6, 700, C(fc), 0, FT_DISPLAY);
        wstring sub = !std::isnan(s.fpsLow) ? F(L"1%% low %.0f", s.fpsLow) : live && !isAdmin() && !kStore ? wstring(tr(L"ca administrator")) : wstring();
        g.text(sub, fx, my + 48, cw - 8, 18, T::fsSmall, 400, C(T::muted));
    }
    for (int i = 0; i < 6; i++) {
        float mx = colX[i + 1], cw = colX[i + 2] - mx;
        g.text(wstring(ms[i].k) + L" · max", mx, my, cw - 8, 18, T::fsSmall, 400, C(T::muted));
        float a = s.avg[ms[i].id], m = s.mx[ms[i].id];
        g.text(std::isnan(m) ? wstring(L"—") : F(ms[i].fmt, m), mx, my + 18, cw - 8, 30, T::fsBig - 6, 700, level(m, ms[i].w, ms[i].c), 0, FT_DISPLAY);
        g.text(std::isnan(a) ? wstring() : F((wstring(tr(L"medie ")) + ms[i].fmt).c_str(), a), mx, my + 48, cw - 8, 18, T::fsSmall, 400, C(T::muted));
    }
    // a limitat placa video frecventa?
    float ty = y + h - 50;
    g.line(x + PAD, ty - 6, x + w - PAD, ty - 6, C(T::grid), 1);
    wstring t, adv; uint32_t col = T::ok; wchar_t ic = T::I::checkCircle;
    if (!s.knownSec) { t = tr(L"Nu se știe dacă placa video și-a redus frecvența (lipsesc datele de la driverul NVIDIA)."); col = T::muted; ic = T::I::info; }
    else {
        float th = 100.f * s.thermalSec / s.knownSec, pw = 100.f * s.powerSec / s.knownSec;
        if (th >= 5) {
            t = F(tr(L"Placa video și-a redus frecvența din cauza temperaturii %.0f%% din timp."), th);
            adv = tr(L"Curăță praful, verifică aerisirea carcasei sau curba ventilatoarelor plăcii.");
            col = T::bad; ic = T::I::warning;
        } else if (pw >= 5) {
            t = F(tr(L"A atins limita de consum %.0f%% din timp."), pw);
            adv = tr(L"E normal când jocul cere tot ce poate placa; nu e o problemă.");
            col = T::accent; ic = T::I::bolt;
        } else t = tr(L"Placa video a mers la viteza ei, fără limitări de temperatură.");
    }
    g.icon(ic, x + PAD, ty, 20, 22, 14, C(col));
    g.text(t, x + PAD + 26, ty, w - 2 * PAD - 26, 22, T::fsSmall, 700, C(col == T::muted ? T::muted : col));
    if (!adv.empty()) g.text(adv, x + PAD + 26, ty + 20, w - 2 * PAD - 26, 20, T::fsSmall, 400, C(T::muted));
    return y + h;
}
float drawGames(float x, float y, float w, float h) {
    float yEnd = y + h;
    if (g_sens.gameActive) y = gameCard(x, y, w, g_sens.curGame, true) + GAP;
    if (g_sens.games.empty() && !g_sens.gameActive) {
        card(x, y, w, 120);
        g.icon(T::I::gpu, x + PAD, y + 18, 28, 30, 22, C(T::muted));
        g.text(tr(L"Nicio sesiune de joc încă"), x + PAD + 40, y + 18, w - 2 * PAD - 40, 30, T::fsTitle, 700, C(T::text));
        g.text(tr(L"O sesiune începe singură când placa video lucrează peste 50% mai mult de un minut și se încheie după 2 minute de pauză. Sesiunile mai scurte de 5 minute nu se păstrează. Rezumatul apare aici și ca notificare."),
               x + PAD + 40, y + 52, w - 2 * PAD - 40, 60, T::fsSmall, 400, C(T::muted), AL_L | TX_WRAP | TX_TOP);
        return y + 120;
    }
    // sesiunile salvate sunt o lista cu derulare proprie (bara in marginea din dreapta); pagina ramane fixa
    float lh = std::max(176.f, yEnd - y);
    float yy = listBegin(LS_GAMES, x, y, w + 14, lh), y0 = yy;
    for (auto& s : g_sens.games) yy = gameCard(x, yy, w, s, false) + GAP;
    float contentH = std::max(0.f, yy - y0 - GAP);
    listEnd(LS_GAMES, y, lh, contentH);
    return y + std::min(lh, contentH);
}

// restarturile si erorile grave din ultimele 30 de zile (jurnalul System al Windows)
struct EvInfo { wstring title, detail; uint32_t col; wchar_t ic; };
EvInfo evInfo(const SysEvent& e) {
    switch (e.kind) {
        case EV_CRASH: return {tr(L"Oprire neașteptată"), tr(L"curent pierdut, blocare sau buton ținut apăsat"), T::bad, T::I::power};
        case EV_BSOD: return {tr(L"Ecran albastru"), e.detail, T::bad, T::I::warning};
        case EV_GPU: return {tr(L"Driverul plăcii video a căzut"), tr(L"și și-a revenit singur"), T::warn, T::I::gpu};
        case EV_HW: return {tr(L"Eroare hardware (WHEA)"), tr(L"raportată de procesor, memorie sau PCIe"), T::bad, T::I::chip};
        case EV_UPDATE: return {tr(L"Restart pentru actualizări Windows"), L"", T::accent, T::I::sync};
        case EV_USER: return {e.powerOff ? tr(L"Oprit de tine") : tr(L"Restart făcut de tine"), L"", T::muted, T::I::power};
    }
    return {F(e.powerOff ? tr(L"Oprire cerută de %s") : tr(L"Restart cerut de %s"), e.detail.c_str()), L"", T::muted, T::I::power};
}
bool evBad(const SysEvent& e) { return e.kind == EV_CRASH || e.kind == EV_BSOD || e.kind == EV_HW; }
wstring evText(const SysEvent& e) { EvInfo i = evInfo(e); return i.detail.empty() ? i.title : i.title + L"  ·  " + i.detail; }

// raportul HTML: alegi unde se salveaza, apoi se deschide in browser
// compacteaza heap-urile si elibereaza paginile fizice nefolosite ale NimbusMON
void trimSelf() {
    HANDLE heaps[64];
    DWORD n = GetProcessHeaps(64, heaps);
    for (DWORD i = 0; i < n && i < 64; i++) HeapCompact(heaps[i], 0);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

void saveReport() {
    wstring pc;
    { Sensors::Shared s(g_sens); pc = g_sens.sys.pc; }
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t file[MAX_PATH];
    wcsncpy_s(file, F(L"NimbusMON-%s-%04d-%02d-%02d.html", pc.empty() ? L"PC" : pc.c_str(), st.wYear, st.wMonth, st.wDay).c_str(), _TRUNCATE);
    wstring filter = wstring(tr(L"Pagină web (*.html)")) + L'\0' + L"*.html" + L'\0' + L'\0';
    OPENFILENAMEW of{sizeof of};
    of.hwndOwner = g_main; of.lpstrFile = file; of.nMaxFile = MAX_PATH; of.lpstrFilter = filter.c_str(); of.lpstrDefExt = L"html";
    of.lpstrTitle = tr(L"Salvează raportul");
    of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    // dialogul incarca in proces componente ale Explorer-ului (~40 MB care raman): le eliberam dupa
    bool ok = GetSaveFileNameW(&of);
    if (ok && !writeReport(file)) MessageBoxW(g_main, tr(L"Raportul nu s-a putut salva acolo."), tr(L"Raport"), MB_ICONERROR);
    else if (ok) openShell(file);
    trimSelf();
}

int evView = 0;  // 0 = restarturi si erori din jurnalul Windows, 1 = alertele aratate de NimbusMON
void drawAlerts(float x, float y, float w, float h) {
    int n = (int)g_alerts.size();
    wstring sum = n ? F(tr(L"Alerte arătate: %d"), n) : wstring(tr(L"Nicio alertă până acum."));
    g.icon(n ? T::I::warning : T::I::checkCircle, x + PAD, y + 52, 20, 24, 14, C(n ? T::warn : T::ok));
    g.text(sum, x + PAD + 24, y + 52, w * 0.6f, 24, T::fsSmall, 700, C(n ? T::text : T::ok));
    g.text(g_set.notify ? tr(L"ultimele 50") : tr(L"notificările sunt oprite în Setări"), x + w * 0.4f, y + 52, w * 0.6f - PAD, 24, T::fsSmall, 400,
           C(T::muted), AL_R);
    float rh = 26, yy = y + 82, bottom = y + h - 10;
    if (!n) {
        g.text(tr(L"Aici apar notificările arătate de NimbusMON: temperatură mare, memorie plină, disc plin sau cu probleme, baterie descărcată."),
               x + PAD, yy, w - 2 * PAD, 60, T::fsSmall, 400, C(T::muted), TX_WRAP | TX_TOP);
        return;
    }
    int shown = 0;
    for (auto& a : g_alerts) {
        if (yy + rh > bottom - (shown + 1 < n ? rh : 0)) break;
        FILETIME ft{(DWORD)a.time, (DWORD)(a.time >> 32)}, lf; SYSTEMTIME st;
        FileTimeToLocalFileTime(&ft, &lf); FileTimeToSystemTime(&lf, &st);
        wchar_t ic = a.key == L"ram" ? T::I::ram : a.key == L"bat" ? T::I::battery : a.key == L"cpuT" || a.key == L"gpuT" ? T::I::thermo
                   : a.key == L"net" ? T::I::wifi : T::I::disk;
        uint32_t col = a.key.rfind(L"smart", 0) == 0 || a.key.rfind(L"dhErr", 0) == 0 ? T::bad : T::warn;
        g.text(F(L"%02d.%02d, %02d:%02d", st.wDay, st.wMonth, st.wHour, st.wMinute), x + PAD, yy, 90, rh, T::fsSmall, 400, C(T::muted));
        g.icon(ic, x + PAD + 92, yy, 20, rh, 13, C(col));
        float tx = x + PAD + 118, tw = g.textW(a.title, T::fsSmall, 600);
        g.text(a.title, tx, yy, w - (tx - x) - PAD, rh, T::fsSmall, 600, C(T::text));
        g.text(a.text, tx + tw + 10, yy, std::max(0.f, w - (tx - x) - PAD - tw - 10), rh, T::fsSmall, 400, C(T::muted));
        tipAdd(x + PAD, yy, w - 2 * PAD, rh, a.title + L"\n" + a.text);
        yy += rh; shown++;
    }
    if (shown < n) g.text(F(tr(L"+%d mai vechi"), n - shown), x + PAD + 118, yy, w - 2 * PAD, rh, T::fsSmall, 400, C(T::muted));
}
void drawEvents(float x, float y, float w, float h) {
    card(x, y, w, h);
    segBar(x + PAD, y + 10, {{tr(L"Restarturi și erori"), T::I::power, -1, evView == 0, [] { evView = 0; }},
                             {tr(L"Alerte NimbusMON"), T::I::warning, -1, evView == 1, [] { evView = 1; }}});
    if (!visible(y, h)) return;
    if (evView == 1) { drawAlerts(x, y, w, h); return; }
    y += 12;
    auto& ev = g_sens.events;
    if (!g_sens.eventsReady) { g.text(tr(L"Se citește jurnalul Windows…"), x + PAD, y + 44, w - 2 * PAD, 24, T::fsSmall, 400, C(T::muted)); return; }
    int nBad = 0, nGpu = 0, nUpd = 0;
    for (auto& e : ev) { nBad += evBad(e); nGpu += e.kind == EV_GPU; nUpd += e.kind == EV_UPDATE; }
    // rezumatul: ce conteaza (opriri neasteptate, ecrane albastre) primul
    wstring sum = nBad ? F(tr(L"%d opriri neașteptate sau ecrane albastre"), nBad) : wstring(tr(L"Nicio oprire neașteptată"));
    g.icon(nBad ? T::I::warning : T::I::checkCircle, x + PAD, y + 40, 20, 24, 14, C(nBad ? T::bad : T::ok));
    g.text(sum, x + PAD + 24, y + 40, w - 2 * PAD - 24, 24, T::fsSmall, 700, C(nBad ? T::bad : T::ok));
    wstring s2;
    if (nGpu) s2 += F(tr(L"driver video: %d"), nGpu);
    if (nUpd) s2 += (s2.empty() ? L"" : L"  ·  ") + F(tr(L"actualizări: %d"), nUpd);
    float sumW = g.textW(sum, T::fsSmall, 700) + 24 + 16, room = w - 2 * PAD - sumW;
    wstring s2l = s2 + (s2.empty() ? L"" : L"  ·  ") + tr(L"ultimele 30 de zile");
    if (g.textW(s2l, T::fsSmall, 400) <= room) s2 = s2l;
    else if (g.textW(s2, T::fsSmall, 400) > room) s2.clear();  // nu incape nimic langa rezumat
    if (!s2.empty()) g.text(s2, x + w - PAD - room, y + 40, room, 24, T::fsSmall, 400, C(T::muted), AL_R);
    float rh = 26, yy = y + 70, bottom = y + h - 10;
    if (ev.empty()) { g.text(tr(L"Windows nu a înregistrat restarturi sau erori."), x + PAD, yy, w - 2 * PAD, rh, T::fsSmall, 400, C(T::muted)); return; }
    int shown = 0;
    for (auto& e : ev) {
        if (yy + rh > bottom - (shown + 1 < (int)ev.size() ? rh : 0)) break;
        FILETIME ft{(DWORD)e.time, (DWORD)(e.time >> 32)}, lf; SYSTEMTIME st;
        FileTimeToLocalFileTime(&ft, &lf); FileTimeToSystemTime(&lf, &st);
        EvInfo in = evInfo(e);
        g.text(F(L"%02d.%02d, %02d:%02d", st.wDay, st.wMonth, st.wHour, st.wMinute), x + PAD, yy, 90, rh, T::fsSmall, 400, C(T::muted));
        g.icon(in.ic, x + PAD + 92, yy, 20, rh, 13, C(in.col));
        float tx = x + PAD + 118, tw = g.textW(in.title, T::fsSmall, 600);
        g.text(in.title, tx, yy, w - (tx - x) - PAD, rh, T::fsSmall, 600, C(evBad(e) || e.kind == EV_GPU ? in.col : T::text));
        if (!in.detail.empty()) g.text(in.detail, tx + tw + 10, yy, std::max(0.f, w - (tx - x) - PAD - tw - 10), rh, T::fsSmall, 400, C(T::muted));
        yy += rh; shown++;
    }
    if (shown < (int)ev.size()) g.text(F(tr(L"+%d mai vechi"), (int)ev.size() - shown), x + PAD + 118, yy, w - 2 * PAD, rh, T::fsSmall, 400, C(T::muted));
}

float drawSystem(float x, float y, float w, float h) {
    auto& S = g_sens.sys; auto& L = g_sens.live;
    if (!g_sens.sysReady) { g.text(tr(L"Se citesc informațiile…"), x, y, w, 30, T::fsBody, 400, C(T::muted)); return y + 30; }
    float yEnd = y + h;
    int nN = 0, nS = 0, nH = 0;
    for (auto& d : g_sens.disks) (d.nvme ? nN : d.ssd ? nS : nH)++;
    wstring dsk = F(L"%zu  (", g_sens.disks.size());
    if (nN) dsk += F(L"%d NVMe", nN);
    if (nS) dsk += (nN ? L" / " : L"") + F(L"%d SSD", nS);
    if (nH) dsk += (nN || nS ? L" / " : L"") + F(L"%d HDD", nH);
    dsk += L")";
    auto& gp = L.gpu;
    wstring cache = S.l2KB || S.l3KB ? fmtBytes(S.l2KB * 1024.0) + L" / " + fmtBytes(S.l3KB * 1024.0) : wstring(L"—");
    uint64_t bootAgo = L.uptimeSec;
    SYSTEMTIME bt; { FILETIME ft; GetSystemTimeAsFileTime(&ft); ULARGE_INTEGER u{ft.dwLowDateTime, ft.dwHighDateTime};
        u.QuadPart -= bootAgo * 10000000ull; ft = {u.LowPart, u.HighPart}; FILETIME lf; FileTimeToLocalFileTime(&ft, &lf); FileTimeToSystemTime(&lf, &bt); }
    struct R { wchar_t ic; const wchar_t* k; wstring v; };
    std::vector<R> rows = {
        {T::I::monitor, tr(L"Sistem de operare"), S.os}, {T::I::clock, tr(L"Pornit de"), fmtDur(L.uptimeSec)},
        {T::I::chip, tr(L"Procesor"), S.cpu}, {T::I::ram, tr(L"RAM totală"), fmtBytes((double)L.memTotal)},
        {T::I::gpu, tr(L"Plăci video"), S.gpus}, {T::I::disk, tr(L"Discuri"), dsk},
        {T::I::chip, tr(L"Nuclee / fire"), S.cores ? F(L"%d / %d", S.cores, S.threads) : wstring(L"—")},
        {T::I::pulse, tr(L"Frecvență de bază"), S.baseMHz ? Fv(L"%.2f GHz", S.baseMHz / 1000.0) : wstring(L"—")},
        {(wchar_t)0xE81E, tr(L"Cache L2 / L3"), cache},
        {T::I::gpu, tr(L"Memorie video"), !std::isnan(gp.memTotalMB) && gp.memTotalMB > 0 ? fmtBytes(gp.memTotalMB * 1048576.0) : wstring(L"—")},
        {T::I::laptop, tr(L"Nume PC"), S.pc}, {T::I::info, L"Build", S.build},
        {T::I::apps, tr(L"Producător / model"), S.maker + L" " + S.model}, {T::I::sliders, tr(L"Placă de bază"), S.board},
        {T::I::gears, L"BIOS", S.bios}, {T::I::sync, tr(L"Instalat la"), S.installDate},
        {T::I::tasks, tr(L"Procese / fire"), F(L"%lu / %lu", L.procs, L.threads)},
        {T::I::power, tr(L"Windows pornit la"), F(L"%02d.%02d.%04d, %02d:%02d", bt.wDay, bt.wMonth, bt.wYear, bt.wHour, bt.wMinute)}};
    if (L.bat.present) {
        float hl = L.bat.health();
        rows.push_back({T::I::battery, tr(L"Sănătate baterie"),
                        std::isnan(hl) ? wstring(L"—") : F(tr(L"%.0f%%  (%.1f din %.1f Wh)"), hl, L.bat.fullWh, L.bat.designWh)});
        rows.push_back({T::I::sync, tr(L"Cicluri de încărcare"), L.bat.cycles >= 0 ? F(L"%d", L.bat.cycles) : wstring(L"—")});
    }
    const int NR = (int)rows.size();
    // cardul de informatii ocupa spatiul ramas dupa dale si modulele RAM; randurile se distanteaza
    // intre 38 si 64 px, iar ce mai ramane merge la cardul RAM. Pagina nu se deruleaza: daca pe doua coloane
    // nu incape, informatiile trec pe trei coloane, fara desenul PC-ului
    float rhRam = 26, tlh = 60;
    float hm = std::max(170.f, 68 + std::max<size_t>(1, S.ram.size()) * rhRam + 10);  // restarturile si erorile sunt o lista
    float room = yEnd - y - tlh - hm - 2 * GAP - 28;
    int cols = room / ((NR + 1) / 2) >= 38 ? 2 : 3, NL = (NR + cols - 1) / cols;
    float rp = std::clamp(room / NL, 38.f, 64.f);
    float hh = 28 + NL * rp;
    card(x, y, w, hh);
    float tx = x + PAD + 8, tw = w - 2 * PAD - 8;
    if (cols == 2) {
        float artH = std::min(hh - 48, 320.f);
        g.pcArt(x + 30, y + (hh - artH) / 2, 150, artH);
        tx = x + 220; tw = w - 220 - PAD;
    }
    float cw = tw / cols;
    for (int i = 0; i < NR; i++) {
        float rx = tx + (i % cols) * cw, ry = y + 14 + (i / cols) * rp + (rp - 38) / 2;
        g.icon(rows[i].ic, rx, ry, 22, 38, 14, C(T::accent));
        g.text(rows[i].k, rx + 30, ry + 1, cw - 40, 17, T::fsSmall, 400, C(T::muted));
        g.text(rows[i].v, rx + 30, ry + 17, cw - 40, 20, T::fsBody, 600, C(T::text));
    }
    y += hh + GAP;

    // scurtaturi Windows (iconita langa text, ca sa ocupe putin pe verticala)
    struct Tl { wchar_t ic; const wchar_t* t; const wchar_t* cmd; uint32_t c; } tiles[] = {
        {0, tr(L"Sistem"), L"ms-settings:about", 0x3B82F6}, {T::I::sync, tr(L"Actualizări"), L"ms-settings:windowsupdate", 0x3B82F6},
        {T::I::gear, tr(L"Servicii"), L"services.msc", T::muted}, {T::I::power, tr(L"Pornire"), L"ms-settings:startupapps", 0xA855F7},
        {T::I::info, tr(L"Informații"), L"msinfo32.exe", 0x3B82F6}};
    float tlw = (w - 4 * GAP) / 5;
    for (int i = 0; i < 5; i++) {
        float bx = x + i * (tlw + GAP);
        const wchar_t* cmd = tiles[i].cmd;
        bool hv = region(bx, y, tlw, tlh, [cmd] { openShell(cmd); });
        card(bx, y, tlw, tlh);
        if (hv) g.fill(bx, y, tlw, tlh, C(T::accent, 0.08f), T::radius);
        float tw2 = std::min(tlw - 60, g.textW(tiles[i].t, T::fsBody, 600)), sx = bx + (tlw - tw2 - 34) / 2;
        if (tiles[i].ic) g.icon(tiles[i].ic, sx, y, 24, tlh, 20, C(tiles[i].c));
        else g.winLogo(sx + 2, y + tlh / 2 - 10, 20, C(0x3B82F6));
        g.text(tiles[i].t, sx + 34, y, tw2 + 4, tlh, T::fsBody, 600, C(T::text));
    }
    y += tlh + GAP;

    hm = std::max(hm, yEnd - y);
    float ramW = std::floor((w - GAP) * 0.5f);
    drawEvents(x + ramW + GAP, y, w - ramW - GAP, hm);
    w = ramW;
    card(x, y, w, hm);
    cardTitle(x, y, w, tr(L"Module RAM"));
    float iw = w - 2 * PAD, cx[] = {0, 0.28f, 0.64f, 0.79f, 1.f};
    const wchar_t* hd[] = {tr(L"Slot"), tr(L"Model"), tr(L"Mărime"), tr(L"Frecvență")};
    for (int i = 0; i < 4; i++) g.text(hd[i], x + PAD + cx[i] * iw, y + 40, (cx[i + 1] - cx[i]) * iw - 6, 26, T::fsSmall, 700, C(T::muted));
    float yy = y + 68;
    for (auto& m : S.ram) {
        wstring slot = m.slot;
        if (slot.rfind(L"Controller", 0) == 0 && slot.find(L'-') != wstring::npos) slot = slot.substr(slot.find(L'-') + 1);
        if (slot.rfind(L"Channel", 0) == 0) slot = slot.substr(7);  // "ChannelA-DIMM0" -> "A-DIMM0"
        wstring v[] = {slot, m.maker + (m.maker.empty() ? L"" : L" ") + m.part, F(L"%u GB", m.mb / 1024), F(L"%u MT/s", m.cfgSpeed)};
        for (int i = 0; i < 4; i++) g.text(v[i], x + PAD + cx[i] * iw, yy, (cx[i + 1] - cx[i]) * iw - 6, rhRam, T::fsSmall, 500, C(T::text));
        yy += rhRam;
    }
    return y + hm;
}
// ------------------------------------------------------------------ "Ce poți optimiza" (subpagina din Prezentare)
// Adună lucrurile obișnuite de optimizat din datele pe care aplicația le are deja (ultimul minut) și spune ce se poate face.
float drawDiag(float x, float y, float w, float h) {
    float yEnd = y + h;
    auto ck = buildChecks();
    int nBad = 0, nWarn = 0;
    for (auto& c : ck) { if (c.lvl == 2) nBad++; else if (c.lvl == 1) nWarn++; }

    // rezumat
    float sh = 70;
    card(x, y, w, sh);
    uint32_t sc = nBad ? T::bad : nWarn ? T::warn : T::ok;
    iconBadge(x + PAD, y + 13, 44, nBad || nWarn ? T::I::warning : T::I::checkCircle, sc);
    wstring st = nBad + nWarn == 1 ? wstring(tr(L"Un lucru de optimizat")) : nBad + nWarn ? F(tr(L"%d lucruri de optimizat"), nBad + nWarn) : wstring(tr(L"Nimic de optimizat acum"));
    g.text(st, x + PAD + 58, y + 12, w - 2 * PAD - 58, 24, T::fsTitle, 700, C(T::text));
    g.text(nBad + nWarn ? tr(L"Cele mai importante sunt primele. Verificările folosesc ultimul minut de date.")
                        : tr(L"Toate verificările sunt în regulă. Dacă PC-ul tot pare lent, deschide această pagină chiar când se întâmplă."),
           x + PAD + 58, y + 38, w - 2 * PAD - 58, 20, T::fsSmall, 400, C(T::muted));
    y += sh + GAP;

    // verificarile, pe doua coloane
    int rows = ((int)ck.size() + 1) / 2;
    float cw = (w - GAP) / 2;
    float ch = std::clamp((yEnd - y - (rows - 1) * GAP) / rows, 84.f, 120.f);
    for (size_t i = 0; i < ck.size(); i++) {
        auto& c = ck[i];
        float cx = x + (i % 2) * (cw + GAP), cy = y + (i / 2) * (ch + GAP);
        card(cx, cy, cw, ch);
        uint32_t col = c.lvl == 2 ? T::bad : c.lvl == 1 ? T::warn : T::ok;
        g.icon(c.ic, cx + PAD, cy + 12, 20, 22, 15, C(T::muted));
        float bw = c.act ? std::min(cw * 0.42f, g.textW(actLabel(c.act), T::fsBody, 600) + 32) : 0;
        if (c.act) actButton(cx + cw - PAD - bw, cy + 9, bw, 28, c.act, c.pid);
        float iw = c.act ? bw + 8 : 0;
        g.text(c.title, cx + PAD + 28, cy + 12, cw - 2 * PAD - 60 - iw, 22, T::fsBody, 700, C(T::text));
        g.icon(c.lvl ? T::I::warning : T::I::checkCircle, cx + cw - PAD - 22 - iw, cy + 12, 22, 22, 15, C(col));
        g.text(c.detail, cx + PAD, cy + 38, cw - 2 * PAD, 20, T::fsSmall, 600, C(c.lvl ? col : T::text));
        g.text(c.advice, cx + PAD, cy + 60, cw - 2 * PAD, ch - 66, T::fsSmall, 400, C(T::muted), TX_WRAP | TX_TOP);
    }
    return y + rows * (ch + GAP) - GAP;
}

// ------------------------------------------------------------------ Despre (subpagina din Setari)
bool aboutOpen = false;
float drawAbout(float x, float y, float w, float) {
    const float BH = 34;

    // antet: logo, nume, versiune, descriere scurta, legaturi
    // legaturile: butoane de actiune, unul sub altul, aliniate la dreapta (Store: fara Actualizari; GitHub: + Microsoft Store daca are ID)
    int us = g_updState.load();
    bool upd = us == UPD_NEWER || us == UPD_DOWNLOADING || us == UPD_INSTALLING || us == UPD_DLFAIL;
    wstring l1 = L"GitHub", l2 = upd ? updLabel() : wstring(tr(L"Actualizări")), l3 = tr(L"Raportează"), l4 = tr(L"Instalează din Microsoft Store");
    float lkw = std::max({btnW(l1, T::I::globe), kStore ? 0.f : btnW(l2, T::I::sync), btnW(l3, T::I::warning), kStoreLink ? btnW(l4, T::I::apps) : 0.f});
    const int nb = 2 + (kStore ? 0 : 1) + (kStoreLink ? 1 : 0);
    float h = std::max(148.f, nb * 34 + (nb - 1) * 6 + 2 * PAD);
    card(x, y, w, h);
    float ls = 88, lx = x + PAD + 8, ly = y + (h - ls) / 2;
    g.fill(lx, ly, ls, ls, C(0x050E1E), ls * 0.22f);
    g.logo(lx + ls * 0.2f, ly + ls * 0.2f, ls * 0.6f, 0xFFFFFF, true, 0x050E1E);
    float tx = lx + ls + 22, tw = w - (tx - x) - lkw - 3 * PAD;
    g.wordmark(tx, y + 20, 40, 28);
    g.text(F(tr(L"Versiunea %s  ·  Windows 10 / 11 (x64)"), NM_VERSION_W) + (kStore ? L"  ·  Microsoft Store" : L""), tx, y + 62, tw, 20, T::fsSmall, 600,
           C(T::brandText));
    g.text(tr(L"Monitor hardware nativ și ușor pentru Windows: temperaturi, încărcare, uzură și sănătatea discurilor, cu widget-uri pe desktop."),
           tx, y + 86, tw, 56, T::fsBody, 400, C(T::muted), TX_WRAP | TX_TOP);
    {
        float bx = x + w - PAD - lkw, by = y + (h - nb * 34 - (nb - 1) * 6) / 2;
        button(bx, by, lkw, 34, l1, [] { openShell(L"" NM_URL); }, BT_NORMAL, true, T::I::globe);
        by += 40;
        if (!kStore) {
            button(bx, by, lkw, 34, l2, [us, upd] { if (upd) updAction(us); else openShell(updPageUrl().c_str()); }, us == UPD_NEWER ? BT_ACCENT : BT_NORMAL,
                   us != UPD_DOWNLOADING && us != UPD_INSTALLING, T::I::sync);
            by += 40;
        }
        button(bx, by, lkw, 34, l3, [] { openShell(L"" NM_URL "/issues"); }, BT_NORMAL, true, T::I::warning);
        by += 40;
        if (kStoreLink) button(bx, by, lkw, 34, l4, [] { openShell(NIMBUS_STORE_URL); }, BT_NORMAL, true, T::I::apps);
    }
    y += h + GAP;

    // doua coloane: proiectul si autorul
    float cw = (w - GAP) / 2;
    h = 214;
    card(x, y, cw, h);
    cardTitle(x, y, cw, tr(L"Despre proiect"));
    struct { wchar_t ic; const wchar_t* t; } facts[] = {
        {T::I::bolt, tr(L"Aplicație nativă C++ / Direct2D de ~0,6 MB, fără dependențe.")},
        {T::I::ram, tr(L"~18 MB RAM când rulează doar widget-ul.")},
        {T::I::shield, tr(L"Fără telemetrie, fără cont, fără reclame. Datele nu părăsesc PC-ul.")},
        {T::I::globe, tr(L"Interfață în română, engleză și rusă.")},
    };
    float fy = y + 48;
    for (auto& f : facts) {
        g.icon(f.ic, x + PAD, fy, 20, 38, 14, C(T::brandText));
        g.text(f.t, x + PAD + 28, fy, cw - 2 * PAD - 28, 38, T::fsSmall, 400, C(T::text), TX_WRAP);
        fy += 40;
    }
    float ax = x + cw + GAP;
    card(ax, y, cw, h);
    cardTitle(ax, y, cw, tr(L"Autor"));
    g.text(L"Stefan Barbu", ax + PAD, y + 50, cw - 2 * PAD, 30, T::fsTitle + 5, 700, C(T::text), AL_L, FT_DISPLAY);
    g.text(L"DevPrimeTek", ax + PAD, y + 80, cw - 2 * PAD, 20, T::fsBody, 600, C(T::brandText));
    g.text(tr(L"NimbusMON este proiectat, dezvoltat și întreținut de Stefan Barbu sub marca DevPrimeTek."),
           ax + PAD, y + 108, cw - 2 * PAD, 48, T::fsSmall, 400, C(T::muted), TX_WRAP | TX_TOP);
    actBtn(ax + PAD, y + h - PAD - 34, tr(L"Profil GitHub"), T::I::globe, [] { openShell(L"https://github.com/DevPrimeTek"); });
    y += h + GAP;

    // licenta
    h = 136;
    card(x, y, w, h);
    cardTitle(x, y, w, tr(L"Licență"));
    g.text(tr(L"Gratuit pentru uz personal și necomercial, sub licența PolyForm Noncommercial 1.0.0. Utilizarea comercială — într-o firmă, vânzarea sau includerea în produse ori servicii plătite — nu este permisă fără acordul autorului."),
           x + PAD, y + 46, w - 2 * PAD - 200, 54, T::fsSmall, 400, C(T::text), TX_WRAP | TX_TOP);
    actBtn(x + w - PAD - btnW(tr(L"Licența"), T::I::info), y + 44, tr(L"Licența"), T::I::info,
           [] { openShell(L"" NM_URL "/blob/main/LICENSE.md"); });
    g.text(tr(L"Copyright © 2026 DevPrimeTek by Stefan Barbu. Senzori suplimentari opționali prin LibreHardwareMonitor; date despre placa video prin NVIDIA NVML."),
           x + PAD, y + h - PAD - 18, w - 2 * PAD, 18, T::fsTiny, 400, C(T::muted));
    return y + h;
}

// Setari: grila cu 2 coloane egale (12 px intre ele). Un card ocupa o coloana sau ambele; cardurile late au subblocuri
// pe 2 coloane interne, cu linia dintre ele pe spatiul dintre coloanele grilei. Rand: numele la stanga, controlul aliniat
// la dreapta blocului; daca nu incap pe un rand, controlul trece sub nume. Descrierea = eticheta la trecerea mouse-ului.
struct SetRow {
    wstring name, hint;                     // hint = descrierea, aratata ca eticheta
    float ch;                               // inaltimea controlului
    std::function<void(float, float)> draw;  // deseneaza controlul la (x, y)
    float cw = 0;                           // latimea controlului
    bool isBar = false;                     // bara de selectoare: in acelasi bloc, barele trec toate sub nume sau niciuna
    std::function<float(float)> fit;        // glisorul isi scurteaza pista ca sa incapa langa nume (latimea disponibila)
};
const float SR_H = 34, SR_GAP = 6, SR_TOP = 44, SR_SUB = 24;  // rand, spatiu, sub titlul cardului, titlu de subbloc
bool setStacked1(const SetRow& r, float pw) { return g.textW(r.name, T::fsBody, 600) + 16 + r.cw > pw - 2 * PAD; }
// un bloc: daca o bara nu incape langa nume, toate barele din bloc trec sub nume (aspect unitar)
bool setBarsStacked(const std::vector<SetRow>& rows, float pw) {
    for (auto& r : rows) if (r.isBar && setStacked1(r, pw)) return true;
    return false;
}
bool setStacked(const SetRow& r, float pw, bool bars) { return r.isBar ? bars : setStacked1(r, pw); }
float setRowH(const SetRow& r, float pw, bool bars) { return setStacked(r, pw, bars) ? 24 + r.ch : std::max(SR_H, r.ch); }
// glisoarele din bloc: aceeasi lungime, cat incape langa cel mai lung nume (intre 100 si 160)
void setFit(std::vector<SetRow>& rows, float pw) {
    float nw = 0;
    for (auto& r : rows) if (r.fit) nw = std::max(nw, g.textW(r.name, T::fsBody, 600));
    for (auto& r : rows) if (r.fit) r.cw = r.fit(pw - 2 * PAD - nw - 16);
}
float setRowsH(std::vector<SetRow>& rows, float pw) {
    setFit(rows, pw);
    bool bars = setBarsStacked(rows, pw);
    float h = 0;
    for (auto& r : rows) h += setRowH(r, pw, bars) + SR_GAP;
    return rows.empty() ? 0 : h - SR_GAP;
}
// randurile unui bloc (card sau subbloc) care incepe la px si are latimea pw
void setRowsDraw(float px, float y, float pw, std::vector<SetRow>& rows) {
    setFit(rows, pw);
    bool bars = setBarsStacked(rows, pw);
    for (auto& r : rows) {
        float rh = setRowH(r, pw, bars), nw = g.textW(r.name, T::fsBody, 600);
        bool st = setStacked(r, pw, bars);
        float ny = st ? y : y + (rh - 20) / 2;
        g.text(r.name, px + PAD, ny, pw - 2 * PAD, 20, T::fsBody, 600, C(T::text));
        if (!r.hint.empty()) {  // linie punctata fina sub nume: are eticheta
            for (float dx = 0; dx < nw; dx += 3) g.fill(px + PAD + dx, ny + 19, 1, 1, C(T::muted, 0.7f));
            tipAdd(px + PAD, ny, nw, 22, r.hint);
        }
        float cx = px + pw - PAD - r.cw, cy = st ? y + 24 : y + (rh - r.ch) / 2;
        if (!r.hint.empty()) tipAdd(cx, cy, r.cw, r.ch, r.hint);
        r.draw(cx, cy);
        y += rh + SR_GAP;
    }
}
void subTitle(float px, float y, float pw, const wstring& t) { g.text(t, px + PAD, y, pw - 2 * PAD, 18, T::fsSmall, 600, C(T::muted)); }

// Setari pe o axa verticala la 2/5 din latime (nu pe mijloc): coloana stanga, ingusta, tine alegerile simple, cea dreapta
// controalele mari. Pe fiecare rand cardurile au aceeasi inaltime si se intalnesc pe axa; cardul Aplicatie e taiat de ea.
void setName(const wstring& n, const wstring& hint, float x, float y, float w, float size = T::fsBody, float a = 1) {
    g.text(n, x, y, w, 20, size, 600, C(T::text, a));
    if (hint.empty()) return;
    float nw = std::min(w, g.textW(n, size, 600));
    for (float dx = 0; dx < nw; dx += 3) g.fill(x + dx, y + 19, 1, 1, C(T::muted, 0.7f));
    tipAdd(x, y, nw, 22, hint);
}
float drawSettings(float x, float y, float w, float ah) {
    if (aboutOpen) return drawAbout(x, y, w, ah);
    const float cw2 = std::floor((w - GAP) * 0.4f), x2 = x + cw2 + GAP, w2 = w - cw2 - GAP, axis = x + cw2 + GAP / 2;
    const float FB = 22 + SEG_H, FB_GAP = 10;  // nume deasupra + bara pe toata latimea
    auto tog = [](const wstring& n, const wstring& h, bool on, std::function<void()> fn) {
        return SetRow{n, h, 26, [on, fn](float cx, float cy) { toggle(cx, cy, on, fn); }, 46};
    };
    auto fullBar = [&](float px, float yy, float pw, const wstring& n, const std::vector<SegItem>& it, float a = 1) {
        setName(n, L"", px + PAD, yy, pw - 2 * PAD, T::fsBody, a);
        segBar(px + PAD, yy + 22, it, pw - 2 * PAD);
    };

    // ---- rand 1: Aspect | Widget-uri pe desktop (stil si widget-urile afisate)
    std::vector<SegItem> th = {
        {tr(L"Întunecată"), T::I::moon, -1, g_set.theme == TH_DARK, [] { g_set.theme = TH_DARK; saveSettings(); applyTheme(); }},
        {tr(L"Luminoasă"), T::I::sun, -1, g_set.theme == TH_LIGHT, [] { g_set.theme = TH_LIGHT; saveSettings(); applyTheme(); }},
        {tr(L"Ca Windows"), T::I::monitor, -1, g_set.theme == TH_SYSTEM, [] { g_set.theme = TH_SYSTEM; saveSettings(); applyTheme(); }}};
    std::vector<SegItem> ln;
    for (int l = 0; l < LANG_COUNT; l++) ln.push_back({LANG_NAMES[l], 0, l, g_lang == l, [l] { setLanguage(l); }});
    std::vector<SegItem> md;
    {
        struct { const wchar_t* t; wchar_t ic; int m; } modes[] = {
            {tr(L"Panou"), 0xE90C, WM_COMPACT}, {tr(L"Carduri"), 0xECA5, WM_BAR_CARD}, {tr(L"Bandă"), 0xE90E, WM_BAR_MINI},
            {tr(L"Separate"), 0xE8A9, WM_SEPARATE}, {tr(L"Ascunse"), 0xED1A, WM_OFF}};
        for (auto& m : modes) {
            int v = m.m;
            md.push_back({m.t, m.ic, -1, g_set.widgetMode == v, [v] { g_set.widgetMode = v; saveSettings(); widgetsApply(); }});
        }
    }
    bool sepOn = g_set.widgetMode == WM_SEPARATE;  // widget-urile separate se aleg doar la stilul Separate; bara sta mereu acolo
    std::vector<SegItem> sp;
    {
        const wchar_t* names[] = {L"", L"CPU", L"GPU", L"RAM", tr(L"Disc"), tr(L"Rețea"), tr(L"Stocare")};
        const wchar_t icons[] = {0, T::I::cpu, T::I::gpu, T::I::ram, T::I::gauge, T::I::net, T::I::disk};
        for (int k = W_SEP_FIRST; k < W_SEP_END; k++)
            sp.push_back({names[k], icons[k], -1, g_set.sep[k], [k] { g_set.sep[k] = !g_set.sep[k]; saveSettings(); widgetsApply(); }, sepOn});
    }
    float h = SR_TOP + 2 * FB + FB_GAP + PAD - 2;
    card(x, y, cw2, h);
    cardTitle(x, y, cw2, tr(L"Aspect"));
    fullBar(x, y + SR_TOP, cw2, tr(L"Temă"), th);
    fullBar(x, y + SR_TOP + FB + FB_GAP, cw2, tr(L"Limbă"), ln);
    card(x2, y, w2, h);
    cardTitle(x2, y, w2, tr(L"Widget-uri pe desktop"));
    fullBar(x2, y + SR_TOP, w2, tr(L"Stil"), md);
    fullBar(x2, y + SR_TOP + FB + FB_GAP, w2, tr(L"Afișate"), sp, sepOn ? 1.f : 0.5f);
    y += h + GAP;

    // ---- rand 2: Transparenta (glisoare pe toata latimea) | Comportament (placute 2x2)
    struct Sl { const wchar_t* n; const wchar_t* h; int* v; int lo, hi; } sls[] = {
        {tr(L"Opacitate"), tr(L"Cât de opace sunt widget-urile."), &g_set.opacity, 30, 100},
        {tr(L"Opacitate fundal"), tr(L"Cât se vede desktopul prin ele."), &g_set.bgOpacity, 0, 100}};
    struct Tl { const wchar_t* n; wstring h; bool on; std::function<void()> fn; } tls[] = {
        {tr(L"Mereu deasupra ferestrelor"), tr(L"Altfel widget-urile stau pe desktop, sub ferestre."), g_set.topmost,
         [] { g_set.topmost = !g_set.topmost; saveSettings(); widgetsApply(); }},
        {tr(L"Blochează poziția"), tr(L"Împiedică mutarea accidentală a widget-urilor."), g_set.locked, [] { g_set.locked = !g_set.locked; saveSettings(); }},
        {tr(L"Clic prin widget-uri"), tr(L"Clicurile ajung la ce e dedesubt; widget-urile nu se mai pot muta. Se oprește din meniul de lângă ceas."),
         g_set.clickThrough, [] { g_set.clickThrough = !g_set.clickThrough; saveSettings(); widgetsApply(); }},
        {tr(L"Scurtătura Ctrl+Alt+W"), hotkeyOk ? tr(L"Ascunde sau arată widget-urile oricând, de oriunde.") : tr(L"Ctrl+Alt+W e folosită deja de alt program."),
         g_set.hotkey, [] { g_set.hotkey = !g_set.hotkey; saveSettings(); hotkeyApply(); }}};
    const float SL_H = 22 + 28, SL_GAP = 10, body = 2 * SL_H + SL_GAP;
    h = SR_TOP + body + PAD - 2;
    card(x, y, cw2, h);
    cardTitle(x, y, cw2, tr(L"Transparență"));
    for (int k = 0; k < 2; k++) {
        float yy = y + SR_TOP + k * (SL_H + SL_GAP);
        setName(sls[k].n, sls[k].h, x + PAD, yy, cw2 - 2 * PAD);
        float sw = cw2 - 2 * PAD - 8 - 58;
        tipAdd(x + PAD, yy + 22, cw2 - 2 * PAD, 28, sls[k].h);
        slider(x + PAD + 8, yy + 22, sw, 28, *sls[k].v, sls[k].lo, sls[k].hi);
    }
    card(x2, y, w2, h);
    cardTitle(x2, y, w2, tr(L"Comportament"));
    const float tw = std::floor((w2 - 2 * PAD - 8) / 2), tlh = (body - 8) / 2;
    for (int k = 0; k < 4; k++) {
        float tx = x2 + PAD + (k % 2) * (tw + 8), ty = y + SR_TOP + (k / 2) * (tlh + 8);
        g.fill(tx, ty, tw, tlh, T::dark ? C(0x000000, 0.18f) : C(0x1A2440, 0.04f), 9);
        g.stroke(tx + .5f, ty + .5f, tw - 1, tlh - 1, C(T::border), 9, 1);
        float avail = tw - 14 - 46 - 12 - 8;
        if (g.textW(tls[k].n, T::fsBody, 600) <= avail) setName(tls[k].n, tls[k].h, tx + 14, ty + (tlh - 20) / 2, avail);
        else {  // numele lung trece pe doua randuri, nu se taie
            g.text(tls[k].n, tx + 14, ty + 2, avail, tlh - 4, T::fsBody, 600, C(T::text), TX_WRAP);
            tipAdd(tx + 14, ty, avail, tlh, tls[k].h);
        }
        tipAdd(tx + tw - 12 - 46, ty + (tlh - 26) / 2, 46, 26, tls[k].h);
        toggle(tx + tw - 12 - 46, ty + (tlh - 26) / 2, tls[k].on, tls[k].fn);
    }
    y += h + GAP;

    // ---- rand 3: Aplicatie, taiat de axa: pornire si notificari | intervalul si pragul lor, rand cu rand
    std::vector<SegItem> iv;
    for (int ms : {1000, 2000, 5000})
        iv.push_back({F(L"%d s", ms / 1000), T::I::clock, -1, g_set.interval == ms, [ms] { g_set.interval = ms; g_sens.intervalMs = ms; saveSettings(); }});
    std::vector<SegItem> tt;
    for (int t : {80, 85, 90, 95})
        tt.push_back({F(L"%d °C", t), 0, -1, g_set.notifyTemp == t, [t] { g_set.notifyTemp = t; saveSettings(); }, g_set.notify});
    // Store: pornirea cu Windows e sarcina de pornire a pachetului (o comuti din Setari Windows), fara verificarea de actualizari
    const wstring swl = tr(L"Deschide Pornire");
    const float swb = btnW(swl, T::I::power);
    SetRow L[3] = {kStore ? SetRow{tr(L"Pornește cu Windows"), tr(L"Pornirea cu Windows: Setări Windows › Aplicații › Pornire."), SEG_H,
                                   [swl, swb](float cx, float cy) {
                                       button(cx, cy, swb, SEG_H, swl, [] { openShell(L"ms-settings:startupapps"); }, BT_NORMAL, true, T::I::power);
                                   }, swb}
                          : tog(tr(L"Pornește cu Windows"), tr(L"Pornește în tray, doar cu widget-urile (fereastra se deschide la cerere)."), autostartEnabled(),
                                [] { setAutostart(!autostartEnabled()); }),
                   tog(tr(L"Notificări Windows la probleme"), tr(L"Temperatură mare, memorie plină, disc aproape plin, disc cu probleme, baterie descărcată, conexiune instabilă."), g_set.notify,
                       [] { g_set.notify = !g_set.notify; saveSettings(); }),
                   kStore ? SetRow{L"", L"", 0.f, [](float, float) {}, 0.f}
                          : tog(tr(L"Verifică actualizări zilnic"), tr(L"O dată pe zi întreabă GitHub dacă există o versiune nouă și te anunță printr-o notificare. Nu trimite date despre tine."),
                                g_set.updCheck, [] { g_set.updCheck = !g_set.updCheck; saveSettings(); })};
    const float rbw = std::max(segBarW(iv), segBarW(tt));  // cele doua bare din dreapta: aceeasi latime, segmente egale
    auto eqBar = [rbw](std::vector<SegItem> it, const wstring& nm, const wstring& hn) {
        return SetRow{nm, hn, SEG_H, [it, rbw](float cx, float cy) { segBar(cx, cy, it, rbw); }, rbw, true};
    };
    // versiunea si verificarea la cerere; cand exista una noua, butonul duce la pagina de descarcare
    int us = g_updState.load();
    wstring ul = updLabel();
    wchar_t uic = us == UPD_LATEST ? T::I::checkCircle : us == UPD_ERROR || us == UPD_DLFAIL ? T::I::warning : us == UPD_NEWER ? T::I::sync : T::I::refresh;
    float ubw = btnW(ul, uic);
    // GitHub: langa buton, "Instalează din Microsoft Store" cand NIMBUS_STORE_ID e completat
    const wstring sl = tr(L"Instalează din Microsoft Store");
    const float sbw = kStoreLink ? btnW(sl, T::I::apps) : 0.f;
    SetRow R[3] = {eqBar(iv, tr(L"Interval de actualizare"), tr(L"Interval mai mare = consum și mai mic.")),
                   eqBar(tt, tr(L"Prag temperatură"), tr(L"Pentru procesor și placa video.")),
                   kStore ? SetRow{F(tr(L"Versiunea %s"), NM_VERSION_W) + L"  ·  Microsoft Store", tr(L"Actualizările vin prin Microsoft Store."), 20.f,
                                   [](float, float) {}, 0.f}
                          : SetRow{F(tr(L"Versiunea %s"), NM_VERSION_W), tr(L"Caută acum o versiune nouă pe GitHub."), SEG_H,
                                   [ul, uic, ubw, us, sl, sbw](float cx, float cy) {
                                       button(cx, cy, ubw, SEG_H, ul, [us] { updAction(us); }, us == UPD_NEWER ? BT_ACCENT : BT_NORMAL,
                                              us != UPD_CHECKING && us != UPD_DOWNLOADING && us != UPD_INSTALLING, uic);
                                       if (kStoreLink) button(cx + ubw + 8, cy, sbw, SEG_H, sl, [] { openShell(NIMBUS_STORE_URL); }, BT_NORMAL, true, T::I::apps);
                                   }, ubw + (kStoreLink ? 8 + sbw : 0.f)}};
    float rh[3], body3 = 0;
    for (int k = 0; k < 3; k++) {
        std::vector<SetRow> l{L[k]}, r{R[k]};
        rh[k] = std::max(setRowsH(l, cw2), setRowsH(r, w2));
        body3 += rh[k] + (k < 2 ? SR_GAP : 0);
    }
    h = SR_TOP + body3 + PAD - 2;
    card(x, y, w, h);
    cardTitle(x, y, w, tr(L"Aplicație"));
    g.fill(axis, y + SR_TOP, 1, body3, C(T::border));
    float ay = y + SR_TOP;
    for (int k = 0; k < 3; k++) {
        std::vector<SetRow> l{L[k]}, r{R[k]};
        setRowsDraw(x, ay + (rh[k] - setRowsH(l, cw2)) / 2, cw2, l);
        setRowsDraw(x2, ay + (rh[k] - setRowsH(r, w2)) / 2, w2, r);
        ay += rh[k] + SR_GAP;
    }
    return y + h;
}

// ------------------------------------------------------------------ cadru
void releaseRt();
wstring titleTip; float titleTipX = 0;  // eticheta butonului din bara ferestrei peste care e mouse-ul
void titleButton(float x, float w, wchar_t ic, std::function<void()> fn, bool close = false, const wchar_t* tip = nullptr, bool on = false) {
    bool hv = region(x, 0, w, TOP, std::move(fn));
    if (on && !hv) g.fill(x, 0, w, TOP, C(T::accent, 0.16f));
    if (hv) g.fill(x, 0, w, TOP, close ? C(0xE81123) : C(T::hover, 0.8f));
    if (hv && tip) { titleTip = tip; titleTipX = x + w; }
    g.icon(ic, x, 0, w, TOP, ic == T::I::info ? 14.f : 10.f, C(hv && close ? 0xFFFFFF : on ? T::brandText : T::text));
}

void paint() {
    if (!rt) {
        RECT rc; GetClientRect(g_main, &rc);
        D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,  // fara driver GPU => ~10x mai putina RAM
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), dpi, dpi);
        if (FAILED(Gfx::d2d->CreateHwndRenderTarget(p, D2D1::HwndRenderTargetProperties(g_main, D2D1::SizeU(rc.right, rc.bottom)), &rt))) return;
        g.bind(rt);
    }
    RECT rc; GetClientRect(g_main, &rc);
    W = rc.right * 96.f / dpi; H = rc.bottom * 96.f / dpi;
    hits.clear();
    sliders.clear();
    tipZones.clear();
    chartZones.clear();
    chartTip = ChartTip();
    clipT = 0; clipB = 1e9f;
    rt->BeginDraw();
    rt->Clear(C(T::bg));
    Sensors::Shared lock(g_sens);

    // bara laterala, pe toata inaltimea, cu inscriptia NimbusMON sus (aceeasi pozitie si marime ca in NimbusCHK):
    // de la x=26, aliniata cu iconitele din meniu, lata de 180 px, centrata pe banda unde era iconita (y 20-62).
    // Marca N ramane doar in Despre si in sistem (.ico, zona de notificare).
    float sw = T::sidebarW;
    g.fill(0, 0, sw, H, C(T::sidebar));
    g.line(sw, 0, sw, H, C(T::border), 1);
    g.wordmarkFit(26, 41, 180);
    float ty = 104;
    // pasul dintre taburi: 52 px, mai strans doar daca fereastra e joasa si ar ajunge la butonul Administrator de jos
    float tstep;
    {
        int nq = 2 + (g_sens.live.gpu.ok ? 1 : 0) + (g_sens.live.bat.present ? 1 : 0);
        float admTop = H - 46 - 28 - 24 * (nq - 1) - 12 - 36;
        tstep = std::clamp((admTop - 10 - ty) / TB_COUNT, 44.f, 52.f);
    }
    const float th = tstep - 6;
    for (int i = 0; i < TB_COUNT; i++) {
        bool sel = i == tab;
        bool hv = region(14, ty, sw - 28, th, [i] { tab = i; aboutOpen = false; diagOpen = false; gamesOpen = false; });
        if (sel) {
            g.fill(14, ty, sw - 28, th, C(T::navSel), 10);
            g.fill(0, ty + 6, 4, th - 12, C(T::brand), 2);
        } else if (hv) g.fill(14, ty, sw - 28, th, C(T::hover, 0.8f), 10);
        g.icon(TAB_ICON[i], 26, ty, 26, th, 17, C(T::text, sel || hv ? 1.f : 0.85f));
        // textele lungi (ex. RU) trec pe doua randuri
        bool two = g.textW(tr(TABS[i]), T::fsBody + 1.5f, sel ? 600 : 500) > sw - 84;
        g.text(tr(TABS[i]), 64, ty, sw - 84, th, two ? T::fsBody : T::fsBody + 1.5f, sel ? 600 : 500, C(T::text, sel || hv ? 1.f : 0.88f), two ? TX_WRAP : 0);
        ty += tstep;
    }
    // stare rapida jos in bara laterala (aceleasi fonturi si pozitii ca zona de jos din NimbusCHK)
    {
        auto& L = g_sens.live;
        int n = 2 + (L.gpu.ok ? 1 : 0) + (L.bat.present ? 1 : 0);
        float sy = H - 46 - 28 - 24 * (n - 1);
        // Administrator: acelasi loc in NimbusMON si NimbusCHK (deasupra starii rapide)
        float ay = sy - 12 - 36;
        if (!isAdmin() && kStore) {
            // versiunea din Microsoft Store ruleaza fara drepturi de administrator: fara buton
        } else if (!isAdmin()) {
            bool hv = region(14, ay, sw - 28, 36, [] { relaunchAdmin(); });
            g.fill(14, ay, sw - 28, 36, C(T::warn, hv ? 0.16f : 0.06f), 9);
            g.stroke(14.5f, ay + .5f, sw - 29, 35, C(T::warn, 0.5f), 9, 1);
            g.icon(T::I::shield, 26, ay, 20, 36, 14, C(T::warn));
            g.text(tr(L"Administrator"), 52, ay, sw - 80, 36, T::fsBody, 600, C(T::warn));
        } else {
            g.circle(28, ay + 18, 4, C(T::ok));
            g.text(tr(L"Administrator"), 40, ay, sw - 54, 36, T::fsSmall, 600, C(T::text, 0.85f));
        }
        auto quick = [&](uint32_t c, const wstring& t) {
            g.circle(28, sy + 11, 4, C(c));
            g.text(t, 40, sy, sw - 50, 22, T::fsSmall, 600, C(T::text, 0.85f));
            sy += 24;
        };
        quick(T::cCpu, (g_sens.hist[H_CPU].count ? F(L"CPU  %.0f%%", L.cpu) : wstring(L"CPU  —")) + (L.tempSrc ? F(L"  ·  %.0f°", L.cpuTemp) : wstring()));
        if (L.gpu.ok) quick(T::cGpu, L"GPU  " + fmtVal(L.gpu.util, VF_PCT) + (std::isnan(L.gpu.temp) ? wstring() : F(L"  ·  %.0f°", L.gpu.temp)));
        quick(T::cRam, L.memTotal ? F(L"RAM  %.0f%%", L.memPct()) : wstring(L"RAM  —"));
        if (L.bat.present) quick(batCol(L.bat), tr(L"Baterie") + (std::isnan(L.bat.pct) ? wstring(L"  —") : F(L"  %.0f%%", L.bat.pct)) + (L.bat.charging ? L"  ⚡" : L""));
        if (!selfWs) {  // prima desenare, inainte de primul tic
            PROCESS_MEMORY_COUNTERS_EX pm{sizeof pm};
            if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm, sizeof pm)) { selfMem = pm.PrivateUsage; selfWs = pm.WorkingSetSize; }
        }
        g.icon(T::I::info, 20, H - 46, 18, 22, 13, C(T::muted));
        g.text(selfWs ? F(L"v%s  ·  %s RAM", NM_VERSION_W, fmtBytes((double)selfWs).c_str()) : F(L"v%s", NM_VERSION_W), 44, H - 46, sw - 50, 22, T::fsSmall, 500, C(T::muted));
    }

    // butoanele ferestrei, in dreapta sus peste zona de continut
    float bw = 46, bx = W - bw;
    titleButton(bx, bw, T::I::close, [] { PostMessageW(g_main, WM_CLOSE, 0, 0); }, true); bx -= bw;
    titleButton(bx, bw, IsZoomed(g_main) ? T::I::restore : T::I::maximize, [] { ShowWindow(g_main, IsZoomed(g_main) ? SW_RESTORE : SW_MAXIMIZE); }); bx -= bw;
    titleButton(bx, bw, T::I::minimize, [] { ShowWindow(g_main, SW_MINIMIZE); }); bx -= bw + 6;
    titleButton(bx, bw, T::dark ? T::I::sun : T::I::moon, [] { g_set.theme = T::dark ? TH_LIGHT : TH_DARK; saveSettings(); applyTheme(); }); bx -= bw;
    // Despre: buton cu text, sus-dreapta, la 8 px de butonul de tema (ca in NimbusCHK)
    {
        wstring at = tr(L"Despre");
        bool on = tab == TB_SET && aboutOpen;
        float abw = g.textW(at, T::fsBody, 600) + 45, abx = bx + bw - 8 - abw, aby = (TOP - 30) / 2;
        bool hv = region(abx, aby, abw, 30, [] { tab = TB_SET; aboutOpen = true; diagOpen = gamesOpen = false; scrollY[TB_SET] = 0; });
        g.fill(abx, aby, abw, 30, C(hv ? T::hover : T::panel2), 9);
        g.stroke(abx + .5f, aby + .5f, abw - 1, 29, on ? C(T::accent) : hv ? C(T::muted, 0.7f) : C(T::border), 9, 1);
        uint32_t tc = on ? T::brandText : T::text;
        g.icon(T::I::info, abx + 12, aby, 15, 30, 15, C(tc));
        g.text(at, abx + 33, aby, abw - 45, 30, T::fsBody, 600, C(tc));
    }

    // antet de pagina: titlu mare (+ stare), sub el o fraza (ca in NimbusCHK)
    float x = sw + 28, cw = W - x - 28;
    float tw, hy = 26;
    // subpagina deschisa: titlul ei si "Inapoi" in dreapta antetului
    bool sub = (tab == TB_OVERVIEW && diagOpen) || (tab == TB_GPU && gamesOpen) || (tab == TB_SET && aboutOpen);
    wstring hb; wchar_t hbIc = 0; std::function<void()> hbFn; int hbSt = BT_ACCENT;
    if (sub) {
        hb = tr(L"Înapoi"); hbIc = 0xE72B; hbSt = BT_OUTLINE;
        hbFn = [] { diagOpen = gamesOpen = aboutOpen = false; };
    } else if (tab == TB_SYS) { hb = tr(L"Salvează raport"); hbIc = T::I::list; hbFn = [] { saveReport(); }; }
    else if (tab == TB_GPU) { hb = tr(L"Sesiuni de joc"); hbIc = T::I::gpu; hbFn = [] { gamesOpen = true; }; }
    float hbw = hb.empty() ? 0 : std::max(160.f, g.textW(hb, T::fsBody, 600) + 56);
    if (!hb.empty()) button(x + cw - hbw, 60, hbw, 34, hb, hbFn, hbSt, true, hbIc);
    float pw = cw - (hbw ? hbw + 20 : 0);  // latimea frazei de sub titlu
    wstring phrase;
    if (tab == TB_OVERVIEW && !sub) {
        wstring t = tr(L"Bine ai venit în");
        float t1 = g.textW(t, 28, 800, FT_DISPLAY) + 10;
        g.text(t, x, hy, t1 + 4, 40, 28, 800, C(T::text), 0, FT_DISPLAY);
        tw = t1 + g.wordmark(x + t1, hy + 3, 40, 28);  // inscriptia vectoriala, literele cat textul
        phrase = tr(L"Urmărește în timp real procesorul, placa video, memoria și discurile și te anunță când ceva nu e în regulă.");
    } else {
        wstring t = !sub ? wstring(tr(TABS[tab])) : diagOpen ? wstring(tr(L"Ce poți optimiza")) : gamesOpen ? wstring(tr(L"Sesiuni de joc")) : wstring(tr(L"Despre NimbusMON"));
        g.text(t, x, hy, pw, 40, 28, 800, C(T::text), 0, FT_DISPLAY);
        tw = g.textW(t, 28, 800, FT_DISPLAY);
        // fraza de sub titlu: pe fiecare pagina, la aceeasi pozitie (ca in NimbusCHK)
        static const wchar_t* PH[TB_COUNT] = {
            L"", L"Încărcarea procesorului pe nuclee, frecvența și ce ocupă memoria.",
            L"Viteza, temperatura și consumul plăcii video și ce o limitează.", L"Partițiile, sănătatea discurilor și activitatea lor.",
            L"Ping-ul, pachetele pierdute, Wi-Fi-ul și traficul conexiunii la internet.",
            L"Toate temperaturile, ventilatoarele și consumurile citite de aplicație.", L"Programele care rulează, cu procesor, placă video, rețea și memorie.",
            L"Componentele PC-ului, modulele RAM, restarturile și erorile.", L"Aspect, widget-uri pe desktop și comportamentul aplicației."};
        phrase = tr(PH[tab]);
        if (gamesOpen && tab == TB_GPU) phrase = tr(L"Media și maximul pe durata fiecărui joc. Se păstrează ultimele 20 de sesiuni.");
        if (diagOpen && tab == TB_OVERVIEW) phrase = tr(L"Verificările din ultimul minut, cu ce poți face pentru fiecare.");
        if (aboutOpen && tab == TB_SET) phrase = tr(L"Versiunea, autorul și licența.");
    }
    if (!phrase.empty()) g.text(phrase, x, 66, pw, 24, T::fsBody + 1.5f, 400, C(T::muted));
    (void)tw;

    // continut derulabil
    float top = CONTENT_TOP;
    clipT = top; clipB = H;
    rt->PushAxisAlignedClip(D2D1::RectF(sw + 1, top, W, H), D2D1_ANTIALIAS_MODE_ALIASED);
    // fiecare tab se incadreaza in inaltimea disponibila; derularea paginii ramane doar ca rezerva
    // pentru ecrane foarte mici (sub inaltimea minima a ferestrei)
    float y0 = top + 2 - scrollY[tab], end = y0, ah = std::max(400.f, H - top - 20);
    for (auto& l : lists) l.on = false;
    switch (tab) {
        case TB_OVERVIEW: end = diagOpen ? drawDiag(x, y0, cw, ah) : drawOverview(x, y0, cw, ah); break;
        case TB_CPU: end = drawCpu(x, y0, cw, ah); break;
        case TB_GPU: end = gamesOpen ? drawGames(x, y0, cw, ah) : drawGpu(x, y0, cw, ah); break;
        case TB_STOR: end = drawStorage(x, y0, cw, ah); break;
        case TB_NET: end = drawNet(x, y0, cw, ah); break;
        case TB_SENS: end = drawSensors(x, y0, cw, ah); break;
        case TB_PROC: end = drawProcs(x, y0, cw, ah); break;
        case TB_SYS: end = drawSystem(x, y0, cw, ah); break;
        case TB_SET: end = drawSettings(x, y0, cw, ah); break;
    }
    float contentH = end - y0 + 18;
    maxScroll = std::max(0.f, contentH - (H - top));
    if (maxScroll > 0) {  // bara de derulare
        float vh = H - top, th = std::max(40.f, vh * vh / contentH), tp = top + (vh - th) * (scrollY[tab] / maxScroll);
        g.fill(W - 8, tp, 4, th, C(T::muted, 0.35f), 2);
    }
    rt->PopAxisAlignedClip();
    if (tipShown && !tipSuppressed && tipZone >= 0 && tipZone < (int)tipZones.size()) {
        // eticheta: panel2, chenar border, colturi 8, padding 8 x 10, max 360, la 8 px sub element (deasupra / spre stanga daca nu incape)
        auto& z = tipZones[tipZone];
        float tw = std::min(360.f, g.textW(z.t, T::fsSmall, 400) + 22);
        int lines = g.textLines(z.t, tw - 20, T::fsSmall, 400);
        float th = lines * 17.f + 16, tx = z.r.left, ty = z.r.bottom + 8;
        if (tx + tw > W - 8) tx = W - 8 - tw;
        if (ty + th > H - 8) ty = z.r.top - 8 - th;
        g.fill(tx + 1, ty + 3, tw, th, C(0x000000, T::dark ? 0.35f : 0.12f), 9);
        g.fill(tx, ty, tw, th, C(T::panel2), 8);
        g.stroke(tx + .5f, ty + .5f, tw - 1, th - 1, C(T::border), 8, 1);
        g.text(z.t, tx + 10, ty + 8, tw - 20, th - 16, T::fsSmall, 400, C(T::text), TX_WRAP | TX_TOP);
    }
    if (chartTip.on) {  // cardul de sub mouse de pe grafic: ora, valorile seriilor, apoi vinovatii
        auto& ct = chartTip;
        float tw = g.textW(ct.head, T::fsSmall, 700);
        for (size_t i = 0; i < ct.rows.size(); i++) tw = std::max(tw, g.textW(ct.rows[i].first, T::fsSmall, i < ct.nVals ? 600 : 400) + (i < ct.nVals ? 16 : 0));
        tw = std::min(tw + 24, 460.f);
        float th = 12 + 20 + ct.rows.size() * 19.f + (ct.rows.size() > ct.nVals ? 8 : 0) + 8;
        float tx = ct.x + 14, ty = ct.y + 14;
        if (tx + tw > W - 8) tx = ct.x - 14 - tw;
        if (ty + th > H - 8) ty = H - 8 - th;
        g.fill(tx + 1, ty + 3, tw, th, C(0x000000, T::dark ? 0.35f : 0.12f), 9);
        g.fill(tx, ty, tw, th, C(T::panel2), 8);
        g.stroke(tx + .5f, ty + .5f, tw - 1, th - 1, C(T::border), 8, 1);
        float yy = ty + 10;
        g.text(ct.head, tx + 12, yy, tw - 24, 20, T::fsSmall, 700, C(T::text));
        yy += 22;
        for (size_t i = 0; i < ct.rows.size(); i++) {
            auto& [s, c] = ct.rows[i];
            if (i < ct.nVals) {
                g.circle(tx + 16, yy + 9.5f, 4, C(c));
                g.text(s, tx + 28, yy, tw - 40, 19, T::fsSmall, 600, C(T::text));
            } else if (c == 0) {  // titlul vinovatilor, cu o linie deasupra
                yy += 8;
                g.line(tx + 12, yy - 4, tx + tw - 12, yy - 4, C(T::grid), 1);
                g.text(s, tx + 12, yy, tw - 24, 19, T::fsTiny, 600, C(T::muted));
            } else g.text(s, tx + 12, yy, tw - 24, 19, T::fsSmall, 400, C(T::text));
            yy += 19;
        }
    }
    if (!titleTip.empty()) {  // eticheta butonului din bara ferestrei, sub el, aliniata la dreapta
        float tw = g.textW(titleTip, T::fsSmall, 600) + 20, tx = std::min(titleTipX, W - 8.f) - tw;
        g.fill(tx, TOP + 4, tw, 26, C(T::panel2), 7);
        g.stroke(tx + .5f, TOP + 4.5f, tw - 1, 25, C(T::border), 7, 1);
        g.text(titleTip, tx, TOP + 4, tw, 26, T::fsSmall, 600, C(T::text), AL_C);
        titleTip.clear();
    }
    if (rt->EndDraw() == D2DERR_RECREATE_TARGET) releaseRt();
    if (scrollY[tab] > maxScroll) { scrollY[tab] = maxScroll; InvalidateRect(g_main, nullptr, FALSE); }
    g_sens.wantProcs = (tab == TB_OVERVIEW || tab == TB_PROC || tab == TB_CPU); g_sens.wantGpuProcs = (tab == TB_PROC); g_sens.wantNetUi = ((tab == TB_OVERVIEW && topNet) || tab == TB_NET);
    g_sens.wantDetail = (tab == TB_GPU);
}

int hitAt(float x, float y) {
    for (int i = (int)hits.size() - 1; i >= 0; i--) {
        auto& r = hits[i].r;
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return i;
    }
    return -1;
}

void releaseRt() {
    if (rt) { g.unbind(); rt->Release(); rt = nullptr; }
}

void applyDwm() {
    BOOL dark = T::dark;
    DwmSetWindowAttribute(g_main, 20, &dark, sizeof dark);         // DWMWA_USE_IMMERSIVE_DARK_MODE
    int corner = 2;                                                // DWMWCP_ROUND
    DwmSetWindowAttribute(g_main, 33, &corner, sizeof corner);
    COLORREF bc = RGB((T::border >> 16) & 255, (T::border >> 8) & 255, T::border & 255);
    DwmSetWindowAttribute(g_main, 34, &bc, sizeof bc);             // DWMWA_BORDER_COLOR
    MARGINS m = {0, 0, 1, 0};  // pastreaza umbra ferestrei
    DwmExtendFrameIntoClientArea(g_main, &m);
}

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
        case WM_NCCALCSIZE:
            if (wp) {  // fara rama: zona client = toata fereastra (la maximizare scadem marginea ascunsa)
                if (IsZoomed(h)) {
                    UINT d = GetDpiForWindow(h);
                    int f = GetSystemMetricsForDpi(SM_CXFRAME, d) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, d);
                    auto* p = (NCCALCSIZE_PARAMS*)lp;
                    p->rgrc[0].left += f; p->rgrc[0].top += f; p->rgrc[0].right -= f; p->rgrc[0].bottom -= f;
                }
                return 0;
            }
            break;
        case WM_NCACTIVATE: return DefWindowProcW(h, m, wp, -1);
        case WM_NCHITTEST: {
            POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(h, &pt);
            RECT rc; GetClientRect(h, &rc);
            int b = MulDiv(6, (int)dpi, 96);
            if (!IsZoomed(h)) {
                bool l = pt.x < b, r = pt.x >= rc.right - b, t = pt.y < b, bo = pt.y >= rc.bottom - b;
                if (t && l) return HTTOPLEFT; if (t && r) return HTTOPRIGHT; if (bo && l) return HTBOTTOMLEFT; if (bo && r) return HTBOTTOMRIGHT;
                if (l) return HTLEFT; if (r) return HTRIGHT; if (t) return HTTOP; if (bo) return HTBOTTOM;
            }
            float x = pt.x * 96.f / dpi, y = pt.y * 96.f / dpi;
            if (y < TOP && hitAt(x, y) < 0) return HTCAPTION;
            return HTCLIENT;
        }
        case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); paint(); EndPaint(h, &ps); return 0; }
        case WM_ERASEBKGND: return 1;
        case WM_SIZE:
            if (rt) rt->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_DPICHANGED: {
            dpi = HIWORD(wp);
            if (rt) rt->SetDpi(dpi, dpi);
            RECT* r = (RECT*)lp;
            SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* mi = (MINMAXINFO*)lp;
            mi->ptMinTrackSize = {LONG(1120 * dpi / 96), LONG(760 * dpi / 96)};
            return 0;
        }
        case WM_LBUTTONDOWN: {
            float x = GET_X_LPARAM(lp) * 96.f / dpi, y = GET_Y_LPARAM(lp) * 96.f / dpi;
            if (tipShown && !tipSuppressed) { tipSuppressed = true; InvalidateRect(h, nullptr, FALSE); }
            KillTimer(h, TIP_TIMER);
            for (auto& s : sliders)
                if (x >= s.r.left - 10 && x < s.r.right + 10 && y >= s.r.top && y < s.r.bottom) {
                    drag = s; dragOn = true; dragTick = 0;
                    SetCapture(h);
                    sliderSet(x);
                    return 0;
                }
            break;
        }
        case WM_CAPTURECHANGED:
            if (dragOn) { dragOn = false; saveSettings(); widgetsUpdate(); InvalidateRect(h, nullptr, FALSE); }
            return 0;
        case WM_MOUSEMOVE: {
            mx = GET_X_LPARAM(lp) * 96.f / dpi; my = GET_Y_LPARAM(lp) * 96.f / dpi;
            if (dragOn) { sliderSet(mx); return 0; }
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            int hh = hitAt(mx, my);
            if (hh != hoverHit) { hoverHit = hh; InvalidateRect(h, nullptr, FALSE); }
            bool oc = inChartZone(mx, my);
            if (oc || overChart) { overChart = oc; InvalidateRect(h, nullptr, FALSE); }
            int tz = tipAt(mx, my);
            if (tz != tipZone) {
                bool was = tipShown && !tipSuppressed;
                tipZone = tz; tipShown = false; tipSuppressed = false;
                if (tz >= 0) SetTimer(h, TIP_TIMER, 400, nullptr); else KillTimer(h, TIP_TIMER);
                if (was) InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_TIMER:
            if (wp == TIP_TIMER) {
                KillTimer(h, TIP_TIMER);
                if (tipZone >= 0) { tipShown = true; InvalidateRect(h, nullptr, FALSE); }
                return 0;
            }
            break;
        case WM_MOUSELEAVE:
            mx = my = -1; hoverHit = -1; tipZone = -1; tipShown = false; overChart = false; KillTimer(h, TIP_TIMER);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursor(nullptr, hoverHit >= 0 ? IDC_HAND : IDC_ARROW)); return TRUE; }
            break;
        case WM_LBUTTONUP: {
            if (dragOn) { ReleaseCapture(); return 0; }  // WM_CAPTURECHANGED salveaza si aplica
            float x = GET_X_LPARAM(lp) * 96.f / dpi, y = GET_Y_LPARAM(lp) * 96.f / dpi;
            int i = hitAt(x, y);
            if (i >= 0) {
                auto fn = hits[i].fn;
                fn();
                g_sens.wantProcs = (tab == TB_OVERVIEW || tab == TB_PROC || tab == TB_CPU); g_sens.wantGpuProcs = (tab == TB_PROC); g_sens.wantNetUi = ((tab == TB_OVERVIEW && topNet) || tab == TB_NET);
                g_sens.wantDetail = (tab == TB_GPU);
                if (g_main) InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(h, &p);
            float d = -GET_WHEEL_DELTA_WPARAM(wp) / 120.f * 90.f;
            {   // rotita pe un glisor: ±5%
                float sx = p.x * 96.f / dpi, sy = p.y * 96.f / dpi;
                for (auto& s : sliders)
                    if (sx >= s.r.left - 10 && sx < s.r.right + 10 && sy >= s.r.top && sy < s.r.bottom) {
                        *s.v = std::clamp(*s.v + (d < 0 ? 5 : -5), s.lo, s.hi);
                        saveSettings(); widgetsUpdate();
                        InvalidateRect(h, nullptr, FALSE);
                        return 0;
                    }
            }
            // lista de sub cursor se deruleaza; pagina doar daca nu incape (ecran foarte mic)
            if (!listWheel(p.x * 96.f / dpi, p.y * 96.f / dpi, d)) scrollY[tab] = std::clamp(scrollY[tab] + d, 0.f, maxScroll);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_PRIOR || wp == VK_NEXT || wp == VK_HOME) {
                int li = tab == TB_PROC ? LS_PROC : tab == TB_SENS ? LS_SENS : -1;
                float step = wp == VK_HOME ? -1e9f : (wp == VK_NEXT ? 1 : -1) * (H - 240);
                if (li >= 0 && lists[li].max > 0) lists[li].y = std::clamp(lists[li].y + step, 0.f, lists[li].max);
                else scrollY[tab] = std::clamp(scrollY[tab] + step, 0.f, maxScroll);
                InvalidateRect(h, nullptr, FALSE);
            }
            else if (wp == VK_ESCAPE && tab == TB_PROC) { procFilter.clear(); InvalidateRect(h, nullptr, FALSE); }
            return 0;
        case WM_CHAR:
            if (tab == TB_PROC) {
                if (wp == 8) { if (!procFilter.empty()) procFilter.pop_back(); }
                else if (wp >= 32 && procFilter.size() < 40) procFilter += (wchar_t)wp;
                lists[LS_PROC].y = 0;
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        case WM_APP_LOG: InvalidateRect(h, nullptr, FALSE); return 0;
        case WM_CLOSE:
            ShowWindow(h, SW_HIDE);
            releaseRt();
            g_sens.wantProcs = false; g_sens.wantGpuProcs = false; g_sens.wantNetUi = false;
            g_sens.wantDetail = false;  // opreste procesul NVML
            saveSettings();             // memoreaza limita de consum GPU
            trimSelf();  // paginile ramase de la desenarea ferestrei
            return 0;
        case WM_DESTROY: releaseRt(); g_main = nullptr; return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
}  // namespace

// pentru raport (report.cpp): aceleasi texte ca in aplicatie
wstring reportEvText(const SysEvent& e) { return evText(e); }
bool reportEvBad(const SysEvent& e) { return evBad(e); }
wstring reportGameName(const GameSession& s) { return gameName(s); }

bool mainVisible() { return g_main && IsWindowVisible(g_main) && !IsIconic(g_main); }

void mainThemeChanged() {
    if (!g_main) return;
    applyDwm();
    InvalidateRect(g_main, nullptr, FALSE);
}

void mainCreate() {
    if (g_main) return;
    WNDCLASSEXW wc{sizeof wc};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = proc; wc.hInstance = g_inst; wc.lpszClassName = L"NimbusMONMain";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = appIconHandle();
    wc.hIconSm = (HICON)SendMessageW(g_host, WM_GETICON, ICON_SMALL, 0);
    RegisterClassExW(&wc);
    POINT pt; GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof mi}; GetMonitorInfoW(mon, &mi);
    UINT dx = 96, dy = 96;
    typedef HRESULT(WINAPI * GetDpiForMonitorFn)(HMONITOR, int, UINT*, UINT*);
    if (HMODULE sh = LoadLibraryExW(L"shcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))
        if (auto f = (GetDpiForMonitorFn)GetProcAddress(sh, "GetDpiForMonitor")) f(mon, 0, &dx, &dy);
    dpi = (float)dx;
    RECT wa = mi.rcWork;
    int ww = std::min<int>(int(1440 * dpi / 96), wa.right - wa.left - 40), wh = std::min<int>(int(920 * dpi / 96), wa.bottom - wa.top - 40);
    g_main = CreateWindowExW(0, wc.lpszClassName, APP_NAME, WS_OVERLAPPEDWINDOW,
                             wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh,
                             nullptr, nullptr, g_inst, nullptr);
    applyDwm();
    SetWindowPos(g_main, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void mainOnTick() {
    // consum propriu
    FILETIME c, e, k, u;
    GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
    uint64_t cpu = (((uint64_t)k.dwHighDateTime << 32) | k.dwLowDateTime) + (((uint64_t)u.dwHighDateTime << 32) | u.dwLowDateTime);
    uint64_t now = GetTickCount64();
    static int ncpu = [] { SYSTEM_INFO si; GetSystemInfo(&si); return (int)si.dwNumberOfProcessors; }();
    if (selfPrevTick && now > selfPrevTick) selfCpu = float((cpu - selfPrevCpu) / ((now - selfPrevTick) * 10000.0) / ncpu * 100);
    selfPrevCpu = cpu; selfPrevTick = now;
    PROCESS_MEMORY_COUNTERS_EX pm{sizeof pm};
    if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm, sizeof pm)) { selfMem = pm.PrivateUsage; selfWs = pm.WorkingSetSize; }
    if (mainVisible()) InvalidateRect(g_main, nullptr, FALSE);
}

void showMain(int t) {
    mainCreate();
    if (t >= 0 && t < TB_COUNT) tab = t;
    ShowWindow(g_main, IsIconic(g_main) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(g_main);
    InvalidateRect(g_main, nullptr, FALSE);
    g_sens.wantProcs = (tab == TB_OVERVIEW || tab == TB_PROC || tab == TB_CPU); g_sens.wantGpuProcs = (tab == TB_PROC); g_sens.wantNetUi = ((tab == TB_OVERVIEW && topNet) || tab == TB_NET);
    g_sens.wantDetail = (tab == TB_GPU);
}
