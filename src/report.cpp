// Raportul pentru tehnician sau forum: un singur fisier HTML (fara scripturi, fara fisiere externe) cu
// componentele, sanatatea discurilor, temperaturile si incarcarea din ultimele 24 de ore, alertele de acum,
// restarturile si erorile din ultimele 30 de zile si ultimele sesiuni de joc. Se scrie in limba aplicatiei.
// Nu contine nume de utilizator, numere de serie sau adrese de retea: doar numele PC-ului si ce se vede in aplicatie.
#include "app.h"
#include "lang.h"
#include "sensors.h"
#include "version.h"
#include <cstdio>
#include <ctime>

// definite in mainwin.cpp (aceleasi texte ca in aplicatie)
wstring reportEvText(const SysEvent& e);
bool reportEvBad(const SysEvent& e);
wstring reportGameName(const GameSession& s);

namespace {
wstring esc(const wstring& s) {
    wstring r;
    for (wchar_t c : s) {
        if (c == L'<') r += L"&lt;"; else if (c == L'>') r += L"&gt;"; else if (c == L'&') r += L"&amp;"; else if (c == L'"') r += L"&quot;";
        else r += c;
    }
    return r;
}
struct Html {
    wstring s;
    Html& operator<<(const wstring& t) { s += t; return *this; }
    void h2(const wchar_t* t) { s += L"<h2>" + esc(t) + L"</h2>\n"; }
    void row(const wstring& k, const wstring& v, const wchar_t* cls = L"") {
        s += L"<tr><th>" + esc(k) + L"</th><td class=\"" + cls + L"\">" + esc(v.empty() ? L"—" : v) + L"</td></tr>\n";
    }
};
wstring num(float v, const wchar_t* fmt) { return std::isnan(v) ? wstring(L"—") : F(fmt, v); }
wstring dateOf(uint64_t ft) {
    FILETIME f{(DWORD)ft, (DWORD)(ft >> 32)}, l; SYSTEMTIME st;
    FileTimeToLocalFileTime(&f, &l); FileTimeToSystemTime(&l, &st);
    return F(L"%02d.%02d.%04d, %02d:%02d", st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute);
}
}  // namespace

