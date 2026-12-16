#pragma once
#include "common.h"

// Optimizarea (planuri de alimentare, curatare, TRIM, SFC/DISM...) s-a mutat in NimbusCHK.
// Aici au ramas inchiderea unui proces (tabul Procese) si eliberarea memoriei (tabul CPU & RAM).
bool killProcess(DWORD pid, wstring& err);

// Elibereaza memoria nefolosita a programelor din fundal (le goleste setul de lucru) si, ca administrator,
// cache-ul din memorie (lista "standby"). Programele din "protect" nu sunt atinse. Dureaza 1-3 s.
struct RamCleanResult {
    int64_t freed = 0;         // cu cat a scazut memoria folosita (octeti; poate fi 0)
    int trimmed = 0;           // programe din fundal golite
    int skipped = 0;           // programe protejate
    bool cachePurged = false;  // cache-ul golit (doar ca administrator)
};
RamCleanResult freeRam(const std::vector<DWORD>& protect);
