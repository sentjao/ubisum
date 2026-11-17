# Журнал уроков — прошивка Ubisum

Записи о работе с железом: что сделано, что выяснено, какие цифры получены.
Пишется по ходу дела, в тот же момент, когда опыт поставлен. Всё, что не записано
сюда сразу, теряется — проверено дважды.

Формат свободный. Обязательны три вещи: дата, что именно делали, что из этого вышло.

---

## Среда

| Что | Значение |
|---|---|
| Фреймворк | ESP-IDF **6.1.0** |
| Путь ESP-IDF | `C:\esp\v6.1\esp-idf` |
| Путь инструментов | `C:\Espressif\tools` |
| Редактор | VS Code + расширение ESP-IDF **2.3.0** |
| Проекты уроков | `C:\src\ubisum\firmware\lessons\NN-имя` |
| Цель сборки | `esp32s3` |
| Язык | C++ там, где нужна XPowersLib; остальное C |

**Путь к проекту — без пробелов и нелатинских букв.** Сборка ESP-IDF на Windows
об это спотыкается, а ошибки выглядят не связанными с путями.

### Зависимости

XPowersLib подключена напрямую из оригинального репозитория, не через реестр
компонентов: в реестре лежит форк `cube32esp/xpowerslib`, и какой версии оригинала
он соответствует — не указано.

`main/idf_component.yml`:

```yaml
dependencies:
  idf:
    version: ">=5.0"
  XPowersLib:
    git: https://github.com/lewisxhe/XPowersLib.git
    version: master
```

`version` для git-зависимости означает ветку, тег или коммит. Перед продуктом
заменить `master` на конкретный коммит.

Компонент `main` автоматически зависит от всех остальных, поэтому `REQUIRES`
для драйвера I²C указывать не нужно. В отдельном компоненте — придётся
(`REQUIRES esp_driver_i2c`).

---

## Железо: что надо знать

Плата **LilyGO T-SIM7080G-S3 V1.0**: ESP32-S3 + модем SIM7080G + микросхема
питания AXP2101.

### Микросхема питания AXP2101

| Параметр | Значение |
|---|---|
| Адрес на шине I²C | `0x34` |
| SDA | GPIO **15** |
| SCL | GPIO **7** |
| Прерывание | GPIO **6** |
| Регистр идентификатора | `0x03`, значение `0x4A` |

Чтение `0x03` — первая проверка при любых подозрениях на связь с микросхемой.
Если приходит `0xFF` — на шине никто не ответил.

### Разъёмы и кнопки

- Два USB: **USB** (Type-C) идёт к процессору, **SUSB** — к модему.
  Для заливки и консоли нужен Type-C.
- Кнопки: **RST**, **BOOT**, **PWR**, **SBOOT**.
- Переключатель **ON/OFF** рядом с USB — при питании от батареи должен быть в ON.
- Включение от батареи: переключатель ON, затем держать **PWR две секунды**.
  Выключение: держать PWR шесть секунд.

### Питание

- Диапазон батареи 3.5–4.2 В. Для замеров подаём **3.9 В** на контакты
  держателя 18650: **⊕** верхний, **⊖** нижний (знаки нанесены на плате).
- **VSYS подавать питание нельзя.** Это системный узел микросхемы питания,
  то есть выход, а не вход.
- Разъём `GND/SOLAR` — вход зарядки 4.4–6 В, другая цепь. Для питания не годится.
- DC1 — основное питание процессора, из программы не трогать.
- DC3 — питание модема, BLDO2 — питание антенны GPS.

Назначение каналов подтверждено исходниками LilyGO (`MinimalDeepSleepExample`):
`setDC3Voltage(3000)` с комментарием «SIM7080 Modem main power channel»,
`setBLDO2Voltage(3300)` — «The antenna power must be turned on to use the GPS».

### Модем SIM7080G

Распиновка подтверждена в двух репозиториях LilyGO; плата опознаётся по
I²C-пинам 15/7 и прерыванию PMU на 6 — это вариант `LILYGO_SIM7080G_S3`,
он же «LilyGo-T-SIM7080G-S3-PMU».

| Сигнал | GPIO |
|---|---|
| Modem RX | **4** |
| Modem TX | **5** |
| PWRKEY | **41** |
| DTR | **42** |
| RI | **3** |

Скорость UART 115200.

**Запуск модема** (из примера LilyGO): PWRKEY в LOW на 100 мс, затем HIGH на
1000 мс, затем LOW. После этого модем отвечает на `AT`.

**Выключение модема — только в таком порядке:** сначала AT-команда выключения
(`modem.poweroff()`, то есть `AT+CPOWD`), затем пауза около 10 секунд, и лишь
потом `disableDC3()` и `disableBLDO2()`. Снятие питания с работающего модема
не даёт ему дописать собственную энергонезависимую память.

**DTR управляет сном модема.** После `AT+CSCLK=1` модуль засыпает по сигналу
DTR и просыпается по обратному. В коде LilyGO это выглядит так:
`digitalWrite(DTR, HIGH)` — уснуть, `digitalWrite(DTR, LOW)` — проснуться.

Осторожно: в их же комментарии сказано, что между процессором и модемом стоит
преобразователь уровня и сигнал инвертируется, но комментарий противоречит
соседней строке кода. **Проверить на железе**, прежде чем закладывать в логику.

### Консоль

Идёт через **встроенный USB самого ESP32-S3**. Следствия:

- В глубоком сне USB-устройство исчезает, COM-порт пропадает из системы.
  Монитор ругается `ClearCommError` и ждёт — это нормально.
- Первые 1–2 секунды вывода после пробуждения **теряются**: USB не успевает
  подняться. Для отладки в начале `app_main` ставится `vTaskDelay(2000)`.
- Пока плата спит, залить прошивку нельзя — порта нет.

---

## Процедуры

### Заливка

1. **Закрыть монитор** (`Ctrl+]`) и **все** терминалы в нижней панели
   (значок корзины у каждого). Пока монитор жив, он держит COM-порт.
2. Если плата спит: зажать **BOOT**, коротко нажать и отпустить **RST**,
   отпустить BOOT. Плата встанет в режим загрузки и ждёт.
3. In the ESP-IDF terminal, from `firmware\build` (the chip stays in the
   bootloader, so the first start is not spent before anyone watches; lesson 5):
   ```
   python -m esptool --chip esp32s3 -p COM8 --after no-reset erase-flash
   python -m esptool --chip esp32s3 -p COM8 -b 460800 --after no-reset write-flash "@flash_args"
   ```
   Both end with `Staying in bootloader.` Leave out `erase-flash` to keep NVS
   (binding, snapshot, counters). `"@flash_args"` in quotes: in PowerShell a bare
   `@` means something else.
