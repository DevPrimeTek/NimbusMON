// Fereastra principala NimbusMON: fara rama Windows (bara de titlu e desenata de aplicatie),
// UI "immediate mode" desenat integral cu Direct2D. Se deseneaza doar cand e vizibila;
// cand e inchisa, render target-ul este eliberat.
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
int hoverHit = -1;
float mx = -1, my = -1;
float clipT = 0, clipB = 1e9f;

// Optimizarea si programele de la pornire s-au mutat in NimbusCHK
enum Tab { TB_OVERVIEW, TB_CPU, TB_GPU, TB_STOR, TB_SENS, TB_PROC, TB_SYS, TB_SET, TB_COUNT };
static_assert(TB_SET == TAB_SETTINGS, "TAB_SETTINGS din app.h trebuie sa indice tabul Setari");
const wchar_t* TABS[TB_COUNT] = {L"Prezentare", L"CPU & RAM", L"GPU", L"Stocare", L"Senzori", L"Procese", L"Sistem", L"Setări"};
const wchar_t TAB_ICON[TB_COUNT] = {T::I::home, T::I::chip, T::I::gpu, T::I::disk, T::I::thermo, T::I::tasks, T::I::monitor, T::I::gear};
int tab = TB_OVERVIEW;
float scrollY[TB_COUNT] = {};
float maxScroll = 0;

wstring procFilter;
int procSort = 2; bool procDesc = true; DWORD selPid = 0;
int histRange = 0;  // graficele: 0 = 5 minute, 1 = 24 de ore, 2 = 7 zile

// consumul propriu al aplicatiei
float selfCpu = 0; uint64_t selfMem = 0, selfWs = 0, selfPrevCpu = 0, selfPrevTick = 0;

const float PAD = T::pad, GAP = T::gap, TOP = T::titleH;
const float CONTENT_TOP = T::titleH + 62;

// ------------------------------------------------------------------ primitive UI
bool visible(float y, float h) { return y + h >= clipT && y <= clipB; }

bool region(float x, float y, float w, float h, std::function<void()> fn) {
    float t = std::max(y, clipT), b = std::min(y + h, clipB);
    if (b <= t) return false;
    hits.push_back({D2D1::RectF(x, t, x + w, b), std::move(fn)});
    return mx >= x && mx < x + w && my >= t && my < b;
}
enum { BT_NORMAL, BT_ACCENT, BT_DANGER, BT_SELECTED, BT_GHOST, BT_OUTLINE };
void button(float x, float y, float w, float h, const wstring& t, std::function<void()> fn, int style = BT_NORMAL, bool enabled = true,
            wchar_t ic = 0) {
    bool hv = enabled && region(x, y, w, h, std::move(fn));
    float a = enabled ? 1.f : 0.45f;
    uint32_t tc = T::text;
    switch (style) {
        case BT_ACCENT: case BT_SELECTED:
            g.fill(x, y, w, h, C(T::accent, a), T::radiusSm);
            if (hv) g.fill(x, y, w, h, C(0xFFFFFF, 0.12f), T::radiusSm);
            tc = T::onAccent;
            break;
        case BT_DANGER:
            g.fill(x, y, w, h, C(T::bad, hv ? 0.22f : 0.12f * a), T::radiusSm);
            g.stroke(x, y, w, h, C(T::bad, 0.5f * a), T::radiusSm, 1);
            tc = T::dark ? T::dangerText : T::bad;
            break;
        case BT_OUTLINE:
            g.fill(x, y, w, h, C(T::accent, hv ? 0.18f : T::dark ? 0.08f : 0.06f), T::radiusSm);
            g.stroke(x, y, w, h, C(T::accent, (T::dark ? 0.55f : 0.45f) * a), T::radiusSm, 1);
            tc = T::dark ? 0xDCE6FF : T::accent;
            break;
        case BT_GHOST:
            if (hv) g.fill(x, y, w, h, C(T::hover), T::radiusSm);
            tc = T::muted;
            break;
        default:
            g.fill(x, y, w, h, C(hv ? T::hover : T::panel2, a), T::radiusSm);
            g.stroke(x, y, w, h, C(T::border, a), T::radiusSm, 1);
    }
    if (ic) {
        float tw = g.textW(t, T::fsBody, 600) + 24;
        float sx = x + (w - tw) / 2;
        g.icon(ic, sx, y, 16, h, 13, C(tc, enabled ? 1.f : 0.5f));
        g.text(t, sx + 24, y, w - (sx - x) - 24, h, T::fsBody, 600, C(tc, enabled ? 1.f : 0.5f));
    } else
        g.text(t, x + 6, y, w - 12, h, T::fsBody, 600, C(tc, enabled ? 1.f : 0.5f), AL_C);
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
    float cw = (w - 2 * PAD) / cols;
    for (size_t i = 0; i < kv.size(); i++) {
        int r = (int)i / cols, c = (int)i % cols;
        float xx = x + PAD + c * cw, yy = y + top + r * rh;
        float lw = std::min(170.f, cw * 0.42f);
        g.text(kv[i].first, xx, yy, lw, rh, T::fsSmall, 400, C(T::muted));
        g.text(kv[i].second, xx + lw, yy, cw - lw - 12, rh, T::fsBody, 600, C(T::text));
    }
    return h;
}

// ------------------------------------------------------------------ liste cu derulare proprie
// Paginile se incadreaza in fereastra; doar listele (procese, senzori etc.) se deruleaza, fiecare separat.
enum { LS_SENS, LS_PROC, LS_PARTS, LS_DISKS, LS_COUNT };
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

void chartCard(float x, float y, float w, float h, const wchar_t* title, std::initializer_list<int> ids,
               std::initializer_list<uint32_t> cols, std::initializer_list<const wchar_t*> labels, float ymax, ValFmt vf,
               const ValFmt* vfs = nullptr) {
    card(x, y, w, h);
    if (!visible(y, h)) return;
    float tw0 = std::min(w * 0.4f, g.textW(title, T::fsTitle, 700) + 4);
    g.text(title, x + PAD, y + PAD - 2, tw0, 22, T::fsTitle, 700, C(T::text));
    // perioada graficului: 5 minute (o valoare pe secunda) sau istoricul salvat pe disc (o valoare pe minut)
    static const wchar_t* rl[] = {L"5 min", L"24 h", nullptr};
    float sx = x + PAD + tw0 + 12;
    for (int r = 0; r < 3; r++) {
        wstring t = r == 2 ? wstring(tr(L"7 zile")) : wstring(rl[r]);
        float bw = g.textW(t, T::fsSmall, 600) + 18;
        button(sx, y + PAD - 3, bw, 24, t, [r] { histRange = r; }, histRange == r ? BT_SELECTED : BT_GHOST);
        sx += bw + 4;
    }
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
        wstring t = vfs ? F(L"%.0f", v) : vf == VF_RATE ? fmtRate(v) : vf == VF_PCT ? F(L"%.0f%%", v) : vf == VF_DEG ? F(L"%.0f°", v) : vf == VF_W ? F(L"%.0f W", v) : F(L"%.0f", v);
        g.text(t, x + 4, ay + ah * i / gl - 9, 44 + PAD, 18, T::fsTiny, 400, C(T::muted), AL_R);
    }
    g.line(ax, ay + ah, ax + aw, ay + ah, C(T::grid), 1);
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

