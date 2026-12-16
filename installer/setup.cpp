// NimbusMON Setup — instalator per-utilizator, fara drepturi de administrator si fara dependinte.
//
//   NimbusMON-Setup.exe                 instaleaza / actualizeaza (cu dialog)
//   NimbusMON-Setup.exe /quiet          instaleaza fara intrebari (pornire cu Windows activata)
//   uninstall.exe /uninstall [/quiet]   dezinstaleaza (apelat din Setari Windows > Aplicatii)
//
// Aplicatia (NimbusMON.exe) si licenta sunt incorporate ca resurse. Instalarea scrie doar in:
//   %LOCALAPPDATA%\Programs\NimbusMON, meniul Start, desktop si HKCU (Run + Uninstall).
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <commctrl.h>
#include <tlhelp32.h>
#include <string>
#include "../src/version.h"

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

using std::wstring;

namespace {
enum { RES_APP = 101, RES_LICENSE = 102 };
const wchar_t* APP = L"NimbusMON";
const wchar_t* UNINST_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\NimbusMON";
const wchar_t* RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const int BTN_GO = 100, BTN_OPEN = 101;

// ------------------------------------------------------------------ texte (RO / EN / RU)
int lang = 1;
enum S {
    S_TITLE, S_INSTALL_Q, S_UPDATE_Q, S_INSTALL_TXT, S_LICENSE_LINK, S_INSTALL_BTN, S_UPDATE_BTN, S_AUTOSTART,
    S_DONE, S_DONE_TXT, S_OPEN, S_CLOSE, S_ERR_WRITE, S_ERR_RUNNING,
    S_UN_TITLE, S_UN_Q, S_UN_TXT, S_UN_PURGE, S_UN_BTN, S_UN_DONE, S_COUNT
};
const wchar_t* TXT[S_COUNT][3] = {
    {L"Instalare NimbusMON %s", L"NimbusMON %s Setup", L"Установка NimbusMON %s"},
    {L"Instalezi NimbusMON?", L"Install NimbusMON?", L"Установить NimbusMON?"},
    {L"Actualizezi NimbusMON la versiunea %s?", L"Update NimbusMON to version %s?", L"Обновить NimbusMON до версии %s?"},
    {L"Monitorizare hardware pentru PC: temperaturi, încărcare, uzură și widget-uri pe desktop.\n\nSe instalează doar pentru utilizatorul curent, în:\n%s\n\n"
     L"NimbusMON este gratuit pentru uz personal și necomercial (licența PolyForm Noncommercial 1.0.0). Utilizarea comercială nu este permisă.",
     L"PC hardware monitoring: temperatures, load, wear and desktop widgets.\n\nInstalled for the current user only, in:\n%s\n\n"
     L"NimbusMON is free for personal and noncommercial use (PolyForm Noncommercial License 1.0.0). Commercial use is not permitted.",
     L"Мониторинг оборудования ПК: температуры, нагрузка, износ и виджеты на рабочем столе.\n\nУстанавливается только для текущего пользователя в:\n%s\n\n"
     L"NimbusMON бесплатен для личного и некоммерческого использования (лицензия PolyForm Noncommercial 1.0.0). Коммерческое использование запрещено."},
    {L"<a href=\"lic\">Citește licența</a>", L"<a href=\"lic\">Read the license</a>", L"<a href=\"lic\">Прочитать лицензию</a>"},
    {L"Instalează", L"Install", L"Установить"},
    {L"Actualizează", L"Update", L"Обновить"},
    {L"Pornește NimbusMON odată cu Windows (doar widget-urile)", L"Start NimbusMON with Windows (widgets only)", L"Запускать NimbusMON вместе с Windows (только виджеты)"},
    {L"NimbusMON a fost instalat.", L"NimbusMON has been installed.", L"NimbusMON установлен."},
    {L"Îl găsești în meniul Start și pe desktop. Se dezinstalează din Setări Windows › Aplicații.",
     L"You'll find it in the Start menu and on the desktop. Uninstall it from Windows Settings › Apps.",
     L"Ярлыки — в меню «Пуск» и на рабочем столе. Удаление — в Параметры Windows › Приложения."},
    {L"Deschide NimbusMON", L"Open NimbusMON", L"Открыть NimbusMON"},
    {L"Închide", L"Close", L"Закрыть"},
    {L"Nu am putut scrie:\n%s", L"Could not write:\n%s", L"Не удалось записать:\n%s"},
    {L"NimbusMON încă rulează. Închide-l din iconița din tray (Ieșire) și încearcă din nou.",
     L"NimbusMON is still running. Close it from its tray icon (Exit) and try again.",
     L"NimbusMON всё ещё работает. Закройте его через значок в трее (Выход) и повторите."},
    {L"Dezinstalare NimbusMON", L"Uninstall NimbusMON", L"Удаление NimbusMON"},
    {L"Dezinstalezi NimbusMON?", L"Uninstall NimbusMON?", L"Удалить NimbusMON?"},
    {L"Se șterg aplicația, scurtăturile și pornirea automată.", L"The app, its shortcuts and autostart entry will be removed.",
     L"Будут удалены приложение, ярлыки и автозапуск."},
    {L"Șterge și setările mele (poziția widget-urilor, tema, limba)", L"Also delete my settings (widget positions, theme, language)",
     L"Удалить и мои настройки (положение виджетов, тема, язык)"},
    {L"Dezinstalează", L"Uninstall", L"Удалить"},
    {L"NimbusMON a fost dezinstalat.", L"NimbusMON has been uninstalled.", L"NimbusMON удалён."},
};
const wchar_t* T(S s) { return TXT[s][lang]; }
wstring Fmt(const wchar_t* f, const wstring& a) { wchar_t b[2048]; swprintf_s(b, f, a.c_str()); return b; }

// ------------------------------------------------------------------ utilitare
wstring knownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr; wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &p))) r = p;
    CoTaskMemFree(p);
    return r;
}
wstring installDir() { return knownFolder(FOLDERID_UserProgramFiles) + L"\\NimbusMON"; }
wstring selfPath() { wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); return p; }

