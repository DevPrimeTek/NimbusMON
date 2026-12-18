// Colectare date live: PDH (CPU, disc, termic), NVML (GPU NVIDIA), IP Helper (retea),
// NtQuerySystemInformation (procese), WinHTTP (LibreHardwareMonitor optional).
#include "sensors.h"
#include "lang.h"
#include <pdh.h>
#include <pdhmsg.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <winhttp.h>
#include <winternl.h>
#include <d3dkmthk.h>
#include <wbemidl.h>
#include <winioctl.h>
#include <setupapi.h>
#include <batclass.h>
#include <tlhelp32.h>
#include <map>

Sensors g_sens;

bool isAdmin() {
    static int cached = -1;
    if (cached < 0) {
        HANDLE tok; TOKEN_ELEVATION e{}; DWORD sz;
        cached = 0;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) {
            if (GetTokenInformation(tok, TokenElevation, &e, sizeof e, &sz)) cached = e.TokenIsElevated ? 1 : 0;
            CloseHandle(tok);
        }
    }
    return cached == 1;
}

// =================================================================== NVML
namespace {
typedef int nvret;
typedef struct nvmlDevice_st* nvdev;
struct NvUtil { unsigned gpu, memory; };
struct NvMem { unsigned long long total, free, used; };

struct Nvml {
    HMODULE dll = nullptr; nvdev dev = nullptr; bool ok = false;
    nvret (*Init)();
    nvret (*Handle)(unsigned, nvdev*);
    nvret (*Name)(nvdev, char*, unsigned);
    nvret (*Temp)(nvdev, int, unsigned*);
    nvret (*Util)(nvdev, NvUtil*);
    nvret (*Mem)(nvdev, NvMem*);
    nvret (*Power)(nvdev, unsigned*);
    nvret (*Limit)(nvdev, unsigned*);
    nvret (*Fan)(nvdev, unsigned*);
    nvret (*Clock)(nvdev, int, unsigned*);
    nvret (*MaxClock)(nvdev, int, unsigned*);
    nvret (*PState)(nvdev, int*);
    nvret (*Throttle)(nvdev, unsigned long long*);
    nvret (*Driver)(char*, unsigned);
    nvret (*PcieGen)(nvdev, unsigned*);
    nvret (*PcieW)(nvdev, unsigned*);
    template <class Fn> void get(Fn& f, const char* n) { f = (Fn)GetProcAddress(dll, n); }
    wstring name, driver; float maxClock = NAN; int gen = 0, width = 0;

    void init() {
        dll = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll) dll = LoadLibraryW(L"C:\\Program Files\\NVIDIA Corporation\\NVSMI\\nvml.dll");
        if (!dll) return;
        get(Init, "nvmlInit_v2"); get(Handle, "nvmlDeviceGetHandleByIndex_v2"); get(Name, "nvmlDeviceGetName");
        get(Temp, "nvmlDeviceGetTemperature"); get(Util, "nvmlDeviceGetUtilizationRates");
        get(Mem, "nvmlDeviceGetMemoryInfo"); get(Power, "nvmlDeviceGetPowerUsage");
        get(Limit, "nvmlDeviceGetEnforcedPowerLimit"); get(Fan, "nvmlDeviceGetFanSpeed");
        get(Clock, "nvmlDeviceGetClockInfo"); get(MaxClock, "nvmlDeviceGetMaxClockInfo");
        get(PState, "nvmlDeviceGetPerformanceState"); get(Throttle, "nvmlDeviceGetCurrentClocksThrottleReasons");
        get(Driver, "nvmlSystemGetDriverVersion"); get(PcieGen, "nvmlDeviceGetCurrPcieLinkGeneration");
        get(PcieW, "nvmlDeviceGetCurrPcieLinkWidth");
        if (!Init || !Handle || Init() != 0 || Handle(0, &dev) != 0) return;
        char buf[96] = {};
        if (Name && Name(dev, buf, sizeof buf) == 0) name = utf8(buf);
        if (Driver && Driver(buf, sizeof buf) == 0) driver = utf8(buf);
        unsigned v;
        if (MaxClock && MaxClock(dev, 0, &v) == 0) maxClock = (float)v;
        ok = true;
    }
    void shutdown() {
        if (!dll) return;
        if (ok) { auto sd = (nvret(*)())GetProcAddress(dll, "nvmlShutdown"); if (sd) sd(); }
        FreeLibrary(dll);
        dll = nullptr; dev = nullptr; ok = false;
    }
    void read(GpuInfo& g) {
        if (!ok) return;
        g.ok = true; g.detailed = true; g.name = name; g.driver = driver; g.clockGrMax = maxClock;
        unsigned v; NvUtil u; NvMem m; int ps; unsigned long long t;
        if (Temp && Temp(dev, 0, &v) == 0) g.temp = (float)v;
        if (Util && Util(dev, &u) == 0) { g.util = (float)u.gpu; g.memUtil = (float)u.memory; }
        if (Mem && Mem(dev, &m) == 0) { g.memUsedMB = m.used / 1048576.f; g.memTotalMB = m.total / 1048576.f; }
        if (Power && Power(dev, &v) == 0) g.powerW = v / 1000.f;
        if (Limit && Limit(dev, &v) == 0) g.powerLimitW = v / 1000.f;
        if (Fan && Fan(dev, &v) == 0) g.fan = (float)v;
        if (Clock && Clock(dev, 0, &v) == 0) g.clockGr = (float)v;
        if (Clock && Clock(dev, 2, &v) == 0) g.clockMem = (float)v;
        if (PState && PState(dev, &ps) == 0) g.pstate = ps;
        if (Throttle && Throttle(dev, &t) == 0) g.throttle = t;
        if (PcieGen && PcieGen(dev, &v) == 0) g.pcieGen = v;
        if (PcieW && PcieW(dev, &v) == 0) g.pcieWidth = v;
    }
} nv;

// NVML ruleaza intr-un proces auxiliar (NimbusMON.exe /nvml <pid>) cat timp fereastra principala e
// deschisa; la inchidere procesul e oprit si toata memoria NVML (~20 MB) este eliberata.
struct NvPod {
    volatile LONG seq; int ok;
    float temp, util, memUtil, memUsedMB, memTotalMB, powerW, powerLimitW, fan, clockGr, clockGrMax, clockMem;
    int pstate, pcieGen, pcieWidth; unsigned long long throttle;
    wchar_t name[96], driver[32];
};
wstring nvMapName(DWORD pid) { return F(L"Local\\NimbusMONNvml%lu", pid); }

struct NvClient {
    HANDLE proc = nullptr, map = nullptr; NvPod* view = nullptr;
    bool running() const { return proc != nullptr; }
    void start() {
        if (proc) return;
        map = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(NvPod), nvMapName(GetCurrentProcessId()).c_str());
        if (!map) return;
        view = (NvPod*)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(NvPod));
        if (!view) { CloseHandle(map); map = nullptr; return; }
        memset((void*)view, 0, sizeof(NvPod));
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        wstring cl = F(L"\"%s\" /nvml %lu", exe, GetCurrentProcessId());
        STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
        if (CreateProcessW(exe, &cl[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread); proc = pi.hProcess;
        } else stop();
    }
    void stop() {
        if (proc) { TerminateProcess(proc, 0); WaitForSingleObject(proc, 1000); CloseHandle(proc); proc = nullptr; }
        if (view) { UnmapViewOfFile(view); view = nullptr; }
        if (map) { CloseHandle(map); map = nullptr; }
    }
    bool read(GpuInfo& g) {
        if (!view) return false;
        NvPod p;
        for (int tries = 0; tries < 4; tries++) {
            LONG s1 = view->seq;
            if (s1 & 1) { Sleep(1); continue; }
            memcpy(&p, (const void*)view, sizeof p);
            if (view->seq == s1) { if (!p.ok) return false; goto got; }
        }
        return false;
    got:
        g.ok = true; g.detailed = true;
        g.name = p.name; g.driver = p.driver;
        // NVML poate lipsi pe unele valori (ex. sarcina pe unele placi de laptop): pastreaza ce a citit D3DKMT
        auto put = [](float& d, float s) { if (!std::isnan(s)) d = s; };
        put(g.temp, p.temp); put(g.util, p.util); put(g.memUtil, p.memUtil); put(g.memUsedMB, p.memUsedMB); put(g.memTotalMB, p.memTotalMB);
        put(g.powerW, p.powerW); put(g.powerLimitW, p.powerLimitW); put(g.fan, p.fan); put(g.clockGr, p.clockGr); put(g.clockGrMax, p.clockGrMax);
        put(g.clockMem, p.clockMem); g.pstate = p.pstate; g.pcieGen = p.pcieGen; g.pcieWidth = p.pcieWidth; g.throttle = p.throttle;
        return true;
    }
} nvc;