// ------------------------------------------------------------------ taburi
// Fiecare tab primeste inaltimea disponibila (h) si isi imparte spatiul: elementele elastice
// (graficele) iau ce ramane, listele lungi se deruleaza in interiorul cardului lor.
float drawOverview(float x, float y, float w, float h) {
    auto& L = g_sens.live;
    auto& gp = L.gpu;
    float h1 = std::clamp(h * 0.24f, 150.f, 196.f), h2 = 78, h4 = std::clamp(h * 0.34f, 200.f, 290.f);
    float hc = std::max(110.f, h - h1 - h2 - h4 - 3 * GAP);
    float c4 = (w - 3 * GAP) / 4;
    float r = std::min(58.f, std::min(c4, h1 - 46) / 2 - 10);
    struct G { const wchar_t* t; float v; uint32_t c; wstring sub; } gs[4] = {
        {L"CPU", L.cpu, loadCol(L.cpu, T::cCpu), F(L"%.2f GHz", L.freq / 1000)},
        {L"RAM", L.memPct(), loadCol(L.memPct(), T::cRam), gbPair(double(L.memTotal - L.memAvail), (double)L.memTotal)},
        {L"GPU", gp.util, loadCol(gp.util, T::cGpu), gp.ok ? gp.name.substr(gp.name.find(L"RTX") != wstring::npos ? gp.name.find(L"RTX") : 0) : wstring(tr(L"nedetectat"))},
        {tr(L"Disc"), L.diskAct, loadCol(L.diskAct, T::cDisk), fmtRate(L.diskR + L.diskW)}};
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

    chartCard(x, y, w, hc, tr(L"Încărcare"), {H_CPU, H_GPU, H_RAM}, {T::cCpu, T::cGpu, T::cRam}, {L"CPU", L"GPU", L"RAM"}, 100, VF_PCT);
    y += hc + GAP;

    // statistici sesiune / alerte / top procese
    card(x, y, c3, h4);
    cardTitle(x, y, c3, tr(L"Statistici sesiune"));
    const struct { const wchar_t* n; int id; ValFmt f; } rows[] = {
        {L"CPU", H_CPU, VF_PCT}, {L"RAM", H_RAM, VF_PCT}, {tr(L"Temp. CPU"), H_CPUT, VF_DEG}, {L"GPU", H_GPU, VF_PCT},
        {tr(L"Temp. GPU"), H_GPUT, VF_DEG}, {tr(L"Consum GPU"), H_GPUW, VF_W}, {L"VRAM", H_VRAM, VF_PCT}};
    float cw = (c3 - 2 * PAD - 92) / 4, yy = y + 42;
    float srh = std::min(30.f, (h4 - 42 - 22 - 10) / 7);
    const wchar_t* hd[] = {tr(L"acum"), tr(L"min"), tr(L"medie"), tr(L"max")};
    for (int i = 0; i < 4; i++) g.text(hd[i], x + PAD + 92 + i * cw, yy, cw, 20, T::fsTiny, 600, C(T::muted), AL_R);
    yy += 22;
    for (auto& rw : rows) {
        auto& st = g_sens.stat[rw.id];
        g.text(rw.n, x + PAD, yy, 92, srh, T::fsSmall, 500, C(T::text));
        float v[4] = {g_sens.hist[rw.id].last(), st.n ? st.mn : NAN, st.avg(), st.n ? st.mx : NAN};
        for (int i = 0; i < 4; i++) g.text(fmtVal(v[i], rw.f), x + PAD + 92 + i * cw, yy, cw, srh, T::fsSmall, i == 0 ? 700 : 400, C(i == 0 ? T::text : T::muted), AL_R);
        yy += srh;
    }

    float ax = x + c3 + GAP;
    card(ax, y, c3, h4);
    cardTitle(ax, y, c3, tr(L"Alerte & stare"));
    std::vector<wstring> crit, warn;
    g_sens.issues(crit, warn);
    yy = y + 46;
    auto alert = [&](const wstring& m, uint32_t c, wchar_t ic) {
        if (yy > y + h4 - 70) return;  // restul alertelor apar in antet (numarul lor)
        g.icon(ic, ax + PAD, yy, 18, 22, 14, C(c));
        g.text(m, ax + PAD + 26, yy, c3 - 2 * PAD - 26, 22, T::fsSmall, 600, C(c));
        yy += 26;
    };
    for (auto& m : crit) alert(m, T::bad, T::I::warning);
    for (auto& m : warn) alert(m, T::warn, T::I::warning);
    if (crit.empty() && warn.empty()) alert(tr(L"Nicio problemă detectată"), T::ok, T::I::checkCircle);
    yy += 6;
    g.icon(T::I::clock, ax + PAD, yy, 18, 20, 13, C(T::muted));
    g.text(tr(L"Pornit de ") + fmtDur(L.uptimeSec), ax + PAD + 26, yy, c3 - 2 * PAD, 20, T::fsSmall, 400, C(T::muted)); yy += 24;
    g.icon(T::I::pulse, ax + PAD, yy, 18, 20, 13, C(T::muted));
    g.text(tr(L"Monitorizare de ") + fmtDur((GetTickCount64() - g_sens.startedTick) / 1000), ax + PAD + 26, yy, c3 - 2 * PAD, 20, T::fsSmall, 400, C(T::muted)); yy += 26;
    if (L.tempSrc < 2 && yy + 36 < y + h4)
        g.text(tr(L"Pentru temperatura reală a CPU vezi tabul Senzori."), ax + PAD, yy, c3 - 2 * PAD, y + h4 - yy - 8, T::fsSmall, 400, C(T::muted), TX_TOP | TX_WRAP);

    float px = ax + c3 + GAP;
    card(px, y, c3, h4);
    cardTitle(px, y, c3, tr(L"Top procese (CPU)"));
    auto pr = g_sens.procs;
    float prh = 30;
    size_t np = std::min<size_t>(pr.size(), (size_t)std::max(1.f, (h4 - 46 - 8) / prh));  // cate incap
    std::partial_sort(pr.begin(), pr.begin() + np, pr.end(), [](auto& a, auto& b) { return a.cpu > b.cpu; });
    yy = y + 44;
    for (size_t i = 0; i < np; i++) {
        g.text(pr[i].name, px + PAD, yy, c3 - 2 * PAD - 150, prh, T::fsSmall, 500, C(T::text));
        g.text(F(L"%.1f%%", pr[i].cpu), px + c3 - PAD - 150, yy, 60, prh, T::fsSmall, 700, C(T::cCpu), AL_R);
        g.text(fmtBytes((double)pr[i].mem), px + c3 - PAD - 86, yy, 86, prh, T::fsSmall, 400, C(T::muted), AL_R);
        yy += prh;
    }
    if (pr.empty()) g.text(tr(L"se colectează…"), px + PAD, yy, c3, 24, T::fsSmall, 400, C(T::muted));
    return y + h4;
}

// ------------------------------------------------------------------ "Ce ocupa memoria" + "Elibereaza RAM"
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

void drawRamTop(float x, float y, float w, float h) {
    card(x, y, w, h);
    cardTitle(x, y, w, tr(L"Ce ocupă memoria"));
    if (!visible(y, h)) return;
    auto& L = g_sens.live;
    float lw = (w - GAP) * 0.58f, rx = x + lw + GAP, rw = w - lw - GAP - PAD;
    // primele 5 programe dupa memoria privata
    std::vector<ProcRow> top = g_sens.procs;
    std::partial_sort(top.begin(), top.begin() + std::min<size_t>(5, top.size()), top.end(),
                      [](const ProcRow& a, const ProcRow& b) { return a.mem > b.mem; });
    if (top.size() > 5) top.resize(5);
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
        if (!isAdmin()) msg += wstring(L" ") + tr(L"Ca administrator golește și cache-ul din memorie.");
    }
    g.text(msg, rx, y + 56, rw, h - 56 - 10, T::fsSmall, 400, C(col), AL_L | TX_WRAP | TX_TOP);
}