bool writeResource(int id, const wstring& path) {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r) return false;
    DWORD size = SizeofResource(nullptr, r);
    const void* data = LockResource(LoadResource(nullptr, r));
    wstring tmp = path + L".new";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    bool ok = WriteFile(f, data, size, &w, nullptr) && w == size;
    CloseHandle(f);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(tmp.c_str()); return false; }
    return true;
}

bool appRunning() {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe{sizeof pe};
    bool found = false;
    for (BOOL ok = Process32FirstW(s, &pe); ok && !found; ok = Process32NextW(s, &pe)) found = !_wcsicmp(pe.szExeFile, L"NimbusMON.exe");
    CloseHandle(s);
    return found;
}
// cere aplicatiei sa se inchida (mesajul e permis si cand ruleaza ca Administrator); asteapta pana la 8 s
bool closeApp() {
    if (!appRunning()) return true;
    UINT quit = RegisterWindowMessageW(L"NimbusMON.Quit");
    if (HWND h = FindWindowW(L"NimbusMONHost", nullptr)) PostMessageW(h, quit, 0, 0);
    for (int i = 0; i < 80; i++) { if (!appRunning()) return true; Sleep(100); }
    return false;
}

bool shortcut(const wstring& lnk, const wstring& target, const wstring& args, const wstring& dir) {
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&sl)))) return false;
    sl->SetPath(target.c_str()); sl->SetArguments(args.c_str()); sl->SetWorkingDirectory(dir.c_str());
    sl->SetIconLocation(target.c_str(), 0);
    sl->SetDescription(L"NimbusMON — PC hardware monitor");
    IPersistFile* pf = nullptr;
    bool ok = SUCCEEDED(sl->QueryInterface(IID_PPV_ARGS(&pf))) && SUCCEEDED(pf->Save(lnk.c_str(), TRUE));
    if (pf) pf->Release();
    sl->Release();
    return ok;
}

void regStr(HKEY k, const wchar_t* n, const wstring& v) { RegSetValueExW(k, n, 0, REG_SZ, (const BYTE*)v.c_str(), DWORD((v.size() + 1) * 2)); }
void regDw(HKEY k, const wchar_t* n, DWORD v) { RegSetValueExW(k, n, 0, REG_DWORD, (const BYTE*)&v, sizeof v); }

wstring installedVersion() {
    wchar_t b[64]; DWORD sz = sizeof b;
    if (RegGetValueW(HKEY_CURRENT_USER, UNINST_KEY, L"DisplayVersion", RRF_RT_REG_SZ, nullptr, b, &sz) == ERROR_SUCCESS) return b;
    return L"";
}

void setAutostart(const wstring& exe, bool on) {
    HKEY h;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_SET_VALUE, &h) != ERROR_SUCCESS) return;
    if (on) regStr(h, APP, L"\"" + exe + L"\" /tray");
    else RegDeleteValueW(h, APP);
    RegCloseKey(h);
}

// ------------------------------------------------------------------ dialoguri
HRESULT CALLBACK tdProc(HWND, UINT msg, WPARAM, LPARAM lp, LONG_PTR) {
    if (msg == TDN_HYPERLINK_CLICKED)
        ShellExecuteW(nullptr, L"open", L"" NM_URL "/blob/main/LICENSE.md", nullptr, nullptr, SW_SHOWNORMAL);
    return S_OK;
}

