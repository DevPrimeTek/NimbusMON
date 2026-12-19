// Punct de intrare: instanta unica, fereastra-gazda ascunsa, iconita in tray, setari, tema.
#include "app.h"
#include "wordmark.h"
#include "gfx.h"
#include "lang.h"
#include "sensors.h"
#include <shellapi.h>
#include <shlobj.h>
#include <map>
#ifdef NIMBUS_STORE
#include <roapi.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include <windows.applicationmodel.h>
#include <windows.applicationmodel.activation.h>
#pragma comment(lib, "runtimeobject.lib")
#endif

Settings g_set;
std::vector<AlertRec> g_alerts;
HINSTANCE g_inst;
HWND g_host = nullptr;

namespace {
NOTIFYICONDATAW nid{};
HICON appIcon = nullptr, appIconBig = nullptr;
wstring iniPath;
const wchar_t* RUNKEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
enum { TM_OPEN = 1, TM_SETTINGS, TM_COMPACT, TM_BARCARD, TM_BARMINI, TM_SEPARATE, TM_HIDE, TM_CLICK, TM_TOGGLE, TM_EXIT, TM_LANG0 };

wstring exePath() { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); return p; }

// iconita generata la rulare (fara fisiere de resurse): cubul NimbusMON desenat cu Direct2D
HICON makeIcon(int size) {
    BITMAPV5HEADER bh{}; bh.bV5Size = sizeof bh; bh.bV5Width = size; bh.bV5Height = -size; bh.bV5Planes = 1;
    bh.bV5BitCount = 32; bh.bV5Compression = BI_BITFIELDS;
    bh.bV5RedMask = 0x00FF0000; bh.bV5GreenMask = 0x0000FF00; bh.bV5BlueMask = 0x000000FF; bh.bV5AlphaMask = 0xFF000000;
    void* bits = nullptr;
    HDC sdc = GetDC(nullptr);
    HBITMAP col = CreateDIBSection(sdc, (BITMAPINFO*)&bh, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, sdc);
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(dc, col);
    ID2D1DCRenderTarget* rt = nullptr;
    D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    if (SUCCEEDED(Gfx::d2d->CreateDCRenderTarget(&p, &rt))) {
        RECT rc = {0, 0, size, size};
        rt->BindDC(dc, &rc);
        Gfx g; g.bind(rt);
        bool d = T::dark; T::apply(true);
        rt->BeginDraw();
        rt->Clear(D2D1::ColorF(0, 0, 0, 0));
        // patrat inchis la culoare (vizibil pe bare luminoase si intunecate) cu "N"-ul alb si pulsul turcoaz
        g.fill(0, 0, (float)size, (float)size, C(0x050E1E), size * 0.22f);
        g.logo(size * 0.2f, size * 0.2f, size * 0.6f, 0xFFFFFF, true, 0x050E1E);
        rt->EndDraw();
        T::apply(d);
        g.unbind(); rt->Release();
    }
    SelectObject(dc, old); DeleteDC(dc);
    // CreateIconIndirect vrea alfa nepremultiplicat
    auto* px = (uint32_t*)bits;
    for (int i = 0; i < size * size; i++) {
        uint32_t v = px[i], a = v >> 24;
        if (a && a < 255) {
            uint32_t r = std::min(255u, ((v >> 16) & 255) * 255 / a), gg = std::min(255u, ((v >> 8) & 255) * 255 / a), b = std::min(255u, (v & 255) * 255 / a);
            px[i] = (a << 24) | (r << 16) | (gg << 8) | b;
        }
    }
    HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
    ICONINFO ii{TRUE, 0, 0, mask, col};
    HICON ic = CreateIconIndirect(&ii);
    DeleteObject(mask); DeleteObject(col);
    return ic;
}

