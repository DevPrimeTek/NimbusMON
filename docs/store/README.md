# NimbusMON în Microsoft Store

Tot ce trebuie ca NimbusMON să apară în Microsoft Store: pachetul MSIX, textele paginii, politica de
confidențialitate, clasificarea de vârstă și notele pentru testerii Microsoft. Pachetul îl semnează Store-ul,
gratuit, așa că nu e nevoie de un certificat propriu și SmartScreen nu mai avertizează.

## Ce e în dosar

| Fișier | Ce conține |
|---|---|
| `README.md` | acest fișier: cum se face pachetul și pașii tăi, în ordine |
| `listing.md` | textele paginii din Store în română, engleză și rusă, termenii de căutare, capturile de ecran |
| `privacy.md` | politica de confidențialitate în trei limbi (obligatorie, politica Store 10.5.1) |
| `age-rating.md` | răspunsurile la chestionarul IARC (politica Store 11.11.1) |
| `certification-notes.md` | notele pentru testeri, în engleză |

În rădăcina depozitului:

| Fișier | Ce conține |
|---|---|
| `store/AppxManifest.xml` | manifestul pachetului (șablon) |
| `store/identity.json` | identitatea din Partner Center; goală = identitate de test |
| `tools/make-store-assets.ps1` | face iconițele pachetului din `assets/logo.png` |
| `tools/release.ps1 -Store` | face `dist/NimbusMON-<versiune>.msix` |

## Ce e diferit în versiunea din Store

Se compilează cu `build.bat store` (`/DNIMBUS_STORE`). Față de versiunea de pe GitHub:

- **Fără actualizare proprie.** Nu face nicio cerere spre GitHub; rândul „Verifică actualizări zilnic” lipsește.
  O actualizează Store-ul.
- **Pornirea cu Windows** nu mai folosește cheia de registru Run. Pachetul are o sarcină de pornire, oprită
  implicit; utilizatorul o pornește din Setări Windows › Aplicații › Pornire (butonul „Deschide Pornire” din
  Setări duce acolo). Pornită așa, aplicația stă doar în tray, ca înainte.
- **Fără drepturi de administrator.** Butonul Administrator lipsește. Traficul pe program, FPS-ul în jocuri și
  uzura / orele de funcționare ale discurilor nu sunt disponibile; unde ar apărea, un rând scurt spune că
  versiunea din Store rulează fără drepturi de administrator.
- **Fără servicii, drivere sau sarcini programate** (politicile Store 10.2.4 și 10.2.7). Fișierele cu setări și
  istoric create de versiunea din Store stau în dosarul pachetului și Windows le șterge la dezinstalare (dacă
  versiunea de pe GitHub a fost instalată înainte, fișierele ei existente din `%APPDATA%\NimbusMON` rămân ale ei).
- **Despre** arată „Microsoft Store” lângă versiune.

Rămâne la fel: ping-ul din tabul Rețea (1.1.1.1 implicit, se poate opri) și citirea opțională a
LibreHardwareMonitor de pe `127.0.0.1:8085`. Aplicația nu descarcă și nu rulează cod (politica Store 10.2.2) și
nu schimbă setări Windows (politica Store 10.2.8): butoanele spre Setări Windows doar deschid pagina.

## Cum se face pachetul

Pe un PC cu Visual Studio 2022 (sau Build Tools, cu „Desktop development with C++”) și Windows SDK:

```powershell
pwsh tools/release.ps1 -Store
```

Rezultatul: `dist/NimbusMON-<versiune>.msix`, nesemnat (îl semnează Store-ul), plus rândul lui în
`dist/SHA256SUMS.txt`. GitHub Actions îl face la fiecare push și îl pune în artefact și, la tag-urile `v*`, în
release.

Cu `store/identity.json` gol, pachetul are o identitate de test (`DevPrimeTek.NimbusMON`,
`CN=DevPrimeTek-Test`). Pentru Store trebuie completat cu valorile din Partner Center (pasul 3).

**Probă pe PC-ul tău, înainte de trimitere:** pornește **Setări Windows › Sistem › Pentru dezvoltatori › Mod
dezvoltator**, rulează `pwsh tools/release.ps1 -Store`, apoi:

