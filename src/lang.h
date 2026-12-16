#pragma once
// Traduceri: textul romanesc din cod este cheia; tr() intoarce varianta in limba activa.
// Tabelul sta in segmentul read-only al exe-ului: zero alocari, zero fisiere externe.
enum Lang { LANG_RO = 0, LANG_EN = 1, LANG_RU = 2, LANG_COUNT };

extern int g_lang;                       // limba activa
void langSet(int l);                     // -1 = dupa limba Windows
const wchar_t* langLocale();             // "ro-RO" / "en-US" / "ru-RU"
const wchar_t* tr(const wchar_t* ro);    // cheie necunoscuta -> intoarce cheia
inline const wchar_t* LANG_NAMES[LANG_COUNT] = {L"Română", L"English", L"Русский"};