void updateTray() {
    Sensors::Shared s(g_sens);
    auto& L = g_sens.live;
    wstring tip = F(L"%s\nCPU %.0f%%", APP_NAME, L.cpu);
    if (L.tempSrc) tip += F(L" · %.0f°C", L.cpuTemp);
    if (L.gpu.ok) {
        tip += F(L"\nGPU %.0f%% · %.0f°C", L.gpu.util, L.gpu.temp);
        if (!std::isnan(L.gpu.powerW)) tip += F(L.gpu.powerEst ? L" · ~%.0f W" : L" · %.0f W", L.gpu.powerW);
    }
    tip += F(L"\nRAM %.0f%%", L.memPct());
    wcsncpy_s(nid.szTip, tip.c_str(), _TRUNCATE);
    nid.uFlags = NIF_TIP | NIF_SHOWTIP;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

// ------------------------------------------------------------------ notificari Windows
// O problema trebuie sa dureze `hold` ms ca sa genereze o notificare (temperaturile sar scurt in sus);
// se anunta o singura data si se rearmeaza abia dupa ce a disparut 2 minute.
struct NState { uint64_t since = 0, clearSince = 0; bool sent = false; };
std::map<wstring, NState> nstate;
uint64_t lastNotify = 0;
wstring alertsPath;
void loadAlerts() {
    g_alerts.clear();
    FILE* f = nullptr;
    if (alertsPath.empty() || _wfopen_s(&f, alertsPath.c_str(), L"r, ccs=UTF-8") || !f) return;
    wchar_t line[2048];
    while (fgetws(line, 2048, f) && g_alerts.size() < 50) {
        wstring s = line;
        while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r')) s.pop_back();
        size_t a = s.find(L'\t'), b = a == wstring::npos ? a : s.find(L'\t', a + 1), c = b == wstring::npos ? b : s.find(L'\t', b + 1);
        if (c == wstring::npos) continue;
        g_alerts.push_back({_wcstoui64(s.substr(0, a).c_str(), nullptr, 10), s.substr(a + 1, b - a - 1), s.substr(b + 1, c - b - 1), s.substr(c + 1)});
    }
    fclose(f);
}
void saveAlerts() {
    FILE* f = nullptr;
    if (alertsPath.empty() || _wfopen_s(&f, alertsPath.c_str(), L"w, ccs=UTF-8") || !f) return;
    auto clean = [](wstring s) { for (auto& ch : s) if (ch == L'\t' || ch == L'\n' || ch == L'\r') ch = L' '; return s; };
    for (auto& a : g_alerts)
        fwprintf(f, L"%llu\t%s\t%s\t%s\n", a.time, clean(a.key).c_str(), clean(a.title).c_str(), clean(a.text).c_str());
    fclose(f);
}
void alertRecord(const wstring& key, const wstring& title, const wstring& text) {
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    g_alerts.insert(g_alerts.begin(), {((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime, key, title, text});
    if (g_alerts.size() > 50) g_alerts.resize(50);
    saveAlerts();
    if (g_main) InvalidateRect(g_main, nullptr, FALSE);
}
int notifyTab = -1;  // tabul deschis la clic pe ultima notificare (-1 = cel de acum, TAB_UPDATE = pagina de descarcare)
const int TAB_UPDATE = -2;

void showNotification(const wstring& title, const wstring& text, bool warning = true, int tab = -1) {
    notifyTab = tab;
    nid.uFlags = NIF_INFO;
    wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(nid.szInfo, text.c_str(), _TRUNCATE);
    nid.dwInfoFlags = (warning ? NIIF_WARNING : NIIF_INFO) | NIIF_RESPECT_QUIET_TIME;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void notifyCheck() {
    if (!g_set.notify) return;
    uint64_t now = GetTickCount64();
    if (now - g_sens.startedTick < 30000) return;  // la pornire valorile inca se aseaza
    struct Act { wstring key; uint64_t hold; wstring title, text; int tab = -1; };
    std::vector<Act> act;
    {
        Sensors::Shared s(g_sens);
        auto& L = g_sens.live;
        float thr = (float)g_set.notifyTemp;
        if (L.tempSrc && !std::isnan(L.cpuTemp) && L.cpuTemp >= thr)
            act.push_back({L"cpuT", 10000, tr(L"Procesorul e fierbinte"), F(tr(L"Procesorul are %.0f °C (pragul tău: %d °C). Verifică ce rulează și dacă ventilatoarele merg."), L.cpuTemp, g_set.notifyTemp)});
        if (L.gpu.ok && !std::isnan(L.gpu.temp) && L.gpu.temp >= thr)
            act.push_back({L"gpuT", 10000, tr(L"Placa video e fierbinte"), F(tr(L"Placa video are %.0f °C (pragul tău: %d °C). Verifică aerisirea și ventilatoarele."), L.gpu.temp, g_set.notifyTemp)});
        for (auto& p : g_sens.parts) {
            if (!p.total) continue;
            float pct = 100.f * (p.total - p.free) / p.total;
            if (pct >= 95) act.push_back({L"part" + p.root, 0, tr(L"Disc aproape plin"),
                                          F(tr(L"Partiția %s e plină %.0f%% (liber %s)."), p.root.c_str(), pct, fmtBytes((double)p.free).c_str())});
        }
        for (auto& d : g_sens.disks)
            if (d.critWarn > 0) act.push_back({L"smart" + d.model, 0, tr(L"Disc cu probleme"),
                                               F(tr(L"%s raportează o problemă critică (S.M.A.R.T.). Fă o copie de siguranță a datelor."), d.model.c_str())});
        // memoria: peste 90% timp de 3 minute; numeste programul care foloseste cel mai mult; clic -> tabul CPU & RAM
        float mp = L.memPct();
        if (L.memTotal && mp >= 90) {
            const ProcRow* top = nullptr;
            for (auto& p : g_sens.procs) {  // doar programe pe care le poti inchide, nu memoria sistemului
                static const wchar_t* sys[] = {L"Memory Compression", L"System", L"Secure System", L"Registry", L"Idle", L"_Total"};
                bool skip = false;
                for (auto* n : sys) if (!_wcsicmp(p.name.c_str(), n)) skip = true;
                if (!skip && (!top || p.mem > top->mem)) top = &p;
            }
            wstring t = top ? F(tr(L"RAM folosit %.0f%% de 3 minute. Cel mai mult: %s (%s). Clic pentru CPU & RAM."), mp, top->name.c_str(),
                                fmtBytes((double)top->mem).c_str())
                            : F(tr(L"RAM folosit %.0f%% de 3 minute. Clic pentru CPU & RAM."), mp);
            act.push_back({L"ram", 180000, tr(L"Memoria e aproape plină"), t, 1});
        }
        // reteaua: pachete pierdute spre internet in ultimul minut; spune si unde e problema (acasa sau la furnizor)
        auto& pn = g_sens.pingNet; auto& pg = g_sens.pingGw;
        if (pn.sent >= 60 && pn.loss >= 5) {
            bool home = pg.sent >= 30 && pg.loss >= std::max(2.f, pn.loss * 0.5f);
            act.push_back({L"net", 0, tr(L"Conexiune instabilă"),
                           F(home ? tr(L"%.0f%% din pachete s-au pierdut în ultimul minut, și până la router: e de la Wi-Fi sau rețeaua de acasă.")
                                  : tr(L"%.0f%% din pachete s-au pierdut în ultimul minut. Routerul răspunde: problema e la furnizorul de internet."), pn.loss),
                           TAB_NET});
        }
        auto& b = L.bat;
        if (b.present && !b.ac && !std::isnan(b.pct) && b.pct <= 10)
            act.push_back({L"bat", 0, tr(L"Baterie descărcată"), F(tr(L"Mai ai %.0f%%. Conectează încărcătorul."), b.pct)});
    }
    for (auto& a : act) nstate[a.key];  // creeaza starea pentru problemele noi
    for (auto& [key, st] : nstate) {
        const Act* a = nullptr;
        for (auto& x : act) if (x.key == key) { a = &x; break; }
        if (a) {
            if (!st.since) st.since = now;
            st.clearSince = 0;
            if (!st.sent && now - st.since >= a->hold && now - lastNotify >= 15000) {
                showNotification(a->title, a->text, true, a->tab);
                alertRecord(key, a->title, a->text);
                st.sent = true; lastNotify = now;
            }
        } else {
            st.since = 0;
            if (st.sent) {
                if (!st.clearSince) st.clearSince = now;
                else if (now - st.clearSince >= 120000) { st.sent = false; st.clearSince = 0; }
            }
        }
    }
}

void setMode(int m) { g_set.widgetMode = m; saveSettings(); widgetsApply(); }

void trayMenu() {
    POINT pt; GetCursorPos(&pt);
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | MF_DEFAULT, TM_OPEN, (wstring(tr(L"Deschide ")) + APP_NAME).c_str());
    AppendMenuW(m, MF_STRING, TM_SETTINGS, tr(L"Setări"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    auto chk = [](int mode) { return MF_STRING | (g_set.widgetMode == mode ? MF_CHECKED : 0); };
    AppendMenuW(m, chk(WM_COMPACT), TM_COMPACT, tr(L"Widget: panou vertical"));
    AppendMenuW(m, chk(WM_BAR_CARD), TM_BARCARD, tr(L"Widget: bandă cu carduri"));
    AppendMenuW(m, chk(WM_BAR_MINI), TM_BARMINI, tr(L"Widget: bandă compactă"));
    AppendMenuW(m, chk(WM_SEPARATE), TM_SEPARATE, tr(L"Widget-uri separate"));
    AppendMenuW(m, chk(WM_OFF), TM_HIDE, tr(L"Fără widget-uri"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    UINT wOn = g_set.widgetMode == WM_OFF ? MF_GRAYED : 0;
    AppendMenuW(m, MF_STRING | wOn | (widgetsHidden ? MF_CHECKED : 0), TM_TOGGLE, (wstring(tr(L"Ascunde widget-urile acum")) + L"\tCtrl+Alt+W").c_str());
    AppendMenuW(m, MF_STRING | wOn | (g_set.clickThrough ? MF_CHECKED : 0), TM_CLICK, tr(L"Clic prin widget-uri"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    HMENU lm = CreatePopupMenu();
    for (int l = 0; l < LANG_COUNT; l++) AppendMenuW(lm, MF_STRING | (g_lang == l ? MF_CHECKED : 0), TM_LANG0 + l, LANG_NAMES[l]);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)lm, tr(L"Limbă"));
    AppendMenuW(m, MF_STRING, TM_EXIT, tr(L"Ieșire"));
    SetForegroundWindow(g_host);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_host, nullptr);
    DestroyMenu(m);
    switch (cmd) {
        case TM_OPEN: showMain(); break;
        case TM_SETTINGS: showMain(TAB_SETTINGS); break;
        case TM_COMPACT: setMode(WM_COMPACT); break;
        case TM_BARCARD: setMode(WM_BAR_CARD); break;
        case TM_BARMINI: setMode(WM_BAR_MINI); break;
        case TM_SEPARATE: setMode(WM_SEPARATE); break;
        case TM_HIDE: setMode(WM_OFF); break;
        case TM_TOGGLE: widgetsToggle(); break;
        case TM_CLICK: g_set.clickThrough = !g_set.clickThrough; saveSettings(); widgetsApply(); break;
        case TM_EXIT: quitApp(); break;
    }
}

UINT taskbarCreated = 0;
UINT quitMsg = 0;  // trimis de instalator/dezinstalator ca aplicatia sa se inchida curat
void addTray() {
    nid.cbSize = sizeof nid; nid.hWnd = g_host; nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = WM_APP_TRAY; nid.hIcon = appIcon;
    wcscpy_s(nid.szTip, APP_NAME);
    Shell_NotifyIconW(NIM_ADD, &nid);
    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
}

bool systemIsLight() {
    DWORD v = 0, sz = sizeof v;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme",
                 RRF_RT_REG_DWORD, nullptr, &v, &sz);
    return v != 0;
}

LRESULT CALLBACK hostProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == taskbarCreated && taskbarCreated) { addTray(); return 0; }
    if (m == quitMsg && quitMsg) { quitApp(); return 0; }
    switch (m) {
        case WM_APP_TICK: {
            static int n = 0;
            widgetsUpdate();
            mainOnTick();
            if (++n % 2 == 0) updateTray();
            notifyCheck();
            diskHistUpdate();
            {  // actualizari: la un minut dupa pornire, apoi o data la 24 de ore; o incercare esuata se reia peste o ora
                static uint64_t lastTry = 0;
                uint64_t now = GetTickCount64();
                int hNow = (int)(time(nullptr) / 3600);
                if (!kStore && g_set.updCheck && g_updState != UPD_CHECKING && now - g_sens.startedTick > 60000 && (!lastTry || now - lastTry >= 3600000) &&
                    hNow - g_set.updLastH >= 24) {
                    lastTry = now;
                    updStart(false);
                }
            }
            // scurtatura ocupata (de alt program sau de instanta care tocmai se inchide): reincearca la ~5 s
            if (g_set.hotkey && !hotkeyOk && n % 5 == 0) hotkeyApply();
            return 0;
        }
        case WM_HOTKEY:
            if (wp == 1) widgetsToggle();
            return 0;
        case WM_APP_GAME:  // rezumatul sesiunii de joc abia incheiate
            if (g_set.notify) {
                GameSession s;
                { Sensors::Shared sh(g_sens); if (!g_sens.games.empty()) s = g_sens.games[0]; }
                if (!s.start) return 0;
                wstring t = fmtDur((uint64_t)s.dur);
                if (!std::isnan(s.fpsAvg)) t += F(L"  ·  %.0f FPS", s.fpsAvg) + (std::isnan(s.fpsLow) ? wstring() : F(L" (1%% low %.0f)", s.fpsLow));
                if (!std::isnan(s.mx[GS_GPUT])) t += F(tr(L"  ·  GPU max %.0f °C"), s.mx[GS_GPUT]);
                if (!std::isnan(s.mx[GS_CPUT])) t += F(tr(L"  ·  CPU max %.0f °C"), s.mx[GS_CPUT]);
                if (s.knownSec && s.thermalSec * 20 >= s.knownSec) t += L"\n" + F(tr(L"Placa video și-a redus frecvența din cauza temperaturii %.0f%% din timp."), 100.f * s.thermalSec / s.knownSec);
                showNotification(s.exe.empty() ? wstring(tr(L"Sesiune de joc încheiată")) : F(tr(L"Sesiune de joc încheiată: %s"), s.exe.c_str()), t, false);
            }
            return 0;
        case WM_APP_UPDDL:  // instalatorul a pornit: el inchide aplicatia; altfel ramane butonul catre pagina de descarcare
            g_updState = wp ? UPD_INSTALLING : UPD_DLFAIL;
            if (g_main) InvalidateRect(g_main, nullptr, FALSE);
            return 0;
        case WM_APP_UPD: {
            if (g_updState == UPD_DOWNLOADING || g_updState == UPD_INSTALLING) return 0;
            int ver = (int)wp;
            if (!ver) g_updState = UPD_ERROR;
            else {
                g_updVer = ver;
                g_updState = ver > UPD_CUR ? UPD_NEWER : UPD_LATEST;
                g_set.updLastH = (int)(time(nullptr) / 3600);
                if (ver > UPD_CUR && ver != g_set.updSeen && !lp) {  // o singura notificare pentru fiecare versiune noua
                    g_set.updSeen = ver;
                    showNotification(F(tr(L"NimbusMON %s e disponibil"), updVerText(ver).c_str()),
                                     F(tr(L"Ai versiunea %s. Clic, apoi „Actualizează” în Setări."), NM_VERSION_W), false, TAB_UPDATE);
                }
                saveSettings();
            }
            if (g_main) InvalidateRect(g_main, nullptr, FALSE);
            return 0;
        }
        case WM_APP_TRAY:
            switch (LOWORD(lp)) {
                case WM_LBUTTONUP: case NIN_SELECT: case NIN_KEYSELECT: showMain(); break;
                case NIN_BALLOONUSERCLICK:
                    if (notifyTab == TAB_UPDATE) { if (updInstalled()) showMain(TAB_SETTINGS); else ShellExecuteW(nullptr, L"open", updPageUrl().c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
                    else showMain(notifyTab);
                    notifyTab = -1;
                    break;
                case WM_RBUTTONUP: case WM_CONTEXTMENU: trayMenu(); break;
            }
            return 0;
        case WM_APP_SHOW: showMain(); return 0;
        case WM_DISPLAYCHANGE: widgetsApply(); return 0;
        case WM_SETTINGCHANGE:
            if (g_set.theme == TH_SYSTEM && lp && !wcscmp((const wchar_t*)lp, L"ImmersiveColorSet")) applyTheme();
            return 0;
        case WM_GETICON: return (LRESULT)(wp == ICON_BIG ? appIconBig : appIcon);
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
}  // namespace

void notifyAlert(const wstring& key, const wstring& title, const wstring& text) {
    if (!g_set.notify) return;
    showNotification(title, text);
    alertRecord(key, title, text);
}

HICON appIconHandle() { return appIconBig; }

void setLanguage(int l) {
    g_set.lang = l;
    langSet(l);
    Gfx::setLocale(langLocale());
    saveSettings();
    mainThemeChanged();  // redeseneaza fereastra cu noile texte
    widgetsUpdate();
}

void applyTheme() {
    T::apply(g_set.theme == TH_LIGHT ? false : g_set.theme == TH_DARK ? true : !systemIsLight());
    mainThemeChanged();
    widgetsUpdate();
}

// =================================================================== setari
void loadSettings() {
    wchar_t* appdata = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appdata))) {
        wstring dir = wstring(appdata) + L"\\" APP_NAME;
        CreateDirectoryW(dir.c_str(), nullptr);
        iniPath = dir + L"\\settings.ini";
        // preia setarile versiunii anterioare (PC Monitor)
        wstring old = wstring(appdata) + L"\\PCMonitor\\settings.ini";
        if (GetFileAttributesW(iniPath.c_str()) == INVALID_FILE_ATTRIBUTES) CopyFileW(old.c_str(), iniPath.c_str(), TRUE);
        CoTaskMemFree(appdata);
    }
    auto I = [](const wchar_t* k, int d) { return (int)GetPrivateProfileIntW(L"app", k, d, iniPath.c_str()); };
    g_set.widgetMode = std::clamp(I(L"widgetMode", WM_COMPACT), 0, WM_MODES - 1);
    g_set.theme = std::clamp(I(L"theme", TH_DARK), 0, 2);
    g_set.topmost = I(L"topmost", 0) != 0;
    g_set.locked = I(L"locked", 0) != 0;
    g_set.clickThrough = I(L"clickThrough", 0) != 0;
    g_set.hotkey = I(L"hotkey", 1) != 0;
    g_set.opacity = std::clamp(I(L"opacity", 100), 30, 100);
    g_set.bgOpacity = std::clamp(I(L"bgOpacity", 70), 0, 100);
    g_set.lang = std::clamp(I(L"lang", -1), -1, LANG_COUNT - 1);
    langSet(g_set.lang);
    Gfx::setLocale(langLocale());
    g_set.interval = std::clamp(I(L"interval", 1000), 500, 10000);
    g_set.notify = I(L"notify", 1) != 0;
    g_set.notifyTemp = std::clamp(I(L"notifyTemp", 90), 70, 100);
    g_set.updCheck = I(L"updCheck", 1) != 0;
    g_set.updLastH = I(L"updLastH", 0);
    g_set.updSeen = I(L"updSeen", 0);
    g_sens.pingTarget = std::clamp(I(L"pingTarget", 1), 0, 3);
    int lim = I(L"gpuLimitW", 0);
    if (lim > 0) g_sens.gpuLimitW = (float)lim;
    int wpp = I(L"gpuWPerPct1000", 0);
    if (wpp > 0) g_sens.gpuWPerPct = wpp / 1000.f;
    for (int k = 0; k < W_COUNT; k++) {
        if (k >= W_SEP_FIRST && k < W_SEP_END) g_set.sep[k] = I(F(L"sep%d", k).c_str(), 1) != 0;
        wchar_t buf[32];
        GetPrivateProfileStringW(L"pos", F(L"x%d", k).c_str(), L"", buf, 32, iniPath.c_str());
        if (*buf) g_set.wx[k] = _wtoi(buf);
        GetPrivateProfileStringW(L"pos", F(L"y%d", k).c_str(), L"", buf, 32, iniPath.c_str());
        if (*buf) g_set.wy[k] = _wtoi(buf);
    }
}
void saveSettings() {
    auto W = [](const wchar_t* sec, const wstring& k, int v) { WritePrivateProfileStringW(sec, k.c_str(), std::to_wstring(v).c_str(), iniPath.c_str()); };
    W(L"app", L"widgetMode", g_set.widgetMode);
    W(L"app", L"theme", g_set.theme);
    W(L"app", L"topmost", g_set.topmost);
    W(L"app", L"locked", g_set.locked);
    W(L"app", L"clickThrough", g_set.clickThrough);
    W(L"app", L"hotkey", g_set.hotkey);
    W(L"app", L"opacity", g_set.opacity);
    W(L"app", L"bgOpacity", g_set.bgOpacity);
    if (g_set.lang >= 0) W(L"app", L"lang", g_set.lang);
    W(L"app", L"interval", g_set.interval);
    W(L"app", L"notify", g_set.notify);
    W(L"app", L"notifyTemp", g_set.notifyTemp);
    W(L"app", L"updCheck", g_set.updCheck);
    W(L"app", L"updLastH", g_set.updLastH);
    W(L"app", L"updSeen", g_set.updSeen);
    W(L"app", L"pingTarget", g_sens.pingTarget.load());
    float lim = g_sens.gpuLimitW;
    if (!std::isnan(lim)) W(L"app", L"gpuLimitW", (int)lim);
    float wpp = g_sens.gpuWPerPct;
    if (!std::isnan(wpp)) W(L"app", L"gpuWPerPct1000", (int)(wpp * 1000));
    for (int k = 0; k < W_COUNT; k++) {
        if (k >= W_SEP_FIRST && k < W_SEP_END) W(L"app", F(L"sep%d", k), g_set.sep[k]);
        if (g_set.wx[k] != INT_MIN) { W(L"pos", F(L"x%d", k), g_set.wx[k]); W(L"pos", F(L"y%d", k), g_set.wy[k]); }
    }
}
bool autostartEnabled() {
    wchar_t buf[MAX_PATH * 2]; DWORD sz = sizeof buf;
    return RegGetValueW(HKEY_CURRENT_USER, RUNKEY, APP_NAME, RRF_RT_REG_SZ, nullptr, buf, &sz) == ERROR_SUCCESS;
}
void setAutostart(bool on) {
    HKEY h;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUNKEY, 0, KEY_SET_VALUE, &h) != ERROR_SUCCESS) return;
    RegDeleteValueW(h, L"PCMonitor");  // intrarea veche, dinainte de redenumire
    if (on) {
        wstring v = L"\"" + exePath() + L"\" /tray";
        RegSetValueExW(h, APP_NAME, 0, REG_SZ, (const BYTE*)v.c_str(), DWORD((v.size() + 1) * 2));
    } else RegDeleteValueW(h, APP_NAME);
    RegCloseKey(h);
}

void quitApp() {
    diskHistFlush();
    saveSettings();
    Shell_NotifyIconW(NIM_DELETE, &nid);
    widgetsDestroy();
    if (g_main) DestroyWindow(g_main);
    DestroyWindow(g_host);
}

void relaunchAdmin() {
    if (kStore) return;  // versiunea din Microsoft Store ruleaza fara drepturi de administrator
    wstring exe = exePath();
    SHELLEXECUTEINFOW se{sizeof se};
    se.lpVerb = L"runas"; se.lpFile = exe.c_str(); se.lpParameters = L"/elevated"; se.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&se)) quitApp();
}