// =================================================================== D3DKMT (driver grafic Windows, foarte usor)
struct Kmt {
    D3DKMT_HANDLE h = 0; LUID luid{}; bool ok = false;
    UINT nodes = 0, segs = 0;
    std::vector<uint64_t> prevRun;
    uint64_t prevT = 0;
    float vramTotalMB = NAN, maxClock = NAN;
    wstring name;

    bool info(KMTQUERYADAPTERINFOTYPE t, void* p, UINT sz) {
        D3DKMT_QUERYADAPTERINFO q{}; q.hAdapter = h; q.Type = t; q.pPrivateDriverData = p; q.PrivateDriverDataSize = sz;
        return D3DKMTQueryAdapterInfo(&q) == 0;
    }
    void init() {
        D3DKMT_ENUMADAPTERS2 ea{};
        if (D3DKMTEnumAdapters2(&ea) != 0 || !ea.NumAdapters) return;
        std::vector<D3DKMT_ADAPTERINFO> ai(ea.NumAdapters);
        ea.pAdapters = ai.data();
        if (D3DKMTEnumAdapters2(&ea) != 0) return;
        uint64_t best = 0; int bi = -1;
        for (ULONG i = 0; i < ea.NumAdapters; i++) {  // placa cu cea mai multa memorie dedicata
            D3DKMT_SEGMENTSIZEINFO seg{};
            h = ai[i].hAdapter;
            if (info(KMTQAITYPE_GETSEGMENTSIZE, &seg, sizeof seg) && seg.DedicatedVideoMemorySize > best) { best = seg.DedicatedVideoMemorySize; bi = (int)i; }
        }
        for (ULONG i = 0; i < ea.NumAdapters; i++)
            if ((int)i != bi) { D3DKMT_CLOSEADAPTER c{ai[i].hAdapter}; D3DKMTCloseAdapter(&c); }
        if (bi < 0) return;
        h = ai[bi].hAdapter; luid = ai[bi].AdapterLuid;
        vramTotalMB = best / 1048576.f;
        D3DKMT_DRIVER_DESCRIPTION dd{};
        if (info(KMTQAITYPE_DRIVER_DESCRIPTION, &dd, sizeof dd)) name = dd.DriverDescription;
        D3DKMT_QUERYSTATISTICS qs{};
        qs.Type = D3DKMT_QUERYSTATISTICS_ADAPTER; qs.AdapterLuid = luid;
        if (D3DKMTQueryStatistics(&qs) == 0) { nodes = std::min<UINT>(qs.QueryResult.AdapterInformation.NodeCount, 64); segs = std::min<UINT>(qs.QueryResult.AdapterInformation.NbSegments, 16); }
        prevRun.assign(nodes, 0);
        ok = true;
    }
    void read(GpuInfo& g) {
        if (!ok) return;
        g.ok = true; g.name = name; g.memTotalMB = vramTotalMB;
        D3DKMT_ADAPTER_PERFDATA pd{};
        if (info(KMTQAITYPE_ADAPTERPERFDATA, &pd, sizeof pd)) {
            if (pd.Temperature) g.temp = pd.Temperature / 10.f;
            g.fanRpm = (float)pd.FanRPM;
            g.powerPct = pd.Power / 10.f;
            if (pd.MemoryFrequency) g.clockMem = pd.MemoryFrequency / 1e6f;
        }
        D3DKMT_NODE_PERFDATA np{};
        np.NodeOrdinal = 0;
        if (info(KMTQAITYPE_NODEPERFDATA, &np, sizeof np) && np.Frequency) {
            g.clockGr = np.Frequency / 1e6f;
            g.clockGrMax = np.MaxFrequency / 1e6f;
        }
        // utilizare = maximul dintre motoarele GPU (ca in Task Manager)
        LARGE_INTEGER qpc, fr; QueryPerformanceCounter(&qpc); QueryPerformanceFrequency(&fr);
        uint64_t t = (uint64_t)(qpc.QuadPart * 10000000.0 / fr.QuadPart);
        float util = 0;
        for (UINT n = 0; n < nodes; n++) {
            D3DKMT_QUERYSTATISTICS qs{};
            qs.Type = D3DKMT_QUERYSTATISTICS_NODE; qs.AdapterLuid = luid; qs.QueryNode.NodeId = n;
            if (D3DKMTQueryStatistics(&qs) != 0) continue;
            uint64_t run = qs.QueryResult.NodeInformation.GlobalInformation.RunningTime.QuadPart;
            if (prevT && t > prevT && run >= prevRun[n]) util = std::max(util, float((run - prevRun[n]) * 100.0 / (t - prevT)));
            prevRun[n] = run;
        }
        if (prevT) g.util = std::min(util, 100.f);
        prevT = t;
        uint64_t used = 0;
        for (UINT s = 0; s < segs; s++) {
            D3DKMT_QUERYSTATISTICS qs{};
            qs.Type = D3DKMT_QUERYSTATISTICS_SEGMENT; qs.AdapterLuid = luid; qs.QuerySegment.SegmentId = s;
            if (D3DKMTQueryStatistics(&qs) != 0 || qs.QueryResult.SegmentInformation.Aperture) continue;
            used += qs.QueryResult.SegmentInformation.BytesResident;
        }
        g.memUsedMB = used / 1048576.f;
    }
} kmt;

// =================================================================== ventilatoare si temperatura ASUS
// Laptopurile ASUS (ROG, TUF, Zenbook...) dau turatia ventilatoarelor si temperatura procesorului prin
// interfata WMI a producatorului (AsusAtkWmi_WMNB, metoda DSTS), fara driver si fara drepturi de administrator.
// Raspunsul: bitul 0x10000 = senzor prezent; octetii de jos = turatia in sute de RPM, sau temperatura in °C.
struct AsusFans {
    enum : uint32_t { CPU_FAN = 0x00110013, GPU_FAN = 0x00110014, CPU_TEMP = 0x00120094 };
    IWbemServices* svc = nullptr;
    IWbemClassObject* inDef = nullptr;
    BSTR path = nullptr, method = nullptr;
    bool ok = false;

