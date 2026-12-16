// Widget-uri pe desktop: ferestre "layered" cu transparenta per-pixel, desenate cu un singur
// render target software partajat. Nu depind de fereastra principala.
//   - panou vertical (W_COMPACT)
//   - banda orizontala (W_BAR): stil "carduri" sau "compact"
//   - widget-uri separate (W_CPU..W_STOR)
#include "app.h"
#include "gfx.h"
#include "lang.h"
#include "sensors.h"
#include <windowsx.h>

namespace {
struct Btn { D2D1_RECT_F r; int id; };
struct Widget { HWND h = nullptr; float w = 0, hgt = 0; std::vector<Btn> btns; };
Widget wd[W_COUNT];
ID2D1DCRenderTarget* dcrt = nullptr;
Gfx g;
HDC memDC = nullptr;
HBITMAP dib = nullptr; void* bits = nullptr; int dibW = 0, dibH = 0;
const float PAD = 14;
const wchar_t* CLS = L"NimbusMONWidget";
Widget* cur = nullptr;  // widget-ul desenat acum (pentru butoane)

enum { ID_OPEN = 1, ID_SETTINGS, ID_COMPACT, ID_BARCARD, ID_BARMINI, ID_SEPARATE, ID_HIDE, ID_TOP, ID_LOCK, ID_EXIT, ID_OP100 = 100 };
enum { BTN_SETTINGS = 1, BTN_PIN };

int nParts() { return (int)std::min<size_t>(g_sens.parts.size(), 6); }
float sizeH(int k) {
    Sensors::Shared s(g_sens);
    switch (k) {
        case W_COMPACT: return 462 + 26.f * std::max(1, nParts()) + 12 + 8 + 52 + PAD;
        case W_STOR: return 48 + 34.f * std::max(1, nParts());
        case W_BAR: return g_set.widgetMode == WM_BAR_MINI ? 60.f : 96.f;
        default: return 132;
    }
}
float sizeW(int k) {
    if (k == W_COMPACT) return 336;
    if (k == W_BAR) return g_set.widgetMode == WM_BAR_MINI ? 6 * 112 + 5 * 6 + 16.f : 5 * 160 + 4 * 8 + 20.f;
    return 236;
}

UINT dpiOf(HWND h) { return GetDpiForWindow(h); }

// ------------------------------------------------------------------ elemente
// transparenta fundalului (setarea "Opacitate fundal"); textul si graficele raman opace
float bgA() { return g_set.bgOpacity / 100.f; }
void background(float w, float h, float r) {
    float a = bgA();
    g.fill(0, 0, w, h, C(T::dark ? 0x081326 : 0xF7F9FC, a), r);
    g.stroke(0, 0, w, h, C(T::dark ? 0x2A3B66 : 0xD5DEEF, 0.35f + 0.55f * a), r, 1);
}
void tile(float x, float y, float w, float h, float r = 10) {
    float a = bgA();
    // placile raman ceva mai opace decat fundalul, ca valorile sa fie lizibile pe orice imagine de desktop
    g.fill(x, y, w, h, C(T::dark ? 0x152038 : 0xFFFFFF, std::min(1.f, 0.25f + a * 0.8f)), r);
    g.stroke(x, y, w, h, C(T::dark ? 0x26355E : 0xDCE4F2, 0.3f + 0.6f * a), r, 1);
}
void iconBtn(float x, float y, wchar_t ic, int id, bool on = false) {
    if (on) g.fill(x, y, 26, 26, C(T::accent, 0.25f), 7);
    g.icon(ic, x, y, 26, 26, 13, C(on ? T::accent : T::muted));
    if (cur) cur->btns.push_back({D2D1::RectF(x, y, x + 26, y + 26), id});
}
void miniChart(float x, float y, float w, float h, int id1, uint32_t c1, int id2 = -1, uint32_t c2 = 0, float ymax = 100, int span = 120) {
    const Ring* rs[2] = {&g_sens.hist[id1], id2 >= 0 ? &g_sens.hist[id2] : nullptr};
    uint32_t cs[2] = {c1, c2};
    g.chart(x, y, w, h, rs, cs, id2 >= 0 ? 2 : 1, ymax, true, span, false);
}
wstring statusText(uint32_t& col) {
    std::vector<wstring> crit, warn;
    g_sens.issues(crit, warn);
    col = !crit.empty() ? T::bad : !warn.empty() ? T::warn : T::ok;
    return !crit.empty() ? crit[0] : !warn.empty() ? warn[0] : tr(L"Totul în parametri");
}
wstring gpuPower(const GpuInfo& gp, bool withLimit) {
    if (!std::isnan(gp.powerW)) return (gp.powerEst ? L"~" : L"") + (withLimit && !std::isnan(gp.powerLimitW) ? F(L"%.0f / %.0f W", gp.powerW, gp.powerLimitW) : F(L"%.0f W", gp.powerW));
    if (!std::isnan(gp.powerPct)) return F(L"%.0f%% TGP", gp.powerPct);
    return L"—";
}
const Partition* sysPart() {
    for (auto& p : g_sens.parts) if (p.root.size() >= 2 && (p.root[0] == L'C' || p.root[0] == L'c')) return &p;
    return g_sens.parts.empty() ? nullptr : &g_sens.parts[0];
}

// ------------------------------------------------------------------ panou vertical
void drawPanel(float w, float h) {
    auto& L = g_sens.live; auto& gp = L.gpu;
    background(w, h, 18);
    // antet
    g.logo(PAD + 2, 16, 20, T::dark ? 0xFFFFFF : T::text);
    float sx = PAD + 32 + g.wordmark(PAD + 32, 10, 30, 15.5f) + 10;
    uint32_t sc; wstring st = statusText(sc);
    g.circle(sx + 3, 26, 3.5f, C(sc));
    g.text(st, sx + 11, 10, w - 70 - sx - 11, 30, T::fsTiny, 600, C(sc));
    iconBtn(w - 66, 12, T::I::gear, BTN_SETTINGS);
    iconBtn(w - 38, 12, g_set.topmost ? T::I::pinned : T::I::pin, BTN_PIN, g_set.topmost);

    float iw = w - 2 * PAD;
    // inele
    struct Rg { float v; uint32_t c; wchar_t ic; const wchar_t* t; } rg[3] = {
        {L.cpu, T::cCpu, T::I::chip, L"CPU"}, {gp.util, T::cGpu, T::I::gpu, L"GPU"}, {L.memPct(), T::cRam, T::I::ram, L"RAM"}};
    for (int i = 0; i < 3; i++) {
        float cx = PAD + iw * (2 * i + 1) / 6, cy = 102, r = 38;
        g.ring(cx, cy, r, 7, rg[i].v / 100, C(rg[i].c), C(T::track));
        g.icon(rg[i].ic, cx - 12, cy - 30, 24, 18, 12, C(T::muted));
        g.text(std::isnan(rg[i].v) ? L"—" : F(L"%.0f%%", rg[i].v), cx - r, cy - 13, 2 * r, 26, 19, 700, C(T::text), AL_C, FT_DISPLAY);
        g.text(rg[i].t, cx - r, cy + 11, 2 * r, 16, T::fsTiny, 600, C(rg[i].c), AL_C);
    }
    // grila de valori
    float cw = (iw - 8) / 2, y = 152;
    struct Tl { wchar_t ic; uint32_t icc; const wchar_t* t; wstring v; uint32_t vc; } tl[6] = {
        {T::I::thermo, T::cCpu, L"CPU", L.tempSrc ? F(L"%.0f °C", L.cpuTemp) : wstring(L"—"), levelRgb(L.tempSrc == 2 ? L.cpuTemp : NAN, 80, 90, T::text)},
        {T::I::gpu, T::cGpu, L"GPU", fmtVal(gp.temp, VF_DEG), levelRgb(gp.temp, 80, 87, T::text)},
        {0, T::cFan, tr(L"Vent. GPU"), !std::isnan(gp.fanRpm) ? F(L"%.0f RPM", gp.fanRpm) : !std::isnan(gp.fan) ? F(L"%.0f%%", gp.fan) : wstring(L"—"), T::text},
        {T::I::bolt, T::cPower, tr(L"Consum GPU"), gpuPower(gp, true), T::text},
        {T::I::chip, T::cRam, L"VRAM", gp.ok ? F(L"%.1f / %.0f GB", gp.memUsedMB / 1024, gp.memTotalMB / 1024) : wstring(L"—"), T::cVram},
        {T::I::pulse, T::muted, tr(L"CPU Freq."), F(L"%.2f GHz", L.freq / 1000), T::text}};
    for (int i = 0; i < 6; i++) {
        float tx = PAD + (i % 2) * (cw + 8), ty = y + (i / 2) * 54;
        tile(tx, ty, cw, 46);
        if (tl[i].ic) g.icon(tl[i].ic, tx + 6, ty, 28, 46, 17, C(tl[i].icc));
        else g.fanIcon(tx + 20, ty + 23, 10, C(tl[i].icc));
        g.text(tl[i].t, tx + 38, ty + 5, cw - 42, 16, T::fsTiny, 500, C(T::muted));
        g.text(tl[i].v, tx + 38, ty + 19, cw - 42, 22, 15, 700, C(tl[i].vc), 0, FT_DISPLAY);
    }
    y += 3 * 54;
    // retea + disc
    struct Io { wchar_t ic; const wchar_t* t; float dn, up; } io[2] = {{T::I::net, tr(L"Rețea"), L.netRx, L.netTx}, {T::I::disk, tr(L"Disc"), L.diskR, L.diskW}};
    for (int i = 0; i < 2; i++) {
        float tx = PAD + i * (cw + 8);
        tile(tx, y, cw, 62);
        g.icon(io[i].ic, tx + 6, y + 4, 28, 26, 16, C(T::cCpu));
        g.text(io[i].t, tx + 38, y + 5, cw - 42, 16, T::fsTiny, 500, C(T::muted));
        g.text(L"↓ " + fmtRate(io[i].dn), tx + 38, y + 21, cw - 42, 19, 13.5f, 700, C(T::cDown), 0, FT_DISPLAY);
        g.text(L"↑ " + fmtRate(io[i].up), tx + 38, y + 39, cw - 42, 19, 13.5f, 700, C(T::cUp), 0, FT_DISPLAY);
    }
    y += 62 + 8;
    // grafic
    tile(PAD, y, iw, 72);
    for (int i = 1; i < 6; i++) g.line(PAD + iw * i / 6, y + 6, PAD + iw * i / 6, y + 66, C(T::grid, 0.6f), 1);
    miniChart(PAD + 6, y + 8, iw - 12, 58, H_GPU, T::cGpu, H_CPU, T::cCpu, 100, 150);
    y += 72 + 8;
    // partitii
    int np = std::max(1, nParts());
    tile(PAD, y, iw, np * 26.f + 12);
    for (int i = 0; i < nParts(); i++) {
        auto& p = g_sens.parts[i];
        float py = y + 6 + i * 26.f, pct = p.total ? 100.f * (p.total - p.free) / p.total : 0;
        g.icon(T::I::disk, PAD + 6, py, 20, 26, 12, C(T::muted));
        g.text(p.root.substr(0, 2), PAD + 28, py, 26, 26, T::fsSmall, 700, C(T::text));
        g.bar(PAD + 56, py + 10, iw * 0.33f, 6, pct / 100, C(levelRgb(pct, 85, 95, T::ok)), C(T::track));
        double used = double(p.total - p.free);
        wstring v = p.total >= (1ull << 40) ? F(L"%.1f / %.1f TB (%.0f%%)", used / 1099511627776.0, p.total / 1099511627776.0, pct)
                                            : F(L"%.1f / %.1f GB (%.0f%%)", used / 1073741824.0, p.total / 1073741824.0, pct);
        g.text(v, PAD + 60 + iw * 0.33f, py, iw - 66 - iw * 0.33f, 26, T::fsTiny, 500, C(T::text), AL_R);
    }
    y += np * 26.f + 12 + 8;
    // pornit de
    tile(PAD, y, iw, 52);
    g.icon(T::I::clock, PAD + 8, y, 30, 52, 18, C(T::text));
    g.text(tr(L"Pornit de"), PAD + 46, y + 7, 120, 16, T::fsTiny, 500, C(T::muted));
    g.text(fmtDur(L.uptimeSec), PAD + 46, y + 22, 180, 24, 17, 700, C(T::text), 0, FT_DISPLAY);
    float ex = PAD + iw, ey = y + 52;
    g.line(ex - 64, ey - 4, ex - 8, y + 6, C(T::brand, 0.25f), 9);
    g.line(ex - 64, ey - 4, ex - 8, y + 6, C(T::brand), 2.5f);
}

// ------------------------------------------------------------------ banda orizontala
void drawBarCards(float w, float h) {
    auto& L = g_sens.live; auto& gp = L.gpu;
    background(w, h, 16);
    const Partition* sp = sysPart();
    float spct = sp && sp->total ? 100.f * (sp->total - sp->free) / sp->total : NAN;
    struct Cd { wchar_t ic; uint32_t c; wstring t, v, sub; int hist; float ymax; } cd[5] = {
        {T::I::chip, T::cCpu, L"CPU", F(L"%.0f%%", L.cpu), L"", H_CPU, 100},
        {T::I::gpu, T::cWrite, L"GPU", fmtVal(gp.temp, VF_DEG), L"", H_GPUT, 100},
        {T::I::ram, T::cRam, L"RAM", F(L"%.0f%%", L.memPct()), gbPair0(double(L.memTotal - L.memAvail), (double)L.memTotal), -1, 0},
        {T::I::disk, T::ok, sp ? tr(L"Disc (") + sp->root.substr(0, 2) + L")" : wstring(tr(L"Disc")), std::isnan(spct) ? wstring(L"—") : F(L"%.0f%%", spct),
         sp ? gbPair0(double(sp->total - sp->free), (double)sp->total) : wstring(), -1, 0},
        {T::I::wifi, T::cUp, tr(L"Rețea"), fmtRate(L.netRx) + L" ↓", fmtRate(L.netTx) + L" ↑", -1, 0}};
    float cw = (w - 20 - 4 * 8) / 5;
    for (int i = 0; i < 5; i++) {
        float x = 10 + i * (cw + 8), y = 10, ch = h - 20;
        tile(x, y, cw, ch, 12);
        g.fill(x + 10, y + 12, 38, 38, C(cd[i].c, T::dark ? 0.18f : 0.12f), 10);
        g.icon(cd[i].ic, x + 10, y + 12, 38, 38, 18, C(cd[i].c));
        g.text(cd[i].t, x + 56, y + 8, cw - 62, 18, T::fsSmall, 600, C(T::text));
        g.text(cd[i].v, x + 56, y + 24, cw - 62, 28, i == 4 ? 15.f : 20.f, 700, C(T::text), 0, FT_DISPLAY);
        if (cd[i].hist >= 0) miniChart(x + 56, y + 52, cw - 64, ch - 58, cd[i].hist, cd[i].c, -1, 0, cd[i].ymax, 60);
        else g.text(cd[i].sub, x + 56, y + 52, cw - 62, 18, T::fsTiny, 500, C(T::muted));
    }
}
void drawBarMini(float w, float h) {
    auto& L = g_sens.live; auto& gp = L.gpu;
    background(w, h, 14);
    const Partition* sp = sysPart();
    float spct = sp && sp->total ? 100.f * (sp->total - sp->free) / sp->total : NAN;
    struct Mi { wchar_t ic; uint32_t c; wstring t, v; } mi[6] = {
        {T::I::chip, T::cCpu, L"CPU", F(L"%.0f%%", L.cpu)},
        {T::I::ram, T::cRam, L"RAM", F(L"%.0f%%", L.memPct())},
        {T::I::gpu, T::cWrite, L"GPU", fmtVal(gp.temp, VF_DEG)},
        {T::I::bolt, T::cPower, L"", gpuPower(gp, false)},
        {T::I::disk, T::muted, sp ? sp->root.substr(0, 2) : wstring(L"C:"), std::isnan(spct) ? wstring(L"—") : F(L"%.0f%%", spct)},
        {T::I::wifi, T::cUp, L"", fmtRate(L.netRx + L.netTx)}};
    float cw = (w - 16 - 5 * 6) / 6;
    for (int i = 0; i < 6; i++) {
        float x = 8 + i * (cw + 6), y = 8, ch = h - 16;
        tile(x, y, cw, ch, 10);
        g.icon(mi[i].ic, x + 6, y, 28, ch, 16, C(mi[i].c));
        if (mi[i].t.empty()) g.text(mi[i].v, x + 36, y, cw - 40, ch, 14, 700, C(T::text), 0, FT_DISPLAY);
        else {
            g.text(mi[i].t, x + 36, y + 3, cw - 40, 16, T::fsTiny, 600, C(T::muted));
            g.text(mi[i].v, x + 36, y + 17, cw - 40, 22, 15, 700, C(T::text), 0, FT_DISPLAY);
        }
    }
}

// ------------------------------------------------------------------ widget-uri separate
void sepHeader(float w, wchar_t ic, const wchar_t* title, uint32_t col) {
    g.fill(PAD, 12, 28, 28, C(col, T::dark ? 0.18f : 0.12f), 8);
    g.icon(ic, PAD, 12, 28, 28, 14, C(col));
    g.text(title, PAD + 36, 12, w - 2 * PAD - 36, 28, T::fsSmall, 700, C(T::text));
}
void drawSeparate(int k, float w, float h) {
    auto& L = g_sens.live; auto& gp = L.gpu;
    background(w, h, 16);
    float iw = w - 2 * PAD;
    auto bigVal = [&](const wstring& v, uint32_t c) { g.text(v, PAD, 44, 110, 32, 24, 700, C(c), 0, FT_DISPLAY); };
    auto right = [&](const wstring& a, uint32_t ca, const wstring& b) {
        g.text(a, PAD + 100, 44, iw - 100, 18, T::fsSmall, 700, C(ca), AL_R);
        g.text(b, PAD + 60, 62, iw - 60, 16, T::fsTiny, 500, C(T::muted), AL_R);
    };
    switch (k) {
        case W_CPU:
            sepHeader(w, T::I::chip, tr(L"Procesor"), T::cCpu);
            bigVal(F(L"%.0f%%", L.cpu), T::cCpu);
            right(L.tempSrc ? F(L"%.0f °C", L.cpuTemp) : wstring(L"— °C"), levelRgb(L.tempSrc == 2 ? L.cpuTemp : NAN, 80, 90, T::text), F(L"%.2f GHz", L.freq / 1000));
            miniChart(PAD, 84, iw, h - 84 - 10, H_CPU, T::cCpu, -1, 0, 100, 120);
            break;
        case W_GPU:
            sepHeader(w, T::I::gpu, tr(L"Placă video"), T::cGpu);
            bigVal(fmtVal(gp.util, VF_PCT), T::cGpu);
            right(fmtVal(gp.temp, VF_DEG), levelRgb(gp.temp, 80, 87, T::text),
                  gp.ok ? gpuPower(gp, false) + F(L" · VRAM %.0f%%", 100 * gp.memUsedMB / gp.memTotalMB) : wstring(L"—"));
            miniChart(PAD, 84, iw, h - 84 - 10, H_GPU, T::cGpu, H_VRAM, T::cVram);
            break;
        case W_RAM:
            sepHeader(w, T::I::ram, tr(L"Memorie RAM"), T::cRam);
            bigVal(F(L"%.0f%%", L.memPct()), T::cRam);
            right(gbPair0(double(L.memTotal - L.memAvail), (double)L.memTotal), T::text, tr(L"liber ") + fmtBytes((double)L.memAvail));
            miniChart(PAD, 84, iw, h - 84 - 10, H_RAM, T::cRam);
            break;
        case W_DISK:
            sepHeader(w, T::I::disk, tr(L"Activitate disc"), T::cRead);
            g.text(L"↓ " + fmtRate(L.diskR), PAD, 46, iw / 2, 22, T::fsBody, 700, C(T::cDown), 0, FT_DISPLAY);
            g.text(L"↑ " + fmtRate(L.diskW), PAD + iw / 2, 46, iw / 2, 22, T::fsBody, 700, C(T::cUp), AL_R, FT_DISPLAY);
            miniChart(PAD, 76, iw, h - 76 - 10, H_DR, T::cDown, H_DW, T::cUp, 0);
            break;
        case W_NET:
            sepHeader(w, T::I::wifi, tr(L"Rețea"), T::cUp);
            g.text(L"↓ " + fmtRate(L.netRx), PAD, 46, iw / 2, 22, T::fsBody, 700, C(T::cDown), 0, FT_DISPLAY);
            g.text(L"↑ " + fmtRate(L.netTx), PAD + iw / 2, 46, iw / 2, 22, T::fsBody, 700, C(T::cUp), AL_R, FT_DISPLAY);
            miniChart(PAD, 76, iw, h - 76 - 10, H_RX, T::cDown, H_TX, T::cUp, 0);
            break;
        case W_STOR: {
            sepHeader(w, T::I::disk, tr(L"Stocare"), T::accent);
            float y = 48;
            for (int i = 0; i < nParts(); i++) {
                auto& p = g_sens.parts[i];
                float pct = p.total ? 100.f * (p.total - p.free) / p.total : 0;
                g.text(p.root.substr(0, 2) + L" " + p.label, PAD, y, iw * 0.6f, 16, T::fsTiny, 700, C(T::text));
                g.text(fmtBytes((double)p.free) + tr(L" liber"), PAD + iw * 0.4f, y, iw * 0.6f, 16, T::fsTiny, 500, C(T::muted), AL_R);
                g.bar(PAD, y + 19, iw, 6, pct / 100, C(levelRgb(pct, 85, 95, T::ok)), C(T::track));
                y += 34;
            }
            break;
        }
    }
}

void drawWidget(int k, float w, float h) {
    if (k == W_COMPACT) drawPanel(w, h);
    else if (k == W_BAR) { if (g_set.widgetMode == WM_BAR_MINI) drawBarMini(w, h); else drawBarCards(w, h); }
    else drawSeparate(k, w, h);
}

void render(int k) {
    Widget& W = wd[k];
    if (!W.h) return;
    UINT dpi = dpiOf(W.h);
    float s = dpi / 96.f;
    int pw = (int)ceilf(W.w * s), ph = (int)ceilf(W.hgt * s);
    if (!memDC) memDC = CreateCompatibleDC(nullptr);
    if (pw > dibW || ph > dibH) {
        if (dib) DeleteObject(dib);
        dibW = std::max(pw, dibW); dibH = std::max(ph, dibH);
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), dibW, -dibH, 1, 32, BI_RGB};
        dib = CreateDIBSection(memDC, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        SelectObject(memDC, dib);
    }
    if (!dcrt) {
        D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        if (FAILED(Gfx::d2d->CreateDCRenderTarget(&p, &dcrt))) return;
        dcrt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        g.bind(dcrt);
    }
    RECT rc = {0, 0, pw, ph};
    dcrt->BindDC(memDC, &rc);
    dcrt->SetDpi((float)dpi, (float)dpi);
    dcrt->BeginDraw();
    dcrt->Clear(D2D1::ColorF(0, 0, 0, 0));
    W.btns.clear();
    cur = &W;
    {
        Sensors::Shared lock(g_sens);
        drawWidget(k, W.w, W.hgt);
    }
    cur = nullptr;
    if (dcrt->EndDraw() == D2DERR_RECREATE_TARGET) { g.unbind(); dcrt->Release(); dcrt = nullptr; return; }
    RECT wr; GetWindowRect(W.h, &wr);
    POINT dst = {wr.left, wr.top}, src = {0, 0};
    SIZE sz = {pw, ph};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)(255 * g_set.opacity / 100), AC_SRC_ALPHA};
    UpdateLayeredWindow(W.h, nullptr, &dst, &sz, memDC, &src, 0, &bf, ULW_ALPHA);
}
// dupa desenarea tuturor widget-urilor: elibereaza motorul de randare (WARP) si bitmap-ul,
// recrearea lor o data pe secunda costa ~1 ms si economiseste cativa MB
void releaseRender() {
    if (dcrt) { g.unbind(); dcrt->Release(); dcrt = nullptr; }
    if (dib) { DeleteObject(dib); dib = nullptr; bits = nullptr; dibW = dibH = 0; }
}