4. From `firmware`: `idf.py -p <port> monitor --no-reset` (log to a file:
   `Ctrl+T`, `Ctrl+L`). The port is the one the console is on: COM8 for USB,
   the USB-UART adapter's port for UART0 (HW-3).
5. Power cycle (USB unplugged for 5 s and plugged back in, no 18650 in the
   holder): a real `PowerOn`. **RST** gives
   a different reset reason, not `PowerOn`.

Кнопкой «Build, Flash and Monitor» пользоваться не стоит: она разносит вывод
по разным терминалам, и упавшая заливка остаётся незамеченной.

### Замер на PPK2

1. Закрыть монитор и терминалы, держащие порт.
2. **USB от платы отсоединён.**
3. Элемент 18650 в держателе отсутствует.
4. Зажимы: **коричневый (VOUT) на ⊕**, **чёрный (GND) на ⊖**.
5. Переключатель на плате в **ON**.
6. В Power Profiler: режим **Source meter**, напряжение **3900 мВ**.
7. **Enable power output** — и проверить, что в журнале появилась строка
   **`DUT ON`**. На положение тумблера не полагаться.
8. **PWR** на плате, держать две секунды.
9. **Start**, писать не меньше трёх минут.
10. **Stop** → выделить низкий участок (Shift + протянуть мышью) → снять
    `average` из строки SELECTION → **Save / Export**.

Since lesson 6: press **Start** before **Enable power output**, so that the trace
catches the start. When the output comes on, the board starts by itself; **PWR**
is needed only after the PMU's low-voltage cut-off. Save as **`.ppk2`**: Export
CSV writes only the visible window.

Имя файла замера: `ГГГГ-ММ-ДД-что-мерили-напряжение.ppk`, рядом с проектом урока.

---

## Урок 1 — глубокий сон (08.10.2026)

Проект `lessons/01-sleep`. Прошивка: проснуться, напечатать номер загрузки и
причину пробуждения, бодрствовать 5 секунд, спать 20, по кругу.

### Что выяснено

**Глубокий сон — это перезапуск, а не ожидание.** Процессор стартует заново,
`app_main` вызывается с нуля, обычная память стёрта. Отличить холодный старт от
пробуждения можно только по причине.

**Причина пробуждения в 6.1 — маска, а не одно значение.**
`esp_sleep_get_wakeup_cause()` объявлена устаревшей, вместо неё
`esp_sleep_get_wakeup_causes()`, возвращает `uint32_t`.

Раскладка проверена на железе: **номер бита равен значению из перечисления**.

| Событие | Значение маски |
|---|---|
| Холодный старт (`ESP_SLEEP_WAKEUP_UNDEFINED`) | `1` = BIT(0) |
| Пробуждение по таймеру (`ESP_SLEEP_WAKEUP_TIMER`) | `16` = BIT(4) |

Проверка: `if (causes & BIT(ESP_SLEEP_WAKEUP_TIMER))`.

Это закрывает расхождение, записанное в HLD: там сказано, что `WakeReason` должен
быть маской, и что собирать её придётся из нескольких вызовов. В 6.1 не придётся.

**`RTC_DATA_ATTR`** — не тип, а атрибут размещения: переменная кладётся в
RTC-память, которая переживает глубокий сон (но не сброс и не просадку питания).
Инициализация отрабатывает только при холодном старте.

**`fflush` нужен не после каждой печати, а перед действием, обрывающим
исполнение** — сном, перезагрузкой, снятием питания. Но и его мало: байты
остаются в аппаратной очереди передатчика. Отсюда `vTaskDelay(100)` перед сном.
Правильное решение — ждать опустошения очереди явно.

### Замер

Питание 3.9 В, цикл 5/20 секунд.

| Величина | Значение |
|---|---|
| Ток в глубоком сне | **2.71 мА** |
| Ток бодрствования | ~40 мА |
| Пик при старте | 79 мА |
| Заряд на одно пробуждение | ~212 мКл |

Заряд считается по столбцу `charge` в выделении, за вычетом того, что за то же
время потребил бы сон. Мерить событие током бессмысленно: результат зависит от
того, где поставлены границы выделения, а заряд — нет.

Для сравнения: пример `MinimalDeepSleepExample` самой LilyGO заявляет **~360 мкА**
на этой же плате. Железо одно и то же, разница — в прошивке.

---

## Урок 2 — управление питанием AXP2101 (08–09.10.2026)

Проект `lessons/02-pmu`. Задача: погасить неиспользуемые каналы микросхемы
питания и посмотреть, сколько это даёт.

### Как устроено общение

Шина I²C поднимается средствами ESP-IDF (`driver/i2c_master.h`), а библиотеке
передаются две функции обратного вызова — «прочитать регистр» и «записать
регистр». Так шина остаётся нашей: на неё потом сядет датчик движения.

Частота в новом драйвере задаётся **устройству**, а не шине — разные микросхемы
на одной паре проводов могут работать на разных скоростях.

Запись в регистр требует собрать номер регистра и данные в **один непрерывный
буфер**: микросхема ждёт их подряд, без паузы. При чтении этого не нужно,
`i2c_master_transmit_receive` разбирается с двумя фазами сам.

Один регистр хранит несколько переключателей, по биту на канал. Поэтому
`disableDC2()` внутри делает **чтение — изменение — запись**, и библиотеке нужны
обе наши функции, хотя мы только выключаем.

### Главный факт урока

> **`disableCPUSLDO()` выключать можно и нужно.** Этот канал и даёт основную
> экономию: с ним ток сна падает с 1.95 мА до **0.38 мА**, в пять раз.

Сначала мы записали сюда прямо противоположное — что CPUSLDO трогать нельзя,
потому что после его выключения плата якобы засыпала навсегда. **Это оказалось
ошибкой**, и она прожила в журнале сутки.

Как ошибка возникла: бисекция по одной строке проводилась ровно в тот период,
когда у PPK2 самопроизвольно сбрасывалась галочка `Enable power output`. Плата
выглядела мёртвой, потому что на неё не подавалось питание, а не потому, что
была выключена не та рельса.

Опровергнуто двумя независимыми способами: официальный пример LilyGO
`MinimalDeepSleepExample` вызывает `disableCPUSLDO()` и исправно просыпается по
таймеру; наша плата с этим же вызовом отработала несколько циклов подряд.

**Методический вывод, дороже самого факта:** вывод, сделанный в период, когда
стенд вёл себя непредсказуемо, не считается установленным. Такие выводы надо
помечать и перепроверять, когда стенд починен. Мы этого не сделали и потеряли
на одном месте лишние полтора часа.

### Второй факт, не менее важный

> **Микросхема питания помнит своё состояние.**
>
> Её регистры переживают и глубокий сон процессора, и перепрошивку. Откат кода
> **не откатывает железо**: если убрать вызов `disableDC2()`, канал останется
> выключенным, потому что включать его обратно никто не просил.

