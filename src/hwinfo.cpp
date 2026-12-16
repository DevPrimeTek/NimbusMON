// Informatii statice: registru, SMBIOS, discuri (IOCTL/NVMe health log), programe la pornire.
#include "sensors.h"
#include "lang.h"
#include <winioctl.h>
#include <shlobj.h>
#include <ctime>

namespace {
wstring regStr(HKEY root, const wchar_t* key, const wchar_t* val) {
    wchar_t buf[512]; DWORD sz = sizeof buf;
    if (RegGetValueW(root, key, val, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, buf, &sz) == ERROR_SUCCESS)
        return trim(buf);
    return L"";
}
DWORD regDword(HKEY root, const wchar_t* key, const wchar_t* val) {
    DWORD v = 0, sz = sizeof v;
    RegGetValueW(root, key, val, RRF_RT_REG_DWORD, nullptr, &v, &sz);
    return v;
}

void readSmbiosRam(std::vector<RamModule>& out) {
    UINT sz = GetSystemFirmwareTable('RSMB', 0, nullptr, 0);
    if (!sz) return;
    std::vector<BYTE> buf(sz);
    GetSystemFirmwareTable('RSMB', 0, buf.data(), sz);
    DWORD len = *(DWORD*)&buf[4];
    BYTE* p = &buf[8];
    BYTE* end = p + std::min<DWORD>(len, sz - 8);
    while (p + 4 < end) {
        BYTE type = p[0], flen = p[1];
        if (flen < 4 || p + flen > end) break;
        // tabela de siruri
        std::vector<std::string> strs;
        BYTE* s = p + flen;
        while (s < end && *s) { std::string t((char*)s); strs.push_back(t); s += t.size() + 1; }
        BYTE* next = s + 1;
        if (s < end && s == p + flen) next = s + 2;  // fara siruri: doi de zero
        else next = s + 1;
        auto S = [&](int off) -> wstring {
            if (off >= flen) return L"";
            int i = p[off];
            return (i > 0 && i <= (int)strs.size()) ? trim(utf8(strs[i - 1].c_str())) : L"";
        };
        if (type == 17 && flen >= 0x15) {
            WORD size = *(WORD*)(p + 0x0C);
            if (size && size != 0xFFFF) {
                RamModule m;
                m.mb = (size == 0x7FFF && flen >= 0x20) ? *(DWORD*)(p + 0x1C) : ((size & 0x8000) ? (size & 0x7FFF) / 1024 : size);
                m.slot = S(0x10);
                m.maker = S(0x17);
                m.part = S(0x1A);
                m.speed = flen >= 0x17 ? *(WORD*)(p + 0x15) : 0;
                m.cfgSpeed = flen >= 0x22 ? *(WORD*)(p + 0x20) : m.speed;
                out.push_back(m);
            }
        }
        if (type == 127) break;
        p = next;
    }
}
}  // namespace

