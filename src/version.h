#pragma once
// Versiunea aplicatiei: o singura sursa pentru exe, resurse si instalator.
#define NM_VER_MAJOR 1
#define NM_VER_MINOR 17
#define NM_VER_PATCH 0
#define NM_STR2(x) #x
#define NM_STR(x) NM_STR2(x)
#define NM_VERSION_A NM_STR(NM_VER_MAJOR) "." NM_STR(NM_VER_MINOR) "." NM_STR(NM_VER_PATCH)
#define NM_VERSION_W L"" NM_VERSION_A
#define NM_PUBLISHER "DevPrimeTek by Stefan Barbu"
#define NM_URL "https://github.com/DevPrimeTek/NimbusMON"