```powershell
Add-AppxPackage -Register build\msix\AppxManifest.xml
```

NimbusMON apare în Start ca aplicație din pachet. Se scoate din Setări Windows › Aplicații, ca orice aplicație.
Închide întâi versiunea de pe GitHub: cele două nu pot rula în același timp.

## Pașii tăi, în ordine

1. **Contul de dezvoltator Microsoft Store** (Partner Center, `partner.microsoft.com`). Alege tipul de cont:
   individual (pe numele tău) sau firmă (pe numele firmei, cu verificarea firmei, durează mai mult). Numele
   editorului apare pe pagina din Store și nu se schimbă ușor după aceea. Verifică taxa și actele cerute pe
   pagina de înscriere, la momentul înscrierii.
2. **Rezervă numele.** Partner Center › Aplicații și jocuri › Produs nou › Aplicație MSIX sau PWA › „NimbusMON”.
3. **Completează identitatea.** Partner Center › produsul › Gestionare produs › **Identitatea produsului**.
   Copiază în `store/identity.json`:
   - `identityName` = Package/Identity/Name
   - `publisher` = Package/Identity/Publisher (începe cu `CN=`)
   - `publisherDisplayName` = Package/Properties/PublisherDisplayName
   - `storeId` = Store ID (12 caractere), doar ca să fie la îndemână

   Fă commit; CI-ul face pachetul cu identitatea reală.
4. **Publică politica de confidențialitate** (`privacy.md`, completează contactul și data) la o adresă publică
   care rămâne publică și după ce depozitul de cod devine privat: de exemplu în depozitul public
   `DevPrimeTek/Nimbus-releases` sau pe site-ul firmei. Pune adresa în Partner Center › Proprietăți.
5. **Proprietăți:** categoria (vezi `listing.md`), adresa politicii de confidențialitate, un contact de suport.
6. **Clasificarea de vârstă:** completează chestionarul IARC după `age-rating.md`.
7. **Pachete:** încarcă `dist/NimbusMON-<versiune>.msix` (din artefactul CI sau făcut local, după pasul 3).
8. **Listări în Store:** adaugă româna, engleza și rusa și copiază textele din `listing.md`. Refă capturile de
   ecran la cel puțin 1366 × 768 (detalii în `listing.md`).
9. **Prețul și disponibilitatea:** gratuit; țările în care apare.
10. **Opțiuni de trimitere:** copiază `certification-notes.md` la „Note pentru certificare” și paragraful
    „Why runFullTrust” la justificarea capabilităților restricționate.
11. **Trimite spre certificare** și așteaptă rezultatul (de obicei câteva zile).

### După aprobare

12. **Butonul spre Store în versiunea de pe GitHub.** Pune Store ID-ul în `src/version.h`:
    `#define NIMBUS_STORE_ID "9XXXXXXXXXXX"`. Versiunea de pe GitHub arată atunci, în Despre și lângă
    verificarea de actualizări, butonul „Instalează din Microsoft Store”. Gol = nu se arată nimic.
13. **Puntea pentru copiile deja instalate.** Creează depozitul public `DevPrimeTek/Nimbus-releases` (cu un
    README, ca să aibă un commit) și, în depozitul NimbusMON, secretul `RELEASES_TOKEN` (un token cu drept de
    scriere în `Nimbus-releases`). La următorul tag `v*`, CI-ul publică release-ul și acolo, cu tag-ul
    `NimbusMON-v<versiune>`. Copiile instalate de pe GitHub caută întâi acolo, apoi în depozitul aplicației, așa
    că primesc actualizarea (cu butonul spre Store) și după ce depozitul de cod devine privat.
14. **Abia apoi fă depozitul de cod privat.** Lasă o vreme (de exemplu câteva săptămâni) ca utilizatorii să
    primească versiunea-punte. După ce depozitul e privat, el răspunde 404 și aplicația tratează asta ca „nicio
    versiune nouă”, fără eroare.

**De știut:** butoanele GitHub, Raportează, Licența și Profil GitHub din Despre duc la
`github.com/DevPrimeTek/NimbusMON`. După ce depozitul devine privat, acele pagini nu se mai deschid pentru
ceilalți; hotărăște înainte unde vrei să ducă (de exemplu `Nimbus-releases` sau site-ul firmei).
