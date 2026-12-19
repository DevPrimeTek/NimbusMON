<p align="center">
  <img src="assets/logo.png" width="96" alt="NimbusMON logo">
</p>

<h1 align="center">NimbusMON</h1>

<p align="center">
  Lightweight hardware monitor for Windows — temperatures, load, wear and desktop widgets.<br>
  <a href="#română">Română</a> · <a href="#english">English</a>
</p>

<p align="center">
  <a href="https://github.com/DevPrimeTek/NimbusMON/releases/latest"><b>⬇ Download</b></a> ·
  <a href="LICENSE.md">License: PolyForm Noncommercial 1.0.0</a> ·
  Windows 10 / 11 (x64)
</p>

![Overview](docs/screenshots/overview.png)

---

## English

NimbusMON shows the real state of your PC in one place: CPU, RAM, GPU, disks, network and
processes, in a clean window and in widgets on your desktop. It is a native C++ / Direct2D application of about
0.6 MB. With only the desktop widget running, it uses about 18 MB of RAM and under 2% of one
CPU core.

Looking for cleanup and Windows optimization? Those live in **NimbusCHK**, a separate app by the same author.

### Features

- **Overview:** a welcome header, load gauges, temperatures, GPU power, a 5-minute history, session statistics, alerts and top processes.
- **CPU & RAM:** per-thread load, clocks (current, base and session max), cache, memory modules and committed memory.
- **GPU (NVIDIA):** load, temperature, power vs. limit, fan RPM, VRAM, core and memory clocks, P-state, PCIe link and the throttling reason.
- **Storage:** partitions, plus S.M.A.R.T. / NVMe health (life left, power-on hours, total written, temperature) and disk activity.
- **Sensors:** every sensor from [LibreHardwareMonitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor), if it is running (optional).
- **Processes:** sortable list, search, and ending a process.
- **System:** OS, hardware and BIOS details, CPU cores and cache, video memory, RAM modules and quick links to Windows settings.
- **Desktop widgets:** these keep working while the main window is closed. There are four styles: vertical panel, card strip, compact strip and separate widgets. The strips show CPU and GPU load with the temperature next to it (colored only when it gets high), RAM, every disk (up to four) and the network. Background transparency and position lock are adjustable, and they can stay always on top.
- **Themes and languages:** dark, light or "like Windows" theme. Interface in Romanian, English and Russian.

### Install

