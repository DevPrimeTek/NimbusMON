# Pagina din Microsoft Store: texte pentru NimbusMON

Texte gata de copiat în Partner Center › **Listări în Store**, câte una pentru fiecare limbă (română, engleză,
rusă). Descrierea spune doar ce face versiunea din Store (politica Store 10.1.1, metadate corecte): fără
drepturi de administrator nu are traficul pe program, FPS-ul în jocuri și uzura sau orele de funcționare ale
discurilor, așa că acestea nu apar în texte.

## Setări comune

- **Numele produsului:** NimbusMON (rezervat în Partner Center).
- **Categoria propusă:** Utilitare și instrumente (Utilities & tools). Subcategoria se alege din lista oferită
  de Partner Center, cea mai apropiată de „utilitare de sistem”.
- **Preț:** gratuit. Fără achiziții în aplicație, fără reclame.
- **Cerințe de sistem:** Windows 10 versiunea 2004 (build 19041) sau mai nou, x64.
- **Capturi de ecran:** Store cere imagini de cel puțin 1366 × 768 px. Cele din `docs/screenshots` au
  1240 × 940, deci trebuie refăcute, cu fereastra la 1440 × 920 (mărimea implicită) pe un ecran de cel puțin
  1920 × 1080, câte un set pentru fiecare limbă. Ordinea propusă:
  1. Prezentare (temă întunecată), ca `overview.png`
  2. GPU, ca `gpu.png`
  3. Rețea (tabul nou, nu are încă imagine)
  4. Sistem, ca `system.png`
  5. Prezentare în tema luminoasă, ca `overview-light.png`
  6. Desktopul cu banda cu carduri și banda compactă (ca `strip-cards.png` și `strip-compact.png`, dar ca
     imagine întreagă de desktop, nu doar banda)
  7. Setări, ca `settings.png`
- **Termeni de căutare:** cel mult 7 (politica Store 10.1.3), fără numele altor produse.

---

## Română

**Descriere scurtă**

Monitor hardware ușor: temperaturi, încărcare, discuri, rețea și widget-uri pe desktop.

**Descriere**

NimbusMON îți arată starea reală a PC-ului într-un singur loc: procesor, memorie, placă video, discuri, rețea
și procese, într-o fereastră clară și în widget-uri pe desktop.

E o aplicație nativă C++ / Direct2D, de mai puțin de 1 MB. Când rulează doar widget-ul de pe desktop, folosește
în jur de 18 MB de memorie și sub 2% dintr-un nucleu de procesor (măsurat pe PC-ul autorului; depinde de
calculator).

NimbusMON e gratuit, fără reclame, fără cont și fără telemetrie. Ce măsoară rămâne pe PC-ul tău.

Te anunță printr-o notificare Windows când procesorul sau placa video se încălzesc peste pragul ales, când
memoria e aproape plină, când un disc e aproape plin sau raportează o problemă, când bateria e descărcată și
când conexiunea la internet pierde pachete.

Pentru și mai mulți senzori (tensiuni, ventilatoare, temperatura fiecărui nucleu), NimbusMON citește opțional
LibreHardwareMonitor, dacă îl rulezi pe același PC.

Versiunea din Microsoft Store rulează fără drepturi de administrator.

**Caracteristici**

1. Prezentare: încărcare, temperaturi, istoric pe 5 minute și starea sistemului
2. Procesor și memorie: încărcarea pe fiecare fir, frecvențe, cache și module RAM
3. Placă video NVIDIA: încărcare, temperatură, consum, ventilator, VRAM și frecvențe
4. De ce își reduce placa video frecvența: temperatură sau consum
5. Discuri: partiții, spațiu liber, activitate și temperatură
6. Rețea: ping la internet și la router, pachete pierdute, semnal Wi-Fi și trafic
7. Spune dacă o problemă de rețea e acasă (Wi-Fi, cablu) sau la furnizor
8. Istoric pe 5 minute, 24 de ore și 7 zile
9. Ce program a provocat un vârf de încărcare
10. Procese: listă sortabilă, căutare și închiderea unui program
11. Eliberează memoria programelor din fundal
12. Sistem: detalii despre Windows, componente și BIOS
13. Restarturi și erori din jurnalul Windows
14. Sesiuni de joc: temperaturi și consum pe durata fiecărui joc
15. Widget-uri pe desktop în patru stiluri, cu transparență reglabilă
16. Notificări Windows la probleme, cu istoric
17. Raport HTML cu tot sistemul, salvat unde alegi
18. Temă întunecată, luminoasă sau ca Windows
19. Interfață în română, engleză și rusă
20. Fără reclame, fără cont, fără telemetrie

**Termeni de căutare**

monitor hardware · temperatură procesor · widget desktop · ping · sănătate disc · monitor sistem · placă video

**Ce e nou în această versiune**

Prima versiune în Microsoft Store. Se actualizează prin Store și rulează fără drepturi de administrator.
Pornirea cu Windows se alege din Setări Windows › Aplicații › Pornire.

---

## English

**Short description**

Light hardware monitor: temperatures, load, disks, network and desktop widgets.

