#pragma once
#include "common.h"
#include <map>
#include <unordered_map>

struct GpuInfo {
    bool ok = false, detailed = false, powerEst = false;  // powerEst = W estimati din procentul driverului  // detailed = date NVML (doar cat e deschisa fereastra principala)
    float fanRpm = NAN, powerPct = NAN;
    bool fanKnown = false;  // turatia vine dintr-o sursa sigura (ex. ASUS): 0 RPM inseamna chiar oprit
    wstring name, driver;
    float temp = NAN, util = NAN, memUtil = NAN, memUsedMB = NAN, memTotalMB = NAN;
    float powerW = NAN, powerLimitW = NAN, fan = NAN, clockGr = NAN, clockGrMax = NAN, clockMem = NAN;
    int pstate = -1, pcieGen = 0, pcieWidth = 0;
    unsigned long long throttle = 0;
};

// bateria (laptopuri); present = false pe desktop
struct BatteryInfo {
    bool present = false, ac = false, charging = false;
    float pct = NAN, rateW = NAN;          // rateW: + se incarca, - se descarca
    float designWh = NAN, fullWh = NAN;    // capacitatea de fabrica / cea de acum (uzura)
    int minutesLeft = -1, cycles = -1;
    float health() const { return designWh > 0 && fullWh > 0 ? std::min(100.f, 100.f * fullWh / designWh) : NAN; }
};

struct Partition { wstring root, label, fs; uint64_t total = 0, free = 0; bool removable = false; };  // removable = stick sau disc USB

struct DiskHealth {
    int index = 0;
    wstring model, bus;
    bool ssd = false, nvme = false, healthRead = false;
    uint64_t size = 0;
    float temp = NAN;
    int wear = -1, spare = -1, critWarn = -1;
    int64_t hours = -1, mediaErrors = -1, powerCycles = -1, unsafeShutdowns = -1;
    double readTB = -1, writtenTB = -1;
};

// diskhist.cpp: sanatatea discurilor in timp (o inregistrare pe zi) si avertismentele la schimbari
void diskHistInit(const std::wstring& file);
void diskHistUpdate();  // la fiecare actualizare, pe firul interfetei
void diskHistFlush();   // la iesire
std::wstring diskTrend(const DiskHealth& d);  // "Urmarit din ... · viata ramasa ... · erori ..." sau ""

struct ProcRow { DWORD pid; wstring name; float cpu; uint64_t mem; DWORD threads; float netRx = NAN, netTx = NAN; float io = 0; };  // net*: octeti/s, NAN = necunoscut; io: citiri+scrieri, octeti/s

// netprocs.cpp: trafic de retea pe proces (ETW, doar ca administrator)
bool netTraceStart();
void netTraceStop();
bool netTraceRunning();
void netTraceTake(std::map<DWORD, std::pair<float, float>>& out);
// fps.cpp: cadrele pe secunda ale jocului (ETW, doar ca administrator)
struct FpsSample { DWORD pid = 0; uint32_t frames = 0; double secs = 0; std::vector<float> ft; };  // ft: intervalele dintre cadre, ms
bool fpsTraceStart();
void fpsTraceStop();
bool fpsTraceRunning();
void fpsTraceTake(DWORD fgPid, FpsSample& out);
// netmon.cpp: calitatea conexiunii (ping, pachete pierdute, adaptorul, Wi-Fi)
struct NetConn {
    bool ok = false, wifi = false, wifiDenied = false;  // wifiDenied: Windows nu da datele Wi-Fi (locatia e oprita)
    wstring adapter, ip, gateway, dns, ssid;
    uint64_t linkBps = 0;
    int signal = -1, rssi = 0, channel = 0, wifiGen = 0;  // signal 0-100, rssi dBm (0 = necunoscut), wifiGen 4..7
    float ghz = 0, wifiRxMbps = NAN;
};
struct PingStat { float last = NAN, avg = NAN, loss = NAN; int sent = 0; };  // ms; avg si loss pe ultimele 60 de ping-uri
void netmonStart();
void netmonStop();
void netmonTake(NetConn& c, PingStat& inet, PingStat& router);
struct GpuProc { DWORD pid; wstring name; float util; wstring engine; };  // procese care folosesc placa video (tabul GPU)
enum { GPU_ENG_3D, GPU_ENG_COMPUTE, GPU_ENG_VIDEO, GPU_ENG_COPY, GPU_ENG_COUNT };  // parti ale placii video (contoarele "GPU Engine")
struct LhmRow { wstring hw, group, name, value, mn, mx; };
struct RamModule { wstring slot, maker, part; uint32_t mb = 0, speed = 0, cfgSpeed = 0; };

struct SysInfo {
    wstring pc, maker, model, os, build, installDate, board, bios, cpu, gpus;
    int cores = 0, threads = 0, baseMHz = 0;
    uint32_t l2KB = 0, l3KB = 0;
    std::vector<RamModule> ram;
};