    void close() {
        if (inDef) inDef->Release();
        if (svc) svc->Release();
        if (path) SysFreeString(path);
        if (method) SysFreeString(method);
        inDef = nullptr; svc = nullptr; path = method = nullptr; ok = false;
    }
    void init() {
        // doar pe calculatoare ASUS: pe restul nu incarcam deloc WMI (memorie si timp de pornire)
        wchar_t mk[128] = {}; DWORD sz = sizeof mk;
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemManufacturer",
                         RRF_RT_REG_SZ, nullptr, mk, &sz) != ERROR_SUCCESS || (_wcsupr_s(mk, 128), !wcsstr(mk, L"ASUS"))) return;
        HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(co) && co != RPC_E_CHANGED_MODE) return;
        IWbemLocator* loc = nullptr;
        if (FAILED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_IWbemLocator, (void**)&loc))) return;
        BSTR ns = SysAllocString(L"ROOT\\WMI");
        HRESULT hr = loc->ConnectServer(ns, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &svc);
        SysFreeString(ns); loc->Release();
        if (FAILED(hr)) { svc = nullptr; return; }
        CoSetProxyBlanket(svc, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
                          RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
        // calea instantei (ex. AsusAtkWmi_WMNB.InstanceName="ACPI\\PNP0C14\\ATK_0")
        IEnumWbemClassObject* en = nullptr;
        BSTR wql = SysAllocString(L"WQL"), q = SysAllocString(L"SELECT * FROM AsusAtkWmi_WMNB");
        hr = svc->ExecQuery(wql, q, WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &en);
        SysFreeString(wql); SysFreeString(q);
        if (FAILED(hr) || !en) return close();
        IWbemClassObject* o = nullptr; ULONG n = 0;
        if (en->Next(3000, 1, &o, &n) == S_OK && n) {
            VARIANT v; VariantInit(&v);
            if (SUCCEEDED(o->Get(L"__PATH", 0, &v, nullptr, nullptr)) && v.vt == VT_BSTR) path = SysAllocString(v.bstrVal);
            VariantClear(&v); o->Release();
        }
        en->Release();
        if (!path) return close();
        IWbemClassObject* cls = nullptr;
        BSTR cn = SysAllocString(L"AsusAtkWmi_WMNB");
        hr = svc->GetObject(cn, 0, nullptr, &cls, nullptr);
        SysFreeString(cn);
        if (FAILED(hr) || !cls) return close();
        hr = cls->GetMethod(L"DSTS", 0, &inDef, nullptr);
        cls->Release();
        if (FAILED(hr) || !inDef) { inDef = nullptr; return close(); }
        method = SysAllocString(L"DSTS");
        ok = true;
        if (std::isnan(rpm(CPU_FAN)) && std::isnan(rpm(GPU_FAN)) && std::isnan(cpuTemp())) close();  // model fara acesti senzori
    }
    long long dsts(uint32_t id) {
        IWbemClassObject* in = nullptr;
        if (FAILED(inDef->SpawnInstance(0, &in))) return -1;
        VARIANT v; VariantInit(&v); v.vt = VT_I4; v.lVal = (LONG)id;  // uint32 se trimite ca VT_I4
        in->Put(L"Device_ID", 0, &v, 0);
        IWbemClassObject* out = nullptr;
        HRESULT hr = svc->ExecMethod(path, method, 0, nullptr, in, &out, nullptr);
        in->Release();
        long long r = -1;
        if (SUCCEEDED(hr) && out) {
            VARIANT o; VariantInit(&o);
            if (SUCCEEDED(out->Get(L"device_status", 0, &o, nullptr, nullptr)) && (o.vt == VT_I4 || o.vt == VT_UI4)) r = (uint32_t)o.lVal;
            VariantClear(&o);
        }
        if (out) out->Release();
        return r;
    }
    float rpm(uint32_t id) {
        long long r = ok ? dsts(id) : -1;
        if (r < 0 || !(r & 0x10000)) return NAN;
        return float((r & 0xFFFF) * 100);
    }
    float cpuTemp() {  // controlerul laptopului (EC); NAN daca modelul nu o da sau valoarea nu e plauzibila
        long long r = ok ? dsts(CPU_TEMP) : -1;
        if (r < 0 || !(r & 0x10000)) return NAN;
        int t = int(r & 0xFFFF);
        return t >= 10 && t <= 115 ? float(t) : NAN;
    }
} asusFans;

// =================================================================== baterie
// GetSystemPowerStatus da procentul si sursa; driverul bateriei (IOCTL_BATTERY_*) da consumul in W,
// capacitatea de fabrica si cea de acum (uzura) si ciclurile. Fara drepturi de administrator.
struct Battery {
    HANDLE h = INVALID_HANDLE_VALUE;
    ULONG tag = 0;
    bool searched = false;
    float designWh = NAN, fullWh = NAN; int cycles = -1;

    bool open() {
        if (h != INVALID_HANDLE_VALUE) return true;
        if (searched) return false;
        searched = true;
        static const GUID batGuid = {0x72631e54, 0x78a4, 0x11d0, {0xbc, 0xf7, 0x00, 0xaa, 0x00, 0xb7, 0xb3, 0x2a}};  // GUID_DEVICE_BATTERY
        HDEVINFO di = SetupDiGetClassDevsW(&batGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (di == INVALID_HANDLE_VALUE) return false;
        SP_DEVICE_INTERFACE_DATA did{sizeof did};
        if (SetupDiEnumDeviceInterfaces(di, nullptr, &batGuid, 0, &did)) {
            DWORD need = 0;
            SetupDiGetDeviceInterfaceDetailW(di, &did, nullptr, 0, &need, nullptr);
            std::vector<BYTE> buf(need + sizeof(WCHAR));
            auto* det = (SP_DEVICE_INTERFACE_DETAIL_DATA_W*)buf.data();
            det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (need && SetupDiGetDeviceInterfaceDetailW(di, &did, det, need, nullptr, nullptr))
                h = CreateFileW(det->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        }
        SetupDiDestroyDeviceInfoList(di);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD wait = 0, ret = 0;
        if (!DeviceIoControl(h, IOCTL_BATTERY_QUERY_TAG, &wait, sizeof wait, &tag, sizeof tag, &ret, nullptr) || !tag) { close(); return false; }
        return true;
    }
    void close() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); h = INVALID_HANDLE_VALUE; tag = 0; }
    void readInfo() {  // capacitati: se schimba rar, citite la ~1 min; tot aici se reincearca deschiderea
        if (h == INVALID_HANDLE_VALUE) searched = false;
        if (!open()) return;
        BATTERY_QUERY_INFORMATION q{}; q.BatteryTag = tag; q.InformationLevel = BatteryInformation;
        BATTERY_INFORMATION bi{}; DWORD ret = 0;
        if (!DeviceIoControl(h, IOCTL_BATTERY_QUERY_INFORMATION, &q, sizeof q, &bi, sizeof bi, &ret, nullptr)) { close(); return; }
        if (!(bi.Capabilities & BATTERY_CAPACITY_RELATIVE) && bi.DesignedCapacity && bi.FullChargedCapacity) {
            designWh = bi.DesignedCapacity / 1000.f; fullWh = bi.FullChargedCapacity / 1000.f;
        }
        cycles = bi.CycleCount ? (int)bi.CycleCount : -1;
    }
    void read(BatteryInfo& b, bool slow) {
        b = BatteryInfo{};
        SYSTEM_POWER_STATUS ps{};
        if (!GetSystemPowerStatus(&ps) || ps.BatteryFlag == 128 || ps.BatteryFlag == 255) return;  // fara baterie
        b.present = true;
        b.ac = ps.ACLineStatus == 1;
        b.charging = (ps.BatteryFlag & 8) != 0;
        if (ps.BatteryLifePercent <= 100) b.pct = ps.BatteryLifePercent;
        if (ps.BatteryLifeTime != (DWORD)-1 && !b.ac) b.minutesLeft = (int)(ps.BatteryLifeTime / 60);
        if (slow || !searched) readInfo();  // prima data imediat, apoi la ~1 min
        b.designWh = designWh; b.fullWh = fullWh; b.cycles = cycles;
        if (open()) {
            BATTERY_WAIT_STATUS ws{}; ws.BatteryTag = tag;
            BATTERY_STATUS st{}; DWORD ret = 0;
            if (DeviceIoControl(h, IOCTL_BATTERY_QUERY_STATUS, &ws, sizeof ws, &st, sizeof st, &ret, nullptr)) {
                if (st.Rate != (LONG)BATTERY_UNKNOWN_RATE && !((st.PowerState & BATTERY_POWER_ON_LINE) && st.Rate == 0)) b.rateW = st.Rate / 1000.f;
                if (st.PowerState & BATTERY_CHARGING) b.charging = true;
            } else close();
        }
    }
} battery;

