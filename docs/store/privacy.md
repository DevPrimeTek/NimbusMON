# Politica de confidențialitate NimbusMON

Textul de mai jos e politica de confidențialitate cerută de Microsoft Store pentru aplicațiile desktop
(politica Store 10.5.1). Trebuie publicată la o adresă publică, care rămâne accesibilă și după ce depozitul
de cod devine privat (de exemplu în depozitul public `DevPrimeTek/Nimbus-releases` sau pe site-ul firmei).
Adresa se trece în Partner Center la **Proprietăți › Politica de confidențialitate**.

Înainte de publicare: completează `[e-mail de contact]` și data.

Ce scrie aici e verificat în cod (versiunea 1.21.0). Dacă o versiune nouă adaugă o conexiune de rețea sau un
fișier nou, actualizează textul înainte de a o trimite în Store.

---

## Română

**Politica de confidențialitate NimbusMON**
Ultima actualizare: [data]. Editor: DevPrimeTek (Stefan Barbu). Contact: [e-mail de contact].

**Pe scurt:** NimbusMON nu colectează și nu trimite date despre tine. Nu are telemetrie, reclame sau cont.
Tot ce măsoară rămâne pe PC-ul tău.

**Ce citește pe PC și de ce.** Ca să-ți arate starea calculatorului, NimbusMON citește local, prin funcțiile
Windows: încărcarea și frecvența procesorului, memoria, placa video (pentru NVIDIA, prin biblioteca NVML a
driverului NVIDIA), discurile și partițiile (spațiu, activitate, temperatură și date S.M.A.R.T./NVMe), bateria,
lista de procese, adaptorul de rețea (adresa IP locală, routerul, serverul DNS, viteza legăturii), datele
Wi-Fi (numele rețelei, semnalul, banda, canalul; doar când locația Windows e deja permisă, NimbusMON nu cere
niciodată acces la locație), restarturile și erorile din jurnalul de sistem Windows și detaliile despre
componente și Windows. Aceste date sunt afișate în aplicație și nu pleacă de pe PC.

**Conexiuni de rețea.**

- **Ping (tabul Rețea):** o dată pe secundă, cât timp rulează aplicația, trimite un pachet ICMP mic (32 de
  octeți, fără date despre tine) spre serverul ales și spre routerul tău, ca să măsoare întârzierea și
  pachetele pierdute. Serverul implicit e 1.1.1.1 (Cloudflare); se poate alege 8.8.8.8 (Google), 9.9.9.9 (Quad9)
  sau „Oprit”, caz în care nu se trimite nimic. Serverul care răspunde vede, ca la orice ping, adresa IP publică
  a conexiunii tale.
- **LibreHardwareMonitor (opțional):** dacă rulezi acest program separat pe același PC, NimbusMON îi citește
  senzorii de la `http://127.0.0.1:8085`. Conexiunea nu iese din calculator.
- **Versiunea din Microsoft Store** nu face alte conexiuni. Actualizările vin prin Microsoft Store.
- **Versiunea de pe GitHub** verifică, o dată pe zi și când apeși „Verifică acum”, dacă există o versiune
  nouă: o cerere HTTPS spre `api.github.com` (depozitul public de release-uri DevPrimeTek, apoi cel al
  aplicației). Cererea conține doar numele și versiunea aplicației. Când alegi să actualizezi, descarcă
  instalatorul și sumele de control de la `github.com`. Verificarea zilnică se poate opri din Setări.
- **Legături:** butoanele GitHub, Raportează, Licența și Profil GitHub deschid pagina în browserul tău doar
  când le apeși.

**Fișiere.** Setările și istoricul stau în dosarul aplicației din profilul tău Windows
(`%APPDATA%\NimbusMON`; în versiunea din Store, fișierele noi stau în dosarul pachetului și Windows le
șterge la dezinstalare): `settings.ini`, `history.bin` (istoric pe 7 zile), `culprits.bin` (programul care a consumat cel
mai mult în fiecare minut), `games.txt` (sesiunile de joc), `alerts.txt` (ultimele 50 de notificări) și
`diskhealth.txt` (starea discurilor în ultimele 120 de zile). Raportul HTML se salvează doar unde alegi tu.
Versiunea de pe GitHub mai poate scrie: instalatorul unei actualizări în dosarul temporar (șters la pornirea
următoare) și, dacă pornești „Pornește cu Windows”, o intrare în cheia de registru `HKCU\...\Run`.

**Partajare.** NimbusMON nu vinde, nu partajează și nu trimite date nimănui.

**Copii.** Aplicația nu colectează date, deci nici date despre copii.

**Modificări.** Dacă politica se schimbă, versiunea nouă apare la această adresă, cu data actualizării.

---

## English

**NimbusMON Privacy Policy**
Last updated: [date]. Publisher: DevPrimeTek (Stefan Barbu). Contact: [contact e-mail].

**In short:** NimbusMON does not collect or send any data about you. It has no telemetry, no ads and no account.
Everything it measures stays on your PC.