bool writeReport(const wstring& path) {
    Html h;
    time_t now = time(nullptr); tm lt{}; localtime_s(&lt, &now);
    {
        Sensors::Shared lock(g_sens);
        auto& S = g_sens.sys; auto& L = g_sens.live; auto& gp = L.gpu;
        h << L"<!DOCTYPE html>\n<html lang=\"" << langLocale() << L"\"><head><meta charset=\"utf-8\">\n<title>"
          << esc(F(tr(L"Raport NimbusMON — %s"), S.pc.c_str())) << L"</title>\n<style>\n"
          << L"body{font:14px/1.45 'Segoe UI',system-ui,sans-serif;color:#1b2430;background:#f4f6fa;margin:0;padding:28px}\n"
             L"main{max-width:980px;margin:0 auto}\nh1{font-size:24px;margin:0 0 4px}\n.sub{color:#5b6779;margin-bottom:20px}\n"
             L"h2{font-size:17px;margin:26px 0 10px;padding-bottom:6px;border-bottom:2px solid #18c98f}\n"
             L"section{background:#fff;border:1px solid #dfe4ec;border-radius:10px;padding:14px 18px;margin-bottom:14px}\n"
             L"table{border-collapse:collapse;width:100%}\nth,td{text-align:left;padding:5px 8px;border-bottom:1px solid #eef1f5;vertical-align:top}\n"
             L"th{color:#5b6779;font-weight:600;width:32%}\nthead th{width:auto;background:#f7f9fc}\n"
             L".bad{color:#d61f3a;font-weight:700}.warn{color:#b8650a;font-weight:700}.ok{color:#15803d;font-weight:700}.muted{color:#7a8596}\n"
             L"ul{margin:4px 0;padding-left:20px}\nfooter{color:#7a8596;font-size:12px;margin-top:20px}\n"
             L"@media print{body{background:#fff;padding:0}section{break-inside:avoid}}\n</style></head><body><main>\n";
        h << L"<h1>" << esc(F(tr(L"Raport NimbusMON — %s"), S.pc.c_str())) << L"</h1>\n<div class=\"sub\">"
          << esc(F(tr(L"Creat la %02d.%02d.%04d, %02d:%02d cu NimbusMON %hs"), lt.tm_mday, lt.tm_mon + 1, lt.tm_year + 1900, lt.tm_hour, lt.tm_min, NM_VERSION_A))
          << L"</div>\n";

        // ---- pe scurt
        std::vector<wstring> crit, warn;
        g_sens.issues(crit, warn);
        int nBad = 0, nGpu = 0;
        for (auto& e : g_sens.events) { nBad += reportEvBad(e); nGpu += e.kind == EV_GPU; }
        int nDiskBad = 0;
        for (auto& d : g_sens.disks) nDiskBad += d.critWarn > 0;
        h.h2(tr(L"Pe scurt"));
        h << L"<section><ul>\n";
        if (crit.empty() && warn.empty()) h << L"<li class=\"ok\">" << esc(tr(L"Nicio problemă detectată acum")) << L"</li>\n";
        for (auto& c : crit) h << L"<li class=\"bad\">" << esc(c) << L"</li>\n";
        for (auto& w : warn) h << L"<li class=\"warn\">" << esc(w) << L"</li>\n";
        h << L"<li class=\"" << (nBad ? L"bad" : L"ok") << L"\">"
          << esc(nBad ? F(tr(L"%d opriri neașteptate sau ecrane albastre"), nBad) + L" (" + tr(L"ultimele 30 de zile") + L")"
                      : wstring(tr(L"Nicio oprire neașteptată")) + L" (" + tr(L"ultimele 30 de zile") + L")")
          << L"</li>\n";
        if (nGpu) h << L"<li class=\"warn\">" << esc(F(tr(L"driverul video a căzut: %d"), nGpu)) << L"</li>\n";
        h << L"<li class=\"" << (nDiskBad ? L"bad" : L"ok") << L"\">"
          << esc(nDiskBad ? wstring(tr(L"Un disc raportează o problemă critică (S.M.A.R.T.)")) : wstring(tr(L"Niciun disc nu raportează probleme")))
          << L"</li>\n";
        h << L"<li>" << esc(F(tr(L"Pornit de %s"), fmtDur(L.uptimeSec).c_str())) << L"</li>\n</ul></section>\n";

        // ---- sistem
        h.h2(tr(L"Sistem"));
        h << L"<section><table>\n";
        h.row(tr(L"Nume PC"), S.pc);
        h.row(tr(L"Producător / model"), S.maker + L" " + S.model);
        h.row(tr(L"Sistem de operare"), S.os + L"  (build " + S.build + L")");
        h.row(tr(L"Instalat la"), S.installDate);
        h.row(tr(L"Placă de bază"), S.board);
        h.row(L"BIOS", S.bios);
        h.row(tr(L"Procesor"), S.cpu + (S.cores ? F(L"  ·  %d / %d", S.cores, S.threads) : wstring()) +
                                   (S.baseMHz ? F(L"  ·  %.2f GHz", S.baseMHz / 1000.0) : wstring()));
        h.row(tr(L"RAM totală"), fmtBytes((double)L.memTotal) + F(tr(L"  ·  folosită %.0f%%"), L.memPct()));
        h.row(tr(L"Plăci video"), S.gpus);
        if (L.bat.present) {
            float hl = L.bat.health();
            h.row(tr(L"Sănătate baterie"), std::isnan(hl) ? wstring() : F(tr(L"%.0f%%  (%.1f din %.1f Wh)"), hl, L.bat.fullWh, L.bat.designWh),
                  !std::isnan(hl) && hl < 60 ? L"warn" : L"");
            h.row(tr(L"Cicluri de încărcare"), L.bat.cycles >= 0 ? F(L"%d", L.bat.cycles) : wstring());
        }
        h << L"</table></section>\n";

        // ---- memorie
        if (!S.ram.empty()) {
            h.h2(tr(L"Module RAM"));
            h << L"<section><table><thead><tr><th>" << esc(tr(L"Slot")) << L"</th><th>" << esc(tr(L"Producător")) << L"</th><th>"
              << esc(tr(L"Cod produs")) << L"</th><th>" << esc(tr(L"Capacitate")) << L"</th><th>" << esc(tr(L"Frecvență")) << L"</th></tr></thead>\n";
            for (auto& m : S.ram)
                h << L"<tr><td>" << esc(m.slot) << L"</td><td>" << esc(m.maker) << L"</td><td>" << esc(m.part) << L"</td><td>"
                  << F(L"%u GB", m.mb / 1024) << L"</td><td>" << F(L"%u MT/s", m.cfgSpeed) << L"</td></tr>\n";
            h << L"</table></section>\n";
        }

        // ---- placa video
        if (gp.ok) {
            h.h2(tr(L"Placa video"));
            h << L"<section><table>\n";
            h.row(tr(L"Nume"), gp.name);
            h.row(L"Driver", gp.driver);
            h.row(tr(L"Memorie video"), !std::isnan(gp.memTotalMB) && gp.memTotalMB > 0 ? fmtBytes(gp.memTotalMB * 1048576.0) : wstring());
            h.row(tr(L"Limită consum"), num(gp.powerLimitW, L"%.0f W"));
            h.row(tr(L"Acum"), F(tr(L"încărcare %s  ·  %s  ·  %s"), num(gp.util, L"%.0f%%").c_str(), num(gp.temp, L"%.0f °C").c_str(), num(gp.powerW, L"%.0f W").c_str()));
            h << L"</table></section>\n";
        }

        // ---- discuri
        h.h2(tr(L"Discuri"));
        h << L"<section><table><thead><tr><th>" << esc(tr(L"Disc")) << L"</th><th>" << esc(tr(L"Tip")) << L"</th><th>" << esc(tr(L"Capacitate"))
          << L"</th><th>" << esc(tr(L"Sănătate")) << L"</th><th>" << esc(tr(L"Temperatură")) << L"</th><th>" << esc(tr(L"Ore de funcționare"))
          << L"</th></tr></thead>\n";
        for (auto& d : g_sens.disks) {
            wstring hl = d.critWarn > 0 ? wstring(tr(L"problemă critică")) : d.wear >= 0 ? F(tr(L"uzură %d%%"), d.wear) : d.healthRead ? wstring(tr(L"bună")) : wstring(L"—");
            if (d.mediaErrors > 0) hl += F(tr(L"  ·  erori de date: %lld"), d.mediaErrors);
            const wchar_t* cls = d.critWarn > 0 || d.mediaErrors > 0 ? L"bad" : d.wear >= 80 ? L"warn" : L"";
            h << L"<tr><td>" << esc(d.model) << L"</td><td>" << (d.nvme ? L"NVMe" : d.ssd ? L"SSD" : L"HDD") << (d.bus.empty() || d.bus == L"NVMe" ? wstring() : L" · " + esc(d.bus)) << L"</td><td>"
              << fmtBytes((double)d.size) << L"</td><td class=\"" << cls << L"\">" << esc(hl) << L"</td><td>" << num(d.temp, L"%.0f °C") << L"</td><td>"
              << (d.hours >= 0 ? F(L"%lld", d.hours) : wstring(L"—")) << L"</td></tr>\n";
        }
        h << L"</table>\n";
        for (auto& d : g_sens.disks) {  // cum s-au schimbat in timp (o inregistrare pe zi)
            wstring t = diskTrend(d);
            if (!t.empty()) h << L"<p class=\"muted\">" << esc(d.model) << L": " << esc(t) << L"</p>\n";
        }
        h << L"<table style=\"margin-top:12px\"><thead><tr><th>" << esc(tr(L"Partiție")) << L"</th><th>" << esc(tr(L"Capacitate"))
          << L"</th><th>" << esc(tr(L"Liber")) << L"</th><th>" << esc(tr(L"Plin")) << L"</th></tr></thead>\n";
        for (auto& p : g_sens.parts) {
            if (!p.total) continue;
            float pct = 100.f * (p.total - p.free) / p.total;
            h << L"<tr><td>" << esc(p.root + (p.label.empty() ? L"" : L"  " + p.label)) << L"  <span class=\"muted\">" << esc(p.fs) << L"</span></td><td>"
              << fmtBytes((double)p.total) << L"</td><td>" << fmtBytes((double)p.free) << L"</td><td class=\"" << (pct >= 95 ? L"bad" : pct >= 85 ? L"warn" : L"")
              << L"\">" << F(L"%.0f%%", pct) << L"</td></tr>\n";
        }
        h << L"</table></section>\n";

        // ---- ultimele 24 de ore
        h.h2(tr(L"Ultimele 24 de ore"));
        struct Q { const wchar_t* k; int id; const wchar_t* fmt; } qs[] = {
            {L"CPU", H_CPU, L"%.0f%%"}, {tr(L"Temp. CPU"), H_CPUT, L"%.0f °C"}, {L"RAM", H_RAM, L"%.0f%%"}, {L"GPU", H_GPU, L"%.0f%%"},
            {tr(L"Temp. GPU"), H_GPUT, L"%.0f °C"}, {tr(L"Consum GPU"), H_GPUW, L"%.0f W"}, {L"VRAM", H_VRAM, L"%.0f%%"}};
        h << L"<section><table><thead><tr><th></th><th>" << esc(tr(L"Medie")) << L"</th><th>" << esc(tr(L"Maxim")) << L"</th></tr></thead>\n";
        bool anyH = false;
        for (auto& q : qs) {
            float a, m;
            if (!g_sens.longHist.range(q.id, 24 * 60, a, m)) continue;
            anyH = true;
            h << L"<tr><th>" << esc(q.k) << L"</th><td>" << F(q.fmt, a) << L"</td><td>" << F(q.fmt, m) << L"</td></tr>\n";
        }
        h << L"</table>";
        if (!anyH) h << L"<p class=\"muted\">" << esc(tr(L"Istoricul se strânge cât timp rulează NimbusMON.")) << L"</p>";
        h << L"</section>\n";

        // ---- restarturi si erori
        h.h2(tr(L"Restarturi și erori"));
        h << L"<section>";
        if (g_sens.events.empty()) h << L"<p class=\"muted\">" << esc(tr(L"Windows nu a înregistrat restarturi sau erori.")) << L"</p>";
        else {
            h << L"<table>\n";
            for (auto& e : g_sens.events)
                h << L"<tr><th>" << dateOf(e.time) << L"</th><td class=\"" << (reportEvBad(e) ? L"bad" : e.kind == EV_GPU ? L"warn" : L"") << L"\">"
                  << esc(reportEvText(e)) << L"</td></tr>\n";
            h << L"</table>";
        }
        h << L"</section>\n";

        // ---- alertele aratate de NimbusMON
        h.h2(tr(L"Alerte NimbusMON"));
        h << L"<section>";
        if (g_alerts.empty()) h << L"<p class=\"muted\">" << esc(tr(L"Nicio alertă până acum.")) << L"</p>";
        else {
            h << L"<table>\n";
            for (auto& a : g_alerts)
                h << L"<tr><th>" << dateOf(a.time) << L"</th><td class=\"" << (a.key.rfind(L"smart", 0) == 0 || a.key.rfind(L"dhErr", 0) == 0 ? L"bad" : L"warn") << L"\"><b>"
                  << esc(a.title) << L"</b> " << esc(a.text) << L"</td></tr>\n";
            h << L"</table>";
        }
        h << L"</section>\n";

        // ---- sesiuni de joc
        if (!g_sens.games.empty()) {
            h.h2(tr(L"Sesiuni de joc"));
            h << L"<section><table><thead><tr><th>" << esc(tr(L"Joc")) << L"</th><th>" << esc(tr(L"Durată")) << L"</th><th>GPU max</th><th>"
              << esc(tr(L"Temp. GPU")) << L" max</th><th>" << esc(tr(L"Temp. CPU")) << L" max</th><th>" << esc(tr(L"Frecvență redusă de temperatură"))
              << L"</th></tr></thead>\n";
            for (size_t i = 0; i < g_sens.games.size() && i < 10; i++) {
                auto& s = g_sens.games[i];
                tm gt{}; __time64_t st = s.start; _localtime64_s(&gt, &st);
                float th = s.knownSec ? 100.f * s.thermalSec / s.knownSec : NAN;
                h << L"<tr><td>" << esc(reportGameName(s)) << L" <span class=\"muted\">" << F(L"%02d.%02d.%04d", gt.tm_mday, gt.tm_mon + 1, gt.tm_year + 1900)
                  << L"</span></td><td>" << fmtDur((uint64_t)s.dur) << L"</td><td>" << num(s.mx[GS_GPU], L"%.0f%%") << L"</td><td>"
                  << num(s.mx[GS_GPUT], L"%.0f °C") << L"</td><td>" << num(s.mx[GS_CPUT], L"%.0f °C") << L"</td><td class=\""
                  << (th >= 5 ? L"bad" : L"") << L"\">" << num(th, L"%.0f%%") << L"</td></tr>\n";
            }
            h << L"</table></section>\n";
        }
    }
    h << L"<footer>" << esc(tr(L"Creat cu NimbusMON")) << L" — " NM_URL L"</footer>\n</main></body></html>\n";

    // UTF-8 cu BOM, ca orice editor sa-l deschida corect
    int n = WideCharToMultiByte(CP_UTF8, 0, h.s.c_str(), (int)h.s.size(), nullptr, 0, nullptr, nullptr);
    std::string out = "\xEF\xBB\xBF";
    out.resize(3 + n);
    WideCharToMultiByte(CP_UTF8, 0, h.s.c_str(), (int)h.s.size(), &out[3], n, nullptr, nullptr);
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    bool ok = WriteFile(f, out.data(), (DWORD)out.size(), &w, nullptr) && w == out.size();
    CloseHandle(f);
    return ok;
}