// =================================================================== procese pe placa video
// Contoarele "GPU Engine" (ca in Task Manager): o instanta per proces si motor, de forma
// pid_1234_luid_0x00000000_0x0000D1B2_phys_0_eng_0_engtype_3D. Pentru fiecare proces se aduna
// motoarele de acelasi tip si se ia tipul cel mai ocupat. Se numara doar placa video urmarita (LUID-ul ei),
// ca pe laptop sa nu apara programele care merg pe placa integrata. Interogare separata, colectata
// doar cat e deschis tabul GPU: pe sisteme cu multe procese are sute de instante.
struct GpuProcSampler {
    PDH_HQUERY q = nullptr;
    PDH_HCOUNTER c = 0;
    bool tried = false, ok = false;
    std::vector<BYTE> buf;
    std::map<DWORD, wstring> names;
    bool init() {
        if (tried) return ok;
        tried = true;
        if (PdhOpenQueryW(nullptr, 0, &q) != ERROR_SUCCESS) return false;
        if (PdhAddEnglishCounterW(q, L"\\GPU Engine(*)\\Utilization Percentage", 0, &c) != ERROR_SUCCESS) { PdhCloseQuery(q); q = nullptr; return false; }
        PdhCollectQueryData(q);
        return ok = true;
    }
    wstring nameOf(DWORD pid) {
        auto it = names.find(pid);
        if (it != names.end()) return it->second;
        wstring n;
        if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
            wchar_t p[MAX_PATH]; DWORD sz = MAX_PATH;
            if (QueryFullProcessImageNameW(h, 0, p, &sz)) { const wchar_t* s = wcsrchr(p, L'\\'); n = s ? s + 1 : p; }
            CloseHandle(h);
        }
        if (n.empty()) {
            // procesele protejate (dwm, csrss, System) nu se pot deschide fara administrator: numele vine din lista proceselor
            HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (sn != INVALID_HANDLE_VALUE) {
                PROCESSENTRY32W pe{sizeof pe};
                for (BOOL m = Process32FirstW(sn, &pe); m; m = Process32NextW(sn, &pe))
                    if (pe.th32ProcessID == pid) { n = pe.szExeFile; break; }
                CloseHandle(sn);
            }
        }
        if (n.empty()) n = F(L"PID %u", pid);
        return names[pid] = n;
    }
    // eng: incarcarea pe parti ale placii (GPU_ENG_*); NAN = partea nu exista. Pentru fiecare motor se aduna
    // procesele, apoi pe grupa se ia motorul cel mai ocupat (ca graficele din Task Manager).
    void sample(LUID luid, std::vector<GpuProc>& out, float* eng) {
        out.clear();
        for (int k = 0; k < GPU_ENG_COUNT; k++) eng[k] = NAN;
        if (!init() || PdhCollectQueryData(q) != ERROR_SUCCESS) return;
        DWORD sz = 0, n = 0;
        if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &sz, &n, nullptr) != PDH_MORE_DATA) return;
        buf.resize(sz);
        auto* it = (PDH_FMT_COUNTERVALUE_ITEM_W*)buf.data();
        if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &sz, &n, it) != ERROR_SUCCESS) return;
        wchar_t want[64];
        swprintf_s(want, L"luid_0x%08X_0x%08X", (unsigned)luid.HighPart, (unsigned)luid.LowPart);
        std::map<std::pair<DWORD, wstring>, double> sum;  // (pid, tip motor) -> procent
        std::map<wstring, double> perEng;                  // motor (phys_0_eng_3_engtype_3D) -> procent
        for (DWORD i = 0; i < n; i++) {
            const wchar_t* nm = it[i].szName;
            if (it[i].FmtValue.CStatus != PDH_CSTATUS_VALID_DATA) continue;
            if ((luid.LowPart || luid.HighPart) && !wcsstr(nm, want)) continue;
            if (wcsncmp(nm, L"pid_", 4)) continue;
            const wchar_t* et = wcsstr(nm, L"engtype_");
            if (const wchar_t* ph = wcsstr(nm, L"phys_")) perEng[ph] += it[i].FmtValue.doubleValue;
            if (it[i].FmtValue.doubleValue <= 0) continue;
            sum[{(DWORD)_wtoi(nm + 4), et ? wstring(et + 8) : wstring()}] += it[i].FmtValue.doubleValue;
        }
        std::map<DWORD, GpuProc> best;
        for (auto& [k, v] : sum) {
            auto& b = best[k.first];
            if (v > b.util) { b.pid = k.first; b.util = (float)std::min(100.0, v); b.engine = k.second; }
        }
        for (auto& [pid, b] : best)
            if (pid && b.util >= 0.1f) { b.name = nameOf(pid); out.push_back(b); }
        for (auto& [k, v] : perEng) {
            const wchar_t* et = wcsstr(k.c_str(), L"engtype_");
            if (!et) continue;
            wstring t = et + 8;
            for (auto& ch : t) ch = towlower(ch);
            int gi = t == L"3d" ? GPU_ENG_3D
                   : t.rfind(L"compute", 0) == 0 || t.rfind(L"cuda", 0) == 0 ? GPU_ENG_COMPUTE
                   : t.rfind(L"video", 0) == 0 ? GPU_ENG_VIDEO
                   : t.rfind(L"copy", 0) == 0 ? GPU_ENG_COPY : -1;
            if (gi < 0) continue;
            float u = (float)std::clamp(v, 0.0, 100.0);
            eng[gi] = std::isnan(eng[gi]) ? u : std::max(eng[gi], u);
        }
        std::sort(out.begin(), out.end(), [](const GpuProc& a, const GpuProc& b) { return a.util > b.util; });
        if (names.size() > 2000) names.clear();
    }
} gpuProcSampler;

// =================================================================== PDH
struct Pdh {
    PDH_HQUERY q = nullptr;
    PDH_HCOUNTER tot = 0, cores = 0, perf = 0, freq = 0, dr = 0, dw = 0, didle = 0, tz = 0, procs = 0, threads = 0;
    std::vector<BYTE> buf;
    void add(const wchar_t* path, PDH_HCOUNTER& c) { if (PdhAddEnglishCounterW(q, path, 0, &c) != ERROR_SUCCESS) c = 0; }
    void init() {
        if (PdhOpenQueryW(nullptr, 0, &q) != ERROR_SUCCESS) return;
        add(L"\\Processor Information(_Total)\\% Processor Utility", tot);
        add(L"\\Processor Information(*)\\% Processor Utility", cores);
        add(L"\\Processor Information(_Total)\\% Processor Performance", perf);
        add(L"\\Processor Information(_Total)\\Processor Frequency", freq);
        add(L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec", dr);
        add(L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec", dw);
        add(L"\\PhysicalDisk(_Total)\\% Idle Time", didle);
        add(L"\\Thermal Zone Information(*)\\Temperature", tz);
        add(L"\\System\\Processes", procs);
        add(L"\\System\\Threads", threads);
        PdhCollectQueryData(q);
    }
    double val(PDH_HCOUNTER c) {
        PDH_FMT_COUNTERVALUE v;
        if (!c || PdhGetFormattedCounterValue(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, nullptr, &v) != ERROR_SUCCESS) return NAN;
        return v.doubleValue;
    }
    // intoarce perechi (nume instanta, valoare)
    template <class Fn> void arr(PDH_HCOUNTER c, Fn fn) {
        if (!c) return;
        DWORD sz = 0, n = 0;
        if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &sz, &n, nullptr) != PDH_MORE_DATA) return;
        buf.resize(sz);
        auto* items = (PDH_FMT_COUNTERVALUE_ITEM_W*)buf.data();
        if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &sz, &n, items) != ERROR_SUCCESS) return;
        for (DWORD i = 0; i < n; i++)
            if (items[i].FmtValue.CStatus == ERROR_SUCCESS || items[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA)
                fn(items[i].szName, items[i].FmtValue.doubleValue);
    }
} pdh;

