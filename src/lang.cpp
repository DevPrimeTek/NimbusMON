#include "common.h"
#include "lang.h"

int g_lang = LANG_RO;

namespace {
struct Tr { const wchar_t* ro; const wchar_t* en; const wchar_t* ru; };
// clang-format off
const Tr TABLE[] = {
// ---- navigare
{L"Prezentare", L"Overview", L"Обзор"},
{L"Stocare", L"Storage", L"Накопители"},
{L"Senzori", L"Sensors", L"Датчики"},
{L"Procese", L"Processes", L"Процессы"},
{L"Sistem", L"System", L"Система"},
{L"Setări", L"Settings", L"Настройки"},
{L"CPU & RAM", L"CPU & RAM", L"ЦП и ОЗУ"},
{L"Administrator", L"Administrator", L"Администратор"},
{L"Totul în parametri", L"All systems normal", L"Всё в норме"},
{L"%zu problemă(e) critice", L"%zu critical issue(s)", L"Критических проблем: %zu"},
{L"%zu avertisment(e)", L"%zu warning(s)", L"Предупреждений: %zu"},
// ---- prezentare
{L"Disc", L"Disk", L"Диск"},
{L"Consum", L"Power", L"Питание"},
{L"senzor nucleu", L"core sensor", L"датчик ядра"},
{L"zonă ACPI", L"ACPI zone", L"зона ACPI"},
{L"ventilator ", L"fan ", L"вентилятор "},
{L"limită %.0f W", L"limit %.0f W", L"лимит %.0f Вт"},
{L"placa video", L"graphics card", L"видеокарта"},
{L"Încărcare — ultimele 5 minute", L"Load — last 5 minutes", L"Нагрузка — последние 5 минут"},
{L"Statistici sesiune", L"Session statistics", L"Статистика сеанса"},
{L"acum", L"now", L"сейчас"},
{L"min", L"min", L"мин"},
{L"medie", L"avg", L"сред."},
{L"max", L"max", L"макс"},
{L"Temp. CPU", L"CPU temp.", L"Темп. ЦП"},
{L"Temp. GPU", L"GPU temp.", L"Темп. GPU"},
{L"Consum GPU", L"GPU power", L"Питание GPU"},
{L"Alerte & stare", L"Alerts & status", L"Оповещения и состояние"},
{L"Nicio problemă detectată", L"No problems detected", L"Проблем не обнаружено"},
{L"Pornit de ", L"Up for ", L"Работает "},
{L"Pornit de", L"Uptime", L"Время работы"},
{L"Monitorizare de ", L"Monitoring for ", L"Мониторинг "},
{L"Pentru temperatura reală a CPU vezi tabul Senzori.", L"For the real CPU temperature see the Sensors tab.", L"Реальная температура ЦП — на вкладке «Датчики»."},
{L"Top procese (CPU)", L"Top processes (CPU)", L"Топ процессов (ЦП)"},
{L"se colectează…", L"collecting…", L"сбор данных…"},
{L"nedetectat", L"not detected", L"не обнаружено"},
{L"indisponibil", L"unavailable", L"недоступно"},
{L"indisponibilă", L"unavailable", L"недоступна"},
{L"oprit", L"off", L"выкл."},
{L"controlat de laptop", L"laptop-controlled", L"управляет ноутбук"},
{L"ventilator oprit", L"fan off", L"вентилятор выкл."},
// ---- CPU & RAM
{L"Procesor", L"Processor", L"Процессор"},
{L"Nuclee / fire", L"Cores / threads", L"Ядра / потоки"},
{L"Frecvență", L"Clock", L"Частота"},
{L"Frecvență de bază", L"Base clock", L"Базовая частота"},
{L"Frecvență max (sesiune)", L"Max clock (session)", L"Макс. частота (сеанс)"},
{L"Temperatură", L"Temperature", L"Температура"},
{L"Încărcare", L"Load", L"Нагрузка"},
{L"Încărcare pe nucleu (fir de execuție)", L"Load per core (thread)", L"Нагрузка по ядрам (потокам)"},
{L"cel mai încărcat: #%d  %.0f%%", L"busiest: #%d  %.0f%%", L"самый загруженный: #%d  %.0f%%"},
{L"Procese / fire", L"Processes / threads", L"Процессы / потоки"},
{L"Sursă temperatură", L"Temperature source", L"Источник температуры"},
{L"senzor nucleu (LibreHardwareMonitor)", L"core sensor (LibreHardwareMonitor)", L"датчик ядра (LibreHardwareMonitor)"},
{L"zonă ACPI placă de bază", L"motherboard ACPI zone", L"зона ACPI материнской платы"},
{L"Detalii procesor", L"Processor details", L"Сведения о процессоре"},
{L"Memorie", L"Memory", L"Память"},
{L"RAM totală", L"Total RAM", L"Всего ОЗУ"},
{L"Folosită", L"Used", L"Занято"},
{L"Disponibilă", L"Available", L"Доступно"},
{L"Memorie alocată", L"Committed memory", L"Выделенная память"},
{L"Frecvență RAM", L"RAM speed", L"Частота ОЗУ"},
{L"Module", L"Modules", L"Модули"},
// ---- GPU
{L"Nu a fost găsită o placă video dedicată. Pentru alte plăci, folosește tabul Senzori cu LibreHardwareMonitor.", L"No dedicated graphics card found. For other cards, use the Sensors tab with LibreHardwareMonitor.", L"Дискретная видеокарта не найдена. Для других карт используйте вкладку «Датчики» с LibreHardwareMonitor."},
{L"Limită consum", L"Power limit", L"Лимит мощности"},
{L"Ventilator", L"Fan", L"Вентилятор"},
{L"Frecvență nucleu", L"Core clock", L"Частота ядра"},
{L"Stare energie", L"Power state", L"Режим питания"},
{L"Limitare frecvență", L"Clock throttling", L"Ограничение частоты"},
{L"Se încarcă detaliile NVIDIA (driver, PCIe, limitări)…", L"Loading NVIDIA details (driver, PCIe, throttling)…", L"Загрузка данных NVIDIA (драйвер, PCIe, ограничения)…"},
{L"controler memorie %.0f%%", L"memory controller %.0f%%", L"контроллер памяти %.0f%%"},
{L"din %.0f W", L"of %.0f W", L"из %.0f Вт"},
{L"Frecvență memorie", L"Memory clock", L"Частота памяти"},
{L"Putere", L"Power", L"Мощность"},
{L"Temp", L"Temp", L"Темп."},
// ---- stocare
{L"Partiții", L"Partitions", L"Разделы"},
{L"%.0f%%  (%s folosit, %s liber)", L"%.0f%%  (%s used, %s free)", L"%.0f%%  (занято %s, свободно %s)"},
{L"Sănătate discuri (S.M.A.R.T.)", L"Disk health (S.M.A.R.T.)", L"Состояние дисков (S.M.A.R.T.)"},
{L"Model", L"Model", L"Модель"},
{L"Capacitate", L"Capacity", L"Объём"},
{L"Viață rămasă", L"Life left", L"Ресурс"},
{L"Ore funcționare", L"Power-on hours", L"Наработка"},
{L"Scris total", L"Total written", L"Всего записано"},
{L"Stare", L"Status", L"Состояние"},
{L"Atenție", L"Warning", L"Внимание"},
{L"Uzat / cald", L"Worn / hot", L"Износ / нагрев"},
{L"Sănătos", L"Healthy", L"Исправен"},
{L"OK (doar temp.)", L"OK (temp. only)", L"OK (только темп.)"},
{L"Fără date", L"No data", L"Нет данных"},
{L"Niciun disc detectat.", L"No disks detected.", L"Диски не обнаружены."},
{L"Se citesc discurile…", L"Reading disks…", L"Чтение дисков…"},
{L"Uzura și orele de funcționare se citesc doar ca Administrator. HDD-urile SATA arată doar temperatura.", L"Wear and power-on hours are only readable as Administrator. SATA HDDs show temperature only.", L"Износ и наработка доступны только от имени администратора. SATA HDD показывают только температуру."},
{L"Reîmprospătează", L"Refresh", L"Обновить"},
{L"Activitate disc", L"Disk activity", L"Активность диска"},
{L"Citire", L"Read", L"Чтение"},
{L"Scriere", L"Write", L"Запись"},
{L"Disc citit", L"Disk read", L"Прочитано с диска"},
{L"Disc scris", L"Disk written", L"Записано на диск"},
{L"Descărcat", L"Downloaded", L"Загружено"},
{L"Încărcat", L"Uploaded", L"Отправлено"},
{L"Total de la pornire", L"Total since boot", L"Всего с момента запуска"},
// ---- senzori
{L"Senzori completi (opțional)", L"Full sensors (optional)", L"Полные датчики (необязательно)"},
{L"Windows nu oferă temperatura reală a nucleelor CPU, turațiile ventilatoarelor și tensiunile fără un driver dedicat. ", L"Windows does not expose real CPU core temperatures, fan speeds and voltages without a dedicated driver. ", L"Windows не даёт реальную температуру ядер ЦП, обороты вентиляторов и напряжения без отдельного драйвера. "},
{L"Instalează gratuit LibreHardwareMonitor (librehardwaremonitor.org), pornește-l ca Administrator și activează ", L"Install the free LibreHardwareMonitor (librehardwaremonitor.org), run it as Administrator and enable ", L"Установите бесплатный LibreHardwareMonitor (librehardwaremonitor.org), запустите от имени администратора и включите "},
{L"Options → Remote Web Server (port 8085). NimbusMON îl detectează automat și afișează aici toți senzorii.", L"Options → Remote Web Server (port 8085). NimbusMON detects it automatically and shows all sensors here.", L"Options → Remote Web Server (порт 8085). NimbusMON найдёт его автоматически и покажет здесь все датчики."},
{L"Placă de bază", L"Motherboard", L"Материнская плата"},
{L"Temperaturi", L"Temperatures", L"Температуры"},
{L"Zonă termică ACPI", L"ACPI thermal zone", L"Тепловая зона ACPI"},
{L"Ventilatoare", L"Fans", L"Вентиляторы"},
{L"Frecvențe", L"Clocks", L"Частоты"},
{L"Componentă", L"Component", L"Компонент"},
{L"Grup", L"Group", L"Группа"},
{L"Senzor", L"Sensor", L"Датчик"},
{L"Valoare", L"Value", L"Значение"},
{L"Minim", L"Min", L"Мин."},
{L"Maxim", L"Max", L"Макс."},
// ---- procese
{L"Caută după nume sau PID…", L"Search by name or PID…", L"Поиск по имени или PID…"},
{L"Șterge", L"Clear", L"Очистить"},
{L"Selectează un proces", L"Select a process", L"Выберите процесс"},
{L"Închide ", L"End ", L"Завершить "},
{L"Sigur închizi „%s” (PID %lu)?\nDatele nesalvate din acel program se pierd.", L"End \"%s\" (PID %lu)?\nUnsaved data in that program will be lost.", L"Завершить «%s» (PID %lu)?\nНесохранённые данные этой программы будут потеряны."},
{L"Închide procesul", L"End process", L"Завершить процесс"},
{L"Nu s-a putut închide: ", L"Could not end: ", L"Не удалось завершить: "},
{L"%zu procese", L"%zu processes", L"Процессов: %zu"},
{L"Nume", L"Name", L"Имя"},
{L"Memorie privată", L"Private memory", L"Частная память"},
{L"Fire", L"Threads", L"Потоки"},
// ---- sistem
{L"Se citesc informațiile…", L"Reading information…", L"Чтение сведений…"},
{L"Sistem de operare", L"Operating system", L"Операционная система"},
{L"Plăci video", L"Graphics cards", L"Видеокарты"},
{L"Discuri", L"Disks", L"Диски"},
{L"Nume PC", L"PC name", L"Имя ПК"},
{L"Producător / model", L"Manufacturer / model", L"Производитель / модель"},
{L"Instalat la", L"Installed on", L"Установлена"},
{L"Actualizări", L"Updates", L"Обновления"},
{L"Servicii", L"Services", L"Службы"},
{L"Pornire", L"Startup", L"Автозагрузка"},
{L"Informații", L"Information", L"Сведения"},
{L"Module RAM", L"RAM modules", L"Модули ОЗУ"},
{L"Slot", L"Slot", L"Слот"},
{L"Producător", L"Manufacturer", L"Производитель"},
{L"Cod produs", L"Part number", L"Код продукта"},
// ---- procese
{L"acces refuzat (cod %lu)", L"access denied (code %lu)", L"доступ запрещён (код %lu)"},
{L"cod %lu", L"code %lu", L"код %lu"},
// ---- setari
{L"Aspect", L"Appearance", L"Оформление"},
{L"Temă", L"Theme", L"Тема"},
{L"Întunecată", L"Dark", L"Тёмная"},
{L"Luminoasă", L"Light", L"Светлая"},
{L"Ca Windows", L"Like Windows", L"Как в Windows"},
{L"Limbă", L"Language", L"Язык"},
{L"Widget-uri pe desktop", L"Desktop widgets", L"Виджеты рабочего стола"},
{L"Stil", L"Style", L"Стиль"},
{L"Panou vertical", L"Vertical panel", L"Вертикальная панель"},
{L"Bandă carduri", L"Card strip", L"Лента карточек"},
{L"Bandă compactă", L"Compact strip", L"Компактная лента"},
{L"Separate", L"Separate", L"Отдельные"},
{L"Ascunse", L"Hidden", L"Скрыты"},
{L"Widget-uri separate", L"Separate widgets", L"Отдельные виджеты"},
{L"Rețea", L"Network", L"Сеть"},
{L"Mereu deasupra ferestrelor", L"Always on top of windows", L"Поверх всех окон"},
{L"Altfel widget-urile stau pe desktop, sub ferestre.", L"Otherwise widgets stay on the desktop, below windows.", L"Иначе виджеты остаются на рабочем столе под окнами."},
{L"Blochează poziția", L"Lock position", L"Закрепить положение"},
{L"Împiedică mutarea accidentală a widget-urilor.", L"Prevents moving widgets by accident.", L"Защищает виджеты от случайного перемещения."},
{L"Opacitate", L"Opacity", L"Непрозрачность"},
{L"Opacitate fundal", L"Background opacity", L"Непрозрачность фона"},
{L"Cât de mult se vede desktopul prin widget-uri.", L"How much of the desktop shows through the widgets.", L"Насколько рабочий стол просвечивает сквозь виджеты."},
{L"Aplicație", L"Application", L"Приложение"},
{L"Interval de actualizare", L"Update interval", L"Интервал обновления"},
{L"Interval mai mare = consum și mai mic.", L"Longer interval = even lower usage.", L"Больше интервал — ещё меньше нагрузка."},
{L"Pornește cu Windows", L"Start with Windows", L"Запускать вместе с Windows"},
{L"Pornește în tray, doar cu widget-urile (fereastra se deschide la cerere).", L"Starts in the tray with widgets only (the window opens on demand).", L"Запускается в трее только с виджетами (окно открывается по запросу)."},
{L"Consumul NimbusMON acum:  RAM %s (privat %s)  ·  CPU %.2f%%", L"NimbusMON usage now:  RAM %s (private %s)  ·  CPU %.2f%%", L"Потребление NimbusMON:  ОЗУ %s (частная %s)  ·  ЦП %.2f%%"},
// ---- widget-uri si tray
{L"Vent. GPU", L"GPU fan", L"Вент. GPU"},
{L"CPU Freq.", L"CPU clock", L"Частота ЦП"},
{L"Disc (", L"Disk (", L"Диск ("},
{L"Placă video", L"Graphics card", L"Видеокарта"},
{L"Memorie RAM", L"RAM memory", L"Оперативная память"},
{L"liber ", L"free ", L"свободно "},
{L" liber", L" free", L" свободно"},
{L" widget", L" widget", L" виджет"},
{L"Deschide ", L"Open ", L"Открыть "},
{L"Bandă cu carduri", L"Card strip", L"Лента карточек"},
{L"Ascunde widget-urile", L"Hide widgets", L"Скрыть виджеты"},
{L"Mereu deasupra", L"Always on top", L"Поверх окон"},
{L"Ieșire", L"Exit", L"Выход"},
{L"Widget: panou vertical", L"Widget: vertical panel", L"Виджет: вертикальная панель"},
{L"Widget: bandă cu carduri", L"Widget: card strip", L"Виджет: лента карточек"},
{L"Widget: bandă compactă", L"Widget: compact strip", L"Виджет: компактная лента"},
{L"Fără widget-uri", L"No widgets", L"Без виджетов"},
{L"Direct2D nu este disponibil.", L"Direct2D is not available.", L"Direct2D недоступен."},
// ---- probleme (senzori)
{L"Temperatură CPU %.0f °C", L"CPU temperature %.0f °C", L"Температура ЦП %.0f °C"},
{L"Temperatură GPU %.0f °C", L"GPU temperature %.0f °C", L"Температура GPU %.0f °C"},
{L"GPU-ul își reduce frecvența (limitare termică/hardware)", L"The GPU is throttling (thermal/hardware limit)", L"GPU снижает частоту (тепловое/аппаратное ограничение)"},
{L"RAM folosită %.0f%%", L"RAM used %.0f%%", L"ОЗУ занято %.0f%%"},
{L"Partiția %s ocupată %.0f%% (liber %s)", L"Partition %s %.0f%% full (%s free)", L"Раздел %s заполнен на %.0f%% (свободно %s)"},
// ---- limitari GPU (hwinfo)
{L"inactiv", L"idle", L"простой"},
{L"setare aplicație", L"app setting", L"настройка приложения"},
{L"limită de putere", L"power limit", L"лимит мощности"},
{L"încetinire hardware", L"hardware slowdown", L"аппаратное замедление"},
{L"TERMIC (software)", L"THERMAL (software)", L"ТЕПЛОВОЕ (программное)"},
{L"TERMIC (hardware)", L"THERMAL (hardware)", L"ТЕПЛОВОЕ (аппаратное)"},
{L"frână de putere", L"power brake", L"тормоз питания"},
{L"ceas display", L"display clock", L"частота дисплея"},
{L"niciuna — frecvență maximă disponibilă", L"none — max clock available", L"нет — доступна макс. частота"},
{L"alt motiv (0x%llx)", L"other reason (0x%llx)", L"другая причина (0x%llx)"},
// --- pagina Despre
{L"Înapoi", L"Back", L"Назад"},
{L"Despre NimbusMON", L"About NimbusMON", L"О NimbusMON"},
{L"Versiunea %s  ·  Windows 10 / 11 (x64)", L"Version %s  ·  Windows 10 / 11 (x64)", L"Версия %s  ·  Windows 10 / 11 (x64)"},
{L"Monitor hardware nativ și ușor pentru Windows: temperaturi, încărcare, uzură și sănătatea discurilor, cu widget-uri pe desktop.", L"A lightweight native hardware monitor for Windows: temperatures, load, wear and disk health, with desktop widgets.", L"Лёгкий нативный монитор оборудования для Windows: температуры, нагрузка, износ и состояние дисков, с виджетами на рабочем столе."},
{L"Verifică actualizări", L"Check for updates", L"Проверить обновления"},
{L"Raportează o problemă", L"Report a problem", L"Сообщить о проблеме"},
{L"Despre proiect", L"About the project", L"О проекте"},
{L"Aplicație nativă C++ / Direct2D de ~0,6 MB, fără dependențe.", L"Native C++ / Direct2D app, ~0.6 MB, no dependencies.", L"Нативное приложение C++ / Direct2D, ~0,6 МБ, без зависимостей."},
{L"~18 MB RAM când rulează doar widget-ul.", L"~18 MB RAM with only the widget running.", L"~18 МБ ОЗУ, когда работает только виджет."},
{L"Fără telemetrie, fără cont, fără reclame. Datele nu părăsesc PC-ul.", L"No telemetry, no account, no ads. Your data never leaves the PC.", L"Без телеметрии, аккаунта и рекламы. Данные не покидают ПК."},
{L"Interfață în română, engleză și rusă.", L"Interface in Romanian, English and Russian.", L"Интерфейс на румынском, английском и русском."},
{L"Autor", L"Author", L"Автор"},
{L"NimbusMON este proiectat, dezvoltat și întreținut de Stefan Barbu sub marca DevPrimeTek.", L"NimbusMON is designed, developed and maintained by Stefan Barbu under the DevPrimeTek brand.", L"NimbusMON спроектирован, разработан и поддерживается Стефаном Барбу под брендом DevPrimeTek."},
{L"Profil GitHub DevPrimeTek", L"DevPrimeTek on GitHub", L"DevPrimeTek на GitHub"},
{L"Licență", L"License", L"Лицензия"},
{L"Gratuit pentru uz personal și necomercial, sub licența PolyForm Noncommercial 1.0.0. Utilizarea comercială — într-o firmă, vânzarea sau includerea în produse ori servicii plătite — nu este permisă fără acordul autorului.", L"Free for personal and noncommercial use under the PolyForm Noncommercial License 1.0.0. Commercial use — in a business, resale, or inclusion in paid products or services — is not permitted without the author's permission.", L"Бесплатно для личного и некоммерческого использования по лицензии PolyForm Noncommercial 1.0.0. Коммерческое использование — в компании, перепродажа или включение в платные продукты и услуги — запрещено без согласия автора."},
{L"Citește licența", L"Read the license", L"Прочитать лицензию"},
{L"Copyright © 2026 DevPrimeTek by Stefan Barbu. Senzori suplimentari opționali prin LibreHardwareMonitor; date GPU prin NVIDIA NVML.", L"Copyright © 2026 DevPrimeTek by Stefan Barbu. Optional extra sensors via LibreHardwareMonitor; GPU data via NVIDIA NVML.", L"Copyright © 2026 DevPrimeTek by Stefan Barbu. Дополнительные датчики — через LibreHardwareMonitor; данные GPU — через NVIDIA NVML."},
{L"Bine ai venit în Nimbus", L"Welcome to Nimbus", L"Добро пожаловать в Nimbus"},
{L"Urmărește în timp real procesorul, placa video, memoria și discurile și te anunță când ceva nu e în regulă.", L"Watches your processor, graphics card, memory and disks in real time and warns you when something is wrong.", L"Следит за процессором, видеокартой, памятью и дисками в реальном времени и предупреждает, если что-то не так."},
{L"Cache L2 / L3", L"L2 / L3 cache", L"Кэш L2 / L3"},
{L"Memorie video", L"Video memory", L"Видеопамять"},
{L"Windows pornit la", L"Windows started at", L"Windows запущена"},
};
// clang-format on
constexpr int N = sizeof TABLE / sizeof TABLE[0];

// tabel de dispersie construit o singura data (indici pe 16 biti: ~1 KB)
constexpr int HS = 1024;
uint16_t hidx[HS];
bool built = false;

uint32_t hash(const wchar_t* s) {
    uint32_t h = 2166136261u;
    while (*s) h = (h ^ *s++) * 16777619u;
    return h;
}
void build() {
    for (int i = 0; i < N; i++) {
        uint32_t k = hash(TABLE[i].ro) & (HS - 1);
        while (hidx[k]) k = (k + 1) & (HS - 1);
        hidx[k] = uint16_t(i + 1);
    }
    built = true;
}
}  // namespace

const wchar_t* tr(const wchar_t* ro) {
    if (g_lang == LANG_RO || !ro || !*ro) return ro;
    if (!built) build();
    for (uint32_t k = hash(ro) & (HS - 1); hidx[k]; k = (k + 1) & (HS - 1)) {
        const Tr& t = TABLE[hidx[k] - 1];
        if (!wcscmp(t.ro, ro)) return g_lang == LANG_EN ? t.en : t.ru;
    }
    return ro;
}

void langSet(int l) {
    if (l < 0 || l >= LANG_COUNT) {
        LANGID id = PRIMARYLANGID(GetUserDefaultUILanguage());
        l = id == LANG_ROMANIAN ? LANG_RO : id == LANG_RUSSIAN ? LANG_RU : LANG_EN;
    }
    g_lang = l;
}

const wchar_t* langLocale() { return g_lang == LANG_EN ? L"en-US" : g_lang == LANG_RU ? L"ru-RU" : L"ro-RO"; }