SysInfo readSysInfo() {
    SysInfo s;
    wchar_t name[256]; DWORD n = 256;
    if (GetComputerNameW(name, &n)) s.pc = name;
    const wchar_t* bios = L"HARDWARE\\DESCRIPTION\\System\\BIOS";
    s.maker = regStr(HKEY_LOCAL_MACHINE, bios, L"SystemManufacturer");
    s.model = regStr(HKEY_LOCAL_MACHINE, bios, L"SystemProductName");
    s.board = regStr(HKEY_LOCAL_MACHINE, bios, L"BaseBoardManufacturer") + L" " + regStr(HKEY_LOCAL_MACHINE, bios, L"BaseBoardProduct");
    s.bios = regStr(HKEY_LOCAL_MACHINE, bios, L"BIOSVersion") + L"  (" + regStr(HKEY_LOCAL_MACHINE, bios, L"BIOSReleaseDate") + L")";
    const wchar_t* cpu = L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
    s.cpu = regStr(HKEY_LOCAL_MACHINE, cpu, L"ProcessorNameString");
    s.baseMHz = regDword(HKEY_LOCAL_MACHINE, cpu, L"~MHz");
    const wchar_t* nt = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    wstring prod = regStr(HKEY_LOCAL_MACHINE, nt, L"ProductName");
    wstring build = regStr(HKEY_LOCAL_MACHINE, nt, L"CurrentBuild");
    if (_wtoi(build.c_str()) >= 22000) { size_t i = prod.find(L"Windows 10"); if (i != wstring::npos) prod.replace(i, 10, L"Windows 11"); }
    s.os = prod + L" " + regStr(HKEY_LOCAL_MACHINE, nt, L"DisplayVersion");
    s.build = build + L"." + std::to_wstring(regDword(HKEY_LOCAL_MACHINE, nt, L"UBR"));
    time_t inst = regDword(HKEY_LOCAL_MACHINE, nt, L"InstallDate");
    if (inst) { tm t; localtime_s(&t, &inst); wchar_t b[32]; wcsftime(b, 32, L"%Y-%m-%d", &t); s.installDate = b; }

    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationAll, nullptr, &len);
    std::vector<BYTE> buf(len);
    if (GetLogicalProcessorInformationEx(RelationAll, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)buf.data(), &len)) {
        for (DWORD off = 0; off < len;) {
            auto* e = (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)(buf.data() + off);
            if (e->Relationship == RelationProcessorCore) {
                s.cores++;
                for (int g = 0; g < e->Processor.GroupCount; g++) {
                    KAFFINITY m = e->Processor.GroupMask[g].Mask;
                    while (m) { s.threads += (int)(m & 1); m >>= 1; }
                }
            } else if (e->Relationship == RelationCache) {
                if (e->Cache.Level == 2) s.l2KB += e->Cache.CacheSize / 1024;
                if (e->Cache.Level == 3) s.l3KB += e->Cache.CacheSize / 1024;
            }
            off += e->Size;
        }
    }
    readSmbiosRam(s.ram);

    DISPLAY_DEVICEW dd{sizeof dd};
    std::vector<wstring> gpus;
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); i++) {
        wstring g = dd.DeviceString;
        if (std::find(gpus.begin(), gpus.end(), g) == gpus.end()) gpus.push_back(g);
    }
    for (auto& g : gpus) s.gpus += (s.gpus.empty() ? L"" : L"  ·  ") + g;
    return s;
}

// =================================================================== discuri
namespace {
bool query(HANDLE h, STORAGE_PROPERTY_ID id, std::vector<BYTE>& out, size_t size = 4096) {
    STORAGE_PROPERTY_QUERY q{}; q.PropertyId = id; q.QueryType = PropertyStandardQuery;
    out.assign(size, 0);
    DWORD ret = 0;
    return DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, out.data(), (DWORD)size, &ret, nullptr) && ret > 0;
}
uint64_t le64(const BYTE* p) { uint64_t v; memcpy(&v, p, 8); return v; }

void nvmeHealth(HANDLE h, DiskHealth& d) {
    size_t len = FIELD_OFFSET(STORAGE_PROPERTY_QUERY, AdditionalParameters) + sizeof(STORAGE_PROTOCOL_SPECIFIC_DATA) + 512;
    std::vector<BYTE> buf(len, 0);
    auto* q = (STORAGE_PROPERTY_QUERY*)buf.data();
    q->PropertyId = StorageDeviceProtocolSpecificProperty;
    q->QueryType = PropertyStandardQuery;
    auto* ps = (STORAGE_PROTOCOL_SPECIFIC_DATA*)q->AdditionalParameters;
    ps->ProtocolType = ProtocolTypeNvme;
    ps->DataType = NVMeDataTypeLogPage;
    ps->ProtocolDataRequestValue = 2;  // SMART / Health Information
    ps->ProtocolDataRequestSubValue = 0;
    ps->ProtocolDataOffset = sizeof(STORAGE_PROTOCOL_SPECIFIC_DATA);
    ps->ProtocolDataLength = 512;
    DWORD ret = 0;
    if (!DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, buf.data(), (DWORD)len, buf.data(), (DWORD)len, &ret, nullptr)) return;
    auto* desc = (STORAGE_PROTOCOL_DATA_DESCRIPTOR*)buf.data();
    auto* pd = &desc->ProtocolSpecificData;
    if (pd->ProtocolDataOffset < sizeof(STORAGE_PROTOCOL_SPECIFIC_DATA) || pd->ProtocolDataLength < 512) return;
    const BYTE* L = (const BYTE*)pd + pd->ProtocolDataOffset;
    d.healthRead = true;
    d.critWarn = L[0];
    int k = L[1] | (L[2] << 8);
    if (k > 200) d.temp = float(k - 273);
    d.spare = L[3];
    d.wear = L[5];
    d.readTB = le64(L + 32) * 512000.0 / 1e12;
    d.writtenTB = le64(L + 48) * 512000.0 / 1e12;
    d.powerCycles = (int64_t)le64(L + 112);
    d.hours = (int64_t)le64(L + 128);
    d.unsafeShutdowns = (int64_t)le64(L + 144);
    d.mediaErrors = (int64_t)le64(L + 160);
}
}  // namespace

