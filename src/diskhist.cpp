// Sanatatea discurilor in timp: o inregistrare pe zi pentru fiecare disc (uzura, rezerva, erori de citire, temperatura maxima,
// ore, scris total), in %APPDATA%\NimbusMON\diskhealth.txt, ultimele 120 de zile. Fata de zilele de dinainte se anunta
// erorile noi, viata ramasa sub 50 / 25 / 10%, rezerva care scade cu 10 puncte si o zi mult mai calda decat de obicei.
// Fiecare schimbare se anunta o singura data (pragurile anuntate se pastreaza in fisier, deci si dupa repornire).
#include "app.h"
#include "lang.h"
#include "sensors.h"
#include <cstdio>

namespace {
struct DayRec {
    int day = 0;  // aaaallzz, ora locala
    wstring key;
    int wear = -1, spare = -1;
    int64_t err = -1, hours = -1;
    float tmax = NAN;
    double wtb = -1;
    int64_t annErr = -1;  // erorile deja anuntate
    int annLife = 0;      // treapta de viata deja anuntata (0 = peste 50%, 1 = sub 50, 2 = sub 25, 3 = sub 10)
    int annSpare = -1;    // rezerva fata de care se masoara scaderea
    int annTemp = 0;      // ziua calda a fost anuntata
};
std::vector<DayRec> recs;
wstring path;
uint64_t lastSave = 0, lastRun = 0;
bool dirty = false;

int today() { SYSTEMTIME st; GetLocalTime(&st); return st.wYear * 10000 + st.wMonth * 100 + st.wDay; }
wstring dayText(int d) { return F(L"%02d.%02d.%04d", d % 100, d / 100 % 100, d / 10000); }
wstring keyOf(const DiskHealth& d) { return d.model + F(L"#%llu", (unsigned long long)(d.size / 1000000000ull)); }
int lifeBand(int wear) { int life = 100 - wear; return wear < 0 ? 0 : life <= 10 ? 3 : life <= 25 ? 2 : life <= 50 ? 1 : 0; }

void save() {
    FILE* f = nullptr;
    if (path.empty() || _wfopen_s(&f, path.c_str(), L"w, ccs=UTF-8") || !f) return;
    for (auto& r : recs)
        fwprintf(f, L"%d\t%s\t%d\t%d\t%lld\t%.1f\t%lld\t%.3f\t%lld\t%d\t%d\t%d\n", r.day, r.key.c_str(), r.wear, r.spare, r.err,
                 std::isnan(r.tmax) ? -1.f : r.tmax, r.hours, r.wtb, r.annErr, r.annLife, r.annSpare, r.annTemp);
    fclose(f);
    dirty = false;
    lastSave = GetTickCount64();
}
void load() {
    recs.clear();
    FILE* f = nullptr;
    if (path.empty() || _wfopen_s(&f, path.c_str(), L"r, ccs=UTF-8") || !f) return;
    wchar_t line[1024], key[512];
    while (fgetws(line, 1024, f)) {
        DayRec r;
        float t = -1;
        // cheia poate avea spatii: se citeste pana la tab
        if (swscanf_s(line, L"%d\t%511[^\t]\t%d\t%d\t%lld\t%f\t%lld\t%lf\t%lld\t%d\t%d\t%d", &r.day, key, 512, &r.wear, &r.spare, &r.err, &t, &r.hours,
                      &r.wtb, &r.annErr, &r.annLife, &r.annSpare, &r.annTemp) == 12) {
            r.key = key;
            r.tmax = t < 0 ? NAN : t;
            recs.push_back(r);
        }
    }
    fclose(f);
}
const DayRec* prevOf(const wstring& key, int day) {  // cea mai noua zi de dinainte
    const DayRec* p = nullptr;
    for (auto& r : recs)
        if (r.key == key && r.day < day && (!p || r.day > p->day)) p = &r;
    return p;
}
}  // namespace

void diskHistInit(const wstring& file) { path = file; load(); }