// =================================================================== retea
void netTotals(uint64_t& rx, uint64_t& tx) {
    rx = tx = 0;
    MIB_IF_TABLE2* t = nullptr;
    if (GetIfTable2(&t) != NO_ERROR) return;
    for (ULONG i = 0; i < t->NumEntries; i++) {
        auto& r = t->Table[i];
        if (!r.InterfaceAndOperStatusFlags.HardwareInterface || r.InterfaceAndOperStatusFlags.FilterInterface) continue;
        if (r.OperStatus != IfOperStatusUp) continue;
        rx += r.InOctets; tx += r.OutOctets;
    }
    FreeMibTable(t);
}

// =================================================================== procese
struct SPI {
    ULONG NextEntryOffset, NumberOfThreads;
    LARGE_INTEGER WorkingSetPrivateSize;
    ULONG HardFaultCount, NumberOfThreadsHighWatermark;
    ULONGLONG CycleTime;
    LARGE_INTEGER CreateTime, UserTime, KernelTime;
    UNICODE_STRING ImageName;
    LONG BasePriority;
    HANDLE UniqueProcessId, InheritedFromUniqueProcessId;
    ULONG HandleCount, SessionId;
    ULONG_PTR UniqueProcessKey;
    SIZE_T PeakVirtualSize, VirtualSize;
    ULONG PageFaultCount;
    SIZE_T PeakWorkingSetSize, WorkingSetSize, QuotaPeakPagedPoolUsage, QuotaPagedPoolUsage, QuotaPeakNonPagedPoolUsage,
        QuotaNonPagedPoolUsage, PagefileUsage, PeakPagefileUsage, PrivatePageCount;
    LARGE_INTEGER ReadOperationCount, WriteOperationCount, OtherOperationCount, ReadTransferCount, WriteTransferCount, OtherTransferCount;
};
typedef LONG(NTAPI* NtQSI)(ULONG, PVOID, ULONG, PULONG);

struct ProcSampler {
    NtQSI fn = nullptr;
    std::vector<BYTE> buf;
    struct Prev { DWORD pid; uint64_t create; uint64_t cpu; uint64_t io; };
    std::vector<Prev> prev;
    uint64_t lastTick = 0;
    int ncpu = 1;
    void init() {
        fn = (NtQSI)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation");
        SYSTEM_INFO si; GetSystemInfo(&si); ncpu = si.dwNumberOfProcessors;
        buf.resize(1 << 20);
    }
    void sample(std::vector<ProcRow>& out) {
        out.clear();
        if (!fn) return;
        ULONG need = 0;
        while (fn(5, buf.data(), (ULONG)buf.size(), &need) == (LONG)0xC0000004) buf.resize(need + 65536);
        uint64_t now = GetTickCount64();
        double dt = lastTick ? (now - lastTick) * 10000.0 : 0;  // in unitati de 100ns
        lastTick = now;
        std::vector<Prev> cur;
        cur.reserve(prev.size() + 16);
        BYTE* p = buf.data();
        for (;;) {
            auto* s = (SPI*)p;
            DWORD pid = (DWORD)(ULONG_PTR)s->UniqueProcessId;
            uint64_t cpu = s->UserTime.QuadPart + s->KernelTime.QuadPart;
            uint64_t create = s->CreateTime.QuadPart;
            uint64_t io = s->ReadTransferCount.QuadPart + s->WriteTransferCount.QuadPart;
            float pct = 0, ioRate = 0;
            if (pid && dt > 0) {
                auto it = std::lower_bound(prev.begin(), prev.end(), pid, [](const Prev& a, DWORD b) { return a.pid < b; });
                if (it != prev.end() && it->pid == pid && it->create == create) {
                    pct = float((cpu - it->cpu) / dt / ncpu * 100.0);
                    if (io >= it->io) ioRate = float((io - it->io) / (dt / 1e7));
                }
            }
            cur.push_back({pid, create, cpu, io});
            wstring name = pid == 0 ? L"Inactiv sistem" : s->ImageName.Buffer ? wstring(s->ImageName.Buffer, s->ImageName.Length / 2) : L"System";
            if (pid) { out.push_back({pid, name, std::min(pct, 100.f), (uint64_t)s->WorkingSetPrivateSize.QuadPart, s->NumberOfThreads}); out.back().io = ioRate; }
            if (!s->NextEntryOffset) break;
            p += s->NextEntryOffset;
        }
        std::sort(cur.begin(), cur.end(), [](const Prev& a, const Prev& b) { return a.pid < b.pid; });
        prev.swap(cur);
    }
} procSampler;

// =================================================================== LibreHardwareMonitor
struct Json {
    const char *p, *e;
    void ws() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
    bool str(std::string& o) {
        ws(); o.clear();
        if (p >= e || *p != '"') return false;
        p++;
        while (p < e && *p != '"') {
            if (*p == '\\' && p + 1 < e) {
                p++;
                if (*p == 'u' && p + 4 < e) {
                    unsigned cp = strtoul(std::string(p + 1, 4).c_str(), nullptr, 16);
                    wchar_t wc = (wchar_t)cp; char mb[8]; int n = WideCharToMultiByte(CP_UTF8, 0, &wc, 1, mb, 8, 0, 0);
                    o.append(mb, n); p += 5; continue;
                }
                o += (*p == 'n') ? '\n' : *p;
                p++; continue;
            }
            o += *p++;
        }
        p++;
        return true;
    }
    void skip() {
        ws();
        if (p >= e) return;
        if (*p == '"') { std::string t; str(t); return; }
        if (*p == '{' || *p == '[') {
            char open = *p, close = open == '{' ? '}' : ']';
            int depth = 0;
            while (p < e) {
                if (*p == '"') { std::string t; str(t); continue; }
                if (*p == open) depth++;
                else if (*p == close && --depth == 0) { p++; return; }
                p++;
            }
            return;
        }
        while (p < e && *p != ',' && *p != '}' && *p != ']') p++;
    }
    void node(std::vector<wstring>& path, std::vector<LhmRow>& out) {
        ws();
        if (p >= e || *p != '{') { skip(); return; }
        p++;
        std::string key, text, value, mn, mx;
        bool hasKids = false;
        for (;;) {
            ws();
            if (p >= e) return;
            if (*p == '}') { p++; break; }
            if (*p == ',') { p++; continue; }
            if (!str(key)) return;
            ws(); if (p < e && *p == ':') p++;
            ws();
            if (key == "Text") str(text);
            else if (key == "Value") str(value);
            else if (key == "Min") str(mn);
            else if (key == "Max") str(mx);
            else if (key == "Children" && p < e && *p == '[') {
                p++;
                path.push_back(utf8(text.c_str()));
                for (;;) {
                    ws();
                    if (p >= e) break;
                    if (*p == ']') { p++; break; }
                    if (*p == ',') { p++; continue; }
                    hasKids = true;
                    node(path, out);
                }
                path.pop_back();
            } else skip();
        }
        if (!hasKids && !value.empty()) {
            LhmRow r;
            r.hw = path.size() > 2 ? path[2] : (path.empty() ? L"" : path.back());
            r.group = path.empty() ? L"" : path.back();
            r.name = utf8(text.c_str()); r.value = utf8(value.c_str());
            r.mn = utf8(mn.c_str()); r.mx = utf8(mx.c_str());
            out.push_back(std::move(r));
        }
    }
};

