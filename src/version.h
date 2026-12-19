#pragma once
// Versiunea aplicatiei: o singura sursa pentru exe, resurse si instalator.
#define NM_VER_MAJOR 1
#define NM_VER_MINOR 21
#define NM_VER_PATCH 0
#define NM_STR2(x) #x
#define NM_STR(x) NM_STR2(x)
#define NM_VERSION_A NM_STR(NM_VER_MAJOR) "." NM_STR(NM_VER_MINOR) "." NM_STR(NM_VER_PATCH)
#define NM_VERSION_W L"" NM_VERSION_A
#define NM_PUBLISHER "DevPrimeTek by Stefan Barbu"
#define NM_URL "https://github.com/DevPrimeTek/NimbusMON"
// Depozitul public cu release-uri (comun pentru aplicatiile Nimbus): tag-uri "<App>-v<x.y.z>", aceleasi fisiere ca azi.
#define NIMBUS_RELEASES_REPO "DevPrimeTek/Nimbus-releases"
// ID-ul produsului din Microsoft Store (12 caractere, din Partner Center). Gol = nu se arata nimic.
#define NIMBUS_STORE_ID ""
