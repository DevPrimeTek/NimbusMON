// Verificarea de actualizari: o data pe zi (si la cerere, din Setari) intreaba GitHub care e ultima versiune publicata.
// O singura cerere HTTPS catre api.github.com, fara date despre utilizator (doar numele si versiunea aplicatiei, ca User-Agent).
// Rezultatul ajunge la fereastra ascunsa prin WM_APP_UPD (wParam = versiunea gasita sau 0, lParam = 1 daca a fost cerut de mana).
#include "app.h"
#include <winhttp.h>
#include <bcrypt.h>
#include <shlobj.h>
#include <shellapi.h>
#include <cstdio>
#include <string>
#pragma comment(lib, "bcrypt.lib")

std::atomic<int> g_updState{UPD_IDLE};
std::atomic<int> g_updProg{0};
int g_updVer = 0;

namespace {
DWORD WINAPI updThread(void* manual) {
    int ver = 0;
    HINTERNET s = WinHttpOpen(L"NimbusMON/" NM_VERSION_W, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (s) {
        WinHttpSetTimeouts(s, 5000, 5000, 10000, 10000);
        HINTERNET c = WinHttpConnect(s, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
        HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", L"/repos/DevPrimeTek/NimbusMON/releases/latest", nullptr, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                        : nullptr;
        if (r && WinHttpSendRequest(r, L"Accept: application/vnd.github+json\r\n", (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(r, nullptr)) {
            DWORD code = 0, sz = sizeof code;
            WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
            std::string body;
            char tmp[4096];
            DWORD n = 0;
            while (body.size() < 256 * 1024 && WinHttpReadData(r, tmp, sizeof tmp, &n) && n) body.append(tmp, n);
            size_t p = code == 200 ? body.find("\"tag_name\"") : std::string::npos;
            if (p != std::string::npos) {
                p = body.find('"', body.find(':', p));
                int a = 0, b = 0, c2 = 0;
                if (p != std::string::npos && sscanf_s(body.c_str() + p + 1, "v%d.%d.%d", &a, &b, &c2) == 3 && a >= 0 && b >= 0 && c2 >= 0 && b < 100 && c2 < 100)
                    ver = updVerNum(a, b, c2);
            }
        }
        if (r) WinHttpCloseHandle(r);
        if (c) WinHttpCloseHandle(c);
        WinHttpCloseHandle(s);
    }
    PostMessageW(g_host, WM_APP_UPD, (WPARAM)ver, manual ? 1 : 0);
    return 0;
}
// GET https://github.com/<cale>; urmeaza redirectarile (catre serverul de fisiere GitHub); prog: actualizeaza g_updProg
bool githubGet(const wstring& pathPart, std::string& body, size_t cap, bool prog) {
    bool ok = false;
    HINTERNET s = WinHttpOpen(L"NimbusMON/" NM_VERSION_W, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return false;
    WinHttpSetTimeouts(s, 10000, 10000, 20000, 30000);
    HINTERNET c = WinHttpConnect(s, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", pathPart.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    if (r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
        DWORD code = 0, total = 0, sz = sizeof code;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
        sz = sizeof total;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &total, &sz, WINHTTP_NO_HEADER_INDEX);
        if (code == 200) {
            char tmp[16384];
            DWORD n = 0;
            ok = true;
            while (WinHttpReadData(r, tmp, sizeof tmp, &n) && n) {
                if (body.size() + n > cap) { ok = false; break; }
                body.append(tmp, n);
                if (prog && total) g_updProg = (int)(100.0 * body.size() / total);
            }
            if (total && body.size() != total) ok = false;
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok && !body.empty();
}
std::string sha256Hex(const std::string& data) {
    std::string hex;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hh = nullptr;
    unsigned char dig[32];
    if (BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0)) &&
        BCRYPT_SUCCESS(BCryptCreateHash(alg, &hh, nullptr, 0, nullptr, 0, 0)) &&
        BCRYPT_SUCCESS(BCryptHashData(hh, (PUCHAR)data.data(), (ULONG)data.size(), 0)) && BCRYPT_SUCCESS(BCryptFinishHash(hh, dig, 32, 0))) {
        char b[3];
        for (unsigned char x : dig) { sprintf_s(b, "%02x", x); hex += b; }
    }
    if (hh) BCryptDestroyHash(hh);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return hex;
}
wstring tempDir() { wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t); return t; }

// descarca SHA256SUMS.txt si instalatorul versiunii noi, compara amprenta si porneste instalatorul
DWORD WINAPI dlThread(void* pv) {
    int ver = (int)(intptr_t)pv;
    wstring vt = updVerText(ver), base = L"/DevPrimeTek/NimbusMON/releases/download/v" + vt + L"/";
    std::string file = "NimbusMON-Setup-";
    for (wchar_t ch : vt) file += (char)ch;  // doar cifre si puncte
    file += ".exe";
    std::string sums, setup, want;
    bool ok = false;
    if (githubGet(base + L"SHA256SUMS.txt", sums, 64 * 1024, false)) {
        // randuri "<sha256>  <fisier>"
        size_t p = sums.find(file);
        if (p != std::string::npos) {
            size_t ls = sums.rfind('\n', p);
            ls = ls == std::string::npos ? 0 : ls + 1;
            want = sums.substr(ls, 64);
            for (auto& ch : want) ch = (char)tolower((unsigned char)ch);
        }
    }
    if (want.size() == 64 && githubGet(base + std::wstring(file.begin(), file.end()), setup, 32 * 1024 * 1024, true) && sha256Hex(setup) == want) {
        wstring path = tempDir() + std::wstring(file.begin(), file.end());
        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD w = 0;
        bool wrote = f != INVALID_HANDLE_VALUE && WriteFile(f, setup.data(), (DWORD)setup.size(), &w, nullptr) && w == setup.size();
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        if (wrote) {
            // instalatorul inchide aplicatia (mesajul NimbusMON.Quit), o inlocuieste si o reporneste
            wstring cmd = L"\"" + path + L"\" /quiet /relaunch";
            STARTUPINFOW si{sizeof si};
            PROCESS_INFORMATION pi{};
            ok = CreateProcessW(path.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi) != 0;
            if (ok) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
            else DeleteFileW(path.c_str());
        }
    }
    PostMessageW(g_host, WM_APP_UPDDL, ok ? 1 : 0, 0);
    return 0;
}
}  // namespace

bool updInstalled() {
    wchar_t self[MAX_PATH], *pf = nullptr;
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_UserProgramFiles, 0, nullptr, &pf))) dir = wstring(pf) + L"\\NimbusMON\\NimbusMON.exe";
    CoTaskMemFree(pf);
    return !dir.empty() && !_wcsicmp(self, dir.c_str());
}
void updInstall() {
    if (!updInstalled()) { ShellExecuteW(nullptr, L"open", NM_RELEASES_URL, nullptr, nullptr, SW_SHOWNORMAL); return; }  // varianta portabila
    int st = g_updState.load();
    if (st == UPD_DOWNLOADING || st == UPD_INSTALLING || g_updVer <= UPD_CUR) return;
    g_updState = UPD_DOWNLOADING;
    g_updProg = 0;
    HANDLE t = CreateThread(nullptr, 0, dlThread, (void*)(intptr_t)g_updVer, 0, nullptr);
    if (t) CloseHandle(t);
    else g_updState = UPD_DLFAIL;
}
void updCleanup() {
    WIN32_FIND_DATAW fd;
    wstring d = tempDir();
    HANDLE h = FindFirstFileW((d + L"NimbusMON-Setup-*.exe").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do DeleteFileW((d + fd.cFileName).c_str());
    while (FindNextFileW(h, &fd));
    FindClose(h);
}

void updStart(bool manual) {
    int st = g_updState.load();
    if (st == UPD_CHECKING || st == UPD_DOWNLOADING || st == UPD_INSTALLING) return;
    g_updState = UPD_CHECKING;
    HANDLE t = CreateThread(nullptr, 0, updThread, manual ? (void*)1 : nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    else g_updState = UPD_ERROR;
}
wstring updVerText(int v) { return F(L"%d.%d.%d", v / 10000, v / 100 % 100, v % 100); }