Отсюда в `pmu.cpp` живёт функция `pmu_restore_defaults()` — она включает всё,
что гасит `pmu_power_down_unused()`. Это кнопка «вернуть как было»; запускать от
USB, где плата заведомо жива.

Напряжения каналов мы не меняем, только включение-выключение, поэтому обратное
включение возвращает ровно исходное состояние.

### Замеры

Все при 3.9 В, цикл 5/20 секунд, ток в глубоком сне:

| Состояние | Ток сна |
|---|---|
| Всё включено (`pmu_restore_defaults`) | **3.43 мА** |
| Заводское, ничего не трогали | **2.71 мА** |
| Рельсы погашены; CPUSLDO, DC1, DC3 оставлены | **1.94 мА** |
| То же плюс `disableDC3()` (модем обесточен) | **1.95 мА** |
| То же плюс `disableCPUSLDO()`, `disableTSPinMeasure()`, `clearIrqStatus()` | **0.380 мА** |
| Пример LilyGO (заявлено) | ~0.36 мА |

Сырые экспорты PPK2 лежат на локальном диске, в репозиторий не кладутся: запись
идёт со 100 000 выборок в секунду, минута даёт сотни мегабайт. В репозитории —
только выводы.

**Что это значит.**

Выключение DC3 не изменило ничего: 1.94 → 1.95 мА, то есть в пределах шума.
Модем, вопреки нашему прежнему предположению, **не был виновником**. Запись о
том, что в него уходит 1.58 мА, была ошибочной и удалена.

Всю разницу дал **CPUSLDO**. Один вызов — пятикратное снижение.

Достигнутые 0.380 мА практически совпадают с цифрой самой LilyGO (~0.36 мА).
Это, судя по всему, **пол для данной платы**: собственный ток ESP32-S3 в
глубоком сне — единицы микроампер, значит почти всё оставшееся потребляет сама
микросхема питания с включённым каналом DC1. Опускаться ниже можно только
меняя схемотехнику питания, а не прошивку.

**Пересчёт в срок жизни** (элемент 3000 мА·ч):

| Режим | Срок |
|---|---|
| Только сон, без пробуждений | ~330 суток |
| Текущий цикл 5 с бодрствования / 20 с сна | ~16 суток |

Картина перевернулась. Раньше дорогим был сон, теперь — **пробуждение**:
за минуту плата забирает 464 мКл, из них на сон уходит около 18 мКл, остальное
съедают два пятисекундных окна бодрствования по ~30 мА.

Отсюда следующая цель оптимизации: не ток сна, а **стоимость одного
пробуждения** и их частота. Это ровно то, о чём говорит раздел состояний HLD.

### Что гасится

Полный список, совпадающий с примером LilyGO: DC2, DC3, DC4, DC5, ALDO1–4,
BLDO1, BLDO2, **CPUSLDO**, DLDO1, DLDO2, затем `enableBLDO1()` обратно.
Плюс `disableTSPinMeasure()`, `clearIrqStatus()` и отключение внутренних
измерений АЦП: напряжение шины, батареи, системы, температура.

**DC1 не трогать** — это питание процессора.

`disableTSPinMeasure()` отключает контроль терморезистора батареи. У LilyGO
комментарий: без этого элемент не заряжается. У нас батареи нет, но вызов
оставлен для совпадения с их конфигурацией.

В примере LilyGO после выключения BLDO1 он тут же включается обратно. Зачем —
в их коде не объяснено. Повторено вслепую; выяснить по схеме до продукта.

---

## Урок 3 — разговор с модемом (11.10.2026)

Проект `lessons/03-modem`. Задача: включить SIM7080G, получить от него ответ,
корректно выключить и померить, во что это обходится.

### Структура: драйвер стал компонентом

`pmu.cpp` и `pmu.h` переехали из `main` в `firmware/lessons/components/pmu/`, потому что
понадобились двум проектам сразу. (Сначала лежали в `firmware/components/pmu/`; 28.10 перенесены
к урокам: `firmware/` стал проектом прошивки изделия и подхватывал бы учебный компонент — PL-8.) Подключение — строка в корневом
`CMakeLists.txt` каждого проекта, **до** `include(project.cmake)`:

```cmake
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../components")
```

и `REQUIRES pmu` в `main/CMakeLists.txt`.

Зависимость от XPowersLib переехала туда же: объявляет её тот компонент, который
ею пользуется, а не `main`.

В самом компоненте — `PRIV_REQUIRES esp_driver_i2c`, а не `REQUIRES`: заголовок
I²C нужен только внутри `pmu.cpp`, в `pmu.h` его нет. `PRIV_` не протекает
наружу, то есть будущие потребители `pmu` не получат на себя зависимость от
драйвера I²C.

**Как узнать имя компонента для любого заголовка:** найти файл в
`$IDF_PATH/components` — имя первой папки после `components/` и есть имя
компонента.

### Главный факт урока

> **PWRKEY — это переключатель, а не кнопка «включить».**
>
> Импульс на работающем модуле его **выключает**. Безусловный импульс перед
> опросом гасит уже запущенный модем, и дальше всё выглядит как отказ связи.

Признак в логе: на первую же команду приходит `NORMAL POWER DOWN`, хотя
`AT+CPOWD` ещё не посылался. Дальше одна-две команды успевают получить ответ, а
потом наступает тишина — модуль умирает посреди диалога. Это отличает картину от
проблемы с проводами (тишина с самого начала) и от неверной команды (`ERROR`,
а не молчание).

**Правильный порядок:** сначала спросить модуль, жив ли он, и дёргать PWRKEY
только если молчит.

```c
    uint8_t reg80 = 0;
    pmu_read_reg(0x80, &reg80);
    bool was_powered = (reg80 & 0x04) != 0;   // бит 2 = DC3

    pmu_modem_power(true);
    vTaskDelay(pdMS_TO_TICKS(500));
    modem_uart_init();

    if (!was_powered) {
        modem_pwrkey_pulse();      // питания не было — модуль точно выключен
    }

    for (int i = 0; i < 30; i++) {
        if (modem_cmd("AT", resp, sizeof(resp), 1000)) { alive = true; break; }
        if (i % 8 == 7) { modem_pwrkey_pulse(); }
    }
```

Состояние DC3 — быстрая подсказка, но **не ответ на вопрос «работает ли
модуль»**: питание может быть подано, а модуль выключен. Достоверно только
обратное: DC3 выключена → модуль точно мёртв. Прямой ответ даёт сам модуль.

Заодно подтверждено экспериментально: включили ровно DC1 и DC3, получили
`0x05` = `0b101`, значит **DC3 — бит 2** регистра `0x80`.

### Выключение модема

```
AT+CPOWD=1   →   NORMAL POWER DOWN      (не OK!)
пауза
pmu_modem_power(false)
```