1. Download `NimbusMON-Setup-x.y.z.exe` from [Releases](https://github.com/DevPrimeTek/NimbusMON/releases/latest).
2. Run it and click **Install**. No administrator rights are needed. The app is installed for your user only, in `%LOCALAPPDATA%\Programs\NimbusMON`.
3. To uninstall, go to **Windows Settings › Apps › NimbusMON › Uninstall**.

Prefer no installer? Download `NimbusMON-x.y.z-portable.zip`, extract it anywhere and run `NimbusMON.exe`.

> **"Windows protected your PC":** the executables are not code-signed yet, so SmartScreen may warn
> you the first time. Click **More info → Run anyway**. Every release lists SHA-256 checksums in
> `SHA256SUMS.txt`.

**Administrator mode (optional):** click **Administrator** in the top-right corner. It is needed only
for disk wear and power-on hours (S.M.A.R.T. / NVMe).

**Silent install:** `NimbusMON-Setup-x.y.z.exe /quiet`. **Silent uninstall:**
`"%LOCALAPPDATA%\Programs\NimbusMON\uninstall.exe" /uninstall /quiet`.

### Privacy

NimbusMON has no telemetry and no account, and sends no data about you. It uses the network only to ping
the internet and your router once a second in the Network tab (1.1.1.1 by default; can be turned off), to read
LibreHardwareMonitor from `127.0.0.1:8085` if you run it on the same PC, and, in the GitHub version, to ask
GitHub once a day whether a new version exists (can be turned off). The Microsoft Store version does not contact
GitHub. Settings are stored in `%APPDATA%\NimbusMON\settings.ini`. Full policy: [docs/store/privacy.md](docs/store/privacy.md).

### Build from source

You need Visual Studio 2022 or the Build Tools, with the **Desktop development with C++** workload.

```bat
build.bat            :: build\NimbusMON.exe
build.bat setup      :: also build\NimbusMON-Setup.exe
build.bat store      :: build\store\NimbusMON.exe, the Microsoft Store flavour
pwsh tools/release.ps1   :: dist\ : installer, portable zip, SHA256SUMS.txt
pwsh tools/release.ps1 -Store   :: dist\NimbusMON-x.y.z.msix (docs/store/README.md)
```

GitHub Actions builds every push. Pushing a `v*` tag (for example `v1.0.0`) publishes a release
with the installer and the portable zip. The version number lives in `src/version.h`.

### License

NimbusMON is **free for personal and other noncommercial use** under the
[PolyForm Noncommercial License 1.0.0](LICENSE.md).

- You may use it, study it, modify it and share it for **noncommercial purposes**, as long as you keep the license and the `Required Notice` line.
- **Commercial use is not permitted.** This includes using it in or for a business, selling it, bundling it with paid products, or offering it as part of a paid service.
- For a commercial license, open an issue on this repository.

Copyright © 2026 DevPrimeTek by Stefan Barbu.

---

## Română

NimbusMON îți arată starea reală a PC-ului într-un singur loc: procesor, memorie, placă video,
discuri, rețea și procese. Le vezi într-o fereastră clară și în widget-uri pe desktop. E o aplicație
nativă C++ / Direct2D de aproximativ 0,6 MB. Când rulează doar widget-ul de pe desktop, consumă
~18 MB RAM și sub 2% dintr-un nucleu de procesor.

Cauți curățare și optimizare pentru Windows? Acestea sunt în **NimbusCHK**, o aplicație separată, de la același autor.

### Ce face

- **Prezentare:** antet de bun venit, încărcare, temperaturi, consumul plăcii video, istoric pe 5 minute, statistici, alerte și procesele care consumă cel mai mult.
- **CPU & RAM:** încărcarea pe fiecare fir de execuție, frecvențe, cache, module de memorie.
- **GPU (NVIDIA):** încărcare, temperatură, consum față de limită, ventilator, VRAM, frecvențe, stare de energie, PCIe și motivul pentru care frecvența e limitată.
- **Stocare:** partiții, sănătatea discurilor (S.M.A.R.T./NVMe: viață rămasă, ore de funcționare, date scrise) și activitatea discurilor.
- **Rețea:** ping la internet și la router, pachete pierdute, semnalul Wi-Fi, traficul și adaptorul folosit; spune dacă problema e Wi-Fi-ul / rețeaua de acasă sau furnizorul de internet.
- **Senzori:** toți senzorii din LibreHardwareMonitor, dacă rulează (opțional).
- **Procese:** listă sortabilă, căutare, închiderea unui proces.
- **Sistem:** detalii despre Windows, componente și BIOS, nuclee și cache, memorie video, module RAM și scurtături spre setările Windows.
- **Widget-uri pe desktop:** merg și cu fereastra principală închisă. Sunt patru stiluri: panou vertical, bandă cu carduri, bandă compactă și widget-uri separate. Benzile arată încărcarea CPU și GPU cu temperatura alături (colorată doar când e mare), RAM-ul, toate discurile (până la patru) și rețeaua. Poți regla transparența fundalului și bloca poziția, iar widget-urile pot sta mereu deasupra.
- **Teme și limbi:** temă întunecată, luminoasă sau „ca Windows”. Interfața e în română, engleză și rusă.

### Instalare

1. Descarcă `NimbusMON-Setup-x.y.z.exe` din [Releases](https://github.com/DevPrimeTek/NimbusMON/releases/latest).
2. Rulează-l și apasă **Instalează**. Nu are nevoie de drepturi de administrator. Se instalează doar pentru utilizatorul tău, în `%LOCALAPPDATA%\Programs\NimbusMON`.
3. Pentru dezinstalare: **Setări Windows › Aplicații › NimbusMON › Dezinstalare**.

Fără instalare: descarcă `NimbusMON-x.y.z-portable.zip`, dezarhivează-l unde vrei și pornește `NimbusMON.exe`.

> **„Windows a protejat PC-ul”:** fișierele nu sunt încă semnate digital, așa că SmartScreen poate
> afișa acest avertisment la prima rulare. Apasă **Mai multe informații → Rulează oricum**. Sumele
> de control SHA-256 sunt în `SHA256SUMS.txt`, la fiecare versiune.

**Modul Administrator (opțional):** apasă butonul **Administrator** din dreapta sus. E necesar doar
pentru uzura și orele de funcționare ale discurilor (S.M.A.R.T. / NVMe).

### Confidențialitate

NimbusMON nu are telemetrie, nu cere cont și nu trimite date despre tine. Folosește rețeaua doar ca să
trimită un ping la internet și la router o dată pe secundă, în tabul Rețea (1.1.1.1 implicit; se poate opri), ca
să citească LibreHardwareMonitor de pe `127.0.0.1:8085`, dacă îl rulezi pe același PC, și, în versiunea de pe
GitHub, ca să întrebe GitHub o dată pe zi dacă există o versiune nouă (se poate opri). Versiunea din Microsoft
Store nu contactează GitHub. Setările stau în `%APPDATA%\NimbusMON\settings.ini`. Politica completă:
[docs/store/privacy.md](docs/store/privacy.md).

### Licență

NimbusMON este **gratuit pentru uz personal și necomercial**, sub licența
[PolyForm Noncommercial 1.0.0](LICENSE.md).

- Îl poți folosi, studia, modifica și distribui în **scopuri necomerciale**, cu condiția să păstrezi licența și rândul `Required Notice`.
- **Utilizarea comercială nu este permisă.** Asta include folosirea într-o firmă sau pentru o firmă, vânzarea, includerea în produse plătite sau oferirea ca parte dintr-un serviciu plătit.
- Pentru o licență comercială, deschide un issue în acest repository.

Copyright © 2026 DevPrimeTek by Stefan Barbu.

<p align="center">
  <img src="docs/screenshots/gpu.png" width="49%" alt="GPU">
  <img src="docs/screenshots/overview-light.png" width="49%" alt="Light theme">
</p>
<p align="center">
  <img src="docs/screenshots/system.png" width="49%" alt="System">
  <img src="docs/screenshots/settings.png" width="49%" alt="Settings">
</p>
<p align="center">
  <img src="docs/screenshots/strip-cards.png" width="98%" alt="Card strip">
  <img src="docs/screenshots/strip-compact.png" width="90%" alt="Compact strip">
</p>
