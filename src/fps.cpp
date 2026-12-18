// Cadrele pe secunda ale jocurilor: o sesiune ETW in timp real cu furnizorii Microsoft-Windows-DXGI si
// Microsoft-Windows-D3D9 (aceleasi surse ca PresentMon). Fiecare Present() al unui lant de afisare e un cadru.
// Merge doar ca administrator; pornita doar cat placa video lucreaza tare (o posibila sesiune de joc).
#include "common.h"
#include "sensors.h"
#include <evntrace.h>
#include <evntcons.h>
#include <map>

namespace {
// {CA11C036-0102-4A2D-A6AD-F03CFED5D3C9}
const GUID kDxgi = {0xca11c036, 0x0102, 0x4a2d, {0xa6, 0xad, 0xf0, 0x3c, 0xfe, 0xd5, 0xd3, 0xc9}};
// {783ACA0A-790E-4D7F-8451-AA850511C6B9}
const GUID kD3d9 = {0x783aca0a, 0x790e, 0x4d7f, {0x84, 0x51, 0xaa, 0x85, 0x05, 0x11, 0xc6, 0xb9}};
const wchar_t kSession[] = L"NimbusMON-Fps";
const size_t MAX_FT = 4000;  // intervale pastrate intre doua citiri, pe lant (peste ~1000 FPS se pierd cateva)

struct Chain {
    LONGLONG last = 0;      // momentul ultimului cadru (QPC)
    uint32_t frames = 0;    // cadre de la ultima citire
    std::vector<float> ft;  // intervalele dintre cadre, ms
};
SRWLOCK lk = SRWLOCK_INIT;
std::map<std::pair<DWORD, uint64_t>, Chain> chains;  // {pid, lantul de afisare}
uint64_t since = 0;
double qpcMs = 0;
TRACEHANDLE ses = 0, cons = INVALID_PROCESSTRACE_HANDLE;
HANDLE thr = nullptr;

struct Props {
    EVENT_TRACE_PROPERTIES p;
    wchar_t name[64];
};
void initProps(Props& pr) {
    ZeroMemory(&pr, sizeof pr);
    pr.p.Wnode.BufferSize = sizeof pr;
    pr.p.Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    pr.p.Wnode.ClientContext = 1;  // QPC
    pr.p.LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
    pr.p.BufferSize = 64;  // KB
    pr.p.MinimumBuffers = 4;
    pr.p.MaximumBuffers = 32;
    pr.p.FlushTimer = 1;  // s
    pr.p.LoggerNameOffset = offsetof(Props, name);
}

void WINAPI onEvent(PEVENT_RECORD e) {
    const auto& h = e->EventHeader;
    USHORT id = h.EventDescriptor.Id;
    bool dxgi = IsEqualGUID(h.ProviderId, kDxgi), d3d9 = IsEqualGUID(h.ProviderId, kD3d9);
    if (!(dxgi && (id == 42 || id == 55)) && !(d3d9 && id == 1)) return;  // Present_Start / PresentMultiplaneOverlay_Start
    // date: pointerul lantului (4 sau 8 octeti, dupa procesul care il trimite), apoi Flags
    size_t ps = (h.Flags & EVENT_HEADER_FLAG_32_BIT_HEADER) ? 4 : 8;
    if (e->UserDataLength < ps + 4) return;
    const BYTE* d = (const BYTE*)e->UserData;
    uint64_t chain = ps == 4 ? *(const uint32_t*)d : *(const uint64_t*)d;
    uint32_t flags = *(const uint32_t*)(d + ps);
    if (dxgi && (flags & 0x1)) return;  // DXGI_PRESENT_TEST: doar intreaba, nu afiseaza
    LONGLONG ts = h.TimeStamp.QuadPart;
    AcquireSRWLockExclusive(&lk);
    Chain& c = chains[{h.ProcessId, chain}];
    if (c.last) {
        float ms = float((ts - c.last) * qpcMs);
        if (ms > 0 && ms < 2000 && c.ft.size() < MAX_FT) c.ft.push_back(ms);  // o pauza mai lunga nu e un cadru
    }
    c.last = ts;
    c.frames++;
    ReleaseSRWLockExclusive(&lk);
}

DWORD WINAPI pump(void*) {
    ProcessTrace(&cons, 1, nullptr, nullptr);  // se intoarce la CloseTrace
    return 0;
}
void stopSession(TRACEHANDLE s) {
    Props pr;
    initProps(pr);
    ControlTraceW(s, s ? nullptr : kSession, &pr.p, EVENT_TRACE_CONTROL_STOP);
}
}  // namespace