**Description**

NimbusMON shows the real state of your PC in one place: processor, memory, graphics card, disks, network and
processes, in a clean window and in widgets on your desktop.

It is a native C++ / Direct2D app of less than 1 MB. With only the desktop widget running, it uses about 18 MB
of memory and under 2% of one processor core (measured on the author's PC; it depends on the computer).

NimbusMON is free, with no ads, no account and no telemetry. What it measures stays on your PC.

A Windows notification tells you when the processor or graphics card gets hotter than the threshold you chose,
when memory is almost full, when a disk is almost full or reports a problem, when the battery is low and when
your internet connection loses packets.

For even more sensors (voltages, fans, the temperature of each core), NimbusMON can optionally read
LibreHardwareMonitor if you run it on the same PC.

The Microsoft Store version runs without administrator rights.

**Features**

1. Overview: load, temperatures, a 5-minute history and system status
2. Processor and memory: per-thread load, clocks, cache and RAM modules
3. NVIDIA graphics cards: load, temperature, power, fan, VRAM and clocks
4. Why the graphics card lowers its clocks: temperature or power
5. Disks: partitions, free space, activity and temperature
6. Network: ping to the internet and to the router, packet loss, Wi-Fi signal and traffic
7. Tells whether a network problem is at home (Wi-Fi, cable) or at the provider
8. History for 5 minutes, 24 hours and 7 days
9. Which program caused a load peak
10. Processes: sortable list, search and ending a program
11. Frees the memory of background programs
12. System: Windows, hardware and BIOS details
13. Restarts and errors from the Windows log
14. Game sessions: temperatures and power during each game
15. Desktop widgets in four styles, with adjustable transparency
16. Windows notifications for problems, with a history
17. HTML report of the whole system, saved where you choose
18. Dark, light or "like Windows" theme
19. Interface in Romanian, English and Russian
20. No ads, no account, no telemetry

**Search terms**

hardware monitor · CPU temperature · GPU monitor · desktop widget · ping test · disk health · system monitor

**What's new in this version**

First version in the Microsoft Store. It updates through the Store and runs without administrator rights.
Start with Windows is set in Windows Settings › Apps › Startup.

---

## Русский

**Краткое описание**

Лёгкий монитор оборудования: температуры, нагрузка, диски, сеть и виджеты на рабочем столе.

**Описание**

NimbusMON показывает реальное состояние ПК в одном месте: процессор, память, видеокарту, диски, сеть и
процессы, в понятном окне и в виджетах на рабочем столе.

Это нативное приложение на C++ / Direct2D размером меньше 1 МБ. Когда работает только виджет на рабочем столе,
оно использует около 18 МБ памяти и меньше 2% одного ядра процессора (измерено на ПК автора; зависит от
компьютера).

NimbusMON бесплатный, без рекламы, без учётной записи и без телеметрии. Всё, что он измеряет, остаётся на вашем
ПК.

Уведомление Windows сообщит, когда процессор или видеокарта нагреются выше выбранного порога, когда память почти
заполнена, когда диск почти заполнен или сообщает о проблеме, когда батарея разряжена и когда подключение к
интернету теряет пакеты.

Для ещё большего числа датчиков (напряжения, вентиляторы, температура каждого ядра) NimbusMON может читать
LibreHardwareMonitor, если он запущен на этом же ПК.

Версия из Microsoft Store работает без прав администратора.

**Возможности**

1. Обзор: нагрузка, температуры, история за 5 минут и состояние системы
2. Процессор и память: нагрузка по потокам, частоты, кэш и модули ОЗУ
3. Видеокарты NVIDIA: нагрузка, температура, питание, вентилятор, видеопамять и частоты
4. Почему видеокарта снижает частоту: температура или питание
5. Диски: разделы, свободное место, активность и температура
6. Сеть: пинг до интернета и до роутера, потери пакетов, сигнал Wi-Fi и трафик
7. Показывает, где проблема сети: дома (Wi-Fi, кабель) или у провайдера
8. История за 5 минут, 24 часа и 7 дней
9. Какая программа вызвала пик нагрузки
10. Процессы: сортируемый список, поиск и завершение программы
11. Освобождает память фоновых программ
12. Система: сведения о Windows, компонентах и BIOS
13. Перезагрузки и ошибки из журнала Windows
14. Игровые сеансы: температуры и питание во время каждой игры
15. Виджеты на рабочем столе в четырёх стилях с настраиваемой прозрачностью
16. Уведомления Windows о проблемах, с историей
17. HTML-отчёт обо всей системе, сохраняется куда вы выберете
18. Тёмная, светлая тема или как в Windows
19. Интерфейс на румынском, английском и русском
20. Без рекламы, без учётной записи, без телеметрии

**Ключевые слова для поиска**

мониторинг оборудования · температура процессора · виджет рабочего стола · пинг · здоровье диска · системный монитор · видеокарта

**Что нового в этой версии**

Первая версия в Microsoft Store. Обновляется через Store и работает без прав администратора. Автозапуск
настраивается в разделе Параметры Windows › Приложения › Автозагрузка.
