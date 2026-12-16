// Inchiderea unui proces (tabul Procese). Actiunile de optimizare s-au mutat in NimbusCHK.
#include "actions.h"
#include "lang.h"

bool killProcess(DWORD pid, wstring& err) {
    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!h) { err = F(tr(L"acces refuzat (cod %lu)"), GetLastError()); return false; }
    bool ok = TerminateProcess(h, 1) != 0;
    if (!ok) err = F(tr(L"cod %lu"), GetLastError());
    CloseHandle(h);
    return ok;
}