// Actiuni de optimizare, toate native (fara PowerShell).
#include "actions.h"
#include "lang.h"
#include "app.h"
#include "lang.h"
#include "sensors.h"
#include "lang.h"
#include <shellapi.h>
#include <powrprof.h>
#include <tlhelp32.h>
#include <winioctl.h>

std::vector<Action*> g_actions;
namespace {
SRWLOCK logLk = SRWLOCK_INIT;
std::vector<LogLine> logLines;
const uint64_t KEEP_RECENT = 2ull * 3600 * 10000000;  // 2 ore in unitati FILETIME
}

void logMsg(const wstring& s, int kind) {
    AcquireSRWLockExclusive(&logLk);
    SYSTEMTIME t; GetLocalTime(&t);
    logLines.push_back({F(L"[%02d:%02d:%02d] ", t.wHour, t.wMinute, t.wSecond) + s, kind});
    if (logLines.size() > 400) logLines.erase(logLines.begin(), logLines.begin() + 100);
    ReleaseSRWLockExclusive(&logLk);
    if (g_main) PostMessageW(g_main, WM_APP_LOG, 0, 0);
}
std::vector<LogLine> logSnapshot() {
    AcquireSRWLockShared(&logLk);
    auto v = logLines;
    ReleaseSRWLockShared(&logLk);
    return v;
}

void startAction(Action* a) {
    if (a->busy.exchange(true)) return;
    logMsg(wstring(L"▶ ") + tr(a->title) + L"…");
    HANDLE h = CreateThread(nullptr, 0, [](void* p) -> DWORD {
        auto* a = (Action*)p;
        a->run();
        a->busy = false;
        if (g_main) PostMessageW(g_main, WM_APP_LOG, 0, 0);
        return 0;
    }, a, 0, nullptr);
    if (h) CloseHandle(h); else a->busy = false;
}

