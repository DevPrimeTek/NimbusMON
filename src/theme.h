#pragma once
// =====================================================================
//  TEMA NimbusMON — accent = turcoazul din logo (#19E6B5), fara gradiente.
// — culori (doua palete: intunecata / luminoasa),
//  fonturi, dimensiuni si iconite. Tot aspectul vizual porneste de aici.
// =====================================================================
#include <cstdint>

namespace T {
inline bool dark = true;
// culori 0xRRGGBB (setate de apply())
inline uint32_t bg, bg2, glow1, glow2, sidebar, panel, border, panel2, hover, grid, track, text, muted,
    accent, accent2, ok, warn, bad, cCpu, cRam, cGpu, cDisk, cVram, cTempCpu, cTempGpu, cPower,
    cRead, cWrite, cDown, cUp, cFan, danger, dangerText, frame, onAccent, brandText, navSel;
const uint32_t brand = 0x19E6B5;  // turcoazul din logo
inline float panelA = 0.9f;   // opacitate carduri
inline float wAlpha = 0.94f;  // opacitate fundal widget

inline void apply(bool d) {
    dark = d;
    if (d) {
        bg = 0x050E1E; bg2 = 0x050E1E; glow1 = 0x1D3A8A; glow2 = 0x4B2A8C; sidebar = 0x0A1020;
        panel = 0x0F172B; border = 0x1E2B4C; panel2 = 0x18223D; hover = 0x22305A; grid = 0x1A2541; track = 0x1A2340;
        text = 0xEEF2FF; muted = 0x8C96B8; accent = 0x19E6B5; accent2 = 0x19E6B5; onAccent = 0x04121F; brandText = 0x19E6B5; navSel = 0x1E2E58;
        ok = 0x22C55E; warn = 0xF5A524; bad = 0xFF4D5E;
        cCpu = 0x19E6B5; cRam = 0xA78BFA; cGpu = 0x60A5FA; cDisk = 0x34D399; cVram = 0xF472B6;
        cTempCpu = 0x22D3EE; cTempGpu = 0xFF4D5E; cPower = 0xFBBF24; cRead = 0x22D3EE; cWrite = 0xFB923C;
        cDown = 0x19E6B5; cUp = 0x60A5FA; cFan = 0x60A5FA; danger = 0x5B1626; dangerText = 0xFFD5DB; frame = 0x3E6BFF;
        panelA = 0.88f; wAlpha = 0.985f;
    } else {
        bg = 0xF1F4F8; bg2 = 0xF1F4F8; glow1 = 0xC9D8FF; glow2 = 0xE6D9FF; sidebar = 0xF7F9FE;
        panel = 0xFFFFFF; border = 0xDCE3F2; panel2 = 0xEEF2FB; hover = 0xE2E9FB; grid = 0xE6EBF5; track = 0xE1E7F2;
        text = 0x0B1628; muted = 0x5F6B85; accent = 0x0FB893; accent2 = 0x0FB893; onAccent = 0xFFFFFF; brandText = 0x0FA885; navSel = 0xD6F5EC;
        ok = 0x16A34A; warn = 0xD97706; bad = 0xE11D48;
        cCpu = 0x0FA885; cRam = 0x7C3AED; cGpu = 0x2563EB; cDisk = 0x059669; cVram = 0xDB2777;
        cTempCpu = 0x0891B2; cTempGpu = 0xE11D48; cPower = 0xF59E0B; cRead = 0x0891B2; cWrite = 0xEA580C;
        cDown = 0x0FA885; cUp = 0x2563EB; cFan = 0x2563EB; danger = 0xFFE4E8; dangerText = 0xBE123C; frame = 0x8FB0FF;
        panelA = 0.86f; wAlpha = 0.99f;
    }
}

// geometrie (DIP)
const float radius = 14, radiusSm = 9, pad = 16, gap = 12;
const float sidebarW = 232, titleH = 46;  // la fel ca in NimbusCHK

// fonturi
const wchar_t* const font = L"Segoe UI Variable Text";
const wchar_t* const fontDisplay = L"Segoe UI Variable Display";
inline const wchar_t* fontIcons = L"Segoe Fluent Icons";  // Win10: Segoe MDL2 Assets
const float fsTiny = 11, fsSmall = 12.5f, fsBody = 13.5f, fsTitle = 15.5f, fsBig = 26, fsHuge = 30;

// iconite (Segoe Fluent Icons)
namespace I {
const wchar_t home = 0xE80F, cpu = 0xE950, gpu = 0xF211, ram = 0xEEA0, chip = 0xEEA1, pulse = 0xE9D9, disk = 0xEDA2,
              wifi = 0xE701, net = 0xE8CB, bolt = 0xE945, trash = 0xE74D, shield = 0xEA18, refresh = 0xE72C, sync = 0xE895,
              power = 0xE7E8, info = 0xE946, laptop = 0xE770, monitor = 0xE7F4, tasks = 0xE7C4, list = 0xEA37, wrench = 0xE90F,
              clock = 0xE823, gauge = 0xEC4A, thermo = 0xE9CA, broom = 0xEA99, check = 0xE73E, checkCircle = 0xE930,
              warning = 0xE7BA, globe = 0xE774, gear = 0xE713, gears = 0xE9F5, tools = 0xEC7A, sliders = 0xE9E9, sun = 0xE706, moon = 0xE708,
              arrows = 0xE8CB, pin = 0xE718, pinned = 0xE841, chevron = 0xE70D, minimize = 0xE921, maximize = 0xE922,
              restore = 0xE923, close = 0xE8BB, search = 0xE721, apps = 0xF0E2,
              battery = 0xE83F, help = 0xE897, tip = 0xE82F;
}
}  // namespace T