float drawCpu(float x, float y, float w, float h) {
    auto& L = g_sens.live; auto& S = g_sens.sys;
    float hh = 130, mh = h < 700 ? 104.f : 120.f, hk = 166;
    float rmh = 152;  // "Ce ocupa memoria"
    float ch = std::max(130.f, h - hh - mh - hk - rmh - 4 * GAP);
    // antet cu procesorul
    card(x, y, w, hh);
    g.chipArt(x + 22, y + 22, 86);
    float tx = x + 134, tw = w - 134 - PAD;
    g.text(S.cpu.empty() ? tr(L"Procesor") : S.cpu, tx, y + 18, tw, 28, T::fsTitle + 3, 700, C(T::text));
    struct KV { const wchar_t* k; wstring v; uint32_t c; } kv[] = {
        {tr(L"Nuclee / fire"), F(L"%d / %d", S.cores, S.threads), T::text},
        {tr(L"Frecvență"), F(L"%.0f MHz", L.freq), T::text},
        {tr(L"Frecvență de bază"), F(L"%.0f MHz", L.baseFreq), T::text},
        {tr(L"Frecvență max (sesiune)"), F(L"%.0f MHz", g_sens.stat[H_FREQ].n ? g_sens.stat[H_FREQ].mx : NAN), T::text},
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

    float c3 = (w - 2 * GAP) / 3;
    metricCard(x, y, c3, mh, L"CPU", F(L"%.0f%%", L.cpu), T::cCpu, L"", H_CPU, T::cCpu, 100);
    metricCard(x + c3 + GAP, y, c3, mh, tr(L"Frecvență"), F(L"%.0f MHz", L.freq), T::text, L"", H_FREQ, T::accent, 0, true);
    metricCard(x + 2 * (c3 + GAP), y, c3, mh, L"RAM", F(L"%.0f%%", L.memPct()), T::cRam, L"", H_RAM, T::cRam, 100);
    y += mh + GAP;
    drawRamTop(x, y, w, rmh);
    y += rmh + GAP;

    // detalii procesor si memorie, alaturate
    float w1 = (w - GAP) * 0.40f, w2 = w - GAP - w1;
    kvCard(x, y, w1, {
        {tr(L"Procese / fire"), F(L"%lu / %lu", L.procs, L.threads)}, {L"Cache L2 / L3", F(L"%u MB / %u MB", S.l2KB / 1024, S.l3KB / 1024)},
        {tr(L"Sursă temperatură"), L.tempSrc == 3 ? tr(L"senzor ASUS (controlerul laptopului)") : L.tempSrc == 2 ? tr(L"senzor nucleu (LibreHardwareMonitor)") : L.tempSrc == 1 ? tr(L"zonă ACPI placă de bază") : tr(L"indisponibilă")},
        {tr(L"Pornit de"), fmtDur(L.uptimeSec)}}, 1, tr(L"Detalii procesor"), hk);
    wstring mods; uint32_t sp = 0;
    for (auto& m : S.ram) { mods += (mods.empty() ? L"" : L" + ") + F(L"%u GB", m.mb / 1024); sp = m.cfgSpeed; }
    kvCard(x + w1 + GAP, y, w2, {
        {tr(L"RAM totală"), fmtBytes((double)L.memTotal)}, {tr(L"Folosită"), fmtBytes(double(L.memTotal - L.memAvail)) + F(L"  (%.0f%%)", L.memPct())},
        {tr(L"Disponibilă"), fmtBytes((double)L.memAvail)}, {tr(L"Memorie alocată"), fmtBytes((double)L.commit) + L" / " + fmtBytes((double)L.commitLimit)},
        {tr(L"Module"), mods.empty() ? L"—" : mods}, {tr(L"Frecvență RAM"), sp ? F(L"%u MT/s", sp) : wstring(L"—")}}, 2, tr(L"Memorie"), hk);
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
    return k ? F(tr(L"min %s   ·   medie %s   ·   max %s"), fmtVal(mn, vf).c_str(), fmtVal(float(s / k), vf).c_str(), fmtVal(mx, vf).c_str()) : wstring(L"—");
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
    const float hh = 168;
    card(x, y, w, hh);
    g.gpuArt(x + 20, y + 34, 220, 100);
    float tx = x + 270, tw = w - 270 - PAD;
    g.text(gp.name, tx, y + 16, tw, 28, T::fsTitle + 3, 700, C(T::text));
    std::pair<const wchar_t*, wstring> kv[] = {
        {L"Driver", gp.driver.empty() ? L"—" : gp.driver},
        {L"VRAM", F(L"%.0f / %.0f MB (%.0f%%)", gp.memUsedMB, gp.memTotalMB, 100 * gp.memUsedMB / gp.memTotalMB)},
        {tr(L"Limită consum"), fmtVal(gp.powerLimitW, VF_W)},
        {L"PCIe", gp.pcieGen ? F(L"Gen %d x%d", gp.pcieGen, gp.pcieWidth) : wstring(L"—")},
        {tr(L"Frecvență nucleu"), F(L"%.0f MHz", gp.clockGr) + (std::isnan(gp.clockGrMax) ? L"" : F(L" (max %.0f)", gp.clockGrMax))},
        {tr(L"Ventilator"), fanText(gp) + (std::isnan(gp.fan) || std::isnan(gp.fanRpm) ? L"" : F(L" (%.0f%%)", gp.fan))},
        {tr(L"Stare energie"), gp.pstate >= 0 ? F(L"P%d", gp.pstate) : wstring(L"—")},
        {tr(L"Limitare frecvență"), thr}};
    float cw = tw / 2;
    for (int i = 0; i < 8; i++) {
        float kx = tx + (i % 2) * cw, ky = y + 52 + (i / 2) * 27;
        g.text(kv[i].first, kx, ky, 140, 24, T::fsSmall, 400, C(T::muted));
        g.text(kv[i].second, kx + 140, ky, cw - 150, 24, T::fsBody, 600, C(T::text));
    }
    if (!gp.detailed) g.text(tr(L"Se încarcă detaliile NVIDIA (driver, PCIe, limitări)…"), tx, y + hh - 26, tw, 18, T::fsTiny, 400, C(T::muted));
    y += hh + GAP;

    // rand 1: viteza, temperatura, consum
    const float r1 = 196, r2 = 206;
    float hc = std::max(200.f, h - hh - r1 - r2 - 3 * GAP);
    float c3 = (w - 2 * GAP) / 3;
    {   // viteza: frecventa acum fata de maxim si de ce nu merge la maxim, in cuvinte simple
        card(x, y, c3, r1);
        g.text(tr(L"Viteza plăcii video"), x + PAD, y + PAD - 2, c3 - 2 * PAD, 20, T::fsBody, 700, C(T::text));
        bool hasClk = !std::isnan(gp.clockGr) && gp.clockGrMax > 0;
        g.text(std::isnan(gp.clockGr) ? wstring(L"—") : F(L"%.0f MHz", gp.clockGr), x + PAD, y + PAD + 22, c3 * 0.6f, 40, T::fsBig, 700, C(T::cGpu), 0, FT_DISPLAY);
        if (hasClk) {
            g.text(F(tr(L"din %.0f MHz"), gp.clockGrMax), x + c3 * 0.4f, y + PAD + 22, c3 * 0.6f - PAD, 40, T::fsSmall, 400, C(T::muted), AL_R);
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
    const float rowH = 34, ry0 = y + PAD + 32;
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
               rx2, ry0, rw2, 24, T::fsSmall, 400, C(T::muted));    y += r2 + GAP;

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
    button(x + w - PAD - 170, y + 10, 170, 32, tr(L"Reîmprospătează"), [] { g_sens.requestSlow(); }, BT_OUTLINE, true, T::I::refresh);
    bool anyHealth = false;
    for (auto& d : disks) anyHealth |= d.healthRead;
    if (g_sens.disksReady && !anyHealth) {
        float tw0 = g.textW(st0, T::fsTitle, 700);
        g.text(tr(L"Uzura și orele de funcționare se citesc doar ca Administrator. HDD-urile SATA arată doar temperatura."),
               x + PAD + tw0 + 18, y + PAD - 2, w - 2 * PAD - tw0 - 18 - 186, 22, T::fsSmall, 400, C(T::warn));
    }
    float iw = w - 2 * PAD - 48;
    float cx[] = {0, 0.30f, 0.40f, 0.505f, 0.615f, 0.735f, 0.845f};
    const wchar_t* hd0[] = {tr(L"Model"), tr(L"Capacitate"), tr(L"Temperatură"), tr(L"Viață rămasă"), tr(L"Ore funcționare"), tr(L"Scris total"), tr(L"Stare")};
    for (int i = 0; i < 7; i++) g.text(hd0[i], x + PAD + 48 + cx[i] * iw, y + 46, iw * 0.16f, 22, T::fsSmall, 700, C(T::muted));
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
            for (int i = 0; i < 5; i++) g.text(v[i], x + PAD + 48 + cx[i + 1] * iw, yy, iw * 0.1f, drh, T::fsBody, 600, C(vc[i]));
            bool bad = d.critWarn > 0 || d.mediaErrors > 0 || d.wear >= 95;
            bool warn = !bad && (d.wear >= 80 || (!std::isnan(d.temp) && d.temp >= 70));
            const wchar_t* st = bad ? tr(L"Atenție") : warn ? tr(L"Uzat / cald") : d.healthRead ? tr(L"Sănătos") : !std::isnan(d.temp) ? tr(L"OK (doar temp.)") : tr(L"Fără date");
            uint32_t sc = bad ? T::bad : warn ? T::warn : d.healthRead ? T::ok : T::muted;
            float sx = x + PAD + 48 + cx[6] * iw;
            g.icon(bad || warn ? T::I::warning : d.healthRead ? T::I::checkCircle : T::I::info, sx, yy, 18, drh, 14, C(sc));
            g.text(st, sx + 24, yy, iw * 0.15f - 24, drh, T::fsBody, 600, C(sc));
        }
        yy += drh;
    }
    if (disks.empty()) g.text(g_sens.disksReady ? tr(L"Niciun disc detectat.") : tr(L"Se citesc discurile…"), x + PAD, yy, w, drh, T::fsSmall, 400, C(T::muted));
    listEnd(LS_DISKS, ly, lh, yy - y0);
    y += hd + GAP;

    chartCard(x, y, w, hc, tr(L"Activitate disc"), {H_DR, H_DW}, {T::cRead, T::cWrite}, {tr(L"Citire"), tr(L"Scriere")}, 0, VF_RATE);
    y += hc + GAP;
    kvCard(x, y, w, {{tr(L"Disc citit"), fmtBytes(L.diskRTot)}, {tr(L"Disc scris"), fmtBytes(L.diskWTot)},
                     {tr(L"Descărcat"), fmtBytes((double)L.netRxTot)}, {tr(L"Încărcat"), fmtBytes((double)L.netTxTot)}}, 4, tr(L"Total de la pornire"));
    return y + hk;
}