int ask(const wstring& title, const wstring& main, const wstring& content, const wchar_t* goText, const wchar_t* verify,
        bool verifyOn, bool* verifyOut, bool licenseLink, bool warn = false) {
    TASKDIALOG_BUTTON btn[] = {{BTN_GO, goText}};
    TASKDIALOGCONFIG c{sizeof c};
    c.hInstance = GetModuleHandleW(nullptr);
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_ENABLE_HYPERLINKS | TDF_POSITION_RELATIVE_TO_WINDOW | (verifyOn ? TDF_VERIFICATION_FLAG_CHECKED : 0);
    c.pszWindowTitle = title.c_str();
    c.pszMainIcon = warn ? TD_WARNING_ICON : MAKEINTRESOURCEW(1);
    c.pszMainInstruction = main.c_str();
    c.pszContent = content.c_str();
    c.cButtons = 1; c.pButtons = btn; c.nDefaultButton = BTN_GO;
    c.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    c.pszVerificationText = verify;
    if (licenseLink) { c.pszFooter = T(S_LICENSE_LINK); c.pszFooterIcon = TD_INFORMATION_ICON; }
    c.pfCallback = tdProc;
    int pressed = 0; BOOL v = FALSE;
    TaskDialogIndirect(&c, &pressed, nullptr, &v);
    if (verifyOut) *verifyOut = v != FALSE;
    return pressed;
}
void info(const wstring& title, const wstring& main, const wstring& content, bool error) {
    TASKDIALOGCONFIG c{sizeof c};
    c.hInstance = GetModuleHandleW(nullptr);
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
    c.pszWindowTitle = title.c_str();
    c.pszMainIcon = error ? TD_ERROR_ICON : MAKEINTRESOURCEW(1);
    c.pszMainInstruction = main.c_str();
    c.pszContent = content.c_str();
    c.dwCommonButtons = TDCBF_CLOSE_BUTTON;
    TaskDialogIndirect(&c, nullptr, nullptr, nullptr);
}

// ------------------------------------------------------------------ instalare
int install(bool quiet) {
    wstring dir = installDir(), exe = dir + L"\\NimbusMON.exe";
    wstring title = Fmt(T(S_TITLE), NM_VERSION_W);
    wstring prev = installedVersion();
    bool autostart = true;
    if (!quiet) {
        wstring q = prev.empty() ? T(S_INSTALL_Q) : Fmt(T(S_UPDATE_Q), NM_VERSION_W);
        if (ask(title, q, Fmt(T(S_INSTALL_TXT), dir), prev.empty() ? T(S_INSTALL_BTN) : T(S_UPDATE_BTN), T(S_AUTOSTART), true, &autostart, true) != BTN_GO)
            return 1;
    }
    if (!closeApp()) { if (!quiet) info(title, T(S_ERR_RUNNING), L"", true); return 2; }

    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    if (!writeResource(RES_APP, exe)) { if (!quiet) info(title, Fmt(T(S_ERR_WRITE), exe), T(S_ERR_RUNNING), true); return 3; }
    writeResource(RES_LICENSE, dir + L"\\LICENSE.md");
    wstring un = dir + L"\\uninstall.exe";
    if (_wcsicmp(selfPath().c_str(), un.c_str())) CopyFileW(selfPath().c_str(), un.c_str(), FALSE);

    shortcut(knownFolder(FOLDERID_Programs) + L"\\NimbusMON.lnk", exe, L"", dir);
    shortcut(knownFolder(FOLDERID_Desktop) + L"\\NimbusMON.lnk", exe, L"", dir);

    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, UNINST_KEY, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) == ERROR_SUCCESS) {
        SYSTEMTIME st; GetLocalTime(&st);
        wchar_t date[16]; swprintf_s(date, L"%04u%02u%02u", st.wYear, st.wMonth, st.wDay);
        WIN32_FILE_ATTRIBUTE_DATA fa{};
        GetFileAttributesExW(exe.c_str(), GetFileExInfoStandard, &fa);
        regStr(k, L"DisplayName", APP);
        regStr(k, L"DisplayVersion", NM_VERSION_W);
        regStr(k, L"Publisher", L"" NM_PUBLISHER);
        regStr(k, L"DisplayIcon", exe + L",0");
        regStr(k, L"InstallLocation", dir);
        regStr(k, L"InstallDate", date);
        regStr(k, L"URLInfoAbout", L"" NM_URL);
        regStr(k, L"HelpLink", L"" NM_URL "/issues");
        regStr(k, L"UninstallString", L"\"" + un + L"\" /uninstall");
        regStr(k, L"QuietUninstallString", L"\"" + un + L"\" /uninstall /quiet");
        regDw(k, L"NoModify", 1); regDw(k, L"NoRepair", 1);
        regDw(k, L"EstimatedSize", (fa.nFileSizeLow / 1024) * 2 + 64);
        RegCloseKey(k);
    }
    setAutostart(exe, autostart);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);

    if (quiet) return 0;
    TASKDIALOG_BUTTON btn[] = {{BTN_OPEN, T(S_OPEN)}};
    TASKDIALOGCONFIG c{sizeof c};
    c.hInstance = GetModuleHandleW(nullptr);
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
    c.pszWindowTitle = title.c_str();
    c.pszMainIcon = MAKEINTRESOURCEW(1);
    c.pszMainInstruction = T(S_DONE);
    c.pszContent = T(S_DONE_TXT);
    c.cButtons = 1; c.pButtons = btn; c.nDefaultButton = BTN_OPEN;
    c.dwCommonButtons = TDCBF_CLOSE_BUTTON;
    int pressed = 0;
    TaskDialogIndirect(&c, &pressed, nullptr, nullptr);
    if (pressed == BTN_OPEN) ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
    return 0;
}