**What it reads on your PC and why.** To show the state of your computer, NimbusMON reads locally, through
Windows functions: processor load and clocks, memory, the graphics card (for NVIDIA, through the NVIDIA
driver's NVML library), disks and partitions (space, activity, temperature and S.M.A.R.T./NVMe data), the
battery, the process list, the network adapter (local IP address, router, DNS server, link speed), Wi-Fi data
(network name, signal, band, channel; only when Windows location is already allowed, NimbusMON never asks for
location access), restarts and errors from the Windows system log, and hardware and Windows details. This data
is shown in the app and does not leave your PC.

**Network connections.**

- **Ping (Network tab):** once a second, while the app runs, it sends a small ICMP packet (32 bytes, no data
  about you) to the chosen server and to your router, to measure latency and packet loss. The default server is
  1.1.1.1 (Cloudflare); you can choose 8.8.8.8 (Google), 9.9.9.9 (Quad9) or "Off", in which case nothing is sent.
  As with any ping, the server that answers sees your connection's public IP address.
- **LibreHardwareMonitor (optional):** if you run this separate program on the same PC, NimbusMON reads its
  sensors from `http://127.0.0.1:8085`. This connection never leaves the computer.
- **The Microsoft Store version** makes no other connections. Updates come through the Microsoft Store.
- **The GitHub version** checks for a new version once a day and when you press "Check now": one HTTPS request
  to `api.github.com` (DevPrimeTek's public releases repository, then the app's own). The request contains only
  the app's name and version. When you choose to update, it downloads the installer and checksums from
  `github.com`. The daily check can be turned off in Settings.
- **Links:** the GitHub, Report, License and GitHub profile buttons open the page in your browser only when you
  press them.

**Files.** Settings and history are kept in the app's folder in your Windows profile (`%APPDATA%\NimbusMON`; in
the Store version new files are kept in the package's folder and Windows deletes them on uninstall): `settings.ini`,
`history.bin` (7-day history), `culprits.bin` (the program that used the most in each minute), `games.txt`
(game sessions), `alerts.txt` (the last 50 notifications) and `diskhealth.txt` (disk health over the last 120
days). The HTML report is saved only where you choose. The GitHub version may also write an update installer to
the temporary folder (deleted at the next start) and, if you turn on "Start with Windows", an entry in the
`HKCU\...\Run` registry key.

**Sharing.** NimbusMON does not sell, share or send data to anyone.

**Children.** The app collects no data, so it collects no data about children.

**Changes.** If this policy changes, the new version is published at this address with its update date.

---

## Русский

**Политика конфиденциальности NimbusMON**
Последнее обновление: [дата]. Издатель: DevPrimeTek (Stefan Barbu). Контакт: [e-mail для связи].

**Коротко:** NimbusMON не собирает и не отправляет никаких данных о вас. В нём нет телеметрии, рекламы и учётной
записи. Всё, что он измеряет, остаётся на вашем ПК.

**Что читается на ПК и зачем.** Чтобы показать состояние компьютера, NimbusMON локально, через функции Windows,
читает: нагрузку и частоты процессора, память, видеокарту (для NVIDIA через библиотеку NVML драйвера NVIDIA),
диски и разделы (место, активность, температуру и данные S.M.A.R.T./NVMe), батарею, список процессов, сетевой
адаптер (локальный IP-адрес, роутер, DNS-сервер, скорость подключения), данные Wi-Fi (имя сети, сигнал,
диапазон, канал; только если доступ к расположению в Windows уже разрешён, NimbusMON никогда не запрашивает
доступ к расположению), перезагрузки и ошибки из системного журнала Windows, а также сведения о компонентах и
Windows. Эти данные показываются в приложении и не покидают ПК.

**Сетевые подключения.**

- **Пинг (вкладка «Сеть»):** раз в секунду, пока приложение работает, отправляет небольшой ICMP-пакет (32 байта,
  без данных о вас) на выбранный сервер и на ваш роутер, чтобы измерить задержку и потери пакетов. Сервер по
  умолчанию 1.1.1.1 (Cloudflare); можно выбрать 8.8.8.8 (Google), 9.9.9.9 (Quad9) или «Выкл.», тогда ничего не
  отправляется. Как и при любом пинге, отвечающий сервер видит публичный IP-адрес вашего подключения.
- **LibreHardwareMonitor (необязательно):** если на этом же ПК запущена эта отдельная программа, NimbusMON читает
  её датчики с `http://127.0.0.1:8085`. Это подключение не выходит за пределы компьютера.
- **Версия из Microsoft Store** других подключений не делает. Обновления приходят через Microsoft Store.
- **Версия с GitHub** раз в день и по кнопке «Проверить сейчас» проверяет, есть ли новая версия: один
  HTTPS-запрос к `api.github.com` (публичный репозиторий релизов DevPrimeTek, затем репозиторий приложения).
  Запрос содержит только название и версию приложения. Если вы решите обновиться, установщик и контрольные
  суммы скачиваются с `github.com`. Ежедневную проверку можно выключить в настройках.
- **Ссылки:** кнопки GitHub, «Сообщить», «Лицензия» и «Профиль GitHub» открывают страницу в браузере только по
  нажатию.

**Файлы.** Настройки и история хранятся в папке приложения в вашем профиле Windows (`%APPDATA%\NimbusMON`; в
версии из Store новые файлы хранятся в папке пакета, и Windows удаляет их при удалении приложения): `settings.ini`,
`history.bin` (история за 7 дней), `culprits.bin` (программа, которая больше всего нагружала ПК в каждую минуту),
`games.txt` (игровые сеансы), `alerts.txt` (последние 50 уведомлений) и `diskhealth.txt` (состояние дисков за
последние 120 дней). HTML-отчёт сохраняется только туда, куда вы выберете. Версия с GitHub также может записать
установщик обновления во временную папку (удаляется при следующем запуске) и, если включить «Запускать вместе с
Windows», запись в разделе реестра `HKCU\...\Run`.

**Передача данных.** NimbusMON не продаёт, не передаёт и не отправляет данные никому.

**Дети.** Приложение не собирает данных, а значит, и данных о детях.

**Изменения.** Если политика изменится, новая версия будет опубликована по этому адресу с датой обновления.