#ifdef NIMBUS_STORE
// Pachetul Store porneste cu Windows prin sarcina de pornire (Setari Windows > Aplicatii > Pornire), fara argumente:
// o recunoastem ca sa pornim doar in tray, ca vechiul "/tray" din cheia Run.
bool startedByStartupTask() {
    namespace AM = ABI::Windows::ApplicationModel;
    bool r = false;
    HRESULT hr = RoInitialize(RO_INIT_SINGLETHREADED);
    {
        Microsoft::WRL::ComPtr<AM::IAppInstanceStatics> st;
        Microsoft::WRL::ComPtr<AM::Activation::IActivatedEventArgs> args;
        AM::Activation::ActivationKind kind;
        if (SUCCEEDED(RoGetActivationFactory(Microsoft::WRL::Wrappers::HStringReference(L"Windows.ApplicationModel.AppInstance").Get(),
                                             IID_PPV_ARGS(st.GetAddressOf()))) &&
            SUCCEEDED(st->GetActivatedEventArgs(args.GetAddressOf())) && args && SUCCEEDED(args->get_Kind(&kind)))
            r = (int)kind == 1020;  // ActivationKind::StartupTask
    }
    if (SUCCEEDED(hr)) RoUninitialize();
    return r;
}
#endif

// =================================================================== WinMain
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR cmd, int) {
    g_inst = inst;
    if (const wchar_t* nvArg = wcsstr(cmd, L"/nvml ")) return nvmlHelperMain((DWORD)_wtoi(nvArg + 6));
    bool trayOnly = wcsstr(cmd, L"/tray") != nullptr;
#ifdef NIMBUS_STORE
    if (!trayOnly) trayOnly = startedByStartupTask();
#endif
    bool elevated = wcsstr(cmd, L"/elevated") != nullptr;

    HANDLE mtx = CreateMutexW(nullptr, TRUE, L"Local\\NimbusMON.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!elevated || WaitForSingleObject(mtx, 5000) == WAIT_TIMEOUT) {
            HWND other = FindWindowW(L"NimbusMONHost", nullptr);
            if (other) PostMessageW(other, WM_APP_SHOW, 0, 0);
            return 0;
        }
    }

    typedef BOOL(WINAPI * SetCtx)(HANDLE);
    if (auto f = (SetCtx)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext"))
        f((HANDLE)-4);  // PER_MONITOR_AWARE_V2
    if (!Gfx::init()) { MessageBoxW(nullptr, tr(L"Direct2D nu este disponibil."), APP_NAME, MB_ICONERROR); return 1; }
    loadSettings();
    T::apply(g_set.theme == TH_LIGHT ? false : g_set.theme == TH_DARK ? true : !systemIsLight());
    g_sens.intervalMs = g_set.interval;
    appIcon = makeIcon(GetSystemMetrics(SM_CXSMICON) * 2);
    appIconBig = makeIcon(GetSystemMetrics(SM_CXICON) * 2);

    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = hostProc; wc.hInstance = inst; wc.lpszClassName = L"NimbusMONHost"; wc.hIcon = appIconBig; wc.hIconSm = appIcon;
    RegisterClassExW(&wc);
    g_host = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, APP_NAME, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    quitMsg = RegisterWindowMessageW(L"NimbusMON.Quit");
    // permite mesajul si de la un instalator neelevat cand aplicatia ruleaza ca Administrator
    ChangeWindowMessageFilterEx(g_host, quitMsg, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(g_host, taskbarCreated, MSGFLT_ALLOW, nullptr);
    addTray();
    hotkeyApply();

    g_sens.notify = g_host;
    if (!iniPath.empty()) {
        wstring dir = iniPath.substr(0, iniPath.rfind(L'\\'));
        g_sens.histPath = dir + L"\\history.bin";
        g_sens.culPath = dir + L"\\culprits.bin";
        g_sens.gamesPath = dir + L"\\games.txt";
        alertsPath = dir + L"\\alerts.txt";
        loadAlerts();
        diskHistInit(dir + L"\\diskhealth.txt");
        updCleanup();
        g_sens.loadGames();
    }
    g_sens.start();
    // prima citire a partitiilor, ca widget-urile sa aiba inaltimea corecta
    Sleep(50);
    widgetsApply();
    if (!trayOnly) showMain();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    // elibereaza scurtatura inainte de oprirea senzorilor (pana la 3 s): instanta pornita ca administrator o poate lua
    UnregisterHotKey(g_host, 1);
    g_sens.stop();
    wordmarkRelease();
    Shell_NotifyIconW(NIM_DELETE, &nid);
    return 0;
}

// scurtatura globala Ctrl+Alt+W (ascunde / arata widget-urile)
bool hotkeyOk = true;
void hotkeyApply() {
    UnregisterHotKey(g_host, 1);
    hotkeyOk = !g_set.hotkey || RegisterHotKey(g_host, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'W');
}
