// Calitatea conexiunii (tabul Retea): ping la router si la un server public, pachete pierdute,
// adaptorul folosit spre internet (IP, router, DNS, viteza legaturii) si, pe Wi-Fi, semnalul, banda si canalul.
// Ruleaza pe un fir separat ca un ping fara raspuns (pana la 1 s) sa nu intarzie celelalte masuratori.
// Ping-ul (ICMP) merge si fara administrator; datele Wi-Fi cer acces la locatie din Windows 11 24H2.
#include "sensors.h"
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <icmpapi.h>
#include <wlanapi.h>
#include <objbase.h>

namespace {
SRWLOCK lk = SRWLOCK_INIT;
NetConn conn;
PingStat pst[2];  // 0 internet, 1 router
HANDLE thread = nullptr, stopEvt = nullptr;

struct Win {  // ultimele 60 de ping-uri: raspuns sau pierdut
    static const int N = 60;
    float ms[N]; bool ok[N];
    int head = 0, count = 0;
    void push(bool o, float m) { ok[head] = o; ms[head] = m; head = (head + 1) % N; if (count < N) count++; }
    void clear() { head = count = 0; }
    void fill(PingStat& s, float last) const {
        s.last = last; s.sent = count;
        int k = 0, lost = 0; double sum = 0;
        for (int i = 0; i < count; i++) { if (ok[i]) { sum += ms[i]; k++; } else lost++; }
        s.avg = k ? float(sum / k) : NAN;
        s.loss = count ? 100.f * lost / count : NAN;
    }
} win[2];

const ULONG TARGETS[] = {0, 0x01010101, 0x08080808, 0x09090909};  // 1.1.1.1, 8.8.8.8, 9.9.9.9 (aceiasi octeti in orice ordine)

wstring ip4(ULONG a) {  // adresa in ordinea retelei
    auto* b = (const unsigned char*)&a;
    wchar_t s[20]; swprintf(s, 20, L"%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    return s;
}

// ---------------------------------------------------------------- Wi-Fi (wlanapi)
// Cu locatia oprita, apelurile Wi-Fi blocheaza firul si Windows deschide o fereastra care cere locatia.
// De aceea se citesc doar cand locatia e deja permisa (sistem, utilizator si aplicatii desktop).
bool locationAllowed() {
    auto val = [](HKEY root, const wchar_t* path) {
        wchar_t b[16] = {}; DWORD sz = sizeof b;
        if (RegGetValueW(root, path, L"Value", RRF_RT_REG_SZ, nullptr, b, &sz) != ERROR_SUCCESS) return wstring();
        return wstring(b);
    };
    const wchar_t* K = L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\location";
    const wchar_t* KN = L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\location\\NonPackaged";
    if (val(HKEY_LOCAL_MACHINE, K) == L"Deny" || val(HKEY_CURRENT_USER, K) == L"Deny") return false;
    return val(HKEY_CURRENT_USER, KN) == L"Allow";
}
HANDLE wlan = nullptr;
void readWifi(const char* adapterName, NetConn& c) {
    if (!locationAllowed()) { c.wifiDenied = true; return; }
    if (!wlan) {
        DWORD ver = 0;
        __try { if (WlanOpenHandle(2, nullptr, &ver, &wlan) != ERROR_SUCCESS) wlan = nullptr; }
        __except (EXCEPTION_EXECUTE_HANDLER) { wlan = nullptr; }
        if (!wlan) return;
    }
    WLAN_INTERFACE_INFO_LIST* il = nullptr;
    if (WlanEnumInterfaces(wlan, nullptr, &il) != ERROR_SUCCESS) return;
    for (DWORD i = 0; i < il->dwNumberOfItems; i++) {
        GUID gid = il->InterfaceInfo[i].InterfaceGuid;
        wchar_t gs[64]; StringFromGUID2(gid, gs, 64);
        char ga[64]; WideCharToMultiByte(CP_ACP, 0, gs, -1, ga, 64, nullptr, nullptr);
        if (_stricmp(ga, adapterName)) continue;
        DWORD sz = 0; void* p = nullptr; WLAN_OPCODE_VALUE_TYPE vt;
        DWORD r = WlanQueryInterface(wlan, &gid, wlan_intf_opcode_current_connection, nullptr, &sz, &p, &vt);
        if (r == ERROR_ACCESS_DENIED) { c.wifiDenied = true; break; }
        if (r != ERROR_SUCCESS) break;
        auto* ca = (WLAN_CONNECTION_ATTRIBUTES*)p;
        auto& as = ca->wlanAssociationAttributes;
        { int n = MultiByteToWideChar(CP_UTF8, 0, (const char*)as.dot11Ssid.ucSSID, (int)std::min<ULONG>(as.dot11Ssid.uSSIDLength, 32), nullptr, 0);
          c.ssid.resize(n); MultiByteToWideChar(CP_UTF8, 0, (const char*)as.dot11Ssid.ucSSID, (int)std::min<ULONG>(as.dot11Ssid.uSSIDLength, 32), c.ssid.data(), n); }
        c.signal = (int)as.wlanSignalQuality;
        c.wifiRxMbps = as.ulRxRate / 1000.f;
        int phy = (int)as.dot11PhyType;  // 7 HT, 8 VHT, 10 HE, 11 EHT
        c.wifiGen = phy == 11 ? 7 : phy == 10 ? 6 : phy == 8 ? 5 : phy == 7 ? 4 : 0;
        DOT11_MAC_ADDRESS bssid; memcpy(bssid, as.dot11Bssid, sizeof bssid);
        DOT11_SSID ssid = as.dot11Ssid;
        WlanFreeMemory(p);
        LONG rssi = 0; p = nullptr;
        if (WlanQueryInterface(wlan, &gid, wlan_intf_opcode_rssi, nullptr, &sz, &p, &vt) == ERROR_SUCCESS && sz >= sizeof(LONG)) { rssi = *(LONG*)p; WlanFreeMemory(p); }
        c.rssi = rssi < 0 ? rssi : 0;
        p = nullptr;
        if (WlanQueryInterface(wlan, &gid, wlan_intf_opcode_channel_number, nullptr, &sz, &p, &vt) == ERROR_SUCCESS && sz >= sizeof(ULONG)) { c.channel = (int)*(ULONG*)p; WlanFreeMemory(p); }
        // banda: frecventa punctului de acces la care esti conectat (6 GHz nu se poate deduce din canal)
        WLAN_BSS_LIST* bl = nullptr;
        if (WlanGetNetworkBssList(wlan, &gid, &ssid, dot11_BSS_type_infrastructure, TRUE, nullptr, &bl) == ERROR_SUCCESS) {
            for (DWORD k = 0; k < bl->dwNumberOfItems; k++)
                if (!memcmp(bl->wlanBssEntries[k].dot11Bssid, bssid, sizeof bssid)) {
                    ULONG f = bl->wlanBssEntries[k].ulChCenterFrequency;  // kHz
                    c.ghz = f >= 5925000 ? 6.f : f >= 4900000 ? 5.f : f > 0 ? 2.4f : 0.f;
                    if (!c.rssi && bl->wlanBssEntries[k].lRssi < 0) c.rssi = bl->wlanBssEntries[k].lRssi;
                }
            WlanFreeMemory(bl);
        }
        if (c.ghz == 0 && c.channel) c.ghz = c.channel <= 14 ? 2.4f : 5.f;
        break;
    }
    WlanFreeMemory(il);
}

// ---------------------------------------------------------------- adaptorul spre internet
ULONG readConn(NetConn& c) {  // intoarce adresa routerului (0 = necunoscuta)
    c = NetConn();
    sockaddr_in dst{}; dst.sin_family = AF_INET; dst.sin_addr.s_addr = 0x01010101;
    DWORD idx = 0;
    if (GetBestInterfaceEx((sockaddr*)&dst, &idx) != NO_ERROR) return 0;
    ULONG sz = 16 * 1024;
    std::vector<char> buf(sz);
    ULONG r = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_ANYCAST, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &sz);
    if (r == ERROR_BUFFER_OVERFLOW) { buf.resize(sz); r = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_ANYCAST, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &sz); }
    if (r != NO_ERROR) return 0;
    ULONG gw = 0;
    for (auto* a = (IP_ADAPTER_ADDRESSES*)buf.data(); a; a = a->Next) {
        if (a->IfIndex != idx) continue;
        c.ok = true;
        c.adapter = a->Description ? a->Description : L"";
        c.wifi = a->IfType == IF_TYPE_IEEE80211;
        c.linkBps = std::max(a->TransmitLinkSpeed == ~0ull ? 0 : a->TransmitLinkSpeed, a->ReceiveLinkSpeed == ~0ull ? 0 : a->ReceiveLinkSpeed);
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next)
            if (u->Address.lpSockaddr->sa_family == AF_INET) { c.ip = ip4(((sockaddr_in*)u->Address.lpSockaddr)->sin_addr.s_addr); break; }
        for (auto* g = a->FirstGatewayAddress; g; g = g->Next)
            if (g->Address.lpSockaddr->sa_family == AF_INET) { gw = ((sockaddr_in*)g->Address.lpSockaddr)->sin_addr.s_addr; c.gateway = ip4(gw); break; }
        for (auto* d = a->FirstDnsServerAddress; d; d = d->Next)
            if (d->Address.lpSockaddr->sa_family == AF_INET) { c.dns = ip4(((sockaddr_in*)d->Address.lpSockaddr)->sin_addr.s_addr); break; }
        if (c.wifi) readWifi(a->AdapterName, c);
        break;
    }
    return gw;
}