HINTERNET hSession = nullptr;
bool readLhm(std::vector<LhmRow>& out) {
    out.clear();
    if (!hSession) {
        hSession = WinHttpOpen(L"NimbusMON", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0);
        if (!hSession) return false;
        WinHttpSetTimeouts(hSession, 300, 300, 500, 1500);
    }
    HINTERNET c = WinHttpConnect(hSession, L"127.0.0.1", 8085, 0);
    if (!c) return false;
    HINTERNET r = WinHttpOpenRequest(c, L"GET", L"/data.json", nullptr, nullptr, nullptr, 0);
    std::string body;
    if (r && WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
        DWORD n = 0;
        char tmp[16384];
        while (WinHttpReadData(r, tmp, sizeof tmp, &n) && n) body.append(tmp, n);
    }
    if (r) WinHttpCloseHandle(r);
    WinHttpCloseHandle(c);
    if (body.empty()) return false;
    Json j{body.data(), body.data() + body.size()};
    std::vector<wstring> path;
    j.node(path, out);
    return !out.empty();
}

float numOf(const wstring& s) {
    wstring t;
    for (wchar_t ch : s) {
        if (ch == L',') t += L'.';
        else if ((ch >= L'0' && ch <= L'9') || ch == L'.' || ch == L'-') t += ch;
        else if (!t.empty()) break;
    }
    return t.empty() ? NAN : (float)_wtof(t.c_str());
}

float lhmCpuTemp(const std::vector<LhmRow>& rows) {
    static const wchar_t* prefs[] = {L"CPU Package", L"Core (Tctl/Tdie)", L"Core Max", L"Package", L"Core Average"};
    for (auto pre : prefs)
        for (auto& r : rows)
            if (r.value.find(L"\u00B0C") != wstring::npos && r.name.rfind(pre, 0) == 0) return numOf(r.value);
    return NAN;
}

// discurile USB externe apar ca DRIVE_FIXED: le recunoastem dupa magistrala
bool isUsbVolume(wchar_t letter) {
    wchar_t dev[8] = {L'\\', L'\\', L'.', L'\\', letter, L':', 0};
    HANDLE h = CreateFileW(dev, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    STORAGE_PROPERTY_QUERY q{}; q.PropertyId = StorageDeviceProperty; q.QueryType = PropertyStandardQuery;
    BYTE buf[512] = {}; DWORD ret = 0;
    bool usb = DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, buf, sizeof buf, &ret, nullptr) && ret >= sizeof(STORAGE_DEVICE_DESCRIPTOR) &&
               ((STORAGE_DEVICE_DESCRIPTOR*)buf)->BusType == BusTypeUsb;
    CloseHandle(h);
    return usb;
}
void readPartitions(std::vector<Partition>& out) {
    out.clear();
    DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26; i++) {
        if (!(mask & (1u << i))) continue;
        wchar_t root[4] = {wchar_t(L'A' + i), L':', L'\\', 0};
        UINT t = GetDriveTypeW(root);
        if (t != DRIVE_FIXED && t != DRIVE_REMOVABLE) continue;
        Partition p; p.root = root; p.removable = t == DRIVE_REMOVABLE || isUsbVolume(root[0]);
        wchar_t label[64] = {}, fs[32] = {};
        if (!GetVolumeInformationW(root, label, 64, nullptr, nullptr, nullptr, fs, 32)) continue;
        p.label = label; p.fs = fs;
        ULARGE_INTEGER fr, tot;
        if (GetDiskFreeSpaceExW(root, nullptr, &tot, &fr)) { p.total = tot.QuadPart; p.free = fr.QuadPart; }
        out.push_back(p);
    }
    // discurile interne primele (in ordinea literelor), apoi cele USB: un stick nu impinge un disc din benzi
    std::stable_sort(out.begin(), out.end(), [](const Partition& a, const Partition& b) { return !a.removable && b.removable; });
}
}  // namespace

// =================================================================== bucla
void Sensors::start() {
    if (!histPath.empty()) longHist.load(histPath);
    if (!culPath.empty()) culprits.load(culPath);
    stopEvt = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    thread = CreateThread(nullptr, 0, run, this, 0, nullptr);
    SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);
    netmonStart();
}
void Sensors::stop() {
    if (!thread) return;
    SetEvent(stopEvt);
    WaitForSingleObject(thread, 3000);
    netmonStop();
    netTraceStop();
    fpsTraceStop();
    nvc.stop();
    AcquireSRWLockExclusive(&lk);
    longHist.close();  // inchide minutul in curs
    longHist.save(histPath);
    culprits.close();
    culprits.save(culPath);
    ReleaseSRWLockExclusive(&lk);
}

// procesul auxiliar NVML: scrie datele in memoria partajata pana cand parintele se inchide
int nvmlHelperMain(DWORD parentPid) {
    HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, parentPid);
    HANDLE map = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, nvMapName(parentPid).c_str());
    if (!parent || !map) return 1;
    auto* v = (NvPod*)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(NvPod));
    if (!v) return 1;
    nv.init();
    if (!nv.ok) return 2;
    do {
        GpuInfo g; nv.read(g);
        InterlockedIncrement(&v->seq);
        v->ok = 1;
        v->temp = g.temp; v->util = g.util; v->memUtil = g.memUtil; v->memUsedMB = g.memUsedMB; v->memTotalMB = g.memTotalMB;
        v->powerW = g.powerW; v->powerLimitW = g.powerLimitW; v->fan = g.fan; v->clockGr = g.clockGr; v->clockGrMax = g.clockGrMax;
        v->clockMem = g.clockMem; v->pstate = g.pstate; v->pcieGen = g.pcieGen; v->pcieWidth = g.pcieWidth; v->throttle = g.throttle;
        wcsncpy_s(v->name, g.name.c_str(), _TRUNCATE); wcsncpy_s(v->driver, g.driver.c_str(), _TRUNCATE);
        InterlockedIncrement(&v->seq);
    } while (WaitForSingleObject(parent, 1000) == WAIT_TIMEOUT);
    return 0;
}
DWORD WINAPI Sensors::run(void* p) { ((Sensors*)p)->loop(); return 0; }

