# Benzi orizontale — plan de implementare

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Benzile orizontale arată încărcare + temperatură pentru CPU/GPU și toate discurile (max. 4).

**Architecture:** Doar `src/widgets.cpp` (desenare immediate-mode cu `Gfx`) și `src/lang.cpp` (traduceri RO→EN/RU). Datele există deja în `g_sens.live` și `g_sens.parts`.

**Tech Stack:** C++17, Win32, Direct2D/DirectWrite, MSVC (`build.bat`).

**Spec:** `docs/superpowers/specs/2026-12-16-benzi-orizontale-design.md`

## Global Constraints
- Pragurile de culoare existente: CPU 80/90 °C (doar `tempSrc == 2`), GPU 80/87 °C, disc 85/95 % (`levelRgb`).
- Maximum 4 partiții în bandă.
- Fiecare text nou în română trece prin `tr()` și are intrare `{ro, en, ru}` în `lang.cpp`.
- Panoul vertical și widget-urile separate rămân neschimbate.

## Review Focus
- Senzor lipsă (GPU fără date, `tempSrc == 0`): se afișează „—”, nu `nan`.
- O singură partiție: cardul Discuri nu lasă gol urât; 5+ partiții: se taie la 4.
- Discuri TB (>1 TB): procentul rămâne corect.
- Tema luminoasă și opacitate fundal mică: textul rămâne lizibil.
- Limba rusă: etichetele mai lungi nu ies din plăcuță (elipsă).

Proiectul nu are teste automate pentru desenare; verificarea e prin compilare + capturi de ecran pentru ambele benzi, temă întunecată și luminoasă, RO și RU.

---

### Task 1: Bandă compactă (5 plăcuțe)

**Files:** Modify `src/widgets.cpp` (`drawBarMini`, `sizeW` pentru `W_BAR` mini), `src/lang.cpp`.

**Interfaces:**
- Produces: `void diskBars(float x, float y, float w, float h, bool rows)` în namespace-ul anonim din `widgets.cpp` — desenează primele `min(4, parts.size())` partiții; `rows=false` = coloane (literă + bară verticală + procent), `rows=true` = rânduri (literă, bară orizontală, procent). Folosit și de Task 2.
- Produces: `wstring tempTxt(float t)` → `"54°"` sau `"—"`.

- [ ] Plăcuțe: CPU (`L.cpu` mare, temp CPU mic colorat), GPU (`gp.util` mare, `gp.temp` mic colorat), RAM (% mare, `gbPair0` mic), Discuri (`diskBars(..., false)`), Rețea (↓ sus, ↑ jos).
- [ ] Lățime: 5 plăcuțe de 150 px + 4×6 + 16.
- [ ] Build: `build.bat` → `OK: build\NimbusMON.exe`.
- [ ] Captură banda compactă (RO, temă întunecată) — fără text tăiat, fără `nan`.

### Task 2: Bandă cu carduri

**Files:** Modify `src/widgets.cpp` (`drawBarCards`), `src/lang.cpp`.

**Interfaces:** Consumes `diskBars(..., true)` și `tempTxt` din Task 1.

- [ ] CPU și GPU: procent mare, temperatura în dreapta sus colorată, grafic de încărcare (`H_CPU`, `H_GPU`); GPU are `gpuPower(gp,false)` ca text mic sub valoare.
- [ ] Cardul Discuri: titlu „Discuri” + `diskBars(..., true)`.
- [ ] Build + capturi: carduri RO întunecat, RU luminos.
- [ ] Commit (doar la cererea utilizatorului): `git add -- src/widgets.cpp src/lang.cpp docs/superpowers`.
