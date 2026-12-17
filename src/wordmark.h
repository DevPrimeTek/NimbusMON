// Inscriptia NimbusMON / NimbusCHK desenata vectorial (Direct2D), din imaginea de brand.
// "Nimbus" primeste culoarea textului temei (alb pe intunecat, inchis pe deschis);
// sufixul si linia curbata primesc culoarea de accent a produsului.
#pragma once
#include <d2d1.h>

enum WordmarkId { WM_NIMBUSMON = 0, WM_NIMBUSCHK = 1 };

// Culorile din imaginea de brand.
static const UINT32 WM_COLOR_MON = 0x00DDB2;  // turcoaz
static const UINT32 WM_COLOR_CHK = 0xFEC405;  // galben

// Latimea inscriptiei la inaltimea h (raportul se pastreaza).
float wordmarkWidth(WordmarkId id, float h);
// Deseneaza inscriptia cu coltul stanga-sus la (x, y) si inaltimea h. Intoarce latimea desenata.
// swoosh=false ascunde linia curbata (util sub ~18 px inaltime, unde devine prea subtire).
float wordmarkDraw(ID2D1RenderTarget* rt, WordmarkId id, float x, float y, float h,
                   D2D1_COLOR_F nimbus, D2D1_COLOR_F accent, bool swoosh = true);
// Elibereaza geometriile (la inchiderea aplicatiei sau cand se schimba fabrica Direct2D).
void wordmarkRelease();