void savePos(int k) {
    RECT r; GetWindowRect(wd[k].h, &r);
    g_set.wx[k] = r.left; g_set.wy[k] = r.top;
    saveSettings();
}

int kindOf(HWND h) { for (int k = 0; k < W_COUNT; k++) if (wd[k].h == h) return k; return -1; }

int btnAt(HWND h, LPARAM lp, bool screen) {
    int k = kindOf(h);
    if (k < 0) return 0;
    POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    if (screen) ScreenToClient(h, &pt);
    float s = 96.f / dpiOf(h), x = pt.x * s, y = pt.y * s;
    for (auto& b : wd[k].btns)
        if (x >= b.r.left && x < b.r.right && y >= b.r.top && y < b.r.bottom) return b.id;
    return 0;
}

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
        case WM_NCHITTEST:
            if (btnAt(h, lp, true)) return HTCLIENT;
            return g_set.locked ? HTCLIENT : HTCAPTION;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                POINT pt; GetCursorPos(&pt);
                SetCursor(LoadCursor(nullptr, btnAt(h, MAKELPARAM(pt.x, pt.y), true) ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_LBUTTONUP:
            switch (btnAt(h, lp, false)) {
                case BTN_SETTINGS: showMain(TAB_SETTINGS); break;
                case BTN_PIN: g_set.topmost = !g_set.topmost; saveSettings(); widgetsApply(); break;
            }
            return 0;
        case WM_WINDOWPOSCHANGING:
            if (!g_set.topmost) { auto* p = (WINDOWPOS*)lp; p->hwndInsertAfter = HWND_BOTTOM; p->flags &= ~SWP_NOZORDER; }
            break;
        case WM_EXITSIZEMOVE: { int k = kindOf(h); if (k >= 0) savePos(k); return 0; }
        case WM_NCLBUTTONDBLCLK: case WM_LBUTTONDBLCLK: showMain(); return 0;
        case WM_NCRBUTTONUP: case WM_RBUTTONUP: case WM_CONTEXTMENU: {
            POINT pt; GetCursorPos(&pt);
            widgetMenu(h, pt);
            return 0;
        }
        case WM_DPICHANGED: { int k = kindOf(h); if (k >= 0) render(k); return 0; }
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    }
    return DefWindowProcW(h, m, wp, lp);
}