// apelata la fiecare actualizare (firul interfetei); lucreaza o data pe minut
void diskHistUpdate() {
    uint64_t now = GetTickCount64();
    if (path.empty() || now - lastRun < 60000 || now - g_sens.startedTick < 30000) return;
    lastRun = now;
    std::vector<DiskHealth> disks;
    { Sensors::Shared s(g_sens); if (!g_sens.disksReady) return; disks = g_sens.disks; }
    int day = today();
    struct Note { wstring key, title, text; };
    std::vector<Note> notes;
    for (auto& d : disks) {
        if (!d.healthRead && std::isnan(d.temp)) continue;
        wstring key = keyOf(d);
        DayRec* r = nullptr;
        for (auto& x : recs) if (x.key == key && x.day == day) { r = &x; break; }
        if (!r) {
            DayRec n;
            n.day = day; n.key = key;
            if (const DayRec* p = prevOf(key, day)) { n.annErr = p->annErr; n.annLife = p->annLife; n.annSpare = p->annSpare; }
            else { n.annErr = d.mediaErrors; n.annLife = lifeBand(d.wear); n.annSpare = d.spare; }  // prima zi: nimic de anuntat
            recs.push_back(n);
            r = &recs.back();
        }
        r->wear = d.wear; r->spare = d.spare; r->err = d.mediaErrors; r->hours = d.hours; r->wtb = d.writtenTB;
        if (!std::isnan(d.temp) && (std::isnan(r->tmax) || d.temp > r->tmax)) r->tmax = d.temp;
        dirty = true;
        const wchar_t* name = d.model.c_str();
        if (d.mediaErrors >= 0) {
            if (r->annErr < 0) r->annErr = d.mediaErrors;
            else if (d.mediaErrors > r->annErr) {
                notes.push_back({L"dhErr" + key, tr(L"Erori noi pe disc"),
                                 F(tr(L"%s: %lld erori de citire noi (total %lld). Fă o copie de siguranță a datelor."), name, d.mediaErrors - r->annErr, d.mediaErrors)});
                r->annErr = d.mediaErrors;
            }
        }
        int band = lifeBand(d.wear);
        if (band > r->annLife) {
            notes.push_back({L"dhLife" + key, tr(L"Discul se uzează"), F(tr(L"%s: viața rămasă a scăzut la %d%%."), name, 100 - d.wear)});
            r->annLife = band;
        }
        if (d.spare >= 0) {
            if (r->annSpare < 0) r->annSpare = d.spare;
            else if (d.spare <= r->annSpare - 10) {
                notes.push_back({L"dhSpare" + key, tr(L"Rezerva discului scade"), F(tr(L"%s: rezerva a scăzut la %d%% (era %d%%)."), name, d.spare, r->annSpare)});
                r->annSpare = d.spare;
            }
        }
        // ziua calda: fata de maximul obisnuit din ultimele 7 zile (cel putin 3 zile cunoscute)
        if (!r->annTemp && !std::isnan(r->tmax) && r->tmax >= 55) {
            float sum = 0; int n = 0;
            for (auto& x : recs)
                if (x.key == key && x.day < day && x.day >= day - 7 && !std::isnan(x.tmax)) { sum += x.tmax; n++; }
            if (n >= 3 && r->tmax >= sum / n + 8) {
                notes.push_back({L"dhTemp" + key, tr(L"Discul e mai cald ca de obicei"),
                                 F(tr(L"%s: %.0f °C azi, de obicei cel mult %.0f °C. Verifică aerisirea."), name, r->tmax, sum / n)});
                r->annTemp = 1;
            }
        }
    }
    // ultimele 120 de zile
    std::vector<int> days;
    for (auto& x : recs) days.push_back(x.day);
    std::sort(days.begin(), days.end());
    days.erase(std::unique(days.begin(), days.end()), days.end());
    if (days.size() > 120) {
        int cut = days[days.size() - 120];
        recs.erase(std::remove_if(recs.begin(), recs.end(), [cut](const DayRec& x) { return x.day < cut; }), recs.end());
    }
    if (!notes.empty() || (dirty && now - lastSave >= 600000) || lastSave == 0) save();
    for (auto& n : notes) notifyAlert(n.key, n.title, n.text);
}

void diskHistFlush() { if (dirty) save(); }

// rezumatul pentru un disc: de cand e urmarit si cum s-au schimbat valorile ("" daca nu exista inregistrari)
wstring diskTrend(const DiskHealth& d) {
    wstring key = keyOf(d);
    const DayRec *first = nullptr, *last = nullptr;
    float sum = 0; int n = 0, day = today();
    for (auto& r : recs) {
        if (r.key != key) continue;
        if (!first || r.day < first->day) first = &r;
        if (!last || r.day > last->day) last = &r;
        if (r.day > day - 7 && !std::isnan(r.tmax)) { sum = std::max(sum, r.tmax); n++; }
    }
    if (!first) return L"";
    wstring s = F(tr(L"Urmărit din %s"), dayText(first->day).c_str());
    if (first->wear >= 0 && last->wear >= 0) s += L"  ·  " + F(tr(L"viață rămasă %d%% → %d%%"), 100 - first->wear, 100 - last->wear);
    if (first->err >= 0 && last->err >= 0) s += L"  ·  " + F(tr(L"erori %lld → %lld"), first->err, last->err);
    if (first->spare >= 0 && last->spare >= 0 && first->spare != last->spare) s += L"  ·  " + F(tr(L"rezervă %d%% → %d%%"), first->spare, last->spare);
    if (n) s += L"  ·  " + F(tr(L"temp. max %.0f °C (7 zile)"), sum);
    return s;
}
