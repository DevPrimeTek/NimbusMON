// Istoricul lung: pentru fiecare masuratoare (HistId) se pastreaza o valoare pe minut, media si maximul,
// pe ultimele 7 zile. Se salveaza in %APPDATA%\NimbusMON\history.bin (~1,2 MB) la 10 minute si la iesire,
// ca graficele "24 h" si "7 zile" sa arate si ce s-a intamplat inainte de pornirea aplicatiei.
// Minutele in care aplicatia nu a rulat raman goale (NAN) si apar ca pauze in grafic.
#include "sensors.h"
#include <ctime>

namespace {
const uint32_t MAGIC = 0x31484D4E;  // "NMH1"
const uint32_t VERSION = 1;
uint32_t nowMinute() { return (uint32_t)(_time64(nullptr) / 60); }
}  // namespace

void LongHist::flush() {
    if (!curMin) return;
    bool any = false;
    for (int i = 0; i < H_COUNT; i++) any |= n[i] > 0;
    if (!any) return;
    int s = curMin % SLOTS;
    stamp[s] = curMin;
    for (int i = 0; i < H_COUNT; i++) {
        avg[s][i] = n[i] ? float(sum[i] / n[i]) : NAN;
        mx[s][i] = n[i] ? cmax[i] : NAN;
    }
    dirty = true;
}

void LongHist::add(const float* vals) {
    uint32_t m = nowMinute();
    if (m != curMin) {
        flush();
        curMin = m;
        for (int i = 0; i < H_COUNT; i++) { sum[i] = 0; n[i] = 0; cmax[i] = -INFINITY; }
    }
    for (int i = 0; i < H_COUNT; i++) {
        float v = vals[i];
        if (std::isnan(v)) continue;
        sum[i] += v; n[i]++;
        cmax[i] = std::max(cmax[i], v);
    }
}

void LongHist::bucket(int id, int minutes, bool useMax, Ring& out) const {
    out.head = out.count = 0;
    uint32_t now = nowMinute(), start = now - (uint32_t)minutes + 1;
    for (int b = 0; b < Ring::N; b++) {
        uint32_t from = start + (uint32_t)((int64_t)b * minutes / Ring::N), to = start + (uint32_t)((int64_t)(b + 1) * minutes / Ring::N);
        if (to <= from) to = from + 1;
        double s = 0; int k = 0; float m = -INFINITY;
        for (uint32_t t = from; t < to; t++) {
            float a, x;
            if (t == curMin && n[id]) { a = float(sum[id] / n[id]); x = cmax[id]; }  // minutul in curs
            else {
                int sl = t % SLOTS;
                if (stamp[sl] != t) continue;
                a = avg[sl][id]; x = mx[sl][id];
            }
            if (std::isnan(a)) continue;
            s += a; k++; m = std::max(m, x);
        }
        out.push(!k ? NAN : useMax ? m : float(s / k));
    }
}

bool LongHist::range(int id, int minutes, float& a, float& m) const {
    uint32_t now = nowMinute();
    double s = 0; int k = 0; m = -INFINITY;
    for (uint32_t t = now - (uint32_t)minutes + 1; t <= now; t++) {
        float av, x;
        if (t == curMin && n[id]) { av = float(sum[id] / n[id]); x = cmax[id]; }
        else { int sl = t % SLOTS; if (stamp[sl] != t) continue; av = avg[sl][id]; x = mx[sl][id]; }
        if (std::isnan(av)) continue;
        s += av; k++; m = std::max(m, x);
    }
    a = k ? float(s / k) : NAN;
    if (!k) m = NAN;
    return k > 0;
}

bool LongHist::load(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    uint32_t hdr[4] = {};
    DWORD r = 0;
    bool ok = ReadFile(f, hdr, sizeof hdr, &r, nullptr) && r == sizeof hdr && hdr[0] == MAGIC && hdr[1] == VERSION && hdr[2] >= 1 && hdr[2] <= H_COUNT && hdr[3] == SLOTS;
    ok = ok && ReadFile(f, stamp, sizeof stamp, &r, nullptr) && r == sizeof stamp;
    if (ok && hdr[2] == H_COUNT) {
        ok = ReadFile(f, avg, sizeof avg, &r, nullptr) && r == sizeof avg;
        ok = ok && ReadFile(f, mx, sizeof mx, &r, nullptr) && r == sizeof mx;
    } else if (ok) {  // fisier dintr-o versiune cu mai putine masuratori: se pastreaza, cele noi pornesc goale
        const uint32_t oc = hdr[2];
        std::vector<float> tmp((size_t)SLOTS * oc);
        DWORD want = DWORD(tmp.size() * sizeof(float));
        for (int pass = 0; pass < 2 && ok; pass++) {
            ok = ReadFile(f, tmp.data(), want, &r, nullptr) && r == want;
            float (*dst)[H_COUNT] = pass ? mx : avg;
            for (int s = 0; ok && s < SLOTS; s++)
                for (int i = 0; i < H_COUNT; i++) dst[s][i] = (uint32_t)i < oc ? tmp[(size_t)s * oc + i] : NAN;
        }
    }
    CloseHandle(f);
    if (!ok) memset(stamp, 0, sizeof stamp);  // fisier vechi sau stricat: se porneste de la zero
    return ok;
}

bool LongHist::save(const std::wstring& path) {
    if (path.empty()) return false;
    std::wstring tmp = path + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    uint32_t hdr[4] = {MAGIC, VERSION, H_COUNT, SLOTS};
    DWORD w = 0;
    bool ok = WriteFile(f, hdr, sizeof hdr, &w, nullptr) && WriteFile(f, stamp, sizeof stamp, &w, nullptr) &&
              WriteFile(f, avg, sizeof avg, &w, nullptr) && WriteFile(f, mx, sizeof mx, &w, nullptr);
    CloseHandle(f);
    if (ok) ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
    if (!ok) DeleteFileW(tmp.c_str());
    else dirty = false;
    return ok;
}
