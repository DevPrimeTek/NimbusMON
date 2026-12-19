# Changelog

## 1.21.0

- Ready for the Microsoft Store: `build.bat store` builds a Store version and `tools/release.ps1 -Store` packs it as `NimbusMON-x.y.z.msix` (unsigned; the Store signs it), also built by GitHub Actions. The Store version does not check GitHub for updates (the Store updates it), does not use the Run registry key (start with Windows is turned on in Windows Settings › Apps › Startup, and then it starts in the tray as before), and runs without administrator rights: there is no Administrator button, and where traffic per program, game FPS or disk wear would appear, a short line says the Store version runs without them. About shows "Microsoft Store" next to the version. The Store texts, privacy policy, age rating answers and notes for Microsoft's testers are in `docs/store/`.
- Updates in the GitHub version: the check first looks at the public releases repository (DevPrimeTek/Nimbus-releases, tags "NimbusMON-v1.21.0"), then at NimbusMON's own repository; when neither has releases it means no update, without an error. The installer is still checked against SHA256SUMS.txt. Once the Store ID is filled in (after the Store approves the app), the GitHub version shows a "Get it from Microsoft Store" button in About and next to the update check.
- README: the privacy section now lists every network use (the Network tab's ping, LibreHardwareMonitor on 127.0.0.1, the update check).

## 1.20.0

- New Network tab: ping to the internet (1.1.1.1 by default; 8.8.8.8, 9.9.9.9 or off) and to your router once a second, packet loss in the last minute, charts for ping and traffic (5 min, 24 h, 7 days), the adapter, link speed, local IP, router and DNS. Comparing the two pings it says where a problem is: between the PC and the router (Wi-Fi, cable) or at the internet provider. On Wi-Fi it shows the signal, band, channel and Wi-Fi standard when Windows location is allowed (Windows 11 24H2 hides them otherwise; a button opens the setting, and NimbusMON never triggers the location prompt).
- "System status" warns about an unstable connection, and a Windows notification says when more than 5% of packets are lost. The network widgets show the ping when no program uses much traffic.
- The 7-day history keeps its data when new measurements are added; the network totals moved from Storage to the Network tab.

## 1.19.1

- Same words as NimbusCHK (docs/ecosistem.md has the shared glossary and page layout): the Overview card "Status and tips" is now "System status". Romanian texts say "procesor" and "placă video" in sentences (CPU and GPU stay in labels), including the temperature notifications. The Processes tab no longer writes "admin" next to Network: without administrator an info icon explains on hover that traffic per program needs it.

## 1.19.0

- Who caused a peak: hold the mouse over the Load chart (Overview) or the Disk activity chart (Storage), on 5 min, 24 h or 7 days, and a card shows the time, the values at that point and the program that used the most CPU, memory, files (reads and writes, including from the cache) and network then, with the minute it happened. NimbusMON reads the process list every 5 seconds (one Windows call) and keeps, for each minute of the last 7 days, the top program of each kind in culprits.bin (about 0.3 MB) next to the history. Network needs administrator, as before.
- Overview, "Session statistics": the columns fit their content, so the GPU power row no longer runs together ("276… 262 W276 W300 W"). The label column is as wide as the longest label, "now" keeps the unit, and min / average / max show only the numbers.

## 1.18.1

- The top left corner of the sidebar shows the NimbusMON wordmark (Nimbus in the text colour, MON and the curved line in turquoise) instead of the "N" mark, aligned with the menu icons. The Panel widget's header keeps only the wordmark too. The "N" mark stays as the system icon (program, taskbar, installer, tray, notifications) and on the About page.

## 1.18.0

- FPS in gaming sessions: each session now records the average frames per second and the "1% low" (the frame rate of the slowest 1% of frames, where stutters show), next to temperatures and power. The running session shows the FPS right now as well, and the end-of-session notification includes them. While a game runs, the desktop widgets show the live FPS: the Panel in place of the CPU frequency tile, Band with cards on the GPU card, and the separate Graphics card widget in its bottom line. The frames come from the same Windows source PresentMon uses (DirectX 9 to 12 games; Vulkan and OpenGL games depending on the driver), need NimbusMON to run as administrator, and are counted only while the graphics card is busy. Sessions saved by older versions show "—".

## 1.17.0

- No page scrolls any more, only lists do, down to a window about 680 px high (a laptop at 150% scaling): when there is less room, CPU & RAM hides the three small charts (their values are in the header) and joins the details into one card, GPU hides the History chart and tightens its rows, System puts its information on three columns without the PC drawing, and Overview lets its chart and bottom cards shrink a little. Saved gaming sessions are now a list with their own scrolling. The restarts card no longer lets its summary overlap the "last 30 days" text.
- Logo: the "N" is symmetric (it looks the same turned upside down), with the diagonal as thick as the bars and the pulse through the exact middle, in the sidebar, About, the widgets, the tray icon, NimbusMON.ico and logo.png.

## 1.16.0

- Network per program in the widgets: the Panel, Band with cards and separate Network widgets show which program uses the network the most right now ("program · speed"), when it is above about 50 KB/s; it stays a few seconds after it drops. The Panel also shows how busy the disk is ("active 4%"). The compact band has no room and is unchanged.
- Overview: the bottom card is now "Top processes", with a CPU | Network switch. Network lists the programs using the network now, with download and upload speeds.
- Both need NimbusMON to run as administrator (the same Windows source as Resource Monitor); without it the widgets stay as before and the Network list says so. The source runs only while the widgets show the network, the Network list is open or the Processes tab is open.

## 1.15.0

- Updates from inside the app: once a day (a minute after start, then every 24 hours) NimbusMON asks GitHub which version is the latest, with a single HTTPS request that carries no data about you. When a newer one exists, a notification says so, once per version. In Settings > Application, "Version x.y.z" has a button: "Check now", then "Update to x.y.z", which downloads the installer from the GitHub release, checks its SHA-256 against the SHA256SUMS.txt published with it, and runs it; the installer closes NimbusMON, replaces it and starts it again. The portable version opens the download page instead. The daily check can be turned off ("Check for updates daily"). The About page uses the same button.
- Installer: new `/relaunch` option (with `/quiet`) that starts NimbusMON after installing.

## 1.14.0

- Disk health over time: once a day NimbusMON remembers each disk's life left, spare area, read errors, highest temperature, hours and data written (the last 120 days, in diskhealth.txt next to the settings). It warns, once per change, with a notification that also goes to the alert history, when there are new read errors, when life left drops below 50%, 25% or 10%, when the spare area drops by 10 points, and when a disk runs at least 8 °C hotter than its usual daily maximum. On the Storage tab, hovering a disk shows how it changed since tracking started; the report has the same line under each disk.

## 1.13.0

- Alert history: every notification NimbusMON shows (hot CPU or GPU, memory full, disk almost full, failing disk, low battery) is kept with its date and time, the last 50, in alerts.txt next to the settings. On the System tab, the "Restarts and errors" card has a switch at the top to show "NimbusMON alerts" instead (hover a row for the whole text), and the report has its own "NimbusMON alerts" section.

## 1.12.0

- Memory alert: when RAM stays above 90% for 3 minutes, a Windows notification says so and names the program using the most memory (Windows' own memory, such as Memory Compression, is left out). Clicking the notification opens the CPU & RAM tab. It follows the same "Windows notifications for problems" switch in Settings.

## 1.11.3

- Settings have a new layout built on one vertical line at two fifths of the width, shared by every row: Appearance next to Desktop widgets, Transparency next to Behavior, and Application split by that line (start with Windows and notifications on the left, the update interval and the temperature threshold on the right, row by row). Selector bars fill their block with equal segments, so Theme and Language, Style and Shown line up exactly; "Shown" always stays in place and is greyed out unless the style is Separate. The four widget switches are tiles. NimbusMON's own usage left this page (it is in the lower left corner). Descriptions show in a small label when the mouse rests on a setting's name (dotted underline) or its control. Fits on one screen, also at 1120×760.
- The About button at the top right is now a real button with its name ("About", with the "i" icon) instead of a lone icon, so it is easy to see; it is highlighted while the About page is open.

## 1.11.2

- The About page opens from an "i" button at the top right of the window, next to the theme button (as in NimbusCHK); hovering it shows "About NimbusMON". The About button left Settings.

## 1.11.1

- Every single choice in the app is now one selector bar (icon and name in each segment, the chosen one filled in green): theme, language (with the flags), widget style, temperature threshold, refresh interval and the 5 min / 24 h / 7 days range of the charts. The separate widgets (CPU, GPU, RAM…) use the same bar with several segments on.
- One button shape everywhere: 34 px high, icon on the left, the same rounded corners; "Back", "Refresh", About, GitHub, Updates, Report and License all look the same.
- Settings fit on one screen without scrolling at the default window size. The row with the separate widgets appears only when the "Separate" style is chosen.

## 1.11.0

- The Administrator button left the page title on every page: it is now at the bottom of the sidebar, above the quick status (a green dot when the app already has administrator rights). The line under the page title uses the full width.
- Every page and sub-page has a short line under its title saying what it shows, as in NimbusCHK.
- Sub-pages (About, Game sessions, What you can optimize) show their own name as the page title, with "Back" at the top right instead of an extra row.
- Settings and About use one button shape everywhere: tiles with an icon above the name, the same width within a group. Theme and Language are stacked with matching tiles, and every settings row starts its controls at the same column. Widget styles have short names (Panel, Cards, Strip, Separate, Hidden).
- Fewer cut-off texts: GPU details (VRAM in GB, no duplicate max clock), the S.M.A.R.T. table headers, the RAM modules table (slot, model, size, speed), "Max clock" on CPU & RAM, and long Russian labels in the totals card. The Sensors table hides the empty Min/Max columns when LibreHardwareMonitor is not running.
- Settings: theme, language and widget style are picked from compact tiles with an icon above the name (flags for Romanian, English and Russian, drawn by the app). "Opacity" and "Background opacity" are sliders (30–100% and 0–100%) that change the desktop widgets live while you drag and are saved when you let go; the mouse wheel moves them by 5%.
- The Overview page has a "Status and tips" card instead of "Alerts & status": the overall status ("All good" or the number of warnings) moved there from the page title, and each problem or tip has a button that does something: Free RAM, open Processes (sorted by CPU, with the busy program selected), Sensors, GPU, Storage or System. "Details" opens the full list of checks, which now has the same buttons. The "What you can optimize" button in the page title is gone.
- Right after start the gauges, the RAM amount and the CPU frequency show "—" until the first reading, instead of "0%" or "nan GHz"; the app's own memory at the bottom of the sidebar shows from the first frame instead of "0 B".
- Same window frame as NimbusCHK: no separate title bar, the sidebar runs the full height with only the app icon at the top (same place and size in both apps), wider sidebar (232 px) with larger tabs, the page title larger with a line under it, and the window buttons at the top right. The NimbusMON name stays in the welcome title, the About page and the panel widget. Default window size 1440 × 920, minimum 1120 × 760, as in NimbusCHK.

## 1.10.2

- The NimbusMON name is now drawn from the brand artwork as vector shapes (sharp at any size, light and dark theme) instead of a font: title bar, welcome title, About page and the desktop panel widget.
- NimbusMON's own memory grew by about 40 MB after "Save report" and stayed that way: the Windows save dialog loads parts of Explorer into the app. NimbusMON now releases that memory right after the report is saved (about 8 MB stays until the app is closed).

## 1.10.1

- Ctrl+Alt+W did not work after restarting NimbusMON as administrator (the new instance tried to take the shortcut before the old one let go, and never tried again). The closing instance now releases it first, and NimbusMON retries every few seconds while the shortcut is taken.

## 1.10.0

- ASUS laptops: real CPU temperature without LibreHardwareMonitor, read from the laptop's controller through the same ASUS interface as the fans (no driver, no administrator). It is used when LibreHardwareMonitor is not running, counts for alerts and notifications, and shows as "ASUS sensor" in the temperature source.

## 1.9.0

- "What uses the memory" on the CPU & RAM tab: the five programs with the most private memory, with their share of the RAM.
- "Free RAM" button next to it: frees the unused memory of background programs and, as administrator, the memory cache. The active program, programs that are working (CPU or graphics card in use) and large programs (1 GB or more) are not touched, so nothing has to be read back from disk. It then shows how much was freed and how many programs were trimmed or protected.
- Network column in the Processes tab: how much each program downloads and uploads right now, and it can be sorted. It uses the same Windows source as Resource Monitor, so it needs NimbusMON to run as administrator (otherwise the column header says so). It runs only while the Processes tab is open and stops about a minute after you leave it.

## 1.8.0

- Ctrl+Alt+W hides or shows the desktop widgets from anywhere, without changing the chosen style (also in the tray menu). It can be turned off in Settings; if another program already uses the shortcut, Settings says so.
- "Click through widgets": clicks go to whatever is underneath, so the widgets can sit over a game or a video. Turn it on from Settings, the tray menu or the widget's right-click menu; turn it off from Settings or the tray menu.

## 1.7.0

- "Save report" on the System tab: one HTML file (no scripts, nothing external, prints cleanly) for a technician or a forum, in the app's language. It has a summary (current alerts, unexpected shutdowns in the last 30 days, disk problems, uptime), the system and its parts, RAM modules, the graphics card, disks with health, temperature and power-on hours, partitions, average and maximum load, temperatures and power over the last 24 hours, restarts and errors, and the last gaming sessions. It contains the PC name, but no user name, serial numbers or network addresses. You choose where to save it, then it opens in the browser.
- Restarts and errors are now always listed newest first.

## 1.6.0

- Gaming sessions: a session starts by itself when the graphics card stays above 50% load for a minute and ends after 2 minutes under 25% (short pauses such as menus don't split it). For each session NimbusMON keeps the game (the program most often in the foreground), the date, the duration, and the average and maximum CPU and GPU load, CPU and GPU temperature, GPU power and video memory, plus how much of the time the graphics card slowed down because of heat or hit its power limit. While a session runs, the NVIDIA driver data stays on so this is known even with the window closed. The last 20 sessions longer than 5 minutes are kept in %APPDATA%\NimbusMON\games.txt and shown on the new "Gaming sessions" page (button on the GPU tab); a notification sums up each session when it ends.

## 1.5.0

- System tab: new "Restarts and errors" card with the last 30 days from the Windows event log: unexpected shutdowns, blue screens (with the stop code and its name, e.g. 0x116 VIDEO_TDR_FAILURE), graphics driver crashes, hardware errors (WHEA), and restarts requested by you, by Windows Update or by another program. No administrator rights needed. The RAM modules card now shares the row with it.
- "What to optimize": new "Stability" check for the last 7 days, with advice that depends on what happened (graphics card blue screen, other blue screens or hardware errors, freezes, graphics driver crashes).

## 1.4.0

- Charts: 24-hour and 7-day history. Every chart (Overview, GPU, Storage) has "5 min / 24 h / 7 days" buttons. One value per minute is kept for 7 days in %APPDATA%\NimbusMON\history.bin (about 1.2 MB), saved every 10 minutes and on exit, so the history survives restarts. Minutes when NimbusMON wasn't running show as gaps.
- Processes tab: new "GPU" column with each program's graphics card load (empty when it doesn't use it), sortable like the others.
- Chart titles no longer say "last 5 minutes"; the time span is shown under the chart ("−24 h … now").

## 1.3.2

- Installer: removed the patterns that made antivirus programs flag it. Uninstalling no longer copies itself to %TEMP% and no longer deletes itself through a hidden `cmd` / `ping` command; the installer no longer adds NimbusMON to Windows startup on its own (turn it on in the app: Settings › Start with Windows). Existing startup entries are kept on update.

## 1.3.1

- "Why is my PC slow?" is now "What to optimize": the page doesn't run a scan, it lists what can be improved from the last minute of data.
- Overview: the CPU card's sensor and fan text no longer runs into the temperature; in a narrow window it shows only the fan speed.
- GPU tab rearranged, without repeated information. Under the card details: graphics card speed (current vs. maximum frequency and, in plain words, why it isn't at full speed: idle, power limit, temperature, emergency slowdown), temperature and power, each with min / average / max for the last 5 minutes. Below, across the full width and split in half: total load, memory controller and video memory, next to the load of each part of the graphics card (3D / CUDA, Video, Copy, from the same Windows counters as Task Manager, only the dedicated card). At the bottom, one chart for the last 5 minutes.

## Planned (not yet implemented)

Candidates for the next versions, most useful first. Nothing here is promised; the order can change. Ideas and requests are welcome as GitHub issues.

- Export history: save the 24-hour or 7-day charts as a CSV file.

Still to check by hand on a real machine (built and tested in an isolated copy, but not used for real yet):

- "Save report" with the Windows save dialog, and the graphics driver row in the report.
- A real gaming session and its notification at the end, with real FPS counting as administrator (it was tested only with simulated frames).
- The network program in the chart card, as administrator (tested without administrator: CPU, memory and files).
- History saved every 10 minutes, and the 5 min / 24 h / 7 days buttons on the charts.
- CPU temperature on an ASUS laptop: it shows; still to compare with Armoury Crate or G-Helper and check that it rises under load.
- RAM table columns on the System tab.


## 1.3.0

- Battery (laptops): charge level, charging or discharging power in W and time left on the Overview, in the sidebar, and battery health (current vs. factory capacity) and charge cycles on the System tab. Low battery shows as an alert.
- Windows notifications for problems: CPU or GPU above a temperature you choose (80-95 °C) for 10 seconds, a partition over 95% full, a disk reporting a critical S.M.A.R.T. problem, battery under 10%. Each problem is announced once and only again after it has cleared. Can be turned off in Settings.
- "Why is my PC slow?" on the Overview: checks the processor, memory, disk activity, free space on the Windows drive, temperatures and throttling, the graphics card, disk health, time since the last restart and the battery, using the last minute of data, and says what to do for each.
- Desktop strips: internal drives first, so a USB stick or external USB disk never pushes a disk out of the four slots, plus a "+N" hint when more partitions exist. The same order is used everywhere disks are listed.
- Desktop strips: a disk that cannot be read shows "—" instead of "0%".
- Compact strip: shorter RAM used/total on machines with very large memory.

## 1.2.2

- ASUS laptops (ROG, TUF and others): CPU and GPU fan speeds in RPM, read from ASUS's own Windows interface, with no driver and no administrator rights. The GPU fan shows on the GPU tab, the Overview and the desktop widget; the CPU fan on the Overview CPU card and the Sensors tab. On other PCs nothing changes and nothing extra is loaded.

## 1.2.1

Fixes for laptop graphics cards:

- No more false "critical issue": laptops report software thermal throttling at normal temperatures (their own cooling and power policy). It now raises a warning only when the GPU is also hot (80 °C), and a critical alert from 87 °C. Hardware throttling stays a warning.
- GPU fan on laptops shows "laptop-controlled" instead of "off" (NVIDIA cannot read fans the laptop controls).
- GPU load no longer shows "—" and "memory controller nan%" on cards where NVIDIA does not report load: the Windows value is kept.

## 1.2.0

- NimbusMON now focuses on monitoring. The Optimize tab (power plans, cleanup, DNS, TRIM, SFC/DISM, Explorer restart) and the startup programs list moved to NimbusCHK, the separate cleanup app.
- System tab: six more details (CPU cores and threads, base clock, L2/L3 cache, video memory, processes and threads, when Windows started); the page now fills the window evenly.
- Lighter app: the removed tools take their code, 80 translations and one Windows library with them.
- Uptime shows the day unit in the interface language ("1 d 4 h" in English instead of "1 z 4 h").
- New screenshots in the README.

## 1.1.0

- Horizontal desktop strips redesigned around what matters at a glance:
  - CPU and GPU show load as the main number and temperature next to it; the temperature turns yellow or red only when it gets high.
  - The GPU card's chart now shows load instead of temperature; GPU power is shown in the GPU card.
  - All disks are shown (up to four partitions), each with its own bar and percentage, instead of only the system drive.
  - Compact strip: five wider tiles (CPU, GPU, RAM, disks, network).
- Overview page: new welcome header, "Welcome to NimbusMON", with a short line on what the app does.

## 1.0.0

First public release.

- Live monitoring: CPU (per-thread load, clocks, temperature), RAM, NVIDIA GPU (load, temperature, power, fan, VRAM, clocks, throttling), disks (S.M.A.R.T./NVMe health, wear, power-on hours), network, processes.
- Desktop widgets that work without the main window: vertical panel, card strip, compact strip, separate widgets; adjustable background transparency.
- Optimization tools: power plans, temp-file and Recycle Bin cleanup, DNS flush, SSD TRIM, Windows component cleanup, SFC/DISM, Explorer restart, startup programs.
- Dark, light and "like Windows" themes; Romanian, English and Russian interface.
- Lightweight native C++ / Direct2D app (~0.6 MB): about 18 MB RAM with only the widget running.
- Per-user installer (no administrator rights needed) and portable ZIP.
- About page (Settings › About NimbusMON): version, author, license and project links.
