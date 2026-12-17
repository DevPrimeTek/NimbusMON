#pragma once
#include "common.h"
#include "lang.h"
#include "version.h"

#define APP_NAME L"NimbusMON"

// moduri widget (valorile raman stabile in settings.ini)
enum WidgetMode { WM_COMPACT = 0, WM_SEPARATE = 1, WM_OFF = 2, WM_BAR_CARD = 3, WM_BAR_MINI = 4, WM_MODES };
// W_COMPACT = panoul vertical; W_CPU..W_STOR = widget-uri separate; W_BAR = banda orizontala (card / compact)
enum WKind { W_COMPACT, W_CPU, W_GPU, W_RAM, W_DISK, W_NET, W_STOR, W_BAR, W_COUNT };
const int W_SEP_FIRST = W_CPU, W_SEP_END = W_BAR;
enum ThemeMode { TH_DARK = 0, TH_LIGHT = 1, TH_SYSTEM = 2 };

struct Settings {
    int widgetMode = WM_COMPACT;
    int theme = TH_DARK;
    bool sep[W_COUNT] = {false, true, true, true, true, true, true, false};
    bool topmost = false;
    bool locked = false;
    bool clickThrough = false;  // clicurile trec prin widget-uri (nu se pot muta sau apasa)
    bool hotkey = true;         // Ctrl+Alt+W ascunde / arata widget-urile
    int opacity = 100;   // % (tot widget-ul)
    int bgOpacity = 70;  // % doar fundalul widget-urilor (textul ramane opac)
    int lang = -1;       // 0 romana, 1 engleza, 2 rusa (-1 = dupa limba Windows)
    int interval = 1000; // ms
    bool notify = true;  // notificari Windows la probleme
    int notifyTemp = 90; // pragul de temperatura CPU/GPU pentru notificari (°C)
    int wx[W_COUNT], wy[W_COUNT];
    Settings() { for (int i = 0; i < W_COUNT; i++) wx[i] = wy[i] = INT_MIN; }
};

extern Settings g_set;

// istoricul alertelor aratate (cele mai noi primele, cel mult 50); %APPDATA%\NimbusMON\alerts.txt
struct AlertRec { uint64_t time; std::wstring key, title, text; };  // time = FILETIME (UTC)
extern std::vector<AlertRec> g_alerts;
void notifyAlert(const std::wstring& key, const std::wstring& title, const std::wstring& text);  // notificare + istoric (daca sunt pornite)
extern HINSTANCE g_inst;
extern HWND g_host;  // fereastra ascunsa (tray + mesaje)
extern HWND g_main;  // fereastra principala (poate fi nullptr)

void loadSettings();
void saveSettings();
bool autostartEnabled();
void setAutostart(bool on);
void showMain(int tab = -1);
void quitApp();
void relaunchAdmin();
void notifyCheck();       // notificari Windows la probleme (apelata la fiecare actualizare)
void setLanguage(int l);  // schimba limba interfetei (salveaza si redeseneaza)
void applyTheme();   // recalculeaza paleta (inclusiv "ca Windows") si redeseneaza tot
HICON appIconHandle();

// mainwin.cpp
void mainCreate();
void mainOnTick();
bool mainVisible();
void mainThemeChanged();
enum { TAB_SETTINGS = 7 };

// widgets.cpp
void widgetsApply();
extern bool widgetsHidden;  // ascunse temporar cu Ctrl+Alt+W
void widgetsToggle();
extern bool hotkeyOk;       // false = Ctrl+Alt+W e folosita deja de alt program
void hotkeyApply();
void widgetsUpdate();
void widgetsDestroy();
void widgetMenu(HWND owner, POINT pt);