std::vector<DiskHealth> readDisks() {
    std::vector<DiskHealth> out;
    int misses = 0;
    for (int i = 0; i < 32 && misses < 4; i++) {
        wchar_t path[64]; swprintf(path, 64, L"\\\\.\\PhysicalDrive%d", i);
        HANDLE h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) { misses++; continue; }
        misses = 0;
        DiskHealth d; d.index = i;
        std::vector<BYTE> b;
        if (query(h, StorageDeviceProperty, b)) {
            auto* sd = (STORAGE_DEVICE_DESCRIPTOR*)b.data();
            if (sd->ProductIdOffset) d.model = trim(utf8((char*)b.data() + sd->ProductIdOffset));
            if (sd->VendorIdOffset) {
                wstring v = trim(utf8((char*)b.data() + sd->VendorIdOffset));
                if (!v.empty() && d.model.find(v) == wstring::npos) d.model = v + L" " + d.model;
            }
            static const wchar_t* bus[] = {L"?", L"SCSI", L"ATAPI", L"ATA", L"1394", L"SSA", L"Fibre", L"USB", L"RAID", L"iSCSI", L"SAS", L"SATA", L"SD", L"MMC", L"Virtual", L"FileBacked", L"Spaces", L"NVMe", L"SCM", L"UFS"};
            d.bus = sd->BusType < 20 ? bus[sd->BusType] : L"?";
            d.nvme = sd->BusType == BusTypeNvme;
        }
        if (query(h, StorageDeviceSeekPenaltyProperty, b)) d.ssd = !((DEVICE_SEEK_PENALTY_DESCRIPTOR*)b.data())->IncursSeekPenalty;
        if (query(h, StorageDeviceTemperatureProperty, b)) {
            auto* td = (STORAGE_TEMPERATURE_DATA_DESCRIPTOR*)b.data();
            if (td->InfoCount && td->TemperatureInfo[0].Temperature > -100 && td->TemperatureInfo[0].Temperature < 200)
                d.temp = td->TemperatureInfo[0].Temperature;
        }
        DISK_GEOMETRY_EX geo; DWORD ret;
        if (DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, nullptr, 0, &geo, sizeof geo, &ret, nullptr)) d.size = geo.DiskSize.QuadPart;
        if (d.nvme) nvmeHealth(h, d);
        CloseHandle(h);
        out.push_back(d);
    }
    return out;
}

