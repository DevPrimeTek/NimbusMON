# Changelog

## Next release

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
