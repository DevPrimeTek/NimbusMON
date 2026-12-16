#pragma once
#include "common.h"

// Optimizarea (planuri de alimentare, curatare, TRIM, SFC/DISM...) s-a mutat in NimbusCHK.
// Aici a ramas doar inchiderea unui proces, folosita de tabul Procese.
bool killProcess(DWORD pid, wstring& err);