struct Live {
    float cpu = 0, freq = NAN, baseFreq = 0;
    std::vector<float> cores;
    uint64_t memTotal = 0, memAvail = 0, commit = 0, commitLimit = 0;
    float diskR = 0, diskW = 0, netRx = 0, netTx = 0, diskAct = NAN;
    double diskRTot = 0, diskWTot = 0;
    uint64_t netRxTot = 0, netTxTot = 0;
    float cpuFanRpm = NAN;  // ventilator procesor (laptopuri ASUS)
    BatteryInfo bat;
    float cpuTemp = NAN, acpiTemp = NAN, asusTemp = NAN; int tempSrc = 0;  // 0 nimic, 1 ACPI, 2 LibreHardwareMonitor, 3 ASUS (EC)
    GpuInfo gpu;
    DWORD procs = 0, threads = 0;
    uint64_t uptimeSec = 0;
    float memPct() const { return memTotal ? 100.f * (memTotal - memAvail) / memTotal : 0; }
};

// H_PING / H_PINGGW: ping la internet / router (ms, NAN = fara raspuns); H_LOSS: % pachete pierdute spre internet in ultimul minut
enum HistId { H_CPU, H_RAM, H_GPU, H_GPUT, H_CPUT, H_GPUW, H_VRAM, H_DR, H_DW, H_RX, H_TX, H_FREQ, H_GMEM, H_DACT, H_PING, H_PINGGW, H_LOSS, H_COUNT };

// restarturi si erori grave din jurnalul Windows (events.cpp)
enum { EV_CRASH, EV_BSOD, EV_GPU, EV_HW, EV_UPDATE, EV_USER, EV_OTHER };
struct SysEvent {
    uint64_t time = 0;       // FILETIME (UTC)
    int kind = EV_OTHER;
    std::wstring detail;     // codul ecranului albastru sau programul care a cerut restartul
    bool powerOff = false;   // oprire, nu restart (doar pentru cele cerute)
    bool fromPower = false;  // din Kernel-Power 41
};
std::vector<SysEvent> readSysEvents(int days);

// sesiunile de joc (games.cpp): media si maximul pe durata jocului
enum { GS_CPU, GS_GPU, GS_GPUT, GS_CPUT, GS_GPUW, GS_VRAM, GS_RAM, GS_N };
struct GameSession {
    int64_t start = 0;  // secunde de la 1.1.1970
    int dur = 0;        // secunde
    std::wstring exe;   // programul aflat cel mai des in prim-plan ("" = necunoscut)
    float avg[GS_N], mx[GS_N];
    int thermalSec = 0, powerSec = 0, knownSec = 0;  // secunde cu frecventa redusa (temperatura / consum) din cele stiute
    float fpsAvg = NAN, fpsLow = NAN;  // cadre pe secunda: media si "1% low"; NAN = necunoscut (fara administrator sau alt API)
    GameSession() { for (int i = 0; i < GS_N; i++) avg[i] = mx[i] = NAN; }
};

// istoric lung: o valoare pe minut (media si maximul) pentru fiecare HistId, 7 zile, salvat pe disc (history.cpp)
struct LongHist {
    static const int SLOTS = 7 * 24 * 60;
    uint32_t stamp[SLOTS] = {};  // minutul (de la 1.1.1970) scris in slot; alt numar = slot gol
    float avg[SLOTS][H_COUNT], mx[SLOTS][H_COUNT];
    uint32_t curMin = 0;         // minutul in curs, inca neagregat
    double sum[H_COUNT] = {};
    int n[H_COUNT] = {};
    float cmax[H_COUNT] = {};
    bool dirty = false;
    void add(const float* vals);  // la fiecare citire (sub lock-ul exclusiv)
    // umple `out` cu Ring::N puncte pe ultimele `minutes` minute: media sau maximul fiecarui interval, NAN = fara date
    void bucket(int id, int minutes, bool useMax, Ring& out) const;
    bool load(const std::wstring& path);
    bool save(const std::wstring& path);
    void close() { flush(); }  // la iesire: scrie si minutul inceput
    // media si maximul pe ultimele `minutes` minute; false = fara date
    bool range(int id, int minutes, float& avg, float& mx) const;
private:
    void flush();
};

// "Vinovatul varfului" (culprits.cpp): programul de varf pe fiecare minut, 7 zile
enum { CU_CPU, CU_RAM, CU_DISK, CU_NET, CU_N };
struct Culprits {
    static const int SLOTS = 7 * 24 * 60;
    static const uint16_t NONE = 0xFFFF;
    struct Slot { uint32_t stamp; uint16_t name[CU_N]; float val[CU_N]; };  // val: % CPU, octeti RAM, octeti/s disc si retea
    Culprits();
    void addProcs(const std::vector<ProcRow>& rows);
    void addNet(const std::map<DWORD, std::pair<float, float>>& rates);
    // cel mai mare vinovat de tipul kind in minutele [from, to); false = nimic stiut
    bool best(int kind, uint32_t from, uint32_t to, wstring& name, float& val, uint32_t& minute) const;
    void close() { flush(); }
    bool load(const wstring& path);
    bool save(const wstring& path);
    bool dirty = false;
private:
    std::vector<Slot> slots;
    std::vector<wstring> names;
    std::unordered_map<wstring, uint16_t> index;
    uint32_t curMin = 0;
    int procSamples = 0, netSamples = 0;
    std::unordered_map<wstring, double> acc[CU_N];
    std::unordered_map<DWORD, wstring> pidName;
    uint16_t nameId(const wstring& n);
    void roll();
    void flush();
    void compact();
};