`AT+CPOWD=1` отвечает `NORMAL POWER DOWN`, а не `OK`. Команда не выполняется в
обычном смысле — модуль прощается и уходит. Проверка ответа на `OK` вернёт на
ней `false`, и это не ошибка.

Пауза нужна, чтобы модуль отцепился от сети и дописал собственную
энергонезависимую память. LilyGO ждёт десять секунд; по нашему графику видно,
что реально требуется куда меньше (см. ниже).

### Светодиоды — 5.6 мА впустую

По схеме (`schematic/T-SIM7080G_Schematic.pdf`, лист 4):

```
NETLIGHT (вывод 41) → LED1 → R46 390Ω → D5  RED
STATUS   (вывод 42) → LED2 → R47 390Ω → D6  RED
```

Оба красных светодиода принадлежат модему. При 390 Ом и падении около 1.9 В
каждый ест **примерно 2.8 мА** — в сумме больше, чем вся плата во сне в
пятнадцать раз.

- **NETLIGHT гасится командой `AT+CNETLIGHT=0`** (AT Command Manual V1.05,
  раздел 5.2.12; значения 0 и 1, по умолчанию 1).
- **STATUS командой не гасится** — это аппаратный вывод, отражающий факт
  «модуль включён». В изделии его просто не ставить.

**Для методики измерений:** пока мы меряем на этой плате, около 2.8 мА в любой
цифре «модем включён» приходится на STATUS, которого в изделии не будет. При
пересчёте на продукт это вычитается.

### Незапрошенные сообщения

Ответ на команду приходит вперемешку с тем, что модуль говорит сам:

```
AT
OK

+CFUN: 1
+CPIN: NOT INSERTED
```

Здесь эхо команды, её ответ и два события, прилетевшие в тот же момент.
Разбор «прочитал буфер — там ответ на мою команду» в продукте не годится:
настоящий драйвер читает построчно и раскладывает строки на ответ текущей
команды и на события (потеря сети, входящее сообщение, смена статуса).

Эхо выключается командой `ATE0` — иначе модуль возвращает твою же команду
перед ответом.

### Замеры

Цикл: пробуждение → DC3 → PWRKEY → `AT` → `ATE0` → `AT+CNETLIGHT=0` →
`AT+SIMCOMATI` → `AT+CPOWD=1` → пауза → DC3 off → сон 30 с. SIM-карты нет,
то есть к сети модуль не подключается.

| Величина | Значение |
|---|---|
| Заряд одного эпизода | **1.22 Кл** (0.34 мА·ч) |
| Длительность эпизода | 32.26 с |
| Средний ток в эпизоде | 37.69 мА |
| **Пик при старте модема** | **294.56 мА** |
| Ток сна после всего | **379 мкА** |

379 мкА совпадают с 380 мкА из урока 2 — значит модем выключен полностью и
ничего не осталось висеть под питанием.

**Из чего состоят 1.22 Кл** (оценка):

| Составляющая | мКл | Доля |
|---|---|---|
| Процессор бодрствует 32 с (~30 мА) | ~970 | 79 % |
| Светодиод STATUS | ~90 | 7 % |
| Модем: бросок плюс покой | ~160 | 13 % |

**Модем — не главная статья расхода.** Три четверти заряда съедает то, что
процессор всё это время не спит.

### Девятнадцать секунд впустую

На графике эпизода видно: примерно с тринадцатой секунды шум пропадает и до
конца тянется ровная полоса около 33 мА. Шум — это модем; раз его нет, модуль
уже выключился.

Сопоставив с последовательностью команд: `CPOWD` уходит около двенадцатой
секунды, дальше десять секунд таймаута плюс десять секунд паузы. То есть
**модуль выключается почти сразу, а мы после этого девятнадцать секунд держим
процессор включённым просто так** — около 630 мКл, больше половины эпизода.

Что с этим делать — **это задача урока 4**:

1. `modem_send_at` должна возвращаться **по полученному ответу**, а не досиживать
   таймаут. Читать построчно до `OK`, `ERROR` или `NORMAL POWER DOWN`.
2. Паузу после `CPOWD` сократить до реально необходимой.

Ожидание: эпизод с 32 секунд до примерно 13, заряд с 1.22 до ~0.5 Кл. Это
измеримая цель урока 4: цифры «до» зафиксированы здесь.

### Пик 294 мА

Отдельная цифра для схемотехники: стабилизатор в изделии обязан держать бросок
при старте модема. И это **без SIM-карты и без передачи** — при выходе в сеть
будет кратно больше, вплоть до двух ампер.

---

## Урок 4 — разбор AT-ответов: выход по ответу, а не по таймауту (12.10.2026)

Проект `lessons/04-at-parser` (копия урока 3). Задача: `modem_send_at` должна
возвращаться по полученному ответу (`OK` / `ERROR` / `NORMAL POWER DOWN`), а не
досиживать весь таймаут. В уроке 3 на это уходило ~19 секунд впустую за эпизод.

### Симптом: модем «не отвечал», хотя был жив

Проект собирался и прошивался, но `app_main` печатал `modem did not answer`.
В логе на `AT` приходило ровно `AT\r` — эхо без `OK`, и каждая попытка стоила
~140 мс вместо 500. При этом в уроке 3 тот же модем на том же железе отвечал.

### Причина: `sizeof` по указателю-параметру

Опрос был вынесен в функцию `isAlive(char *resp)`, и внутри неё стояло:

```c
alive = modem_cmd("AT", resp, sizeof(resp), 500);
```

`resp` здесь — параметр-указатель, а не массив. В C массив при передаче в
функцию распадается в указатель (array decay), и `sizeof` от него даёт размер
указателя, а не исходного буфера. ESP32-S3 — 32-битный, значит `sizeof(resp)`
= 4 байта, а не 256.

Дальше однозначно: в `modem_send_at` уходит `resp_size = 4`, свободного места
`4 - 1 - 0 = 3` байта. Из ответа `AT\r\r\nOK\r\n` помещаются ровно первые три
байта — `A`, `T`, `\r`. Буфер упирается в `space == 0`, функция выходит с
`"AT\r"`. `OK` стоит на четвёртом байте и внутрь не попадает, поэтому
`modem_cmd` (`return got && strstr(resp,"OK")`) возвращает `false`, и `alive`
не выставляется никогда. «3 видимых байта = 4-байтовый указатель минус место
под `\0`» — это подпись ошибки, а не совпадение.

Фикс: протащить размер буфера параметром, как это уже делает сама
`modem_send_at`. `isAlive(char *resp, size_t resp_size)`, внутри передавать
`resp_size`, а вызывать `isAlive(resp, sizeof(resp))` из `app_main`, где `resp`
— настоящий массив и `sizeof` честен.

### Что получилось

