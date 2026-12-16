// Restarturile si erorile grave din jurnalul "System" al Windows (ultimele 30 de zile), pentru tabul Sistem
// si pagina "Ce poti optimiza": opriri neasteptate, ecrane albastre, driverul placii video care a cazut,
// erori hardware (WHEA) si restarturile cerute de cineva (utilizatorul, actualizarile Windows, alt program).
// Se citeste doar cu API-ul de jurnal al Windows (wevtapi), fara drepturi de administrator.
#include "sensors.h"
#include <winevt.h>
#include <algorithm>

namespace {
// numele celor mai dese coduri de ecran albastru
const wchar_t* bugName(uint32_t c) {
    switch (c) {
        case 0x0A: return L"IRQL_NOT_LESS_OR_EQUAL";
        case 0x19: return L"BAD_POOL_HEADER";
        case 0x1A: return L"MEMORY_MANAGEMENT";
        case 0x1E: return L"KMODE_EXCEPTION_NOT_HANDLED";
        case 0x3B: return L"SYSTEM_SERVICE_EXCEPTION";
        case 0x50: return L"PAGE_FAULT_IN_NONPAGED_AREA";
        case 0x7A: return L"KERNEL_DATA_INPAGE_ERROR";
        case 0x7E: return L"SYSTEM_THREAD_EXCEPTION_NOT_HANDLED";
        case 0x9F: return L"DRIVER_POWER_STATE_FAILURE";
        case 0xC2: return L"BAD_POOL_CALLER";
        case 0xD1: return L"DRIVER_IRQL_NOT_LESS_OR_EQUAL";
        case 0xEF: return L"CRITICAL_PROCESS_DIED";
        case 0x101: return L"CLOCK_WATCHDOG_TIMEOUT";
        case 0x116: return L"VIDEO_TDR_FAILURE";
        case 0x124: return L"WHEA_UNCORRECTABLE_ERROR";
        case 0x133: return L"DPC_WATCHDOG_VIOLATION";
        case 0x139: return L"KERNEL_SECURITY_CHECK_FAILURE";
        case 0x154: return L"UNEXPECTED_STORE_EXCEPTION";
        case 0x1E2: return L"CRITICAL_STRUCTURE_CORRUPTION";
    }
    return nullptr;
}
std::wstring bugText(uint32_t c) {
    const wchar_t* n = bugName(c);
    return n ? F(L"0x%X  %s", c, n) : F(L"0x%X", c);
}
uint64_t varU(const EVT_VARIANT& v) {
    switch (v.Type) {
        case EvtVarTypeByte: return v.ByteVal;
        case EvtVarTypeUInt16: return v.UInt16Val;
        case EvtVarTypeUInt32: case EvtVarTypeHexInt32: return v.UInt32Val;
        case EvtVarTypeUInt64: case EvtVarTypeHexInt64: return v.UInt64Val;
        case EvtVarTypeString: return v.StringVal ? wcstoull(v.StringVal, nullptr, 0) : 0;
    }
    return 0;
}
std::wstring varS(const EVT_VARIANT& v) { return v.Type == EvtVarTypeString && v.StringVal ? v.StringVal : L""; }
std::wstring lower(std::wstring s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }
}  // namespace

