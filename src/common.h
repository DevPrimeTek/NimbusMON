#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <string>
#include <vector>
#include <algorithm>
#include <functional>
#include <atomic>

using std::wstring;

#define WM_APP_TICK (WM_APP + 1)
#define WM_APP_GAME (WM_APP + 9)  // s-a incheiat o sesiune de joc (pentru notificare)
#define WM_APP_LOG  (WM_APP + 2)
#define WM_APP_TRAY (WM_APP + 3)
#define WM_APP_SHOW (WM_APP + 4)
#define WM_APP_UPD  (WM_APP + 10)  // rezultatul verificarii de actualizari (update.cpp)
#define WM_APP_UPDDL (WM_APP + 11)  // descarcarea actualizarii s-a terminat (wParam = 1 daca instalatorul a pornit)

// ------------------------------------------------------------------ istoric
struct Ring {
    static const int N = 300;  // 5 minute la 1 s
    float v[N];
    int head = 0, count = 0;
    void push(float x) { v[head] = x; head = (head + 1) % N; if (count < N) count++; }
    float at(int i) const { return v[(head - count + i + N * 2) % N]; }  // 0 = cel mai vechi
    float last() const { return count ? at(count - 1) : NAN; }
};

struct Stat {
    float mn = INFINITY, mx = -INFINITY; double sum = 0; int n = 0;
    void add(float x) { if (std::isnan(x)) return; mn = std::min(mn, x); mx = std::max(mx, x); sum += x; n++; }
    float avg() const { return n ? float(sum / n) : NAN; }
};

// ------------------------------------------------------------------ formatare
inline wstring F(const wchar_t* fmt, ...) {
    wchar_t buf[512];
    va_list a; va_start(a, fmt); _vsnwprintf_s(buf, 512, _TRUNCATE, fmt, a); va_end(a);
    return buf;
}
// o singura valoare; "—" cat timp nu se stie (NAN), ca pe ecran sa nu apara "nan"
inline wstring Fv(const wchar_t* fmt, double v) { return std::isnan(v) ? wstring(L"—") : F(fmt, v); }
inline wstring fmtBytes(double b) {
    static const wchar_t* u[] = {L"B", L"KB", L"MB", L"GB", L"TB"};
    int i = 0;
    while (b >= 1024 && i < 4) { b /= 1024; i++; }
    return i ? F(L"%.1f %s", b, u[i]) : F(L"%.0f B", b);
}
inline wstring fmtRate(double b) { return fmtBytes(b) + L"/s"; }
inline wstring fmtDur(uint64_t sec) {
    uint64_t d = sec / 86400, h = sec % 86400 / 3600, m = sec % 3600 / 60;
    extern int g_lang;                   // din lang.cpp: 0 ro, 1 en, 2 ru
    static const wchar_t* dayU[] = {L"z", L"d", L"д"};
    return d ? F(L"%llu %s %llu h %02llu m", d, dayU[(unsigned)g_lang < 3 ? g_lang : 0], h, m) : F(L"%llu h %02llu m", h, m);
}
inline wstring utf8(const char* s, int n = -1) {
    int len = MultiByteToWideChar(CP_UTF8, 0, s, n, nullptr, 0);
    wstring w(len, 0);
    MultiByteToWideChar(CP_UTF8, 0, s, n, &w[0], len);
    if (n < 0 && !w.empty()) w.pop_back();
    return w;
}
inline wstring trim(wstring s) {
    size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n");
    return a == wstring::npos ? L"" : s.substr(a, b - a + 1);
}

bool isAdmin();
