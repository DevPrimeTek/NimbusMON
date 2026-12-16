// Trafic de retea pe proces: o sesiune ETW in timp real cu furnizorul Microsoft-Windows-Kernel-Network
// (acelasi pe care il foloseste Monitorul de resurse). Merge doar ca administrator; pornita doar cat
// e deschis tabul Procese.
#include "common.h"
#include <evntrace.h>
#include <evntcons.h>
#include <map>

namespace {
// {7DD42A49-5329-4832-8DFD-43D979153A88}
const GUID kNetProvider = {0x7dd42a49, 0x5329, 0x4832, {0x8d, 0xfd, 0x43, 0xd9, 0x79, 0x15, 0x3a, 0x88}};
const wchar_t kSession[] = L"NimbusMON-Net";

SRWLOCK lk = SRWLOCK_INIT;
std::map<DWORD, std::pair<uint64_t, uint64_t>> acc;  // pid -> {primit, trimis} de la ultima citire
uint64_t accSince = 0;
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
    pr.p.MaximumBuffers = 16;
    pr.p.FlushTimer = 1;  // s
    pr.p.LoggerNameOffset = offsetof(Props, name);
}

void WINAPI onEvent(PEVENT_RECORD e) {
    if (!IsEqualGUID(e->EventHeader.ProviderId, kNetProvider) || e->UserDataLength < 8) return;
    int dir;  // 0 primit, 1 trimis
    switch (e->EventHeader.EventDescriptor.Id) {
        case 10: case 26: case 42: case 58: dir = 1; break;  // TCP/UDP, IPv4/IPv6, trimis
        case 11: case 27: case 43: case 59: dir = 0; break;  // ... primit
        default: return;
    }
    const BYTE* d = (const BYTE*)e->UserData;
    DWORD pid = *(const DWORD*)d, size = *(const DWORD*)(d + 4);
    AcquireSRWLockExclusive(&lk);
    auto& a = acc[pid];
    (dir ? a.second : a.first) += size;
    ReleaseSRWLockExclusive(&lk);
}

DWORD WINAPI pump(void*) {
    ProcessTrace(&cons, 1, nullptr, nullptr);  // se intoarce la CloseTrace
    return 0;
}
}  // namespace

bool netTraceRunning() { return ses != 0; }

bool netTraceStart() {
    if (ses) return true;
    Props pr;
    initProps(pr);
    ControlTraceW(0, kSession, &pr.p, EVENT_TRACE_CONTROL_STOP);  // ramasa de la o inchidere fortata
    initProps(pr);
    if (StartTraceW(&ses, kSession, &pr.p) != ERROR_SUCCESS) { ses = 0; return false; }
    if (EnableTraceEx2(ses, &kNetProvider, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_VERBOSE, 0x30 /*IPv4|IPv6*/, 0, 0, nullptr) != ERROR_SUCCESS) {
        initProps(pr);
        ControlTraceW(ses, nullptr, &pr.p, EVENT_TRACE_CONTROL_STOP);
        ses = 0;
        return false;
    }
    EVENT_TRACE_LOGFILEW lf{};
    lf.LoggerName = const_cast<wchar_t*>(kSession);
    lf.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
    lf.EventRecordCallback = onEvent;
    cons = OpenTraceW(&lf);
    if (cons == INVALID_PROCESSTRACE_HANDLE) {
        initProps(pr);
        ControlTraceW(ses, nullptr, &pr.p, EVENT_TRACE_CONTROL_STOP);
        ses = 0;
        return false;
    }
    AcquireSRWLockExclusive(&lk);
    acc.clear();
    accSince = GetTickCount64();
    ReleaseSRWLockExclusive(&lk);
    thr = CreateThread(nullptr, 0, pump, nullptr, 0, nullptr);
    return true;
}

void netTraceStop() {
    if (!ses) return;
    Props pr;
    initProps(pr);
    ControlTraceW(ses, nullptr, &pr.p, EVENT_TRACE_CONTROL_STOP);
    ses = 0;
    if (cons != INVALID_PROCESSTRACE_HANDLE) CloseTrace(cons);
    cons = INVALID_PROCESSTRACE_HANDLE;
    if (thr) { WaitForSingleObject(thr, 2000); CloseHandle(thr); thr = nullptr; }
}

// octetii pe proces de la ultima citire, transformati in octeti/s
void netTraceTake(std::map<DWORD, std::pair<float, float>>& out) {
    out.clear();
    AcquireSRWLockExclusive(&lk);
    uint64_t now = GetTickCount64();
    double s = (now - accSince) / 1000.0;
    if (s > 0.2) {
        for (auto& [pid, a] : acc) out[pid] = {float(a.first / s), float(a.second / s)};
        acc.clear();
        accSince = now;
    }
    ReleaseSRWLockExclusive(&lk);
}