// =================================================================== pornire Windows
namespace {
const wchar_t* RUN = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* RUN32 = L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* APPR_RUN = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
const wchar_t* APPR_RUN32 = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run32";
const wchar_t* APPR_FOLDER = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\StartupFolder";

bool approved(HKEY root, const wchar_t* key, const wstring& name) {
    BYTE v[12]; DWORD sz = sizeof v;
    if (RegGetValueW(root, key, name.c_str(), RRF_RT_REG_BINARY, nullptr, v, &sz) != ERROR_SUCCESS) return true;
    return !(v[0] & 1);  // 02/06 activ, 03/07 dezactivat
}
void enumRun(HKEY root, const wchar_t* key, const wchar_t* appr, const wchar_t* where, bool canEdit, std::vector<StartupItem>& out) {
    HKEY h;
    if (RegOpenKeyExW(root, key, 0, KEY_READ, &h) != ERROR_SUCCESS) return;
    for (DWORD i = 0;; i++) {
        wchar_t name[256]; DWORD nl = 256; BYTE data[2048]; DWORD dl = sizeof data - 2, type;
        if (RegEnumValueW(h, i, name, &nl, nullptr, &type, data, &dl) != ERROR_SUCCESS) break;
        if (type != REG_SZ && type != REG_EXPAND_SZ) continue;
        data[dl] = data[dl + 1] = 0;
        StartupItem it; it.name = name; it.cmd = (wchar_t*)data; it.where = where;
        it.root = root; it.approvedKey = appr; it.enabled = approved(root, appr, it.name); it.canToggle = canEdit;
        out.push_back(it);
    }
    RegCloseKey(h);
}
void enumFolder(int csidl, HKEY root, const wchar_t* where, bool canEdit, std::vector<StartupItem>& out) {
    wchar_t dir[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr, csidl, nullptr, 0, dir))) return;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((wstring(dir) + L"\\*").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (!_wcsicmp(fd.cFileName, L"desktop.ini")) continue;
        StartupItem it; it.name = fd.cFileName; it.cmd = wstring(dir) + L"\\" + fd.cFileName; it.where = where;
        it.root = root; it.approvedKey = APPR_FOLDER; it.enabled = approved(root, APPR_FOLDER, it.name); it.canToggle = canEdit;
        out.push_back(it);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
}
}  // namespace

std::vector<StartupItem> readStartup() {
    std::vector<StartupItem> out;
    bool adm = isAdmin();
    enumRun(HKEY_CURRENT_USER, RUN, APPR_RUN, L"Utilizator (registru)", true, out);
    enumRun(HKEY_LOCAL_MACHINE, RUN, APPR_RUN, L"Toți utilizatorii (registru)", adm, out);
    enumRun(HKEY_LOCAL_MACHINE, RUN32, APPR_RUN32, L"Toți utilizatorii (32-bit)", adm, out);
    enumFolder(CSIDL_STARTUP, HKEY_CURRENT_USER, L"Folder Startup utilizator", true, out);
    enumFolder(CSIDL_COMMON_STARTUP, HKEY_LOCAL_MACHINE, L"Folder Startup comun", adm, out);
    return out;
}

bool setStartupEnabled(const StartupItem& it, bool on) {
    HKEY h;
    if (RegCreateKeyExW(it.root, it.approvedKey.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr) != ERROR_SUCCESS) return false;
    BYTE v[12] = {};
    v[0] = on ? 0x02 : 0x03;
    if (!on) { FILETIME ft; GetSystemTimeAsFileTime(&ft); memcpy(v + 4, &ft, 8); }
    bool ok = RegSetValueExW(h, it.name.c_str(), 0, REG_BINARY, v, sizeof v) == ERROR_SUCCESS;
    RegCloseKey(h);
    return ok;
}

const wchar_t* throttleText(unsigned long long c, wstring& out) {
    out.clear();
    static const struct { unsigned long long bit; const wchar_t* t; } T[] = {
        {0x1, L"inactiv"}, {0x2, L"setare aplicație"}, {0x4, L"limită de putere"}, {0x8, L"încetinire hardware"},
        {0x10, L"sync boost"}, {0x20, L"TERMIC (software)"}, {0x40, L"TERMIC (hardware)"},
        {0x80, L"frână de putere"}, {0x100, L"ceas display"}};
    if (!c) return out.assign(tr(L"niciuna — frecvență maximă disponibilă")).c_str();
    unsigned long long known = 0;
    for (auto& x : T) { known |= x.bit; if (c & x.bit) out += (out.empty() ? L"" : L", ") + wstring(tr(x.t)); }
    if (c & ~known) out += (out.empty() ? L"" : L", ") + F(tr(L"alt motiv (0x%llx)"), c & ~known);
    return out.c_str();
}
