// Sesiunile de joc: o sesiune incepe cand placa video lucreaza tare (>= 50%) un minut fara pauza si se termina
// dupa 2 minute de incarcare mica (< 25%). Pe durata ei se aduna media si maximul pentru procesor, placa video,
// temperaturi, consum si memorie, plus cat timp si-a redus placa video frecventa din cauza temperaturii sau a
// limitei de consum. Jocul e programul aflat cel mai des in prim-plan. Sesiunile mai scurte de 5 minute nu
// se pastreaza. Ultimele 20 se salveaza in %APPDATA%\NimbusMON\games.txt.
// Cadrele pe secunda (doar ca administrator, fps.cpp): media si "1% low" = FPS-ul celui mai lent 1% din cadre,
// dintr-o histograma a intervalelor dintre cadre (pasi de 0,25 ms pana la 250 ms).
#include "sensors.h"
#include <cstdio>
#include <ctime>
#include <map>

namespace {
const float HI = 50, LO = 25;
const uint64_t START_MS = 60000, END_MS = 120000, MIN_SEC = 300;
const size_t KEEP = 20;
const int FT_N = 1000;  // histograma: FT_N pasi de 0,25 ms + unul pentru tot ce e mai lung

struct Acc {
    double sum[GS_N] = {};
    int n[GS_N] = {};
    float mx[GS_N];
    int thermal = 0, power = 0, known = 0, secs = 0;
    uint64_t frames = 0;
    double ftSum = 0;
    uint32_t ftH[FT_N + 1] = {};
    Acc() { for (auto& m : mx) m = -INFINITY; }
    void addFrames(const FpsSample* f) {
        if (!f) return;
        for (float ms : f->ft) { frames++; ftSum += ms; ftH[std::min(FT_N, int(ms * 4))]++; }
    }
    float fpsAvg() const { return frames >= 30 && ftSum > 0 ? float(frames * 1000.0 / ftSum) : NAN; }
    float fpsLow() const {
        if (frames < 100) return NAN;
        uint64_t need = (frames + 99) / 100, n = 0;
        for (int i = FT_N; i >= 0; i--) {
            n += ftH[i];
            if (n >= need) return 1000.f / ((i + 0.5f) / 4);
        }
        return NAN;
    }
    void add(const float* v, bool det, unsigned long long thr) {
        for (int i = 0; i < GS_N; i++) {
            if (std::isnan(v[i])) continue;
            sum[i] += v[i]; n[i]++; mx[i] = std::max(mx[i], v[i]);
        }
        secs++;
        if (det) {
            known++;
            if (thr & (0x8 | 0x20 | 0x40)) thermal++;
            else if (thr & (0x4 | 0x80)) power++;
        }
    }
    void merge(const Acc& o) {
        for (int i = 0; i < GS_N; i++) { sum[i] += o.sum[i]; n[i] += o.n[i]; mx[i] = std::max(mx[i], o.mx[i]); }
        thermal += o.thermal; power += o.power; known += o.known; secs += o.secs;
        frames += o.frames; ftSum += o.ftSum;
        for (int i = 0; i <= FT_N; i++) ftH[i] += o.ftH[i];
    }
};

struct Tracker {
    bool active = false;
    uint64_t hiSince = 0, loSince = 0, lastFg = 0;
    int64_t startUnix = 0;
    Acc main, pending;  // pending = perioada de incarcare mica de la final (nu intra daca sesiunea se termina)
    std::map<std::wstring, int> fg;
} T;

std::wstring foregroundExe() {
    HWND w = GetForegroundWindow();
    DWORD pid = 0;
    if (!w || !GetWindowThreadProcessId(w, &pid) || !pid || pid == GetCurrentProcessId()) return L"";
    std::wstring r;
    if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        wchar_t buf[MAX_PATH]; DWORD n = MAX_PATH;
        if (QueryFullProcessImageNameW(p, 0, buf, &n)) { r = buf; r = r.substr(r.find_last_of(L'\\') + 1); }
        CloseHandle(p);
    }
    if (!_wcsicmp(r.c_str(), L"explorer.exe") || !_wcsicmp(r.c_str(), L"ShellExperienceHost.exe")) return L"";
    return r;
}

GameSession finish(const Acc& a, int64_t start, const std::map<std::wstring, int>& fg) {
    GameSession s;
    s.start = start; s.dur = a.secs;
    int best = 0;
    for (auto& [k, v] : fg) if (v > best) { best = v; s.exe = k; }
    for (int i = 0; i < GS_N; i++) { s.avg[i] = a.n[i] ? float(a.sum[i] / a.n[i]) : NAN; s.mx[i] = a.n[i] ? a.mx[i] : NAN; }
    s.thermalSec = a.thermal; s.powerSec = a.power; s.knownSec = a.known;
    s.fpsAvg = a.fpsAvg(); s.fpsLow = a.fpsLow();
    return s;
}
}  // namespace