// ------------------------------------------------------------------ dezinstalare
// Pasul 1 (uninstall.exe din folderul aplicatiei): confirma, apoi se copiaza in %TEMP% si continua de acolo,
// pentru ca un exe nu se poate sterge pe sine cat ruleaza.
// Pasul 2 (copia din %TEMP%): sterge fisierele cunoscute, scurtaturile si cheile, apoi se sterge si ea.
void removeFile(const wstring& p) { SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL); DeleteFileW(p.c_str()); }

int uninstallRun(const wstring& dir, bool purge, bool quiet, DWORD parent) {
    if (HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, parent)) { WaitForSingleObject(p, 10000); CloseHandle(p); }
    wstring title = T(S_UN_TITLE);
    if (!closeApp()) { if (!quiet) info(title, T(S_ERR_RUNNING), L"", true); return 2; }
    // doar fisierele instalate de noi; folderul se sterge doar daca a ramas gol
    for (auto* f : {L"\\NimbusMON.exe", L"\\uninstall.exe", L"\\LICENSE.md"}) removeFile(dir + f);
    RemoveDirectoryW(dir.c_str());
    removeFile(knownFolder(FOLDERID_Programs) + L"\\NimbusMON.lnk");
    removeFile(knownFolder(FOLDERID_Desktop) + L"\\NimbusMON.lnk");
    setAutostart(L"", false);
    RegDeleteKeyW(HKEY_CURRENT_USER, UNINST_KEY);
    if (purge) {
        wstring cfg = knownFolder(FOLDERID_RoamingAppData) + L"\\NimbusMON";
        removeFile(cfg + L"\\settings.ini");
        RemoveDirectoryW(cfg.c_str());
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    if (!quiet) info(title, T(S_UN_DONE), L"", false);
    // copia temporara se sterge dupa ce iese
    wstring cmd = L"cmd.exe /c ping 127.0.0.1 -n 3 >nul & del /f /q \"" + selfPath() + L"\"";
    STARTUPINFOW si{sizeof si}; si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    return 0;
}

int uninstall(bool quiet) {
    bool purge = false;
    if (!quiet && ask(T(S_UN_TITLE), T(S_UN_Q), T(S_UN_TXT), T(S_UN_BTN), T(S_UN_PURGE), false, &purge, false, true) != BTN_GO) return 1;
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp);
    wstring copy = wstring(tmp) + L"NimbusMON-uninstall.exe";
    if (!CopyFileW(selfPath().c_str(), copy.c_str(), FALSE)) return uninstallRun(installDir(), purge, quiet, 0);
    wstring cmd = L"\"" + copy + L"\" /uninstall-run " + std::to_wstring(GetCurrentProcessId()) + (purge ? L" /purge" : L"") + (quiet ? L" /quiet" : L"");
    STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return uninstallRun(installDir(), purge, quiet, 0);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return 0;
}
}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR cmd, int) {
    LANGID l = PRIMARYLANGID(GetUserDefaultUILanguage());
    lang = l == LANG_ROMANIAN ? 0 : l == LANG_RUSSIAN ? 2 : 1;
    typedef BOOL(WINAPI * SetCtx)(HANDLE);
    if (auto f = (SetCtx)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext")) f((HANDLE)-4);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool quiet = wcsstr(cmd, L"/quiet") || wcsstr(cmd, L"/S");
    int rc;
    if (const wchar_t* r = wcsstr(cmd, L"/uninstall-run ")) rc = uninstallRun(installDir(), wcsstr(cmd, L"/purge") != nullptr, quiet, (DWORD)_wtoi(r + 15));
    else if (wcsstr(cmd, L"/uninstall")) rc = uninstall(quiet);
    else rc = install(quiet);
    CoUninitialize();
    return rc;
}