std::vector<SysEvent> readSysEvents(int days) {
    std::vector<SysEvent> out;
    std::wstring q = F(L"*[System[((Provider[@Name='Microsoft-Windows-Kernel-Power'] and EventID=41)"
                       L" or (Provider[@Name='Microsoft-Windows-WER-SystemErrorReporting'] and EventID=1001)"
                       L" or (Provider[@Name='Display'] and EventID=4101)"
                       L" or (Provider[@Name='Microsoft-Windows-WHEA-Logger'] and (Level=1 or Level=2))"
                       L" or (Provider[@Name='User32'] and EventID=1074))"
                       L" and TimeCreated[timediff(@SystemTime) <= %llu]]]", (unsigned long long)days * 86400000ull);
    EVT_HANDLE h = EvtQuery(nullptr, L"System", q.c_str(), EvtQueryChannelPath | EvtQueryReverseDirection);
    if (!h) return out;
    LPCWSTR paths[] = {L"Event/System/Provider/@Name", L"Event/System/EventID", L"Event/System/TimeCreated/@SystemTime",
                       L"Event/EventData/Data[@Name='param1']", L"Event/EventData/Data[@Name='param5']",
                       L"Event/EventData/Data[@Name='BugcheckCode']"};  // dupa nume: pozitia (Data[1]) nu e acceptata aici
    EVT_HANDLE ctx = EvtCreateRenderContext(6, paths, EvtRenderContextValues);
    std::vector<BYTE> buf(8192);
    EVT_HANDLE ev[32];
    DWORD got = 0;
    while (ctx && out.size() < 200 && EvtNext(h, 32, ev, 2000, 0, &got)) {
        for (DWORD i = 0; i < got; i++) {
            DWORD used = 0, n = 0;
            if (!EvtRender(ctx, ev[i], EvtRenderEventValues, (DWORD)buf.size(), buf.data(), &used, &n)) {
                if (GetLastError() == ERROR_INSUFFICIENT_BUFFER) { buf.resize(used + 256); EvtRender(ctx, ev[i], EvtRenderEventValues, (DWORD)buf.size(), buf.data(), &used, &n); }
            }
            EvtClose(ev[i]);
            if (n < 6) continue;
            auto* v = (EVT_VARIANT*)buf.data();
            std::wstring prov = varS(v[0]);
            int id = (int)varU(v[1]);
            SysEvent e;
            e.time = v[2].Type == EvtVarTypeFileTime ? v[2].FileTimeVal : 0;
            if (prov == L"Microsoft-Windows-Kernel-Power") {
                uint32_t code = (uint32_t)varU(v[5]);  // BugcheckCode: nenul = a fost un ecran albastru
                e.kind = code ? EV_BSOD : EV_CRASH;
                if (code) e.detail = bugText(code);
                e.fromPower = true;
            } else if (prov == L"Microsoft-Windows-WER-SystemErrorReporting") {
                e.kind = EV_BSOD;
                e.detail = bugText((uint32_t)wcstoul(varS(v[3]).c_str(), nullptr, 16));  // "0x0000009f (0x..., ...)"
            } else if (prov == L"Display") {
                e.kind = EV_GPU;
            } else if (prov == L"Microsoft-Windows-WHEA-Logger") {
                e.kind = EV_HW;
            } else {  // User32 1074: "C:\...\proces.exe (PC)"
                std::wstring p = varS(v[3]);
                size_t par = p.find(L" ("); if (par != std::wstring::npos) p.resize(par);
                size_t sl = p.find_last_of(L"\\/"); std::wstring exe = sl == std::wstring::npos ? p : p.substr(sl + 1);
                std::wstring le = lower(exe);
                if (le == L"trustedinstaller.exe" || le.rfind(L"mouso", 0) == 0 || le.rfind(L"monotification", 0) == 0 || le == L"usoclient.exe" ||
                    le == L"wuauclt.exe" || le == L"musnotification.exe" || le == L"musnotifyicon.exe")
                    e.kind = EV_UPDATE;
                else if (le == L"startmenuexperiencehost.exe" || le == L"winlogon.exe" || le == L"explorer.exe" || le == L"shellexperiencehost.exe")
                    e.kind = EV_USER;
                else { e.kind = EV_OTHER; e.detail = exe; }
                std::wstring t = lower(varS(v[4]));
                e.powerOff = t.find(L"restart") == std::wstring::npos && !t.empty();
            }
            (void)id;
            out.push_back(std::move(e));
        }
    }
    if (ctx) EvtClose(ctx);
    EvtClose(h);
    // jurnalul nu le intoarce mereu in ordine stricta: cele mai noi primele
    std::stable_sort(out.begin(), out.end(), [](const SysEvent& a, const SysEvent& b) { return a.time > b.time; });
    // Kernel-Power 41 cu cod de ecran albastru se dubleaza cu evenimentul 1001 (scris dupa repornire): il pastram doar pe 1001
    std::vector<SysEvent> res;
    for (size_t i = 0; i < out.size(); i++) {
        if (out[i].fromPower && out[i].kind == EV_BSOD) {
            bool dup = false;
            for (auto& o : out) if (!o.fromPower && o.kind == EV_BSOD && o.time >= out[i].time && o.time - out[i].time < 60ull * 60 * 10000000) dup = true;
            if (dup) continue;
        }
        // acelasi restart scris de doua programe (ex. Windows Update) la cateva minute distanta: ramane unul
        if (!res.empty() && out[i].kind >= EV_UPDATE && res.back().kind == out[i].kind && res.back().time >= out[i].time &&
            res.back().time - out[i].time < 10ull * 60 * 10000000) continue;
        res.push_back(std::move(out[i]));
    }
    return res;
}