// =================================================================== utilitare
namespace {
uint64_t nowFt() { FILETIME f; GetSystemTimeAsFileTime(&f); return ((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime; }

std::vector<wstring> tempDirs() {
    std::vector<wstring> d;
    wchar_t p[MAX_PATH];
    if (GetTempPathW(MAX_PATH, p)) { wstring s = p; if (s.back() == L'\\') s.pop_back(); d.push_back(s); }
    if (isAdmin() && GetWindowsDirectoryW(p, MAX_PATH)) d.push_back(wstring(p) + L"\\Temp");
    return d;
}

// parcurge recursiv; del=true sterge fisierele vechi si folderele goale
void walk(const wstring& dir, bool del, uint64_t cutoff, uint64_t& bytes, uint64_t& files, uint64_t& failed) {
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        wstring p = dir + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
            walk(p, del, cutoff, bytes, files, failed);
            if (del) RemoveDirectoryW(p.c_str());
            continue;
        }
        uint64_t wt = ((uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
        if (wt >= cutoff) continue;
        uint64_t sz = ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        if (del) {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
            if (!DeleteFileW(p.c_str())) { failed++; continue; }
        }
        bytes += sz; files++;
    } while (FindNextFileW(f, &fd));
    FindClose(f);
}

// ruleaza un program ascuns si trimite iesirea in jurnal
DWORD runCapture(const wstring& cmdline, bool utf16Guess = false) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd, wr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return (DWORD)-1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdOutput = si.hStdError = wr; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    wstring cl = cmdline;
    if (!CreateProcessW(nullptr, &cl[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(rd); CloseHandle(wr);
        logMsg(tr(L"Nu s-a putut porni: ") + cmdline, 2);
        return (DWORD)-1;
    }
    CloseHandle(wr);
    std::string raw;
    char buf[4096]; DWORD n;
    wstring pending, lastProgress;
    auto flush = [&](bool final) {
        // decodare: UTF-16 (sfc) sau pagina OEM
        wstring txt;
        size_t zeros = 0;
        for (size_t i = 1; i < raw.size(); i += 2) zeros += raw[i] == 0;
        bool u16 = utf16Guess || (raw.size() > 8 && zeros > raw.size() / 4);
        size_t use = u16 ? raw.size() & ~1ull : raw.size();
        if (u16) txt.assign((const wchar_t*)raw.data(), use / 2);
        else {
            int len = MultiByteToWideChar(CP_OEMCP, 0, raw.data(), (int)use, nullptr, 0);
            txt.resize(len);
            MultiByteToWideChar(CP_OEMCP, 0, raw.data(), (int)use, &txt[0], len);
        }
        raw.erase(0, use);
        pending += txt;
        size_t pos;
        while ((pos = pending.find_first_of(L"\r\n")) != wstring::npos) {
            wstring line = trim(pending.substr(0, pos));
            bool cr = pending[pos] == L'\r' && (pos + 1 >= pending.size() || pending[pos + 1] != L'\n');
            pending.erase(0, pos + 1);
            line.erase(std::remove(line.begin(), line.end(), L'\0'), line.end());
            if (line.empty()) continue;
            if (cr || line.find(L'%') != wstring::npos) { lastProgress = line; continue; }  // linii de progres
            logMsg(L"  " + line);
        }
        if (final) { if (!trim(pending).empty()) logMsg(L"  " + trim(pending)); if (!lastProgress.empty()) logMsg(L"  " + lastProgress); }
    };
    DWORD lastLog = GetTickCount();
    while (ReadFile(rd, buf, sizeof buf, &n, nullptr) && n) {
        raw.append(buf, n);
        flush(false);
        if (!lastProgress.empty() && GetTickCount() - lastLog > 15000) { logMsg(L"  " + lastProgress); lastLog = GetTickCount(); }
    }
    flush(true);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread); CloseHandle(rd);
    return code;
}

wstring sysExe(const wchar_t* exe) {
    wchar_t p[MAX_PATH]; GetSystemDirectoryW(p, MAX_PATH);
    return L"\"" + wstring(p) + L"\\" + exe + L"\"";
}

Action* mk(const wchar_t* t, const wchar_t* d, const wchar_t* b, bool admin, bool danger,
           std::function<wstring()> confirm, std::function<void()> run) {
    auto* a = new Action;
    a->title = t; a->desc = d; a->button = b; a->admin = admin; a->danger = danger; a->confirm = confirm; a->run = run;
    return a;
}
}  // namespace

// =================================================================== planuri de alimentare
std::vector<PowerPlan> powerPlans() {
    std::vector<PowerPlan> out;
    GUID* act = nullptr;
    PowerGetActiveScheme(nullptr, &act);
    for (ULONG i = 0;; i++) {
        GUID g; DWORD sz = sizeof g;
        if (PowerEnumerate(nullptr, nullptr, nullptr, ACCESS_SCHEME, i, (UCHAR*)&g, &sz) != ERROR_SUCCESS) break;
        wchar_t name[256]; DWORD ns = sizeof name;
        PowerReadFriendlyName(nullptr, &g, nullptr, nullptr, (UCHAR*)name, &ns);
        out.push_back({g, name, act && IsEqualGUID(g, *act)});
    }
    if (act) LocalFree(act);
    return out;
}
void setPowerPlan(const PowerPlan& p) {
    DWORD r = PowerSetActiveScheme(nullptr, &p.guid);
    logMsg(r == ERROR_SUCCESS ? tr(L"✔ Plan activ: ") + p.name : F(tr(L"Eroare la schimbarea planului (%lu)"), r), r ? 2 : 1);
}
void addUltimatePlan() {
    static const GUID ult = {0xe9a42b02, 0xd5df, 0x448d, {0xaa, 0x00, 0x03, 0xf1, 0x47, 0x49, 0xeb, 0x61}};
    for (auto& p : powerPlans())
        if (IsEqualGUID(p.guid, ult) || p.name.find(L"Ultimate") != wstring::npos) { logMsg(tr(L"Planul „Ultimate Performance” există deja."), 1); return; }
    GUID* ng = nullptr;
    DWORD r = PowerDuplicateScheme(nullptr, &ult, &ng);
    if (ng) LocalFree(ng);
    logMsg(r == ERROR_SUCCESS ? tr(L"✔ Plan „Ultimate Performance” adăugat.") : F(tr(L"Eroare (%lu)"), r), r ? 2 : 1);
}

bool killProcess(DWORD pid, wstring& err) {
    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!h) { err = F(tr(L"acces refuzat (cod %lu)"), GetLastError()); return false; }
    bool ok = TerminateProcess(h, 1) != 0;
    if (!ok) err = F(tr(L"cod %lu"), GetLastError());
    CloseHandle(h);
    return ok;
}

// =================================================================== lista de actiuni
void actionsInit() {
    g_actions.push_back(mk(
        L"Curăță fișierele temporare", L"Șterge fișierele temporare mai vechi de 2 ore din %TEMP% (și Windows\\Temp ca Administrator). Fișierele în uz sunt sărite.",
        L"Curăță", false, false,
        [] {
            uint64_t b = 0, f = 0, x = 0, cut = nowFt() - KEEP_RECENT;
            wstring dirs;
            for (auto& d : tempDirs()) { walk(d, false, cut, b, f, x); dirs += L"\n" + d; }
            return F(tr(L"Se vor șterge %llu fișiere temporare (%s) din:"), f, fmtBytes((double)b).c_str()) + dirs + tr(L"\n\nContinui?");
        },
        [] {
            uint64_t b = 0, f = 0, x = 0, cut = nowFt() - KEEP_RECENT;
            for (auto& d : tempDirs()) walk(d, true, cut, b, f, x);
            logMsg(F(tr(L"✔ Eliberat %s (%llu fișiere). %llu fișiere în uz au fost sărite."), fmtBytes((double)b).c_str(), f, x), 1);
        }));
    g_actions.push_back(mk(
        L"Golește Coșul de reciclare", L"Eliberează spațiul ocupat de fișierele șterse. Ireversibil.", L"Golește", false, true,
        [] {
            SHQUERYRBINFO q{sizeof q};
            SHQueryRecycleBinW(nullptr, &q);
            return F(tr(L"Coșul conține %lld elemente (%s).\nȘtergerea este DEFINITIVĂ. Continui?"), q.i64NumItems, fmtBytes((double)q.i64Size).c_str());
        },
        [] {
            SHQUERYRBINFO q{sizeof q};
            SHQueryRecycleBinW(nullptr, &q);
            if (!q.i64NumItems) { logMsg(tr(L"Coșul este deja gol."), 1); return; }
            HRESULT r = SHEmptyRecycleBinW(nullptr, nullptr, SHERB_NOCONFIRMATION | SHERB_NOPROGRESSUI | SHERB_NOSOUND);
            logMsg(SUCCEEDED(r) ? F(tr(L"✔ Coș golit: %lld elemente, %s."), q.i64NumItems, fmtBytes((double)q.i64Size).c_str()) : F(tr(L"Eroare 0x%08lx"), r),
                   SUCCEEDED(r) ? 1 : 2);
        }));
    g_actions.push_back(mk(
        L"Golește cache-ul DNS", L"Rezolvă site-uri care nu se încarcă sau adrese vechi după schimbări de rețea.", L"Golește", false, false, nullptr,
        [] {
            HMODULE m = LoadLibraryExW(L"dnsapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            auto fn = m ? (BOOL(WINAPI*)())GetProcAddress(m, "DnsFlushResolverCache") : nullptr;
            bool ok = fn && fn();
            logMsg(ok ? tr(L"✔ Cache DNS golit.") : tr(L"Nu s-a putut goli cache-ul DNS."), ok ? 1 : 2);
        }));
    g_actions.push_back(mk(
        L"Optimizează SSD-urile (TRIM)", L"Trimite TRIM către toate partițiile de pe SSD, menținând viteza de scriere. HDD-urile nu sunt atinse.",
        L"Rulează TRIM", true, false, nullptr,
        [] {
            DWORD mask = GetLogicalDrives();
            int n = 0;
            for (int i = 0; i < 26; i++) {
                if (!(mask & (1u << i))) continue;
                wchar_t root[4] = {wchar_t(L'A' + i), L':', L'\\', 0};
                if (GetDriveTypeW(root) != DRIVE_FIXED) continue;
                wchar_t vol[8] = {L'\\', L'\\', L'.', L'\\', wchar_t(L'A' + i), L':', 0};
                HANDLE h = CreateFileW(vol, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
                if (h == INVALID_HANDLE_VALUE) continue;
                STORAGE_PROPERTY_QUERY q{StorageDeviceSeekPenaltyProperty, PropertyStandardQuery};
                DEVICE_SEEK_PENALTY_DESCRIPTOR d{}; DWORD ret;
                bool ssd = DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, &d, sizeof d, &ret, nullptr) && !d.IncursSeekPenalty;
                CloseHandle(h);
                if (!ssd) continue;
                logMsg(F(tr(L"TRIM pe %c: …"), L'A' + i));
                DWORD c = runCapture(sysExe(L"defrag.exe") + F(L" %c: /L", L'A' + i));
                logMsg(c == 0 ? F(tr(L"✔ %c: optimizat"), L'A' + i) : F(tr(L"%c: cod %lu"), L'A' + i, c), c ? 2 : 1);
                n++;
            }
            if (!n) logMsg(tr(L"Nu am găsit partiții pe SSD."), 2);
        }));
    g_actions.push_back(mk(
        L"Curăță actualizările Windows vechi", L"DISM StartComponentCleanup: elimină versiunile vechi ale componentelor rămase după actualizări.",
        L"Curăță", true, false, [] { return wstring(tr(L"Durează câteva minute și poate elibera câțiva GB. Continui?")); },
        [] {
            DWORD c = runCapture(sysExe(L"Dism.exe") + L" /Online /Cleanup-Image /StartComponentCleanup /English");
            logMsg(c == 0 ? tr(L"✔ Curățare componente terminată.") : F(tr(L"DISM a returnat %lu"), c), c ? 2 : 1);
        }));
    g_actions.push_back(mk(
        L"Verifică fișierele de sistem (SFC)", L"Caută și repară fișiere Windows corupte (sfc /scannow).", L"Scanează", true, false,
        [] { return wstring(tr(L"Scanarea durează 10–20 de minute. Continui?")); },
        [] {
            DWORD c = runCapture(sysExe(L"sfc.exe") + L" /scannow", true);
            logMsg(c == 0 ? tr(L"✔ SFC terminat.") : F(tr(L"SFC a returnat %lu"), c), c ? 2 : 1);
        }));
    g_actions.push_back(mk(
        L"Repară imaginea Windows (DISM)", L"DISM /RestoreHealth — rulează-l dacă SFC a găsit erori pe care nu le-a putut repara.", L"Repară", true, false,
        [] { return wstring(tr(L"Necesită internet și durează 10–30 de minute. Continui?")); },
        [] {
            DWORD c = runCapture(sysExe(L"Dism.exe") + L" /Online /Cleanup-Image /RestoreHealth /English");
            logMsg(c == 0 ? tr(L"✔ DISM terminat.") : F(tr(L"DISM a returnat %lu"), c), c ? 2 : 1);
        }));
    g_actions.push_back(mk(
        L"Repornește Windows Explorer", L"Util când bara de activități sau desktopul se blochează.", L"Repornește", false, false,
        [] { return wstring(tr(L"Bara de activități și ferestrele File Explorer se vor închide și redeschide. Continui?")); },
        [] {
            HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            PROCESSENTRY32W pe{sizeof pe};
            DWORD sess = 0; ProcessIdToSessionId(GetCurrentProcessId(), &sess);
            for (BOOL ok = Process32FirstW(s, &pe); ok; ok = Process32NextW(s, &pe)) {
                DWORD ps = 0;
                if (_wcsicmp(pe.szExeFile, L"explorer.exe") || !ProcessIdToSessionId(pe.th32ProcessID, &ps) || ps != sess) continue;
                HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                if (h) { TerminateProcess(h, 1); CloseHandle(h); }
            }
            CloseHandle(s);
            Sleep(1500);
            if (!FindWindowW(L"Shell_TrayWnd", nullptr)) ShellExecuteW(nullptr, L"open", L"explorer.exe", nullptr, nullptr, SW_SHOWNORMAL);
            logMsg(tr(L"✔ Explorer repornit."), 1);
        }));
    g_actions.push_back(mk(
        L"Aplicații la pornire (Setări Windows)", L"Deschide pagina Windows pentru aplicațiile de la pornire. Le poți dezactiva și direct din tabul Sistem.",
        L"Deschide", false, false, nullptr,
        [] { ShellExecuteW(nullptr, L"open", L"ms-settings:startupapps", nullptr, nullptr, SW_SHOWNORMAL); logMsg(tr(L"Am deschis Setări → Aplicații la pornire."), 1); }));
    g_actions.push_back(mk(
        L"Curățarea discului (Windows)", L"Deschide utilitarul Windows pentru cache-uri, miniaturi, jurnale etc.", L"Deschide", false, false, nullptr,
        [] { ShellExecuteW(nullptr, L"open", L"cleanmgr.exe", nullptr, nullptr, SW_SHOWNORMAL); logMsg(tr(L"Am deschis Curățarea discului."), 1); }));
}