После фикса: `AT` ответил `OK` с четвёртой попытки (первые три — модем ещё
грузился после импульса PWRKEY; `reg 0x80 = 0x01` → DC3 на старте была
выключена, `was_powered = false`, поэтому один импульс дан штатно). Дальше
`ATE0`, `CNETLIGHT=0`, `SIMCOMATI`, и `CPOWD=1` вернул `NORMAL POWER DOWN`
сразу, не досидев свой 10-секундный таймаут. Пауза после `CPOWD` заодно
сокращена с 10 с до 3 с.

### Замер (PPK2, 3.9 В, выделение по одному эпизоду)

| Величина | Урок 3 | Урок 4 |
|---|---|---|
| Длительность эпизода | 32.26 с | 8.887 с |
| Заряд эпизода | 1.22 Кл | 0.497 Кл (496.88 мКл) |
| Средний ток в эпизоде | 37.69 мА | 55.91 мА |
| Пик при старте модема | 294.56 мА | 300.80 мА |

Цель (эпизод до ~13 с, заряд до ~0.5 Кл) достигнута и перевыполнена по времени:
8.9 с вместо 13. Заряд упал на 59 %.

Средний ток вырос (37.7 → 55.9 мА) — и это правильный знак. В уроке 3
девятнадцать «мёртвых» секунд при ~33 мА тянули среднее вниз. Мы их вырезали, и
в оставшемся времени доля реальной работы модема выше — поэтому среднее растёт,
хотя суммарный заряд падает. Подтверждение, что убрали дешёвое ожидание, а не
дорогую работу. Пик 300.80 мА совпал с уроком 3 (294.56 мА) — тот же бросок
старта, физика не изменилась, модем реально стартовал. Ток сна после эпизода — 378.75 мкА (max 434 мкА, близко к среднему → выделение чистое), совпадает с уроком 3 (379 мкА). Важная проверка: сокращение паузы после `CPOWD` с 10 до 3 с не оставило модем недовыключенным — питание снято чисто, ничего не висит под током.

### Что сделано и что нет

Сделан выход по ответу. Полноценного построчного разбора с отделением
незапрошенных событий (`+CPIN`, `+CFUN`) от ответа команды — нет: ответ по-
прежнему берётся целиком и проверяется через `strstr`. Для продукта это
остаётся (см. урок 3, «Незапрошенные сообщения»).

Что ещё можно снять по энергии, не делали:
- Пауза после `CPOWD` — 3 с. По графику урока 3 модуль гаснет почти сразу;
  вероятно, хватит ~1 с. Диминишинг, но ~2 с эпизода.
- Три пустых опроса на старте (~1.5 с) — модем грузится после импульса PWRKEY.
- Главная оставшаяся статья — процессор не спит все 8.9 с. Упирается в открытый
  вопрос «стоимость пробуждения процессора».

---

## Lesson 5 — first run of the core on the board, over USB and on the PPK2 (31.10.2026)

Firmware `708d9c1`, `ubisum.bin` 0x417f0, board checks FW-18…FW-21. The board is
powered from USB, no 18650.

### What was done

1. `idf.py -p COM8 erase-flash flash`, then `idf.py -p COM8 monitor --no-reset`.
   The flash ends with `Hard resetting via RTS pin`: the firmware started at once,
   went to deep sleep, and COM8 was gone before the monitor started. The monitor
   gives up if the port is missing at its start:
   `could not open port '\\.\COM8': FileNotFoundError`. That first start after the
   erase was spent unseen, and it was a reset, not a PowerOn.
2. Second try, from `firmware\build`, so that the chip stays in the bootloader and
   COM8 stays:
   ```
   python -m esptool --chip esp32s3 -p COM8 --after no-reset erase-flash
   python -m esptool --chip esp32s3 -p COM8 -b 460800 --after no-reset write-flash "@flash_args"
   ```
   Both end with `Staying in bootloader.` (`"@flash_args"` in quotes: in PowerShell
   a bare `@` means something else.) Then `idf.py -p COM8 monitor --no-reset` from
   `firmware` connected; logging to a file with `Ctrl+T`, `Ctrl+L`. USB unplugged
   for 5 s and plugged back in: a real PowerOn on a clean NVS.
3. 07:19–07:31, two to three HEARTBEAT rounds (5 min in this build): the monitor
   waited for the device to reconnect the whole time. The log file is 0 bytes.
4. NVS read, nothing written: BOOT held, RST pressed and released, BOOT released
   (download mode; the firmware does not run), then
   ```
   python -m esptool --chip esp32s3 -p COM8 --after no-reset read-flash 0x9000 0x6000 C:\src\ubisum\claude-sync\nvs-2026-10-31.bin
   ```
   (`nvs` is at 0x9000, size 0x6000, in the single-app partition table.) Parsed
   with ESP-IDF's `components/nvs_flash/nvs_partition_tool/nvs_tool.py -d written -f text`.

### What NVS shows (namespace `ubisum`)

| Key | Content | Meaning |
|---|---|---|
| `faultlife` | 1 | The fault record in RTC memory was started once (the power-on start). |
| `crashguard` | magic `0xc602`, `faultsInRow` 0, last reasons PowerOn ×3, owner image `2432f54ad847cb45` | Written once. No fault counted. The owner image is the first 8 bytes of the SHA-256 of `build\ubisum.elf` — this build. |
| `snapshot` | format 1, Guard, Stopped, Normal, reasons {Bound}, primary Bound, incident 0, last incident 0, `lastCmdSeq` 0, not Depleted | Written twice: one older version is marked erased on the page, the current one is Guard. |

### Conclusions

- **The core ran on the board.** A clean start reached Guard with reason Bound and
  saved its snapshot; CrashGuard saw no fault; nothing points to a crash loop or to
  Depleted (which is the only path to `NO WAKE SOURCE`).
- **The USB-Serial-JTAG monitor sees nothing of this firmware.** Every awake period
  is shorter than the time the host needs to bring the USB device up (lesson 1: the
  first 1–2 s are lost). The port never stayed long enough to be opened. Not to be
  fixed in the firmware: a delay at start would cost battery on every wake. The
  console for board checks is UART0 with a USB-UART adapter (HW-3).
- **The HEARTBEAT wakes happen** — not visible in NVS (in Guard nothing is written
  there by design, flash wear), but the PPK2 run below shows them.
- **Flashing for a start check: always `--after no-reset`.** Otherwise the first
  start after an erase happens before anyone watches.

### PPK2 run: the wakes seen as current