class Sensors {
public:
    LongHist longHist;
    Culprits culprits;
    std::wstring culPath;  // %APPDATA%\NimbusMON\culprits.bin
    std::wstring histPath;  // %APPDATA%\NimbusMON\history.bin (setat de aplicatie inainte de start)
    SRWLOCK lk = SRWLOCK_INIT;
    Live live;
    Ring hist[H_COUNT];
    Stat stat[H_COUNT];
    std::vector<Partition> parts;
    std::vector<DiskHealth> disks;
    std::vector<ProcRow> procs;
    std::vector<GpuProc> gpuProcs;  // doar cat e deschis tabul GPU
    bool gpuProcsOk = false;        // contoarele "GPU Engine" exista pe acest sistem
    float gpuEng[GPU_ENG_COUNT] = {NAN, NAN, NAN, NAN};  // incarcarea pe parti ale placii video, NAN = nu exista
    std::vector<LhmRow> lhm;
    std::vector<GameSession> games;  // ultimele 20, cele mai noi primele
    GameSession curGame;             // sesiunea in desfasurare (valabila cand gameActive)
    std::atomic<bool> gameActive{false};
    std::wstring gamesPath;          // %APPDATA%\NimbusMON\games.txt
    bool gameTick(const float* v, bool detailed, unsigned long long throttle, uint64_t nowMs, const FpsSample* fps);
    bool gameHot();  // placa video lucreaza tare: o sesiune e in curs sau poate incepe (atunci se numara cadrele)
    float fpsNow = NAN;  // cadrele pe secunda ale jocului acum; NAN = nu se numara sau nimic nu afiseaza
    void loadGames();
    void saveGames();
    std::vector<SysEvent> events;  // ultimele 30 de zile, cele mai noi primele
    bool eventsReady = false;
    SysInfo sys;
    bool sysReady = false, disksReady = false, lhmOk = false;
    uint64_t startedTick = GetTickCount64();

    NetConn conn;                 // adaptorul spre internet
    PingStat pingNet, pingGw;     // internet, router
    std::atomic<int> pingTarget{1};  // 0 oprit, 1 1.1.1.1, 2 8.8.8.8, 3 9.9.9.9
    bool netProcsOk = false;  // traficul pe proces e disponibil (sesiunea ETW ruleaza)
    // programul care foloseste cel mai mult reteaua acum (widget-uri); gol sub ~50 KB/s sau fara administrator
    wstring netTopName;
    float netTopRate = 0;
    std::atomic<bool> wantNetW{false};   // widget-urile arata reteaua
    std::atomic<bool> wantNetUi{false};  // Prezentare generala, lista "Retea"
    std::atomic<bool> wantProcs{false}; std::atomic<bool> wantGpuProcs{false};  // tabul Procese deschis -> coloana GPU
    std::atomic<bool> wantDetail{false};  // fereastra principala deschisa -> incarca NVML
    std::atomic<float> gpuLimitW{NAN};    // limita de consum memorata din NVML
    std::atomic<float> gpuWPerPct{NAN};   // calibrare: wati per procent de putere raportat de driver
    std::atomic<int> intervalMs{1000};
    HWND notify = nullptr;

    void start();
    void stop();
    void requestSlow() { slowReq = true; }
    // o problema gasita: nivel (2 critic, 1 avertisment), ce priveste (pentru butonul de actiune) si textul
    enum IssueKind { IK_CPUTEMP, IK_BAT, IK_GPU, IK_RAM, IK_PART, IK_DISK };
    struct Issue { int lvl; int kind; wstring msg; };
    void issueList(std::vector<Issue>& out);  // cele critice primele; apelantul tine lock-ul
    void issues(std::vector<wstring>& crit, std::vector<wstring>& warn);  // apelantul tine lock-ul

    struct Shared { Sensors* s; Shared(Sensors& x) : s(&x) { AcquireSRWLockShared(&x.lk); } ~Shared() { ReleaseSRWLockShared(&s->lk); } };

private:
    HANDLE thread = nullptr, stopEvt = nullptr;
    std::atomic<bool> slowReq{true};
    static DWORD WINAPI run(void* p);
    void loop();
};

extern Sensors g_sens;

int nvmlHelperMain(DWORD parentPid);

// hwinfo.cpp
SysInfo readSysInfo();
std::vector<DiskHealth> readDisks();
const wchar_t* throttleText(unsigned long long code, wstring& out);
