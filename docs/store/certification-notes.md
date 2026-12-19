# Notes for certification (NimbusMON)

Text to paste into Partner Center › Submission options › **Notes for certification**. The paragraph under
"Why runFullTrust" also goes into the **restricted capabilities** justification field.

---

**What the app does.** NimbusMON is a free, lightweight hardware monitor for Windows (native C++ / Direct2D,
under 1 MB). It shows processor, memory, graphics card (NVIDIA), disk, network and process information in a
window and in optional desktop widgets, and shows Windows notifications for problems (high temperature, memory
almost full, disk almost full or failing, low battery, packet loss). Interface in Romanian, English and Russian
(it follows the Windows display language; it can be changed in Settings).

**Why runFullTrust.** NimbusMON is a classic Win32 desktop application. It reads hardware and system
information through desktop Win32 APIs (performance counters, WMI, the IP helper and ICMP APIs, the Windows
event log, the NVIDIA driver's NVML library) and draws its own windows and desktop widgets, which is not
possible in an app container. It declares no other capability.

**What it does not do.**

- It does not request or use administrator rights (no allowElevation; there is no "run as administrator"
  button in this version). Features that would need administrator rights (traffic per program, frames per
  second in games, disk wear and power-on hours) are not available and the app says so where they would appear.
- It installs no services, drivers or scheduled tasks and does not write to the Run registry key. Start with
  Windows is the package's startup task, disabled by default, which the user turns on in Windows Settings › Apps
  › Startup.
- It has no telemetry, no ads, no account and no in-app purchases. It does not download or run code. It does not
  update itself (updates come through the Store).
- It does not change Windows settings. Buttons that point to Windows settings only open the Settings page.

**Network use.** Once a second it sends a small ICMP echo (ping) to 1.1.1.1 by default (the user can choose
8.8.8.8, 9.9.9.9 or Off in the Network tab) and to the local router, to measure latency and packet loss. If the
user runs LibreHardwareMonitor on the same PC, it reads its sensors from http://127.0.0.1:8085 (local only). It
makes no other connections. Privacy policy: see the URL in the listing.

**How to test.**

1. Start NimbusMON from Start. The Overview page shows load gauges, temperatures (as far as Windows reports them
   without extra drivers), a 5-minute chart and the system status card.
2. Open each tab on the left: CPU & RAM, GPU (detailed data needs an NVIDIA card; otherwise the tab says no
   dedicated graphics card was found), Storage, Network, Sensors, Processes, System, Settings.
3. Network tab: the ping to the internet and to the router updates every second; "Off" stops it.
4. Desktop widgets: right-click the tray icon (notification area) and choose a widget style; Ctrl+Alt+W hides
   or shows them. Closing the main window keeps the app in the tray; "Exit" in the tray menu closes it.
5. Settings › Application › "Open Startup" opens Windows Settings › Apps › Startup, where NimbusMON can be
   turned on.
6. System tab › "Save report" writes an HTML report to a location chosen in the Save dialog.
7. The About button (top right) shows the version followed by "Microsoft Store".

**Known limitations.** Wi-Fi signal, band and channel may show as hidden by Windows on Windows 11 24H2 and later,
because those values require location access; NimbusMON never triggers the location prompt. Detailed GPU data is
available for NVIDIA cards only.

**Contact.** [contact e-mail]