void Sensors::loop() {
    pdh.init();
    kmt.init();
    asusFans.init();
    bool nvTried = false;
    uint64_t nvLinger = 0;
    // frecventa nominala oficiala (ca in Task Manager): registru ~MHz
    DWORD baseMHz = 0, bsz = sizeof baseMHz;
    RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"~MHz", RRF_RT_REG_DWORD, nullptr, &baseMHz, &bsz);
    procSampler.init();
    uint64_t rx0, tx0; netTotals(rx0, tx0);
    uint64_t t0 = GetTickCount64();
    int tick = 0;
    std::vector<LhmRow> lhmTmp;
    std::vector<ProcRow> procTmp, culTmp;
    std::map<DWORD, std::pair<float, float>> netTmp;
    int netIdle = 0, netHold = 0, fpsIdle = 0;
    bool fpsFailed = false;
    FpsSample fpsS;
    std::map<DWORD, wstring> netNames;  // pid -> numele programului (pentru topul retelei)
    bool netFailed = false;  // pornirea sesiunii a esuat o data: nu mai incerca la fiecare secunda
    std::vector<Partition> partTmp;
    int lhmBackoff = 0;

    while (WaitForSingleObject(stopEvt, intervalMs.load()) == WAIT_TIMEOUT) {
        tick++;
        uint64_t now = GetTickCount64();
        double dt = std::max(0.05, (now - t0) / 1000.0);
        t0 = now;
        PdhCollectQueryData(pdh.q);

        Live L;
        L.cpu = (float)std::min(100.0, pdh.val(pdh.tot));
        if (std::isnan(L.cpu)) L.cpu = 0;
        std::vector<std::pair<int, float>> cs;
        pdh.arr(pdh.cores, [&](const wchar_t* n, double v) {
            const wchar_t* c = wcschr(n, L',');
            if (!c || wcsstr(n, L"_Total")) return;
            cs.push_back({_wtoi(n) * 64 + _wtoi(c + 1), (float)std::min(100.0, v)});
        });
        std::sort(cs.begin(), cs.end());
        for (auto& x : cs) L.cores.push_back(x.second);
        L.baseFreq = baseMHz ? (float)baseMHz : (float)pdh.val(pdh.freq);
        double perf = pdh.val(pdh.perf);
        L.freq = (float)(L.baseFreq * perf / 100.0);
        L.diskR = (float)pdh.val(pdh.dr); if (std::isnan(L.diskR)) L.diskR = 0;
        L.diskW = (float)pdh.val(pdh.dw); if (std::isnan(L.diskW)) L.diskW = 0;
        { double idle = pdh.val(pdh.didle); L.diskAct = std::isnan(idle) ? NAN : (float)std::clamp(100.0 - idle, 0.0, 100.0); }
        float tz = NAN;
        pdh.arr(pdh.tz, [&](const wchar_t*, double k) { if (k > 200) tz = std::isnan(tz) ? float(k - 273.15) : std::max(tz, float(k - 273.15)); });
        L.acpiTemp = tz;
        L.procs = (DWORD)pdh.val(pdh.procs);
        L.threads = (DWORD)pdh.val(pdh.threads);

        MEMORYSTATUSEX ms{sizeof ms};
        GlobalMemoryStatusEx(&ms);
        L.memTotal = ms.ullTotalPhys; L.memAvail = ms.ullAvailPhys;
        L.commitLimit = ms.ullTotalPageFile; L.commit = ms.ullTotalPageFile - ms.ullAvailPageFile;

        uint64_t rx, tx; netTotals(rx, tx);
        L.netRx = rx >= rx0 ? float((rx - rx0) / dt) : 0;
        L.netTx = tx >= tx0 ? float((tx - tx0) / dt) : 0;
        rx0 = rx; tx0 = tx;
        L.netRxTot = rx; L.netTxTot = tx;
        L.uptimeSec = GetTickCount64() / 1000;
        // GPU: D3DKMT mereu; NVML doar cand e ceruta vederea detaliata (sau daca D3DKMT lipseste)
        kmt.read(L.gpu);
        // procesul NVML ruleaza doar cat e deschis tabul GPU (+15 s, ca sa nu fie repornit la fiecare
        // schimbare de tab); in rest consumul in W se estimeaza din procentul driverului, calibrat cu NVML
        // si cat dureaza o sesiune de joc, ca rezumatul sa stie daca placa si-a redus frecventa
        if (wantDetail.load() || gameActive.load()) nvLinger = now + 15000;
        bool wantNv = now < nvLinger;
        if (!kmt.ok && !nvTried) { nv.init(); nvTried = true; }  // fara D3DKMT: NVML direct, permanent
        if (nv.ok) nv.read(L.gpu);
        else if (wantNv) nvc.start();
        else if (nvc.running()) nvc.stop();
        if (nv.ok || (nvc.running() && nvc.read(L.gpu))) {
            if (!std::isnan(L.gpu.powerLimitW)) gpuLimitW = L.gpu.powerLimitW;
            if (!std::isnan(L.gpu.powerW) && L.gpu.powerPct > 15) {
                float r = L.gpu.powerW / L.gpu.powerPct, o = gpuWPerPct;
                gpuWPerPct = std::isnan(o) ? r : o * 0.85f + r * 0.15f;
            }
        } else if (!std::isnan(L.gpu.powerPct) && !std::isnan(gpuWPerPct.load())) {
            float lim = gpuLimitW;
            L.gpu.powerW = L.gpu.powerPct * gpuWPerPct;
            if (!std::isnan(lim)) { L.gpu.powerW = std::min(L.gpu.powerW, lim); L.gpu.powerLimitW = lim; }
            L.gpu.powerEst = true;
        }
        if (asusFans.ok) {
            L.cpuFanRpm = asusFans.rpm(AsusFans::CPU_FAN);
            L.asusTemp = asusFans.cpuTemp();
            float g = asusFans.rpm(AsusFans::GPU_FAN);
            if (!std::isnan(g) && L.gpu.ok) { L.gpu.fanRpm = g; L.gpu.fanKnown = true; }
        }
        battery.read(L.bat, tick % 30 == 0);

        // LibreHardwareMonitor: la 2 s cand e disponibil, altfel reincearca la 20 s
        bool lhmNow = false;
        if (lhmBackoff-- <= 0) {
            lhmNow = readLhm(lhmTmp);
            lhmBackoff = lhmNow ? 1 : 20;
        }
        // lista proceselor: la 2 s cat o arata un tab; la 10 s si cand memoria e aproape plina (alerta numeste programul)
        bool doProcs = (wantProcs.load() && tick % 2 == 0) || (L.memPct() >= 88 && tick % 10 == 0);
        if (doProcs) procSampler.sample(procTmp);
        // vinovatul varfului: lista proceselor cel putin o data la ~5 s, chiar daca niciun tab nu o arata
        bool culProcs = doProcs || tick % 5 == 0;
        if (culProcs && !doProcs) procSampler.sample(culTmp);
        // traficul pe proces: sesiunea ETW porneste cu tabul Procese si se opreste la ~1 minut dupa ce e inchis
        bool wantNet = (wantGpuProcs.load() || wantNetW.load() || wantNetUi.load()) && isAdmin();
        if (wantNet) { netIdle = 0; if (!netTraceRunning() && !netFailed) netFailed = !netTraceStart(); }
        else if (netTraceRunning() && ++netIdle > 60) netTraceStop();
        // traficul se citeste la fiecare masuratoare; programul din top ramane afisat 3 masuratori dupa ce scade sub prag
        wstring topName = netTopName;
        float topRate = netTopRate;
        if (netTraceRunning()) {
            netTraceTake(netTmp);
            DWORD tp = 0;
            float tRate = 0;
            for (auto& [pid, v] : netTmp) if (pid > 4 && v.first + v.second > tRate) { tRate = v.first + v.second; tp = pid; }
            if (tp && tRate >= 50 * 1024) {
                auto it = netNames.find(tp);
                if (it == netNames.end()) {
                    if (netNames.size() > 512) netNames.clear();
                    wstring nm;
                    if (HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, tp)) {
                        wchar_t b[MAX_PATH];
                        DWORD n = MAX_PATH;
                        if (QueryFullProcessImageNameW(ph, 0, b, &n)) {
                            nm = b;
                            nm = nm.substr(nm.find_last_of(L'\\') + 1);
                            if (nm.size() > 4 && !_wcsicmp(nm.c_str() + nm.size() - 4, L".exe")) nm.resize(nm.size() - 4);
                        }
                        CloseHandle(ph);
                    }
                    it = netNames.emplace(tp, nm).first;
                }
                if (!it->second.empty()) { topName = it->second; topRate = tRate; netHold = 3; }
            } else if (netHold > 0 && --netHold == 0) { topName.clear(); topRate = 0; }
        } else { topName.clear(); topRate = 0; netHold = 0; }
        if (doProcs && netTraceRunning()) {
            for (auto& p : procTmp) {
                auto it = netTmp.find(p.pid);
                p.netRx = it == netTmp.end() ? 0.f : it->second.first;
                p.netTx = it == netTmp.end() ? 0.f : it->second.second;
            }
        }
        // cadrele pe secunda: sesiunea ETW merge cat placa video lucreaza tare si se opreste la 30 s dupa
        bool wantFps = gameHot() && isAdmin();
        if (wantFps) { fpsIdle = 0; if (!fpsTraceRunning() && !fpsFailed) fpsFailed = !fpsTraceStart(); }
        else if (fpsTraceRunning() && ++fpsIdle > 30) fpsTraceStop();
        bool haveFps = fpsTraceRunning();
        if (haveFps) {
            DWORD fg = 0;
            if (HWND fw = GetForegroundWindow()) GetWindowThreadProcessId(fw, &fg);
            fpsTraceTake(fg, fpsS);
        }
        float fpsTmp = haveFps && fpsS.frames && fpsS.secs > 0.2 ? float(fpsS.frames / fpsS.secs) : NAN;
        std::vector<GpuProc> gpTmp;
        bool doGpuProcs = (wantDetail.load() || wantGpuProcs.load()) && kmt.ok;
        float engTmp[GPU_ENG_COUNT];
        if (doGpuProcs) gpuProcSampler.sample(kmt.luid, gpTmp, engTmp);
        bool doParts = tick % 10 == 1;
        if (doParts) readPartitions(partTmp);
        NetConn connTmp; PingStat pnTmp, pgTmp;
        netmonTake(connTmp, pnTmp, pgTmp);

        AcquireSRWLockExclusive(&lk);
        L.diskRTot = live.diskRTot + L.diskR * dt;
        L.diskWTot = live.diskWTot + L.diskW * dt;
        if (lhmNow) { lhm.swap(lhmTmp); lhmOk = true; }
        else if (lhmBackoff > 1) { lhmOk = false; }
        float lt = lhmOk ? lhmCpuTemp(lhm) : NAN;
        if (!std::isnan(lt)) { L.cpuTemp = lt; L.tempSrc = 2; }
        else if (!std::isnan(L.asusTemp)) { L.cpuTemp = L.asusTemp; L.tempSrc = 3; }
        else if (!std::isnan(L.acpiTemp)) { L.cpuTemp = L.acpiTemp; L.tempSrc = 1; }
        live = std::move(L);
        if (culProcs) culprits.addProcs(doProcs ? procTmp : culTmp);
        if (netTraceRunning()) culprits.addNet(netTmp);
        if (doProcs) { procs.swap(procTmp); netProcsOk = netTraceRunning(); }
        netTopName = topName;
        netTopRate = topRate;
        fpsNow = fpsTmp;
        conn = std::move(connTmp); pingNet = pnTmp; pingGw = pgTmp;
        if (doGpuProcs) { gpuProcs.swap(gpTmp); gpuProcsOk = gpuProcSampler.ok; std::copy(engTmp, engTmp + GPU_ENG_COUNT, gpuEng); }
        if (doParts) parts.swap(partTmp);
        const GpuInfo& g = live.gpu;
        float vals[H_COUNT] = {live.cpu, live.memPct(), g.util, g.temp, live.cpuTemp, g.powerW,
                               g.memTotalMB > 0 ? 100 * g.memUsedMB / g.memTotalMB : NAN,
                               live.diskR, live.diskW, live.netRx, live.netTx, live.freq, g.clockMem, live.diskAct,
                               pingNet.last, pingGw.last, pingNet.sent >= 10 ? pingNet.loss : NAN};
        for (int i = 0; i < H_COUNT; i++) { hist[i].push(vals[i]); stat[i].add(vals[i]); }
        longHist.add(vals);
        float gv[GS_N] = {live.cpu, g.util, g.temp, live.cpuTemp, g.powerW, vals[H_VRAM], live.memPct()};
        bool gameEnded = gameTick(gv, g.detailed, g.throttle, GetTickCount64(), haveFps ? &fpsS : nullptr);
        ReleaseSRWLockExclusive(&lk);
        if (gameEnded) {
            { Shared sh(*this); saveGames(); }
            if (notify) PostMessageW(notify, WM_APP_GAME, 0, 0);
        }

        if (notify) PostMessageW(notify, WM_APP_TICK, 0, 0);
        // istoricul lung pe disc, la 10 minute (interfata doar citeste, deci ajunge lock-ul partajat)
        if (tick % 600 == 599 && longHist.dirty) { Shared sh(*this); longHist.save(histPath); }
        if (tick % 600 == 599 && culprits.dirty) { Shared sh(*this); culprits.save(culPath); }

        // date lente (o data la pornire si la cerere / la 5 minute)
        if (slowReq.exchange(false) || tick % 300 == 0) {
            bool first = !sysReady;
            SysInfo si = first ? readSysInfo() : SysInfo{};
            auto d = readDisks();
            auto evs = readSysEvents(30);
            AcquireSRWLockExclusive(&lk);
            if (first) { sys = std::move(si); sysReady = true; }
            disks = std::move(d); disksReady = true;
            events = std::move(evs); eventsReady = true;
            ReleaseSRWLockExclusive(&lk);
            if (notify) PostMessageW(notify, WM_APP_TICK, 0, 0);
        }
    }
}