Same firmware, NVS left as above (snapshot Guard). USB disconnected, no 18650; PPK2
in Source meter mode at 3900 mV on the 18650 holder contacts (brown VOUT on ⊕, black
GND on ⊖), board switch ON, 10 kS/s. `DUT ON` 07:50:14, `DUT OFF` 08:30:40.
Saved as `2026-10-31-heartbeat-708d9c1-3900mV.ppk2` (the app saves `.ppk2`; it was
first saved into `claude-sync\` with a double extension `.ppk.ppk2`).

| Quantity | Value |
|---|---|
| Sleep current | **2.70 mA** (lesson 1: 2.71 mA with the PMU left as it comes) |
| Wakes in the recording | **7**, evenly spaced, all of the same shape; no extra wakes, no stuck-awake periods |
| One wake, length | **≈ 0.40 s** |
| One wake, selection of 798.5 ms around it | average 24.59 mA, max **87.50 mA**, charge **19.64 mC** |
| One wake, charge without the sleep at its edges | **≈ 18.5 mC** (≈ 46 mA over 0.40 s) |
| Sleep between two wakes | ≈ 2.70 mA × 300 s ≈ **810 mC** |

Shape of a wake: a short step of ~30 mA (bootloader), a step of ~45 mA (application
start), ~50–55 mA with ripple (the core's work), a peak of 87.5 mA, then a sharp drop
to the sleep level.

Findings:
- **The timer wakes the chip, the core does its pass and the chip goes back to deep
  sleep — 7 rounds in a row.** What the core did inside a wake (`handle
  Timer(Heartbeat)`, `would send Heartbeat`) is still to be seen over UART (HW-3).
- **This is why the USB monitor saw nothing:** awake for ~0.4 s, while the host
  needs 1–2 s to bring the USB device up.
- **Sleep costs ~44 times more than a wake** at a 5-min HEARTBEAT with the PMU left as
  it comes. The saving is in the PMU rails (power service, FW-39; lesson 2:
  2.71 → 0.38 mA), not in making the core faster.
- No power-on spike in the recording, and the PWR press at Start changed nothing
  visible: the board seems to have powered on by itself when the PPK2 output was
  enabled, before the recording started. This contradicts the section "Железо: что надо знать"
  (on battery: switch ON, then hold PWR two seconds) — to check: record from before
  `Enable power output` and do not press PWR.
- Small bumps about once a second in the sleep current (2.6–3.5 mA) are far too small
  for a chip wake; most likely the PMU's own periodic work. Not investigated.
- Open: the exact interval between wakes (RTC RC-clock accuracy). The Power Profiler
  view could not be widened to two wakes; over UART it comes from the `wake at rtc`
  and `rtc X s` lines to the millisecond.

---

## Lesson 6 — brownout: what survives in RTC memory (16–17.11.2026)

The event-loop spec 6.8 §14 asked whether `RTC_NOINIT_ATTR` survives a brownout
reset; its table said "unknown". The fault record, the breadcrumb and the live
values of the diagnostic counters are kept there. YouTrack FW-71.

### The lesson app

`06-brownout`, label `lesson6-brownout-2`, image 172 976 B. The top
`CMakeLists.txt` has `idf_build_set_property(MINIMAL_BUILD ON)`: a full build
crashed GCC (see the pitfalls). At every start the app:
- reads a probe in `RTC_NOINIT_ATTR` (magic, start count, check) — `kept (n)` or
  `LOST`;
- reads a control in `RTC_DATA_ATTR` — `kept` or `reset`;
- reads the RTC timer (`esp_rtc_get_time_us()`) — the product's monotonic clock;
- adds a line to a history of 32 starts in NVS (the reason from
  `esp_reset_reason()`) and prints the whole history every 10 s.

Supply for the runs: PPK2 in Source meter mode on the empty 18650 holder (VOUT on
⊕, GND on ⊖), USB unplugged. The history is read afterwards over USB
(`idf.py -p COM8 monitor` from the lesson's folder).

### Reference starts on USB (16.11)

```
start  reason       RTC_NOINIT probe     RTC_DATA  RTC timer at start
    1  POWERON      LOST                 reset     0.104 s     erase-flash flash
    2  POWERON      LOST                 reset     0.104 s     the RST button
    3  POWERON      LOST                 reset     0.104 s     USB out for 5 s
```

**RST is a full power loss on this board** (it pulls CHIP_PU): reason `POWERON`,
everything lost.

### Runs A and B — detector level 7 (2.44 V, the default)

- **A, slow steps** from 3900 mV down to 2500 mV: the chip runs down to 2900 mV;
  at **2800 mV the board goes dark** (0.75 mA); no restart at any step. Back at
  3900 mV it stays off (1.03 mA) until **PWR is held 2 s**.
- **B, a quick dip** to 2800 mV: the board is off **within 20 ms** of the change;
  back at 3900 mV it stays off; PWR again.
- So with level 7 a battery sag never reaches the chip's detector: **the PMU
  (AXP2101) cuts all rails between 2900 and 2800 mV first** and does not start
  again by itself (VBUS not tried).
- At 3.9 V: on 30.5 mA (a peak of ~48 mA every 10 s — the history print), off
  1.01–1.03 mA.

### Run C — level 2 (3.19 V), the window's top (16.11)

Level 2 set in the lesson's `sdkconfig` (`CONFIG_ESP_BROWNOUT_DET_LVL_SEL_2`),
flashed without an erase. Recording `ppk2-20261116T132123.ppk2`.
- 3700 … 3300 mV: runs normally.
- **3200 mV: a fast reset loop** — out of reset for 1.5–7 ms (~25 mA), pulled
  back (~11 mA), over and over; far too short to reach the app, no history line.
- **3100 mV and lower: held in reset**, a steady ~10 mA; the PMU stays on.
- Back at 3900 mV: **starts by itself**, no PWR.
- History: `12  BROWNOUT  kept (2)  reset  0.104 s`. In the same history the
  positive control: `9  USB  kept (2)  reset  249.473 s` — the reset esptool makes
  over USB after flashing does not touch the supply, so the probe and the RTC
  timer both go on. The probe works.

### Run D — level 2, the window's bottom (17.11)

Recordings `ppk2-20261117T080138.ppk2` (09:58:52–10:01:35) and
`ppk2-20261117T080459.ppk2` (10:03:22–10:04:57), 100 kS/s. The recording was
stopped once in the middle by mistake; the output stayed on.

| Time | Supply | Current |
|---|---|---|
| 09:59:01.35 | output on, 3900 mV: starts by itself (inrush 633 mA) | ~30.4 mA, a peak every 10 s from 09:59:04.65 |
| 10:00:00.93 | 3200 mV: the reset loop | ~17.7 mA average (10 ↔ 26 mA) |
| 10:00:12.35 | 3000 mV: held in reset | 9.69 mA |
| 10:00:28.84 | 2950 mV: held in reset | 9.58 mA, steady up to 10:03:28 (both files) |
| 10:03:28.46 | 3900 mV: **starts by itself** (inrush 816 mA) | ~30.4 mA, the first peak 3.27 s later |

History afterwards, on USB:

```
start  reason       RTC_NOINIT probe     RTC_DATA  RTC timer at start
    1  USB          LOST                 reset     0.104 s     flashed after an erase
    2  USB          kept (2)             reset     1.977 s     the monitor's reset
    3  POWERON      LOST                 reset     0.104 s     PPK2 output on
    4  BROWNOUT     kept (2)             reset     0.104 s     run D
    5  POWERON      LOST                 reset     0.104 s     USB plugged in
    6  USB          kept (2)             reset     173.334 s   the monitor's reset
```

Three minutes at 2950 mV — 50 mV above the PMU's cut-off — and the PMU did not
cut: the board came back by itself at 3900 mV, while after a cut-off it waits for
PWR (runs A, B). Run E (below the cut-off) was skipped: runs A and B already show
that the cut-off is a power loss.

### Result

- **`RTC_NOINIT_ATTR` survives a brownout across the whole window** — from the
  chip's detector (about 3200 mV of battery at level 2) down to the PMU's cut-off
  (2900–2800 mV). Below the cut-off it is a power loss: `POWERON`, lost.
- **The RTC timer does not:** a brownout starts it again from zero, like a power
  loss. It went on only across the USB resets, which do not touch the supply.
- `RTC_DATA_ATTR` is re-initialised at every start here (none was a wake from
  deep sleep), as expected.
- RST is a power loss.
- Lesson 5's open point is answered: when the supply comes on, the board starts by
  itself; PWR is needed only after the PMU's cut-off.

### What it changed in the specs

Decisions in `claude/fw9-code-decisions.md`, edits in the event-loop spec 6.8:
- **K-23** — the monotonic clock is guaranteed to run only through deep sleep; a
  moment is kept only in RAM or `RTC_DATA_ATTR` (5.7 §4.4, 6.8 §13); FW-69 makes
  the compiler check it.
- **K-24** — 6.8 §14: brownout × `RTC_NOINIT_ATTR` "unknown" → kept across the
  window; the diagnostic counters step back only after a power loss; §12.6: the
  fault record survives a brownout, a power loss (RST too) wipes it.
- **K-25** — `age_ms` only for items created in the current `boot_epoch`.
- **K-26** — the brownout series counter in `RTC_NOINIT_ATTR`, not in NVS.
- Follow-ups: FW-39, FW-40, FW-70 (FW-71 lists them).

### PPK2 notes

- At each voltage change the trace shows 0 mA for 2–244 ms (longest on steps
  down). It is a gap in the measurement, not in the supply: the chip held in
  reset kept its state and the PMU stayed on.
- `claude-sync\tools\ppk2_read.py` reads a `.ppk2` without the app: `summary`
  (on/off edges, peaks) and `window` (mean, min, max per step).

---

## Грабли

Каждая стоила не меньше часа.

**USB должен быть физически отсоединён от платы при измерении.** С подключённым
USB микросхема питания берёт энергию от VBUS, а PPK2 меряет **зарядный ток** в
батарейные контакты. Коварство в том, что ошибка не даёт ни нуля, ни абсурда:
график выглядит правдоподобно — ровная полка в разумных миллиамперах, с шумом.
Такие ошибки самые дорогие.

**Проверяй выделение на PPK2 по его `max`.** Для участка сна максимум должен
быть близок к среднему. Если он в десятки раз больше — границы захватили край
активной фазы, и `average` завышен. Одна секунда на 40 мА внутри тридцати секунд
добавляет к среднему больше миллиампера: 0.38 превращается в 1.98, и это выглядит
как настоящая проблема в коде.

**Монитор держит COM-порт.** Незакрытый монитор не даёт esptool открыть порт.
Заливка падает с `PermissionError(13, 'Access is denied')` — но в **другой**
вкладке терминала, а монитор как ни в чём не бывало показывает плату, крутящую
**старую** прошивку. Симптом: вечное `waiting for download`.
Лечение: закрывать все терминалы и заливать командой в одном терминале.

**`Enable power output` сбрасывается при переподключении PPK2.** После того как
прибор вынут и воткнут обратно, выход выключен, напряжение не подаётся, и плата
мертва при любой прошивке. Проверять **по журналу** (`DUT ON`), а не по тумблеру.
Полтора часа гипотез о прошивке и микросхеме питания — отсюда.

**Ток ниже микроампера означает разомкнутую цепь.** Микросхема питания под
напряжением, но с выключенной системой, потребляет единицы-десятки микроампер.
Если прибор показывает сотни наноампер — питание не доходит вовсе, и причину
надо искать в проводах и настройках, а не в коде.

**Кабель PPK2 — в разъём `USB DATA/POWER`.** В `USB POWER ONLY` прибор включится
и загорится зелёным, но компьютер его не увидит.

**Цвета измерительного кабеля PPK2 ничего не значат.** На нашем экземпляре:
GND — чёрный, **VIN — красный**, **VOUT — коричневый**, GND — чёрный.
Ориентироваться только по подписям на плате прибора.

**Предел PPK2 в источниковом режиме — 1 А.** Бросок при старте платы доходит до
0.8 А. Для замера передачи модема (около 2 А) этого прибора **не хватит**,
понадобится другая схема питания.

**Метка версии в выводе.** Без неё невозможно понять, какая прошивка в плате.
Введена после двух случаев, когда рассуждения строились на выводе старой
прошивки. Теперь `app_main` печатает строку вида
`build: lesson2-dc3-off`, и она меняется при каждом опыте.

**Вывод, сделанный на сломанном стенде, не считается выводом.** Пока стенд
ведёт себя непредсказуемо, любые заключения о коде надо помечать как
предварительные и перепроверять после починки. Ошибка про CPUSLDO прожила
сутки и стоила полутора часов именно поэтому.

**Проверять состояние железа чтением регистра, а не рассуждением.** Регистр
`0x80` AXP2101 — включение DC-DC каналов, по биту на канал. `0x01` означает,
что жив только DC1. Одна строка кода вместо получаса гипотез.

**`sizeof` по параметру-указателю даёт размер указателя, а не буфера.** В C
массив при передаче в функцию распадается в указатель; `sizeof(resp)` внутри
`f(char *resp)` на ESP32-S3 равен 4, а не длине массива. В уроке 4 из-за этого
буфер ответа модема был обрезан до трёх байт, в него влезало только эхо `AT\r`,
и живой модем выглядел молчащим. Правило: функция, принимающая буфер, обязана
принимать и его размер отдельным аргументом; `sizeof` честен только там, где
массив объявлен, не через параметр. GCC ловит это `-Wsizeof-pointer-memaccess`
/ `-Wsizeof-array-argument`, но на форме `char *resp` (в отличие от
`char resp[]`) предупреждение срабатывает не всегда.

**Flashing with a reset spends the first start unseen.** `idf.py … erase-flash
flash` (and the VS Code "Build, Flash and Monitor" button) ends with esptool
resetting the chip. The new firmware starts at once and runs its first start --
after an erase, the only Setup → Guard with HELLO "binding" -- in about 0.4 s,
then goes to deep sleep. The monitor opens the port only after that: the lines
were printed, but nobody was listening yet. The reset reason of that start is
not `PowerOn` either, and the next start is a deep-sleep wake, so the first
start can only be seen again after another erase. Remedy: flash with
`--after no-reset`, open the monitor with `--no-reset`, then a power cycle
(lesson 5). Bench only: the product never starts under a programmer.

**A new terminal does not know `idf.py`.** Each new PowerShell needs the ESP-IDF
profile first: `. C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1`
(the dot and the space are part of it). The prompt then shows the `(venv)` of
ESP-IDF's Python.

**The ESP-IDF extension builds for its own target.** `idf.py set-target esp32s3`
in a terminal is not the extension's setting: its Build button built for the
default `esp32`, and esptool refused the chip ("This chip is ESP32-S3, not
ESP32"). Lesson builds stay in the terminal (lesson 6).

**GCC 15.2 crashed on `esp_lcd_panel_rgb.c`** (a segmentation fault) in a full
build of a lesson. `idf_build_set_property(MINIMAL_BUILD ON)` in the lesson's top
`CMakeLists.txt` builds only what `main` needs: 563 steps instead of 1079
(lesson 6).

**An erased chip beeps.** After `erase-flash` with nothing flashed, the ROM loader
finds no image and resets about once a second; the USB port drops and comes back
with it, and Windows plays its connect sound each time. It is not the cable:
flash an image (BOOT held + RST if esptool cannot catch the port) (lesson 6).

**Opening the monitor resets the chip** (`rst:0x15 USB_UART_CHIP_RESET`): every
`idf.py monitor` without `--no-reset` adds a start with reason `USB`, RTC memory
and the RTC timer going on. Count it when reading a history of starts (lesson 6).

**RST wipes RTC memory on this board.** RST pulls CHIP_PU — a full power loss for
the chip, reason `POWERON`. Pressing RST before a fault record or a probe in
`RTC_NOINIT_ATTR` has been read destroys it (lesson 6).

**Power Profiler: Export CSV writes only the visible window** — of run A only
10 s survived. Save as `.ppk2` keeps the whole recording. **Stopping the
recording does not switch the output off**, and a new Start probably clears an
unsaved recording: save first (lesson 6).

---

## Открытые вопросы

- **Урок 4 — выход по ответу — РЕШЕНО (12.10.2026).** `modem_send_at` больше не
  досиживает таймаут. Эпизод 32.26 → 8.887 с, заряд 1.22 → 0.497 Кл. Подробности
  и грабля с `sizeof` — в разделе «Урок 4». Остаётся для продукта: построчный
  разбор с отделением незапрошенных событий (сейчас буфер берётся целиком).
- **Три числа для энергобюджета.** Нужны заряд на определение координат, на
  подключение к сети и на одну передачу. **Первое приближение получено:**
  запуск и выключение модема без сети — 1.22 Кл. Остальные требуют SIM-карты.
- **Стоимость пробуждения процессора.** Из чего складываются ~185 мКл на цикл
  без модема: загрузка, инициализация периферии, собственно работа.
  Мерить по частям.
- **Режимы сна модема.** Четыре уровня, от дешёвого к дорогому по времени отклика:
  `AT+CSCLK=1` (сон по DTR, модем остаётся в сети), **PSM** `AT+CPSMS`
  (договор с сетью, радио почти выключено, десятки микроампер), **eDRX**
  (периодическая прослушка, достижим сверху), полное выключение `AT+CPOWD`.
  Выбор определяется двумя вещами: частотой пробуждений и тем, нужно ли
  устройству быть достижимым из сети. PSM и eDRX — функции **сети**, а не
  модема: без SIM-карты и регистрации их не проверить, и Soracom с 1NCE могут
  поддерживать их по-разному.
- **Поканальный разбор.** Мы погасили рельсы скопом, кроме CPUSLDO, который
  измерен отдельно. Вклад остальных по отдельности неизвестен.
- **BLDO1** — зачем в примере LilyGO он включается обратно.
- **DTR и инверсия уровня** — см. раздел про модем, проверить на железе.
- **Пол платы.** 0.38 мА — предел для этой отладочной платы с AXP2101.
  Сколько из них неизбежно в изделии со своей схемой питания — отдельный вопрос,
  от него зависит решение по nRF9151.
- **The PMU does not start again after its low-voltage cut-off** (lesson 6): only
  PWR brought the board back; VBUS not tried. The product has no reachable
  button — FW-40.
- **About 1 mA with the board off** after the cut-off (0.75 mA at 2.5 V, 1.03 mA
  at 3.9 V); the consumer is unknown — FW-40.
- **The product's brownout detector level** — level 7: a sag is a PMU cut-off that
  needs a person; level 2: held in reset at ~10 mA, back by itself — FW-39.
- **Fast dips with the modem running** — can a modem current peak reach the chip's
  detector before the PMU cuts? With the modem working; FW-70 (product board).
- **Starts 7/8 and 10/11 of 16.11** (lesson 6): two `POWERON` lines where one
  start was expected; one start of each pair is not explained.

---

## Правки, которые надо внести в HLD

- Платформа: **ESP-IDF 6.1**, а не 5.x (раздел 3.1).
- Маску причин пробуждения отдаёт сам API одним вызовом; оговорка о сборке её
  из нескольких источников больше не нужна (раздел 19).
- PPK2 не годится для замера энергии сеанса связи: предел 1 А против примерно
  2 А у модема (раздел 21.1).
- Базовый ток сна отладочной платы — **0.38 мА**, а не предполагавшиеся ранее
  единицы миллиампер. Пересчитать бюджет батареи от этой цифры.
- Основная статья расхода — не сон, а пробуждение (~185 мКл за цикл).
  Раздел состояний должен оптимизировать частоту пробуждений в первую очередь.
- Lesson 6: a brownout starts the monotonic clock (the RTC timer) again from zero,
  and `RTC_NOINIT_ATTR` survives it; RST is a power loss — HLD §4.1, §14, §16.3,
  §21.1. The exact edits are listed in the event-loop spec 6.8 §18 (K-23 … K-26).

---

## Источники

- [LilyGo-T-SIM7080G](https://github.com/Xinyuan-LilyGO/LilyGo-T-SIM7080G) —
  репозиторий платы: схема `schematic/T-SIM7080G_Schematic.pdf`, примеры
  `MinimalDeepSleepExample`, `MinimalModemSleepMode`, даташиты SIM7080G.
- [LilyGo-Modem-Series](https://github.com/Xinyuan-LilyGO/LilyGo-Modem-Series) —
  распиновка, блок `LILYGO_SIM7080G_S3` в `examples/*/utilities.h`.
- [XPowersLib](https://github.com/lewisxhe/XPowersLib) — библиотека AXP2101.
- [Обсуждение потребления на форуме LilyGO](https://community.lilygo.cc/post/648).