bool fpsTraceRunning() { return ses != 0; }

bool fpsTraceStart() {
    if (ses) return true;
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    qpcMs = 1000.0 / double(f.QuadPart);
    stopSession(0);  // ramasa de la o inchidere fortata
    Props pr;
    initProps(pr);
    if (StartTraceW(&ses, kSession, &pr.p) != ERROR_SUCCESS) { ses = 0; return false; }
    // cuvintele cheie "Events" | "Analytic", nivelul Information
    ULONGLONG kw = 0x8000000000000002ull;
    bool a = EnableTraceEx2(ses, &kDxgi, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_INFORMATION, kw, 0, 0, nullptr) == ERROR_SUCCESS;
    bool b = EnableTraceEx2(ses, &kD3d9, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_INFORMATION, kw, 0, 0, nullptr) == ERROR_SUCCESS;
    if (!a && !b) { stopSession(ses); ses = 0; return false; }
    EVENT_TRACE_LOGFILEW lf{};
    lf.LoggerName = const_cast<wchar_t*>(kSession);
    lf.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
    lf.EventRecordCallback = onEvent;
    cons = OpenTraceW(&lf);
    if (cons == INVALID_PROCESSTRACE_HANDLE) { stopSession(ses); ses = 0; return false; }
    AcquireSRWLockExclusive(&lk);
    chains.clear();
    since = GetTickCount64();
    ReleaseSRWLockExclusive(&lk);
    thr = CreateThread(nullptr, 0, pump, nullptr, 0, nullptr);
    return true;
}

void fpsTraceStop() {
    if (!ses) return;
    stopSession(ses);
    ses = 0;
    if (cons != INVALID_PROCESSTRACE_HANDLE) CloseTrace(cons);
    cons = INVALID_PROCESSTRACE_HANDLE;
    if (thr) { WaitForSingleObject(thr, 2000); CloseHandle(thr); thr = nullptr; }
    AcquireSRWLockExclusive(&lk);
    chains.clear();
    ReleaseSRWLockExclusive(&lk);
}

// cadrele de la ultima citire ale jocului: lantul cu cele mai multe cadre al programului din prim-plan,
// iar daca acela n-a afisat nimic, lantul cu cele mai multe cadre dintre toate (un joc pe ecran complet exclusiv)
void fpsTraceTake(DWORD fgPid, FpsSample& out) {
    out = FpsSample();
    AcquireSRWLockExclusive(&lk);
    uint64_t now = GetTickCount64();
    out.secs = (now - since) / 1000.0;
    since = now;
    Chain *best = nullptr, *bestFg = nullptr;
    DWORD bestPid = 0;
    DWORD self = GetCurrentProcessId();
    for (auto& [k, c] : chains) {
        if (k.first == self || !c.frames) continue;
        if (k.first == fgPid && (!bestFg || c.frames > bestFg->frames)) bestFg = &c;
        if (!best || c.frames > best->frames) { best = &c; bestPid = k.first; }
    }
    if (bestFg) { best = bestFg; bestPid = fgPid; }
    if (best) {
        out.pid = bestPid;
        out.frames = best->frames;
        out.ft.swap(best->ft);
    }
    // lanturile fara cadre de la ultima citire dispar (jocul s-a inchis); celelalte o iau de la zero
    for (auto it = chains.begin(); it != chains.end();) {
        if (!it->second.frames) it = chains.erase(it);
        else { it->second.frames = 0; it->second.ft.clear(); ++it; }
    }
    ReleaseSRWLockExclusive(&lk);
}