// =================================================================== alerte
void Sensors::issues(std::vector<wstring>& crit, std::vector<wstring>& warn) {
    std::vector<Issue> v;
    issueList(v);
    for (auto& i : v) (i.lvl == 2 ? crit : warn).push_back(i.msg);
}

void Sensors::issueList(std::vector<Issue>& out) {
    auto add = [&](float v, float w, float c, int k, const wstring& msg) {
        if (std::isnan(v)) return;
        if (v >= c) out.push_back({2, k, msg}); else if (v >= w) out.push_back({1, k, msg});
    };
    if (live.tempSrc >= 2) add(live.cpuTemp, 80, 90, IK_CPUTEMP, F(tr(L"Temperatură CPU %.0f °C"), live.cpuTemp));
    const BatteryInfo& b = live.bat;
    if (b.present && !b.ac && !std::isnan(b.pct) && b.pct <= 20)
        out.push_back({b.pct <= 10 ? 2 : 1, IK_BAT, F(tr(L"Baterie descărcată: %.0f%%"), b.pct)});
    const GpuInfo& g = live.gpu;
    if (g.ok) {
        add(g.temp, 80, 87, IK_GPU, F(tr(L"Temperatură GPU %.0f °C"), g.temp));
        // Laptopurile raporteaza des "limitare termica (software)" la temperaturi normale: e politica de
        // racire/consum a laptopului, nu o problema. Alerta apare doar cand placa e si fierbinte; limitarea
        // hardware (0x40, 0x08) ramane avertisment.
        bool hot = !std::isnan(g.temp) && g.temp >= 80;
        if ((g.throttle & 0x20) && hot) out.push_back({g.temp >= 87 ? 2 : 1, IK_GPU, tr(L"Placa video își reduce frecvența (limitare termică/hardware)")});
        else if (g.throttle & (0x40 | 0x08)) out.push_back({hot ? 2 : 1, IK_GPU, tr(L"Placa video își reduce frecvența (limitare termică/hardware)")});
    }
    float rp = live.memPct();
    add(rp, 85, 95, IK_RAM, F(tr(L"RAM folosită %.0f%%"), rp));
    for (auto& p : parts) {
        if (!p.total) continue;
        float pct = 100.f * (p.total - p.free) / p.total;
        add(pct, 85, 95, IK_PART, F(tr(L"Partiția %s ocupată %.0f%% (liber %s)"), p.root.c_str(), pct, fmtBytes((double)p.free).c_str()));
    }
    for (auto& d : disks) {
        if (d.critWarn > 0) out.push_back({2, IK_DISK, F(L"%s: avertisment critic SMART (cod %d)", d.model.c_str(), d.critWarn)});
        if (d.wear >= 0) add((float)d.wear, 80, 95, IK_DISK, F(L"%s: uzură %d%%", d.model.c_str(), d.wear));
        add(d.temp, 65, 75, IK_DISK, F(L"%s: %.0f °C", d.model.c_str(), d.temp));
        if (d.mediaErrors > 0) out.push_back({1, IK_DISK, F(L"%s: %lld erori de mediu", d.model.c_str(), d.mediaErrors)});
    }
    std::stable_sort(out.begin(), out.end(), [](const Issue& a, const Issue& b) { return a.lvl > b.lvl; });
}
