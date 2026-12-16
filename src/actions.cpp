// Inchiderea unui proces (tabul Procese) si eliberarea memoriei (tabul CPU & RAM).
// Restul actiunilor de optimizare s-au mutat in NimbusCHK.
#include "actions.h"
#include "lang.h"
#include <tlhelp32.h>

bool killProcess(DWORD pid, wstring& err) {
    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!h) { err = F(tr(L"acces refuzat (cod %lu)"), GetLastError()); return false; }
    bool ok = TerminateProcess(h, 1) != 0;
    if (!ok) err = F(tr(L"cod %lu"), GetLastError());
    CloseHandle(h);
    return ok;
}
namespace {
int64_t usedNow() {
    MEMORYSTATUSEX m{sizeof m};
    GlobalMemoryStatusEx(&m);
    return int64_t(m.ullTotalPhys - m.ullAvailPhys);
}

// cache-ul din memorie (lista "standby"): NtSetSystemInformation(SystemMemoryListInformation, MemoryPurgeStandbyList)
bool purgeStandby() {
    HANDLE tok;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) return false;
    TOKEN_PRIVILEGES tp{1};
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    bool ok = LookupPrivilegeValueW(nullptr, L"SeProfileSingleProcessPrivilege", &tp.Privileges[0].Luid) &&
              AdjustTokenPrivileges(tok, FALSE, &tp, 0, nullptr, nullptr) && GetLastError() == ERROR_SUCCESS;
    CloseHandle(tok);
    if (!ok) return false;
    using NtSet = LONG(WINAPI*)(int, void*, ULONG);
    auto fn = (NtSet)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtSetSystemInformation");
    int cmd = 4;  // MemoryPurgeStandbyList
    return fn && fn(80 /*SystemMemoryListInformation*/, &cmd, sizeof cmd) >= 0;
}
}  // namespace

RamCleanResult freeRam(const std::vector<DWORD>& protect) {
    // procese de sistem si cele care ar sacadat imaginea sau sunetul daca le golim memoria
    static const wchar_t* never[] = {L"System", L"Registry", L"Memory Compression", L"smss.exe", L"csrss.exe", L"wininit.exe",
                                     L"winlogon.exe", L"lsass.exe", L"services.exe", L"dwm.exe", L"audiodg.exe", L"fontdrvhost.exe"};
    RamCleanResult r;
    int64_t before = usedNow();
    DWORD self = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{sizeof pe};
        for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
            DWORD pid = pe.th32ProcessID;
            if (pid <= 4 || pid == self) continue;
            bool skip = std::find(protect.begin(), protect.end(), pid) != protect.end();
            for (auto n : never) if (!_wcsicmp(pe.szExeFile, n)) skip = true;
            if (skip) { r.skipped++; continue; }
            HANDLE h = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!h) continue;  // fara drepturi (alt utilizator, proces protejat)
            if (SetProcessWorkingSetSizeEx(h, (SIZE_T)-1, (SIZE_T)-1, 0)) r.trimmed++;
            CloseHandle(h);
        }
        CloseHandle(snap);
    }
    r.cachePurged = isAdmin() && purgeStandby();
    Sleep(1500);  // paginile golite ajung in listele de memorie disponibila
    r.freed = std::max<int64_t>(0, before - usedNow());
    return r;
}