// ---------------------------------------------------------------- firul
DWORD WINAPI run(void*) {
    HANDLE icmp = IcmpCreateFile();
    HANDLE ev[2] = {CreateEventW(nullptr, FALSE, FALSE, nullptr), CreateEventW(nullptr, FALSE, FALSE, nullptr)};
    char data[32]; memset(data, 'N', sizeof data);
    const DWORD RS = sizeof(ICMP_ECHO_REPLY) + sizeof data + 8 + 64;
    char reply[2][RS];
    ULONG gw = 0; int tick = 0, lastTarget = -1; ULONG lastGw = 0;
    uint64_t next = GetTickCount64();
    for (;;) {
        if (tick % 5 == 0) {  // adaptorul si Wi-Fi-ul: la 5 s
            NetConn c;
            gw = readConn(c);
            AcquireSRWLockExclusive(&lk); conn = std::move(c); ReleaseSRWLockExclusive(&lk);
        }
        tick++;
        int tg = g_sens.pingTarget.load();
        if (tg != lastTarget) { win[0].clear(); lastTarget = tg; }
        if (gw != lastGw) { win[1].clear(); lastGw = gw; }
        ULONG dst[2] = {tg > 0 && tg < 4 ? TARGETS[tg] : 0, tg > 0 ? gw : 0};
        bool sent[2] = {};
        for (int i = 0; i < 2; i++) {
            if (!dst[i] || icmp == INVALID_HANDLE_VALUE) continue;
            ResetEvent(ev[i]);
            DWORD r = IcmpSendEcho2(icmp, ev[i], nullptr, nullptr, dst[i], data, sizeof data, nullptr, reply[i], RS, 1000);
            sent[i] = r != 0 || GetLastError() == ERROR_IO_PENDING;
        }
        float last[2] = {NAN, NAN};
        for (int i = 0; i < 2; i++) {
            if (!dst[i] || icmp == INVALID_HANDLE_VALUE) continue;
            bool ok = false; float ms = NAN;  // trimiterea esuata pe loc (fara retea) conteaza ca pachet pierdut
            if (sent[i] && WaitForSingleObject(ev[i], 1500) == WAIT_OBJECT_0 && IcmpParseReplies(reply[i], RS)) {
                auto* e = (ICMP_ECHO_REPLY*)reply[i];
                if (e->Status == IP_SUCCESS) { ok = true; ms = (float)e->RoundTripTime; }
            }
            win[i].push(ok, ms);
            last[i] = ms;
        }
        PingStat s[2];
        for (int i = 0; i < 2; i++) if (dst[i]) win[i].fill(s[i], last[i]);
        AcquireSRWLockExclusive(&lk); pst[0] = s[0]; pst[1] = s[1]; ReleaseSRWLockExclusive(&lk);
        next += 1000;
        uint64_t now = GetTickCount64();
        if (next < now) next = now;
        if (WaitForSingleObject(stopEvt, (DWORD)(next - now)) != WAIT_TIMEOUT) break;
    }
    if (icmp != INVALID_HANDLE_VALUE) IcmpCloseHandle(icmp);
    CloseHandle(ev[0]); CloseHandle(ev[1]);
    if (wlan) { WlanCloseHandle(wlan, nullptr); wlan = nullptr; }
    return 0;
}
}  // namespace

void netmonStart() {
    if (thread) return;
    stopEvt = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    thread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr);
}

void netmonStop() {
    if (!thread) return;
    SetEvent(stopEvt);
    WaitForSingleObject(thread, 3000);
    CloseHandle(thread); CloseHandle(stopEvt);
    thread = stopEvt = nullptr;
}

void netmonTake(NetConn& c, PingStat& inet, PingStat& router) {
    AcquireSRWLockShared(&lk);
    c = conn; inet = pst[0]; router = pst[1];
    ReleaseSRWLockShared(&lk);
}
