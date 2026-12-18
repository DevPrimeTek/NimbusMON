// "Vinovatul varfului": pentru fiecare minut din ultimele 7 zile, programul care a folosit cel mai mult
// procesorul, memoria, discul si reteaua, cu valoarea lui. Lista proceselor se citeste la ~5 s (un singur
// apel NtQuerySystemInformation); reteaua pe program vine din sesiunea ETW, doar cand ruleaza (administrator).
// Procesele cu acelasi nume se aduna (toate procesele chrome = "chrome"). Fisierul e %APPDATA%\NimbusMON\culprits.bin
// (~0,3 MB), salvat odata cu istoricul.
#include "sensors.h"
#include <ctime>

namespace {
const uint32_t MAGIC = 0x31434D4E;  // "NMC1"
const uint32_t VERSION = 1;
const size_t MAX_NAMES = 8000;      // peste atat, la sfarsitul minutului raman doar numele folosite
uint32_t nowMinute() { return (uint32_t)(_time64(nullptr) / 60); }
wstring shortName(const wstring& n) {
    if (n.size() > 4 && !_wcsicmp(n.c_str() + n.size() - 4, L".exe")) return n.substr(0, n.size() - 4);
    return n;
}
}  // namespace

Culprits::Culprits() : slots(SLOTS) { for (auto& s : slots) s.stamp = 0; }

uint16_t Culprits::nameId(const wstring& n) {
    auto it = index.find(n);
    if (it != index.end()) return it->second;
    if (names.size() >= 0xFFFE) return NONE;
    names.push_back(n);
    return index[n] = uint16_t(names.size() - 1);
}

void Culprits::roll() {
    uint32_t m = nowMinute();
    if (m == curMin) return;
    flush();
    curMin = m;
    for (auto& a : acc) a.clear();
    procSamples = netSamples = 0;
}

void Culprits::flush() {
    if (!curMin || (!procSamples && !netSamples)) return;
    Slot& s = slots[curMin % SLOTS];
    s.stamp = curMin;
    for (int k = 0; k < CU_N; k++) {
        s.name[k] = NONE; s.val[k] = 0;
        int div = k == CU_RAM ? 1 : k == CU_NET ? netSamples : procSamples;
        if (!div) continue;
        const wstring* best = nullptr; double bv = 0;
        for (auto& [n, v] : acc[k]) if (v > bv) { bv = v; best = &n; }
        if (best) { s.name[k] = nameId(*best); s.val[k] = float(bv / div); }
    }
    dirty = true;
    if (names.size() > MAX_NAMES) compact();
}

// la fiecare citire a proceselor; ProcRow.cpu = % din tot procesorul, mem = memoria privata, io = octeti/s
void Culprits::addProcs(const std::vector<ProcRow>& rows) {
    roll();
    std::unordered_map<wstring, double> ram;
    pidName.clear();
    for (auto& p : rows) {
        wstring n = shortName(p.name);
        pidName[p.pid] = n;
        if (p.cpu > 0) acc[CU_CPU][n] += p.cpu;
        ram[n] += (double)p.mem;
        if (p.io > 0) acc[CU_DISK][n] += p.io;
    }
    for (auto& [n, v] : ram) { double& m = acc[CU_RAM][n]; m = std::max(m, v); }
    procSamples++;
}

// la fiecare masuratoare cat ruleaza sesiunea ETW de retea: octeti/s pe proces (primit, trimis)
void Culprits::addNet(const std::map<DWORD, std::pair<float, float>>& rates) {
    roll();
    for (auto& [pid, r] : rates) {
        auto it = pidName.find(pid);
        if (it == pidName.end() || r.first + r.second <= 0) continue;
        acc[CU_NET][it->second] += r.first + r.second;
    }
    netSamples++;
}

// pastreaza doar numele folosite de minutele salvate
void Culprits::compact() {
    std::vector<wstring> nn;
    std::unordered_map<wstring, uint16_t> ni;
    for (auto& s : slots) {
        if (!s.stamp) continue;
        for (auto& id : s.name) {
            if (id == NONE || id >= names.size()) { id = NONE; continue; }
            auto it = ni.find(names[id]);
            if (it == ni.end()) { nn.push_back(names[id]); it = ni.emplace(names[id], uint16_t(nn.size() - 1)).first; }
            id = it->second;
        }
    }
    names.swap(nn);
    index.swap(ni);
}

bool Culprits::best(int kind, uint32_t from, uint32_t to, wstring& name, float& val, uint32_t& minute) const {
    bool found = false;
    val = 0;
    for (uint32_t t = from; t < to; t++) {
        const Slot& s = slots[t % SLOTS];
        if (s.stamp != t || s.name[kind] == NONE || s.name[kind] >= names.size()) continue;
        if (!found || s.val[kind] > val) { found = true; val = s.val[kind]; name = names[s.name[kind]]; minute = t; }
    }
    // minutul in curs, inca neinchis
    if (curMin >= from && curMin < to) {
        int div = kind == CU_RAM ? 1 : kind == CU_NET ? netSamples : procSamples;
        if (div) for (auto& [n, v] : acc[kind]) if (v / div > val || !found) { found = true; val = float(v / div); name = n; minute = curMin; }
    }
    return found;
}

bool Culprits::load(const wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD r = 0;
    uint32_t hdr[5] = {};
    bool ok = ReadFile(f, hdr, sizeof hdr, &r, nullptr) && r == sizeof hdr && hdr[0] == MAGIC && hdr[1] == VERSION && hdr[2] == SLOTS &&
              hdr[3] == CU_N && hdr[4] < 0xFFFE;
    std::vector<wstring> nn;
    for (uint32_t i = 0; ok && i < hdr[4]; i++) {
        uint16_t len = 0;
        ok = ReadFile(f, &len, 2, &r, nullptr) && r == 2 && len < 1024;
        wstring s(len, L'\0');
        if (ok && len) ok = ReadFile(f, s.data(), len * 2, &r, nullptr) && r == len * 2u;
        nn.push_back(s);
    }
    std::vector<Slot> sl(SLOTS);
    ok = ok && ReadFile(f, sl.data(), DWORD(sizeof(Slot) * SLOTS), &r, nullptr) && r == sizeof(Slot) * SLOTS;
    CloseHandle(f);
    if (!ok) return false;  // fisier vechi sau stricat: se porneste de la zero
    names.swap(nn);
    index.clear();
    for (size_t i = 0; i < names.size(); i++) index[names[i]] = uint16_t(i);
    slots.swap(sl);
    return true;
}

bool Culprits::save(const wstring& path) {
    if (path.empty()) return false;
    wstring tmp = path + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    uint32_t hdr[5] = {MAGIC, VERSION, SLOTS, CU_N, (uint32_t)names.size()};
    bool ok = WriteFile(f, hdr, sizeof hdr, &w, nullptr);
    for (auto& n : names) {
        uint16_t len = (uint16_t)std::min<size_t>(n.size(), 1023);
        ok = ok && WriteFile(f, &len, 2, &w, nullptr) && (!len || WriteFile(f, n.data(), len * 2, &w, nullptr));
    }
    ok = ok && WriteFile(f, slots.data(), DWORD(sizeof(Slot) * SLOTS), &w, nullptr);
    CloseHandle(f);
    if (ok) ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
    if (!ok) DeleteFileW(tmp.c_str());
    else dirty = false;
    return ok;
}