// apelata o data pe secunda din bucla senzorilor, sub lock-ul exclusiv; true = s-a incheiat o sesiune
bool Sensors::gameHot() { return T.active || T.hiSince; }

bool Sensors::gameTick(const float* v, bool detailed, unsigned long long thr, uint64_t now, const FpsSample* fps) {
    float gpu = v[GS_GPU];
    bool hi = !std::isnan(gpu) && gpu >= HI, lo = std::isnan(gpu) || gpu < LO;
    // jocul: programul din prim-plan, verificat la 10 secunde
    if ((T.active || T.hiSince) && now - T.lastFg >= 10000) {
        T.lastFg = now;
        std::wstring e = foregroundExe();
        if (!e.empty()) T.fg[e]++;
    }
    if (!T.active) {
        if (!hi) { T.hiSince = 0; T.main = Acc(); T.fg.clear(); return false; }
        if (!T.hiSince) { T.hiSince = now; T.startUnix = _time64(nullptr); T.lastFg = 0; }
        T.main.add(v, detailed, thr);
        T.main.addFrames(fps);
        if (now - T.hiSince >= START_MS) { T.active = true; T.loSince = 0; T.pending = Acc(); }
    } else {
        if (lo) {
            if (!T.loSince) T.loSince = now;
            T.pending.add(v, detailed, thr);
            T.pending.addFrames(fps);
            if (now - T.loSince >= END_MS) {
                bool keep = (uint64_t)T.main.secs >= MIN_SEC;
                if (keep) {
                    games.insert(games.begin(), finish(T.main, T.startUnix, T.fg));
                    if (games.size() > KEEP) games.resize(KEEP);
                }
                T = Tracker();
                gameActive = false;
                return keep;
            }
        } else {
            if (T.loSince) { T.main.merge(T.pending); T.pending = Acc(); T.loSince = 0; }
            T.main.add(v, detailed, thr);
            T.main.addFrames(fps);
        }
    }
    gameActive = T.active;
    if (T.active) curGame = finish(T.main, T.startUnix, T.fg);
    return false;
}

void Sensors::loadGames() {
    games.clear();
    FILE* f = nullptr;
    if (gamesPath.empty() || _wfopen_s(&f, gamesPath.c_str(), L"rt, ccs=UTF-8") || !f) return;
    wchar_t line[1024];
    while (fgetws(line, 1024, f) && games.size() < KEEP) {
        GameSession s;
        wchar_t* ctx = nullptr;
        wchar_t* t = wcstok_s(line, L"\t\r\n", &ctx);
        int k = 0;
        bool ok = true;
        for (; t; t = wcstok_s(nullptr, L"\t\r\n", &ctx), k++) {
            if (k == 0) s.start = _wcstoi64(t, nullptr, 10);
            else if (k == 1) s.dur = _wtoi(t);
            else if (k == 2) s.exe = wcscmp(t, L"-") ? t : L"";
            else if (k == 3) s.thermalSec = _wtoi(t);
            else if (k == 4) s.powerSec = _wtoi(t);
            else if (k == 5) s.knownSec = _wtoi(t);
            else if (k < 6 + GS_N) s.avg[k - 6] = (float)wcstod(t, nullptr);
            else if (k < 6 + 2 * GS_N) s.mx[k - 6 - GS_N] = (float)wcstod(t, nullptr);
            else if (k == 6 + 2 * GS_N) s.fpsAvg = (float)wcstod(t, nullptr);
            else if (k == 7 + 2 * GS_N) s.fpsLow = (float)wcstod(t, nullptr);
        }
        if (k != 6 + 2 * GS_N && k != 8 + 2 * GS_N) ok = false;  // fara FPS: sesiunile dinainte de 1.18.0
        if (ok && s.start > 0) games.push_back(s);
    }
    fclose(f);
}

void Sensors::saveGames() {
    if (gamesPath.empty()) return;
    std::wstring tmp = gamesPath + L".tmp";
    FILE* f = nullptr;
    if (_wfopen_s(&f, tmp.c_str(), L"wt, ccs=UTF-8") || !f) return;
    for (auto& s : games) {
        fwprintf(f, L"%lld\t%d\t%ls\t%d\t%d\t%d", (long long)s.start, s.dur, s.exe.empty() ? L"-" : s.exe.c_str(), s.thermalSec, s.powerSec, s.knownSec);
        for (int i = 0; i < GS_N; i++) fwprintf(f, L"\t%.2f", s.avg[i]);
        for (int i = 0; i < GS_N; i++) fwprintf(f, L"\t%.2f", s.mx[i]);
        fwprintf(f, L"\t%.1f\t%.1f", s.fpsAvg, s.fpsLow);
        fwprintf(f, L"\n");
    }
    fclose(f);
    MoveFileExW(tmp.c_str(), gamesPath.c_str(), MOVEFILE_REPLACE_EXISTING);
}