POINT defaultPos(int k, int pw, int ph) {
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
    RECT wa = mi.rcWork;
    HDC dc = GetDC(nullptr); UINT dpi = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(nullptr, dc);
    int margin = MulDiv(20, dpi, 96);
    if (k == W_COMPACT) return {wa.right - pw - margin, wa.top + margin};
    if (k == W_BAR) return {wa.left + (wa.right - wa.left - pw) / 2, wa.bottom - ph - margin};
    int gapPx = MulDiv(12, dpi, 96);
    int y = wa.top + margin;
    for (int i = W_SEP_FIRST; i < k; i++) if (g_set.sep[i]) y += MulDiv((int)sizeH(i), dpi, 96) + gapPx;
    return {wa.right - pw - margin, y};
}

void createWidget(int k) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc{sizeof wc};
        wc.style = CS_DBLCLKS; wc.lpfnWndProc = proc; wc.hInstance = g_inst; wc.lpszClassName = CLS;
        wc.hCursor = LoadCursor(nullptr, IDC_SIZEALL);
        RegisterClassExW(&wc);
        reg = true;
    }
    Widget& W = wd[k];
    W.w = sizeW(k); W.hgt = sizeH(k);
    HDC dc = GetDC(nullptr); int dpi = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(nullptr, dc);
    int pw = MulDiv((int)W.w, dpi, 96), ph = MulDiv((int)W.hgt, dpi, 96);
    POINT p = {g_set.wx[k], g_set.wy[k]};
    // pozitie salvata invalida (monitor deconectat) -> implicita
    RECT test = {p.x, p.y, p.x + pw, p.y + ph};
    if (p.x == INT_MIN || !MonitorFromRect(&test, MONITOR_DEFAULTTONULL)) p = defaultPos(k, pw, ph);
    DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | (g_set.topmost ? WS_EX_TOPMOST : 0);
    W.h = CreateWindowExW(ex, CLS, APP_NAME L" widget", WS_POPUP, p.x, p.y, pw, ph, nullptr, nullptr, g_inst, nullptr);
    render(k);
    ShowWindow(W.h, SW_SHOWNOACTIVATE);
    if (!g_set.topmost) SetWindowPos(W.h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
}  // namespace