float drawSensors(float x, float y, float w, float h) {
    float yEnd = y + h;
    if (!g_sens.lhmOk) {
        float ih = 150;
        card(x, y, w, ih);
        iconBadge(x + PAD, y + PAD, 40, T::I::thermo, T::accent);
        g.text(tr(L"Senzori completi (opțional)"), x + PAD + 54, y + PAD, w, 40, T::fsTitle, 700, C(T::text));
        g.text(wstring(tr(L"Windows nu oferă temperatura reală a nucleelor CPU, turațiile ventilatoarelor și tensiunile fără un driver dedicat. ")) + tr(L"Instalează gratuit LibreHardwareMonitor (librehardwaremonitor.org), pornește-l ca Administrator și activează ") + tr(L"Options → Remote Web Server (port 8085). NimbusMON îl detectează automat și afișează aici toți senzorii."),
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
            rows.push_back({gp.name, tr(L"Frecvențe"), L"GPU Memory", F(L"%.0f MHz", gp.clockMem), L"", L""});
            rows.push_back({gp.name, tr(L"Frecvențe"), L"GPU Core", F(L"%.0f MHz", gp.clockGr), L"", L""});
        }
        for (auto& d : g_sens.disks)
            if (!std::isnan(d.temp)) rows.push_back({d.model, tr(L"Temperaturi"), tr(L"Disc"), fmtVal(d.temp, VF_DEG), L"", L""});
    }
    float rh = 30, want = 46 + std::max<size_t>(1, rows.size()) * rh + 10;
    float th = std::min(want, std::max(160.f, yEnd - y));  // tabelul nu creste peste fereastra
    card(x, y, w, th);
    float cx[] = {0, 0.28f, 0.42f, 0.66f, 0.78f, 0.89f};
    const wchar_t* hd[] = {tr(L"Componentă"), tr(L"Grup"), tr(L"Senzor"), tr(L"Valoare"), tr(L"Minim"), tr(L"Maxim")};
    float iw = w - 2 * PAD - 8;
    float colw[] = {0.27f, 0.13f, 0.23f, 0.11f, 0.10f, 0.11f};
    for (int i = 0; i < 6; i++) g.text(hd[i], x + PAD + cx[i] * iw, y + 12, colw[i] * iw - 6, 28, T::fsSmall, 700, C(T::muted), i >= 3 ? AL_R : AL_L);
    float ly = y + 44, lh = th - 44 - 8;
    float yy = listBegin(LS_SENS, x, ly, w, lh), y0 = yy;
    wstring lastHw;
    for (auto& r : rows) {
        if (visible(yy, rh)) {
            float colw[] = {0.27f, 0.13f, 0.23f, 0.11f, 0.10f, 0.11f};
            const wstring* v[] = {&r.hw, &r.group, &r.name, &r.value, &r.mn, &r.mx};
            for (int i = 0; i < 6; i++) {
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
    wstring netHd = netOk ? wstring(tr(L"Rețea")) : tr(L"Rețea") + wstring(L" · ") + tr(L"admin");
    const wchar_t* hd[] = {L"PID", tr(L"Nume"), L"CPU", L"GPU", netHd.c_str(), tr(L"Memorie privată"), tr(L"Fire")};
    for (int i = 0; i < 7; i++) {
        wstring t = hd[i];
        if (procSort == i) t += procDesc ? L"  ▼" : L"  ▲";
        float hx = x + PAD + cx[i] * iw;
        bool hv = region(hx, y + 8, cwid[i] * iw, 32, [i] { if (procSort == i) procDesc = !procDesc; else { procSort = i; procDesc = i >= 2; } });
        g.text(t, hx, y + 8, cwid[i] * iw, 32, T::fsSmall, 700, C(hv || procSort == i ? T::text : T::muted), i == 1 ? AL_L : AL_R);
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
bool gamesOpen = false;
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
    float cw = (w - 2 * PAD) / 6, my = y + 52;
    for (int i = 0; i < 6; i++) {
        float mx = x + PAD + i * cw;
        g.text(wstring(ms[i].k) + L"  ·  max", mx, my, cw - 8, 18, T::fsSmall, 400, C(T::muted));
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
    const float BH = 34;
    button(x, y, 120, BH, tr(L"Înapoi"), [] { gamesOpen = false; }, BT_GHOST, true, 0xE72B);
    g.text(tr(L"Media și maximul pe durata fiecărui joc. Se păstrează ultimele 20 de sesiuni."), x + 140, y, w - 140, BH, T::fsSmall, 400, C(T::muted), AL_R);
    y += BH + GAP;
    if (g_sens.gameActive) y = gameCard(x, y, w, g_sens.curGame, true) + GAP;
    if (g_sens.games.empty() && !g_sens.gameActive) {
        card(x, y, w, 120);
        g.icon(T::I::gpu, x + PAD, y + 18, 28, 30, 22, C(T::muted));
        g.text(tr(L"Nicio sesiune de joc încă"), x + PAD + 40, y + 18, w - 2 * PAD - 40, 30, T::fsTitle, 700, C(T::text));
        g.text(tr(L"O sesiune începe singură când placa video lucrează peste 50% mai mult de un minut și se încheie după 2 minute de pauză. Sesiunile mai scurte de 5 minute nu se păstrează. Rezumatul apare aici și ca notificare."),
               x + PAD + 40, y + 52, w - 2 * PAD - 40, 60, T::fsSmall, 400, C(T::muted), AL_L | TX_WRAP | TX_TOP);
        return y + 120;
    }
    for (auto& s : g_sens.games) y = gameCard(x, y, w, s, false) + GAP;
    return y - GAP;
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

void drawEvents(float x, float y, float w, float h) {
    card(x, y, w, h);
    cardTitle(x, y, w, tr(L"Restarturi și erori"));
    g.text(tr(L"ultimele 30 de zile"), x + PAD, y + 8, w - 2 * PAD, 30, T::fsSmall, 400, C(T::muted), AL_R);
    if (!visible(y, h)) return;
    auto& ev = g_sens.events;
    if (!g_sens.eventsReady) { g.text(tr(L"Se citește jurnalul Windows…"), x + PAD, y + 44, w - 2 * PAD, 24, T::fsSmall, 400, C(T::muted)); return; }
    int nBad = 0, nGpu = 0, nUpd = 0;
    for (auto& e : ev) { nBad += evBad(e); nGpu += e.kind == EV_GPU; nUpd += e.kind == EV_UPDATE; }
    // rezumatul: ce conteaza (opriri neasteptate, ecrane albastre) primul
    wstring sum = nBad ? F(tr(L"%d opriri neașteptate sau ecrane albastre"), nBad) : wstring(tr(L"Nicio oprire neașteptată"));
    g.icon(nBad ? T::I::warning : T::I::checkCircle, x + PAD, y + 40, 20, 24, 14, C(nBad ? T::bad : T::ok));
    g.text(sum, x + PAD + 24, y + 40, w * 0.6f, 24, T::fsSmall, 700, C(nBad ? T::bad : T::ok));
    wstring s2;
    if (nGpu) s2 += F(tr(L"driver video: %d"), nGpu);
    if (nUpd) s2 += (s2.empty() ? L"" : L"  ·  ") + F(tr(L"actualizări: %d"), nUpd);
    g.text(s2, x + w * 0.5f, y + 40, w * 0.5f - PAD, 24, T::fsSmall, 400, C(T::muted), AL_R);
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
        {T::I::pulse, tr(L"Frecvență de bază"), S.baseMHz ? F(L"%.2f GHz", S.baseMHz / 1000.0) : wstring(L"—")},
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
    const int NR = (int)rows.size(), NL = (NR + 1) / 2;
    // cardul de informatii ocupa spatiul ramas dupa dale si modulele RAM; randurile se distanteaza
    // intre 38 si 64 px, iar ce mai ramane merge la cardul RAM
    float rhRam = 26, tlh = 60;
    float hm = std::max(250.f, 68 + std::max<size_t>(1, S.ram.size()) * rhRam + 10);  // si loc pentru restarturi si erori
    float rp = std::clamp((yEnd - y - tlh - hm - 2 * GAP - 28) / NL, 38.f, 64.f);
    float hh = 28 + NL * rp;
    card(x, y, w, hh);
    float artH = std::min(hh - 48, 320.f);
    g.pcArt(x + 30, y + (hh - artH) / 2, 150, artH);
    float tx = x + 220, tw = w - 220 - PAD, cw = tw / 2;
    for (int i = 0; i < NR; i++) {
        float rx = tx + (i % 2) * cw, ry = y + 14 + (i / 2) * rp + (rp - 38) / 2;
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
    float iw = w - 2 * PAD, cx[] = {0, 0.26f, 0.45f, 0.65f, 0.83f};
    const wchar_t* hd[] = {tr(L"Slot"), tr(L"Producător"), tr(L"Cod produs"), tr(L"Capacitate"), tr(L"Frecvență")};
    for (int i = 0; i < 5; i++) g.text(hd[i], x + PAD + cx[i] * iw, y + 40, iw * 0.2f, 26, T::fsSmall, 700, C(T::muted));
    float yy = y + 68;
    for (auto& m : S.ram) {
        wstring v[] = {m.slot, m.maker, m.part, F(L"%u GB", m.mb / 1024), F(L"%u MT/s", m.cfgSpeed)};
        for (int i = 0; i < 5; i++) g.text(v[i], x + PAD + cx[i] * iw, yy, iw * 0.22f, rhRam, T::fsSmall, 500, C(T::text));
        yy += rhRam;
    }
    return y + hm;
}
// ------------------------------------------------------------------ "Ce poți optimiza" (subpagina din Prezentare)
// Adună lucrurile obișnuite de optimizat din datele pe care aplicația le are deja (ultimul minut) și spune ce se poate face.
bool diagOpen = false;
float avgLast(int id, int n) {
    auto& r = g_sens.hist[id];
    double s = 0; int k = 0;
    for (int i = std::max(0, r.count - n); i < r.count; i++) { float v = r.at(i); if (!std::isnan(v)) { s += v; k++; } }
    return k ? float(s / k) : NAN;
}
float drawDiag(float x, float y, float w, float h) {
    const float BH = 34;
    float yEnd = y + h;
    button(x, y, 120, BH, tr(L"Înapoi"), [] { diagOpen = false; }, BT_GHOST, true, 0xE72B);
    y += BH + GAP;
    auto& L = g_sens.live; auto& gp = L.gpu;
    struct Chk { int lvl; wchar_t ic; wstring title, detail, advice; };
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
    // memorie
    float mp = L.memPct();
    lv = mp >= 90 ? 2 : mp >= 80 ? 1 : 0;
    ck.push_back({lv, T::I::ram, tr(L"Memorie (RAM)"),
                  F(tr(L"Folosită %.0f%% (%s din %s)"), mp, fmtBytes(double(L.memTotal - L.memAvail)).c_str(), fmtBytes((double)L.memTotal).c_str()) +
                      (topMem ? F(tr(L"  ·  cel mai mult: %s (%s)"), topMem->name.c_str(), fmtBytes((double)topMem->mem).c_str()) : wstring()),
                  lv ? wstring(tr(L"Închide programe sau file din browser pe care nu le folosești.")) +
                           (L.memTotal < 8ull * 1073741824ull ? tr(L" Cu mai puțin de 8 GB, mai multă RAM ajută mult.") : L"")
                     : wstring(tr(L"Memoria nu e o problemă acum."))});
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
    // placa video
    if (gp.ok) {
        float ga = avgLast(H_GPU, 30);
        lv = ga >= 95 ? 1 : 0;
        ck.push_back({lv, T::I::gpu, tr(L"Placa video"), F(tr(L"Încărcare medie %.0f%% în ultimul minut"), ga),
                      lv ? wstring(tr(L"E la maxim: normal într-un joc. Altfel, vezi ce o folosește (browser cu video, minare)."))
                         : wstring(tr(L"Placa video are rezervă."))});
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
    }
    // repornire
    lv = L.uptimeSec >= 7 * 86400ull ? 1 : 0;
    ck.push_back({lv, T::I::power, tr(L"Ultima repornire"), F(tr(L"Pornit de %s"), fmtDur(L.uptimeSec).c_str()),
                  lv ? wstring(tr(L"Repornește PC-ul: eliberează memoria și termină actualizările în așteptare."))
                     : wstring(tr(L"Repornit de curând."))});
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
        g.text(c.title, cx + PAD + 28, cy + 12, cw - 2 * PAD - 60, 22, T::fsBody, 700, C(T::text));
        g.icon(c.lvl ? T::I::warning : T::I::checkCircle, cx + cw - PAD - 22, cy + 12, 22, 22, 15, C(col));
        g.text(c.detail, cx + PAD, cy + 38, cw - 2 * PAD, 20, T::fsSmall, 600, C(c.lvl ? col : T::text));
        g.text(c.advice, cx + PAD, cy + 60, cw - 2 * PAD, ch - 66, T::fsSmall, 400, C(T::muted), TX_WRAP | TX_TOP);
    }
    return y + rows * (ch + GAP) - GAP;
}

// ------------------------------------------------------------------ Despre (subpagina din Setari)
bool aboutOpen = false;
float drawAbout(float x, float y, float w, float) {
    const float BH = 34;
    button(x, y, 120, BH, tr(L"Înapoi"), [] { aboutOpen = false; }, BT_GHOST, true, 0xE72B);
    y += BH + GAP;

    // antet: logo, nume, versiune, descriere scurta, legaturi
    float h = 148;
    card(x, y, w, h);
    float ls = 88, lx = x + PAD + 8, ly = y + (h - ls) / 2;
    g.fill(lx, ly, ls, ls, C(0x050E1E), ls * 0.22f);
    g.logo(lx + ls * 0.2f, ly + ls * 0.2f, ls * 0.6f, 0xFFFFFF, true, 0x050E1E);
    float tx = lx + ls + 22, bw = 190, tw = w - (tx - x) - bw - 2 * PAD;
    g.wordmark(tx, y + 20, 40, 28);
    g.text(F(tr(L"Versiunea %s  ·  Windows 10 / 11 (x64)"), NM_VERSION_W), tx, y + 62, tw, 20, T::fsSmall, 600, C(T::brandText));
    g.text(tr(L"Monitor hardware nativ și ușor pentru Windows: temperaturi, încărcare, uzură și sănătatea discurilor, cu widget-uri pe desktop."),
           tx, y + 86, tw, 46, T::fsBody, 400, C(T::muted), TX_WRAP | TX_TOP);
    float bx = x + w - PAD - bw;
    button(bx, y + 22, bw, BH, L"GitHub", [] { openShell(L"" NM_URL); }, BT_ACCENT, true, T::I::globe);
    button(bx, y + 22 + BH + 8, bw, BH, tr(L"Verifică actualizări"), [] { openShell(L"" NM_URL "/releases/latest"); }, BT_NORMAL, true, T::I::sync);
    button(bx, y + 22 + 2 * (BH + 8), bw, BH, tr(L"Raportează o problemă"), [] { openShell(L"" NM_URL "/issues"); }, BT_NORMAL, true, T::I::warning);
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
    button(ax + PAD, y + h - PAD - BH, std::min(220.f, cw - 2 * PAD), BH, tr(L"Profil GitHub DevPrimeTek"),
           [] { openShell(L"https://github.com/DevPrimeTek"); }, BT_OUTLINE, true, T::I::globe);
    y += h + GAP;

    // licenta
    h = 136;
    card(x, y, w, h);
    cardTitle(x, y, w, tr(L"Licență"));
    g.text(tr(L"Gratuit pentru uz personal și necomercial, sub licența PolyForm Noncommercial 1.0.0. Utilizarea comercială — într-o firmă, vânzarea sau includerea în produse ori servicii plătite — nu este permisă fără acordul autorului."),
           x + PAD, y + 46, w - 2 * PAD - 200, 54, T::fsSmall, 400, C(T::text), TX_WRAP | TX_TOP);
    button(x + w - PAD - 180, y + 44, 180, BH, tr(L"Citește licența"), [] { openShell(L"" NM_URL "/blob/main/LICENSE.md"); }, BT_NORMAL, true, T::I::info);
    g.text(tr(L"Copyright © 2026 DevPrimeTek by Stefan Barbu. Senzori suplimentari opționali prin LibreHardwareMonitor; date GPU prin NVIDIA NVML."),
           x + PAD, y + h - PAD - 18, w - 2 * PAD, 18, T::fsTiny, 400, C(T::muted));
    return y + h;
}

float drawSettings(float x, float y, float w, float ah) {
    if (aboutOpen) return drawAbout(x, y, w, ah);
    const float lx = 240, RS = 42, BH = 34;  // coloana butoanelor, pas rand, inaltime buton
    float h = 44 + 2 * RS + 4;
    card(x, y, w, h);
    cardTitle(x, y, w, tr(L"Aspect"));
    // intrarea spre pagina Despre, in dreapta randului de titlu
    float abw = std::max(150.f, g.textW(tr(L"Despre NimbusMON"), T::fsSmall, 600) + 56);
    button(x + w - PAD - abw, y + 8, abw, 30, tr(L"Despre NimbusMON"), [] { aboutOpen = true; }, BT_OUTLINE, true, T::I::info);
    float yy = y + 44;
    g.text(tr(L"Temă"), x + PAD, yy, 200, BH, T::fsBody, 600, C(T::text));
    struct { const wchar_t* t; wchar_t ic; int v; } th[] = {{tr(L"Întunecată"), T::I::moon, TH_DARK}, {tr(L"Luminoasă"), T::I::sun, TH_LIGHT}, {tr(L"Ca Windows"), T::I::monitor, TH_SYSTEM}};
    float bx = x + PAD + lx;
    for (auto& t : th) {
        int v = t.v;
        button(bx, yy, 170, BH, t.t, [v] { g_set.theme = v; saveSettings(); applyTheme(); }, g_set.theme == v ? BT_SELECTED : BT_NORMAL, true, t.ic);
        bx += 178;
    }
    yy += RS;
    g.text(tr(L"Limbă"), x + PAD, yy, 200, BH, T::fsBody, 600, C(T::text));
    bx = x + PAD + lx;
    for (int l = 0; l < LANG_COUNT; l++) {
        button(bx, yy, 170, BH, LANG_NAMES[l], [l] { setLanguage(l); }, g_lang == l ? BT_SELECTED : BT_NORMAL, true, T::I::globe);
        bx += 178;
    }
    y += h + GAP;

    auto row = [&](const wchar_t* label, const wchar_t* hint, bool on, std::function<void()> fn) {
        g.text(label, x + PAD, yy, 300, 20, T::fsBody, 600, C(T::text));
        g.text(hint, x + PAD, yy + 19, w - 200, 18, T::fsSmall, 400, C(T::muted));
        toggle(x + w - PAD - 46, yy + 5, on, fn);
        yy += 44;
    };
    h = 44 + 4 * RS + 4 * 44 + 4;
    card(x, y, w, h);
    cardTitle(x, y, w, tr(L"Widget-uri pe desktop"));
    yy = y + 44;
    g.text(tr(L"Stil"), x + PAD, yy, 200, BH, T::fsBody, 600, C(T::text));
    struct { const wchar_t* t; int m; } modes[] = {{tr(L"Panou vertical"), WM_COMPACT}, {tr(L"Bandă carduri"), WM_BAR_CARD}, {tr(L"Bandă compactă"), WM_BAR_MINI},
                                                   {tr(L"Separate"), WM_SEPARATE}, {tr(L"Ascunse"), WM_OFF}};
    bx = x + PAD + lx;
    for (auto& md : modes) {
        int m = md.m;
        float bw = std::min(150.f, (w - lx - 2 * PAD - 32) / 5);
        button(bx, yy, bw, BH, md.t, [m] { g_set.widgetMode = m; saveSettings(); widgetsApply(); }, g_set.widgetMode == m ? BT_SELECTED : BT_NORMAL);
        bx += bw + 8;
    }
    yy += RS;
    g.text(tr(L"Widget-uri separate"), x + PAD, yy, 200, BH, T::fsBody, 600, C(T::text));
    const wchar_t* names[] = {L"", L"CPU", L"GPU", L"RAM", tr(L"Disc"), tr(L"Rețea"), tr(L"Stocare")};
    bx = x + PAD + lx;
    float sbw = std::min(100.f, (w - lx - 2 * PAD) / (W_SEP_END - W_SEP_FIRST) - 6);
    for (int k = W_SEP_FIRST; k < W_SEP_END; k++) {
        button(bx, yy, sbw, BH, names[k], [k] { g_set.sep[k] = !g_set.sep[k]; saveSettings(); widgetsApply(); },
               g_set.sep[k] ? BT_SELECTED : BT_NORMAL, g_set.widgetMode == WM_SEPARATE);
        bx += sbw + 6;
    }
    yy += RS + 2;
    row(tr(L"Mereu deasupra ferestrelor"), tr(L"Altfel widget-urile stau pe desktop, sub ferestre."), g_set.topmost,
        [] { g_set.topmost = !g_set.topmost; saveSettings(); widgetsApply(); });
    row(tr(L"Blochează poziția"), tr(L"Împiedică mutarea accidentală a widget-urilor."), g_set.locked,
        [] { g_set.locked = !g_set.locked; saveSettings(); });
    row(tr(L"Clic prin widget-uri"), tr(L"Clicurile ajung la ce e dedesubt; widget-urile nu se mai pot muta. Se oprește din meniul de lângă ceas."),
        g_set.clickThrough, [] { g_set.clickThrough = !g_set.clickThrough; saveSettings(); widgetsApply(); });
    row(tr(L"Scurtătura Ctrl+Alt+W"), hotkeyOk ? tr(L"Ascunde sau arată widget-urile oricând, de oriunde.")
                                               : tr(L"Ctrl+Alt+W e folosită deja de alt program."),
        g_set.hotkey, [] { g_set.hotkey = !g_set.hotkey; saveSettings(); hotkeyApply(); });
    g.text(tr(L"Opacitate"), x + PAD, yy, 200, BH, T::fsBody, 600, C(T::text));
    bx = x + PAD + lx;
    for (int o : {100, 90, 80, 70, 60}) {
        button(bx, yy, 70, BH, F(L"%d%%", o), [o] { g_set.opacity = o; saveSettings(); widgetsUpdate(); }, g_set.opacity == o ? BT_SELECTED : BT_NORMAL);
        bx += 76;
    }
    yy += RS;
    g.text(tr(L"Opacitate fundal"), x + PAD, yy - 1, 220, 20, T::fsBody, 600, C(T::text));
    g.text(tr(L"Cât de mult se vede desktopul prin widget-uri."), x + PAD, yy + 17, lx - 10, 18, T::fsSmall, 400, C(T::muted));
    bx = x + PAD + lx;
    for (int o : {100, 85, 70, 55, 40}) {
        button(bx, yy, 70, BH, F(L"%d%%", o), [o] { g_set.bgOpacity = o; saveSettings(); widgetsUpdate(); }, g_set.bgOpacity == o ? BT_SELECTED : BT_NORMAL);
        bx += 76;
    }
    y += h + GAP;

    h = 44 + RS + 44 + 44 + RS + 30;
    card(x, y, w, h);
    cardTitle(x, y, w, tr(L"Aplicație"));
    yy = y + 44;
    g.text(tr(L"Interval de actualizare"), x + PAD, yy, 220, BH, T::fsBody, 600, C(T::text));
    bx = x + PAD + lx;
    for (int ms : {1000, 2000, 5000}) {
        button(bx, yy, 90, BH, F(L"%d s", ms / 1000), [ms] { g_set.interval = ms; g_sens.intervalMs = ms; saveSettings(); },
               g_set.interval == ms ? BT_SELECTED : BT_NORMAL);
        bx += 96;
    }
    g.text(tr(L"Interval mai mare = consum și mai mic."), bx + 10, yy, 320, BH, T::fsSmall, 400, C(T::muted));
    yy += RS + 2;
    row(tr(L"Notificări Windows la probleme"), tr(L"Temperatură mare, disc aproape plin, disc cu probleme, baterie descărcată."), g_set.notify,
        [] { g_set.notify = !g_set.notify; saveSettings(); });
    g.text(tr(L"Prag temperatură"), x + PAD, yy - 1, 220, 20, T::fsBody, 600, C(T::text));
    g.text(tr(L"Pentru procesor și placa video."), x + PAD, yy + 17, lx - 10, 18, T::fsSmall, 400, C(T::muted));
    bx = x + PAD + lx;
    for (int t : {80, 85, 90, 95}) {
        button(bx, yy, 80, BH, F(L"%d °C", t), [t] { g_set.notifyTemp = t; saveSettings(); }, g_set.notifyTemp == t ? BT_SELECTED : BT_NORMAL, g_set.notify);
        bx += 86;
    }
    yy += RS + 2;
    row(tr(L"Pornește cu Windows"), tr(L"Pornește în tray, doar cu widget-urile (fereastra se deschide la cerere)."), autostartEnabled(),
        [] { setAutostart(!autostartEnabled()); });
    g.icon(T::I::pulse, x + PAD, yy - 4, 18, 24, 13, C(T::ok));
    g.text(F(tr(L"Consumul NimbusMON acum:  RAM %s (privat %s)  ·  CPU %.2f%%"), fmtBytes((double)selfWs).c_str(), fmtBytes((double)selfMem).c_str(), selfCpu),
           x + PAD + 26, yy - 4, w - 2 * PAD, 24, T::fsSmall, 600, C(T::ok));
    return y + h;
}

// ------------------------------------------------------------------ cadru
void releaseRt();
void titleButton(float x, float w, wchar_t ic, std::function<void()> fn, bool close = false) {
    bool hv = region(x, 0, w, TOP, std::move(fn));
    if (hv) g.fill(x, 0, w, TOP, close ? C(0xE81123) : C(T::hover, 0.8f));
    g.icon(ic, x, 0, w, TOP, 10, C(hv && close ? 0xFFFFFF : T::text));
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
    clipT = 0; clipB = 1e9f;
    rt->BeginDraw();
    rt->Clear(C(T::bg));
    Sensors::Shared lock(g_sens);

    // bara de titlu
    g.logo(18, (TOP - 20) / 2, 20, T::dark ? 0xFFFFFF : T::text, true, T::bg);
    g.line(50, 14, 50, TOP - 14, C(T::brand, 0.8f), 1.5f);
    g.wordmark(60, 0, TOP, 16.5f);
    float bw = 46, bx = W - bw;
    titleButton(bx, bw, T::I::close, [] { PostMessageW(g_main, WM_CLOSE, 0, 0); }, true); bx -= bw;
    titleButton(bx, bw, IsZoomed(g_main) ? T::I::restore : T::I::maximize, [] { ShowWindow(g_main, IsZoomed(g_main) ? SW_RESTORE : SW_MAXIMIZE); }); bx -= bw;
    titleButton(bx, bw, T::I::minimize, [] { ShowWindow(g_main, SW_MINIMIZE); }); bx -= bw + 6;
    titleButton(bx, bw, T::dark ? T::I::sun : T::I::moon, [] { g_set.theme = T::dark ? TH_LIGHT : TH_DARK; saveSettings(); applyTheme(); });

    // bara laterala
    float sw = T::sidebarW;
    g.fill(0, TOP, sw, H - TOP, C(T::sidebar, T::dark ? 0.55f : 0.7f));
    g.line(sw, TOP, sw, H, C(T::border), 1);
    float ty = TOP + 14;
    for (int i = 0; i < TB_COUNT; i++) {
        bool sel = i == tab;
        bool hv = region(12, ty, sw - 24, 40, [i] { tab = i; aboutOpen = false; diagOpen = false; gamesOpen = false; });
        if (sel) {

            g.fill(12, ty, sw - 24, 40, C(T::accent), 10);
        } else if (hv) g.fill(12, ty, sw - 24, 40, C(T::hover, 0.7f), 10);
        uint32_t c = sel ? T::onAccent : hv ? T::text : T::muted;
        g.icon(TAB_ICON[i], 24, ty, 22, 40, 14, C(c));
        g.text(tr(TABS[i]), 56, ty, sw - 70, 40, T::fsBody, sel ? 700 : 500, C(sel ? T::onAccent : T::text, sel || hv ? 1.f : 0.85f));
        ty += 46;
    }
    // stare rapida jos in bara laterala
    auto& L = g_sens.live;
    float sy = H - 118 - (L.bat.present ? 24 : 0);
    auto quick = [&](uint32_t c, const wstring& t) {
        g.circle(26, sy + 11, 4, C(c));
        g.text(t, 38, sy, sw - 44, 22, T::fsSmall, 600, C(T::text));
        sy += 24;
    };
    quick(T::cCpu, F(L"CPU  %.0f%%", L.cpu) + (L.tempSrc ? F(L"  ·  %.0f°", L.cpuTemp) : wstring()));
    if (L.gpu.ok) quick(T::cGpu, L"GPU  " + fmtVal(L.gpu.util, VF_PCT) + (std::isnan(L.gpu.temp) ? wstring() : F(L"  ·  %.0f°", L.gpu.temp)));
    quick(T::cRam, F(L"RAM  %.0f%%", L.memPct()));
    if (L.bat.present) quick(batCol(L.bat), tr(L"Baterie") + (std::isnan(L.bat.pct) ? wstring(L"  —") : F(L"  %.0f%%", L.bat.pct)) + (L.bat.charging ? L"  ⚡" : L""));
    g.text(F(L"v%s  ·  %s RAM", NM_VERSION_W, fmtBytes((double)selfWs).c_str()), 22, sy + 4, sw - 30, 20, T::fsTiny, 400, C(T::muted));

    // antet de pagina: titlu + stare
    float x = sw + 24, cw = W - x - 24;
    float tw, hy = TOP + 8;
    if (tab == TB_OVERVIEW) {
        // prima pagina: bun venit + o fraza despre ce face aplicatia
        wstring t = tr(L"Bine ai venit în");
        float t1 = g.textW(t, 24, 800, FT_DISPLAY) + 10;
        hy = TOP - 2;
        g.text(t, x, hy, t1 + 4, 44, 24, 800, C(T::text), 0, FT_DISPLAY);
        tw = t1 + g.wordmark(x + t1, hy + 3, 44, 24);
        g.text(tr(L"Urmărește în timp real procesorul, placa video, memoria și discurile și te anunță când ceva nu e în regulă."),
               x, TOP + 34, cw - (isAdmin() ? 0 : 210) - 250, 22, T::fsBody, 400, C(T::muted));
    } else {
        g.text(tr(TABS[tab]), x, hy, 400, 44, 24, 700, C(T::text), 0, FT_DISPLAY);
        tw = g.textW(tr(TABS[tab]), 24, 700, FT_DISPLAY);
    }
    std::vector<wstring> crit, warn;
    g_sens.issues(crit, warn);
    wstring hs = !crit.empty() ? F(tr(L"%zu problemă(e) critice"), crit.size()) : !warn.empty() ? F(tr(L"%zu avertisment(e)"), warn.size()) : tr(L"Totul în parametri");
    uint32_t hc = !crit.empty() ? T::bad : !warn.empty() ? T::warn : T::ok;
    g.text(L"–", x + tw + 10, hy, 20, 44, T::fsBody, 600, C(T::muted));
    g.text(hs, x + tw + 28, hy, 400, 44, T::fsBody, 700, C(hc));
    g.icon(crit.empty() && warn.empty() ? T::I::check : T::I::warning, x + tw + 32 + g.textW(hs, T::fsBody, 700), hy, 18, 44, 12, C(hc));
    if (!isAdmin())
        button(x + cw - 190, TOP + 13, 190, 34, tr(L"Administrator"), [] { relaunchAdmin(); }, BT_OUTLINE, true, T::I::shield);
    if (tab == TB_OVERVIEW && !diagOpen) {
        float dw = std::max(220.f, g.textW(tr(L"Ce poți optimiza"), T::fsBody, 600) + 56);
        button(x + cw - (isAdmin() ? 0 : 190 + GAP) - dw, TOP + 13, dw, 34, tr(L"Ce poți optimiza"), [] { diagOpen = true; }, BT_ACCENT, true, T::I::tip);
    }
    if (tab == TB_SYS) {
        float dw = std::max(200.f, g.textW(tr(L"Salvează raport"), T::fsBody, 600) + 56);
        button(x + cw - (isAdmin() ? 0 : 190 + GAP) - dw, TOP + 13, dw, 34, tr(L"Salvează raport"), [] { saveReport(); }, BT_ACCENT, true, T::I::list);
    }
    if (tab == TB_GPU && !gamesOpen) {
        float dw = std::max(200.f, g.textW(tr(L"Sesiuni de joc"), T::fsBody, 600) + 56);
        button(x + cw - (isAdmin() ? 0 : 190 + GAP) - dw, TOP + 13, dw, 34, tr(L"Sesiuni de joc"), [] { gamesOpen = true; }, BT_ACCENT, true, T::I::gpu);
    }

    // continut derulabil
    float top = CONTENT_TOP;
    clipT = top; clipB = H;
    rt->PushAxisAlignedClip(D2D1::RectF(sw + 1, top, W, H), D2D1_ANTIALIAS_MODE_ALIASED);
    // fiecare tab se incadreaza in inaltimea disponibila; derularea paginii ramane doar ca rezerva
    // pentru ecrane foarte mici (sub inaltimea minima a ferestrei)
    float y0 = top + 2 - scrollY[tab], end = y0, ah = std::max(560.f, H - top - 20);
    for (auto& l : lists) l.on = false;
    switch (tab) {
        case TB_OVERVIEW: end = diagOpen ? drawDiag(x, y0, cw, ah) : drawOverview(x, y0, cw, ah); break;
        case TB_CPU: end = drawCpu(x, y0, cw, ah); break;
        case TB_GPU: end = gamesOpen ? drawGames(x, y0, cw, ah) : drawGpu(x, y0, cw, ah); break;
        case TB_STOR: end = drawStorage(x, y0, cw, ah); break;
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
    if (rt->EndDraw() == D2DERR_RECREATE_TARGET) releaseRt();
    if (scrollY[tab] > maxScroll) { scrollY[tab] = maxScroll; InvalidateRect(g_main, nullptr, FALSE); }
    g_sens.wantProcs = (tab == TB_OVERVIEW || tab == TB_PROC || tab == TB_CPU); g_sens.wantGpuProcs = (tab == TB_PROC);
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
            mi->ptMinTrackSize = {LONG(1100 * dpi / 96), LONG(760 * dpi / 96)};
            return 0;
        }
        case WM_MOUSEMOVE: {
            mx = GET_X_LPARAM(lp) * 96.f / dpi; my = GET_Y_LPARAM(lp) * 96.f / dpi;
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            int hh = hitAt(mx, my);
            if (hh != hoverHit) { hoverHit = hh; InvalidateRect(h, nullptr, FALSE); }
            return 0;
        }
        case WM_MOUSELEAVE: mx = my = -1; hoverHit = -1; InvalidateRect(h, nullptr, FALSE); return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) { SetCursor(LoadCursor(nullptr, hoverHit >= 0 ? IDC_HAND : IDC_ARROW)); return TRUE; }
            break;
        case WM_LBUTTONUP: {
            float x = GET_X_LPARAM(lp) * 96.f / dpi, y = GET_Y_LPARAM(lp) * 96.f / dpi;
            int i = hitAt(x, y);
            if (i >= 0) {
                auto fn = hits[i].fn;
                fn();
                g_sens.wantProcs = (tab == TB_OVERVIEW || tab == TB_PROC || tab == TB_CPU); g_sens.wantGpuProcs = (tab == TB_PROC);
                g_sens.wantDetail = (tab == TB_GPU);
                if (g_main) InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(h, &p);
            float d = -GET_WHEEL_DELTA_WPARAM(wp) / 120.f * 90.f;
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
            g_sens.wantProcs = false; g_sens.wantGpuProcs = false;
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
    int ww = std::min<int>(int(1440 * dpi / 96), wa.right - wa.left - 40), wh = std::min<int>(int(940 * dpi / 96), wa.bottom - wa.top - 40);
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
    g_sens.wantProcs = (tab == TB_OVERVIEW || tab == TB_PROC || tab == TB_CPU); g_sens.wantGpuProcs = (tab == TB_PROC);
    g_sens.wantDetail = (tab == TB_GPU);
}
