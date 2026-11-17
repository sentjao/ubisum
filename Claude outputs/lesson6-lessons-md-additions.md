# lessons.md — what was added for lesson 6 (17.11.2026)
_Five places; the rest of the file is unchanged (+180 lines)._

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

## Added at the end of «Грабли»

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

## Added at the end of «Открытые вопросы»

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

## Added at the end of «Правки, которые надо внести в HLD»

- Lesson 6: a brownout starts the monotonic clock (the RTC timer) again from zero,
  and `RTC_NOINIT_ATTR` survives it; RST is a power loss — HLD §4.1, §14, §16.3,
  §21.1. The exact edits are listed in the event-loop spec 6.8 §18 (K-23 … K-26).

---

## Added after step 10 of «Замер на PPK2»

Since lesson 6: press **Start** before **Enable power output**, so that the trace
catches the start. When the output comes on, the board starts by itself; **PWR**
is needed only after the PMU's low-voltage cut-off. Save as **`.ppk2`**: Export
CSV writes only the visible window.