wstring gbPair0(double used, double total) {
    if (total >= 1099511627776.0) return F(L"%.1f / %.1f TB", used / 1099511627776.0, total / 1099511627776.0);
    return F(L"%.1f / %.1f GB", used / 1073741824.0, total / 1073741824.0);
}

void widgetsDestroy() {
    for (auto& w : wd) if (w.h) { DestroyWindow(w.h); w.h = nullptr; }
}

void widgetsApply() {
    widgetsDestroy();
    switch (g_set.widgetMode) {
        case WM_COMPACT: createWidget(W_COMPACT); break;
        case WM_BAR_CARD: case WM_BAR_MINI: createWidget(W_BAR); break;
        case WM_SEPARATE: for (int k = W_SEP_FIRST; k < W_SEP_END; k++) if (g_set.sep[k]) createWidget(k); break;
    }
    if (g_set.widgetMode == WM_OFF && dcrt) { g.unbind(); dcrt->Release(); dcrt = nullptr; }
}

void widgetsUpdate() {
    for (int k = 0; k < W_COUNT; k++) {
        if (!wd[k].h) continue;
        float nh = sizeH(k), nw = sizeW(k);
        if (nh != wd[k].hgt || nw != wd[k].w) {  // numarul de partitii s-a schimbat
            wd[k].hgt = nh; wd[k].w = nw;
            UINT dpi = dpiOf(wd[k].h);
            SetWindowPos(wd[k].h, nullptr, 0, 0, (int)ceilf(nw * dpi / 96), (int)ceilf(nh * dpi / 96), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        render(k);
    }
    releaseRender();
}

void widgetMenu(HWND owner, POINT pt) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, ID_OPEN, (wstring(tr(L"Deschide ")) + APP_NAME).c_str());
    AppendMenuW(m, MF_STRING, ID_SETTINGS, tr(L"Setări"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    auto chk = [](int mode) { return MF_STRING | (g_set.widgetMode == mode ? MF_CHECKED : 0); };
    AppendMenuW(m, chk(WM_COMPACT), ID_COMPACT, tr(L"Panou vertical"));
    AppendMenuW(m, chk(WM_BAR_CARD), ID_BARCARD, tr(L"Bandă cu carduri"));
    AppendMenuW(m, chk(WM_BAR_MINI), ID_BARMINI, tr(L"Bandă compactă"));
    AppendMenuW(m, chk(WM_SEPARATE), ID_SEPARATE, tr(L"Widget-uri separate"));
    AppendMenuW(m, chk(WM_OFF), ID_HIDE, tr(L"Ascunde widget-urile"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (g_set.topmost ? MF_CHECKED : 0), ID_TOP, tr(L"Mereu deasupra"));
    AppendMenuW(m, MF_STRING | (g_set.locked ? MF_CHECKED : 0), ID_LOCK, tr(L"Blochează poziția"));
    HMENU op = CreatePopupMenu();
    for (int o = 100; o >= 50; o -= 10) AppendMenuW(op, MF_STRING | (g_set.opacity == o ? MF_CHECKED : 0), ID_OP100 + o, F(L"%d%%", o).c_str());
    AppendMenuW(m, MF_POPUP, (UINT_PTR)op, tr(L"Opacitate"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, ID_EXIT, tr(L"Ieșire"));
    SetForegroundWindow(owner);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, owner, nullptr);
    DestroyMenu(m);
    auto mode = [](int md) { g_set.widgetMode = md; saveSettings(); widgetsApply(); };
    switch (cmd) {
        case ID_OPEN: showMain(); break;
        case ID_SETTINGS: showMain(TAB_SETTINGS); break;
        case ID_COMPACT: mode(WM_COMPACT); break;
        case ID_BARCARD: mode(WM_BAR_CARD); break;
        case ID_BARMINI: mode(WM_BAR_MINI); break;
        case ID_SEPARATE: mode(WM_SEPARATE); break;
        case ID_HIDE: mode(WM_OFF); break;
        case ID_TOP: g_set.topmost = !g_set.topmost; saveSettings(); widgetsApply(); break;
        case ID_LOCK: g_set.locked = !g_set.locked; saveSettings(); break;
        case ID_EXIT: quitApp(); break;
        default:
            if (cmd >= ID_OP100 + 50 && cmd <= ID_OP100 + 100) { g_set.opacity = cmd - ID_OP100; saveSettings(); widgetsUpdate(); }
    }
}
