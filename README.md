# ArdTimer

A countdown timer on an **Arduino Pro Mini (ATmega328P, 5 V / 16 MHz)** with a 128×64
SSD1306 OLED. One button drives it, three jumpers select the preset, and a relay closes
for 3 seconds at 0:00 to sound a USB‑C rechargeable horn/buzzer.

* Firmware: [ArdTimer.ino](ArdTimer.ino)
* Circuit, power path and wiring: [CIRCUIT.md](CIRCUIT.md)
* Circuit diagram (vector): [circuit-diagram.svg](circuit-diagram.svg)
* Buzzer reference photo: [images/Buzzer.JPEG](images/Buzzer.JPEG)

---

## 1. What it does

| Event | Behaviour |
|---|---|
| Power on | Version splash (`ArdTimer` / `1.0`) for 2 s |
| Idle | `Timer: nn min` in a small font, `0:00` in the biggest font, held steady (no blink) |
| **Press at 0:00** | Latches the jumper preset and counts down `MM:SS` |
| **Short tap while counting** | Adds one minute to the running timer (`4:00` → `5:00`); past the jumper preset it wraps back to the preset and counts down again |
| **Hold ≥ 0.7 s while counting** | Resets to a steady `0:00`; the relay is **never** fired |
| Count reaches 0:00 | Shows `Done` + `0:00`, relay closes for 3 s (buzzer sounds), then back to idle |
| Press during the 3 s alarm | Ends the buzz immediately and returns to idle |
| Jumper changed while idle | The `Timer: nn min` line follows the header live, no power cycle |

Presets (the value is re-read continuously while idle, latched when the button is pressed):

| D7 | D6 | D5 | Timer |
|----|----|----|-------|
| 0 | 0 | 0 | 3 min |
| 0 | 0 | 1 | 5 min |
| 0 | 1 | 0 | 7 min |
| 0 | 1 | 1 | 10 min |
| 1 | 0 | 0 | 15 min |
| 1 | 0 | 1 | 20 min |
| 1 | 1 | 0 | 25 min |
| 1 | 1 | 1 | 30 min |

`0` = jumper removed, `1` = jumper fitted from the pin to GND. Each column has its own
10 kΩ pull-up to +5 V (R1–R3 in the [schematic](circuit-diagram.svg)), so an open jumper
reads a solid high instead of floating; the AVR internal pull-up stays enabled in parallel
as a fallback.

---

## 2. User operation

**Start a countdown**

1. Check the top line of the display — `Timer: 15 min` tells you what the header is set to.
2. Press the button (D2) briefly. The big digits change from `0:00` to `15:00` and step down
   once per second (`14:59`, `14:58`, …). The top line keeps showing the preset.
3. Nothing else is needed — at `0:00` the relay closes for 3 s and the buzzer sounds.

**Add a minute while counting**

Tap the button while the countdown runs: a short press adds one minute to what is left
(`4:00` → `5:00`). The countdown can never exceed the jumper preset — if the extra minute
would overrun it, the timer wraps back to the preset time and keeps counting down from
there (`4:59` with a 5 min preset → `5:00`, restarting the 5 minutes). The top line always
shows the preset, which is the ceiling.

**Abort a countdown**

Hold the button down for about 0.7 s. The timer stops, `0:00` comes back steady and the relay
stays released. The reset happens as soon as the hold reaches the threshold, so a long press
never also adds a minute. Pressing during the 3 s buzz silences it immediately instead
(short or long).

**Other things worth knowing**

* One button, three jobs: at `0:00` it starts, a tap while counting adds a minute, a hold
  while counting resets. There is no separate reset input, so `D3` is unused.
* The press that starts a run is ignored as a hold — keep your finger on the button after
  starting and nothing extra happens until you release and press again.
* While counting, the preset is locked; moving a jumper has no effect until the next run.
* Presses during the 2 s splash are ignored — the timer is only listening once it is idle.
* A press during the alarm ends the buzz; it does not start a new run.
* The seconds are rounded up, so a 3 minute run visibly starts at `3:00` (not `2:59`).
* The display shows minutes as two digits, so the largest value is `30:00`.

---

## 3. Display layout

```
        ┌────────────────────────────┐        ┌────────────────────────────┐
        │  Timer: 15 min             │        │        Timer: 15 min       │
        │                            │        │                            │
        │   ██  ██  ██  ██  ██       │        │   ██  ██  ██  ██  ██       │
        │   15:00   (42 px high)     │        │   14:59   (updates 1/s)    │
        │                            │        │                            │
        └────────────────────────────┘        └────────────────────────────┘
                  idle, steady 0:00                 running

  Power-on:  "ArdTimer" (small)  +  "1.0" (big)   for 2 s
  Alarm   :  "Done"     (small)  +  "0:00" (big)  while the relay is closed
```

Fonts are U8g2 bitmap fonts:

| Element | Font | Size on screen |
|---|---|---|
| `MM:SS` | `u8g2_font_logisoso42_tn` | 123 × 42 px — the largest that fits 128 px wide with the label above |
| Label / splash / `Done` | `u8g2_font_6x10_tf` | 6 × 10 px |

All ten digits advance exactly 27 px in `logisoso42`, so the string width is constant
(4 × 27 + 15 = 123 px) and the numbers never jitter horizontally as they count.
Layout constants in the sketch: `LABEL_BASELINE = 10`, `TIME_BASELINE = 62`.

---

## 4. Design

### Schematic

![ArdTimer circuit diagram](circuit-diagram.svg)

The full vector drawing is [circuit-diagram.svg](circuit-diagram.svg); wiring tables, power
notes and the assembly checklist are in [CIRCUIT.md](CIRCUIT.md).

### State machine

```mermaid
stateDiagram-v2
    [*] --> BOOT
    BOOT --> IDLE: 2 s elapsed
    IDLE --> RUNNING: button pressed
    RUNNING --> RUNNING: tap (remaining +1 min)
    RUNNING --> IDLE: hold >= 0.7 s
    RUNNING --> ALARM: count reaches 0:00
    ALARM --> IDLE: 3 s elapsed or button pressed
```

* `BOOT` – splash only; the button is polled but its edge is consumed and ignored.
* `IDLE` – `0:00` is drawn steadily (no blink) and the jumper header is read every loop.
* `RUNNING` – deadline based: `endAt = millis() + minutes × 60000`, so the countdown
  cannot drift even if a frame takes long. `remainingSeconds()` rounds up and treats a
  passed deadline as 0. A **release** before `LONG_PRESS_MS` calls `addMinute()`, which
  adds 60 s but never past the preset: if `remaining + 60 s > preset`, the countdown is
  reset to the full preset instead (wrap-around). A **hold** past `LONG_PRESS_MS` jumps to
  `IDLE` — `relayWrite()` is never reached there, so aborting can never fire the buzzer.
  `holdDone` makes sure one press produces exactly one of the two actions.
* `ALARM` – relay closed, `stateSince` timestamps the 3 s window.

### Nothing blocks

`loop()` never calls `delay()`. The button is debounced with a 25 ms
"stable for" window and reported as a press / release edge, so the short/long decision is
made from `millis()` timestamps rather than by blocking. `millis()` subtraction is used
everywhere, so the 49‑day rollover is a non-issue.

A **firmware heartbeat on the on-board LED (D13)** runs from `loop()` in every state — it
reports that the program is alive, so it looks the same while the timer waits at `0:00`,
counts down or sounds the alarm; it is deliberately **not** a state indicator.
`heartbeatLed()` compares `millis() / LED_HEARTBEAT_MS` against the last phase, so the pin is
written at most twice per second and the period can't drift. It has its own constant rather
than sharing `BLINK_MS`, so changing the alarm blink rate leaves the heartbeat at 1 Hz.
No wiring is needed — the Pro Mini already has that LED on the board (it is tied to VCC,
hence `LED_ON = LOW`; swap `LED_ON`/`LED_OFF` for an Uno/Nano-style active-high LED).

### Drawing

The display is driven in **page mode** (`U8G2_SSD1306_128X64_NONAME_1_HW_I2C`, 128 B of
RAM instead of a 1 KB framebuffer) and only repainted when something visible changes.
`loop()` builds a frame key from `state`, jumper index, displayed seconds and blink phase;
an identical key skips the I²C transfer entirely. In practice the screen is rewritten once
per second while running, plus twice per second while the alarm `0:00` blinks.

### Resource budget (ATmega328P: 32 KB flash / 2 KB RAM)

| Build | Flash | RAM |
|---|---|---|
| Release (`DEBUG_SERIAL 0`, `SIMULATION 0`) | 13 596 B (44 %) | 738 B (36 %) |
| Debug (`DEBUG_SERIAL 1`) | 16 160 B (52 %) | 924 B (45 %) |
| Debug + simulation (`DEBUG_SERIAL 1`, `SIMULATION 1`) | 16 430 B (53 %) | 908 B (44 %) |

Fonts cost 724 B (`logisoso42_tn`) + 2 000 B (`6x10_tf`). A `free RAM` probe is printed on
the serial port in debug builds to keep an eye on stack headroom.

### Pin map

| Pin | Function |
|---|---|
| D2 | Start / Reset button → GND |
| D4 | Relay module IN (HIGH = contact closed) |
| D5 / D6 / D7 | Preset jumpers → GND (D7 = MSB), 10 kΩ pull-ups to +5 V |
| D13 | On-board LED — 1 Hz heartbeat in all states (no wiring) |
| A4 / A5 | OLED SDA / SCL |
| VCC / GND | 5 V rail from the CKCS BS01 boost / common ground |

Details, including the 18650 + TP4056 + boost power chain and the relay‑to‑buzzer wiring,
are in [CIRCUIT.md](CIRCUIT.md).

---

## 5. Build and flash

**Libraries** (Library Manager or CLI)

```powershell
arduino-cli lib install "U8g2"
```

**Compile / upload** (FTDI header on the Pro Mini, adjust the port if needed)

```powershell
arduino-cli compile --fqbn arduino:avr:pro:cpu=16MHzatmega328 .
arduino-cli upload  --fqbn arduino:avr:pro:cpu=16MHzatmega328 -p COM8 .
```

For a 3.3 V / 8 MHz board use `arduino:avr:pro:cpu=8MHzatmega328`.

**Serial debug** – set the switch at the top of [ArdTimer.ino](ArdTimer.ino) to `1`, rebuild
and open the monitor at 115200 baud:

```cpp
#define DEBUG_SERIAL 1        // 1 = build with serial debug, 0 = release build
#define DEBUG_BAUD 115200
```

Traces cover the startup banner, jumper changes, button edges, state transitions,
each counted second and relay switching. With `0` all of it (including the flash strings)
is compiled out. Example:

```
ArdTimer 1.0 | free RAM 1123 B
Button D2, Relay D4
On-board LED D13: 1 Hz heartbeat (all states, not a state cue)
[0] jumpers 001 = 5 min
[2002] BOOT -> IDLE  free RAM 1240 B
[5310] D2 pressed
[5336] IDLE -> RUNNING  preset=5 min, ends at 305336  free RAM 1215 B
[5336] 5:00
[6337] 4:59
[7102] D2 pressed
[7224] D2 released
[7224] short press - +1 min, 5 min left
[8110] D2 pressed
[8850] long press - reset to 0:00
[8850] RUNNING -> IDLE  free RAM 1240 B
```

**Simulation build** – for a hands-off bench run, put both switches on:

```cpp
#define DEBUG_SERIAL 1
#define SIMULATION 1              // 5 min preset, auto-start after 60 s idle
```

With `SIMULATION` on, the jumper header is ignored and the preset is fixed at
`SIM_PRESET_MINUTES` (5). Once the timer is idle and nobody presses the button for
`SIM_AUTO_START_MS` (60 s), a Start press is simulated. From there nothing is faked: the
display counts down, the relay closes for 3 s at 0:00, and the build re-arms itself when it
returns to idle — so it keeps cycling for as long as you leave it running.

```
ArdTimer 1.0 | free RAM 1147 B
Button D2, Relay D4
On-board LED D13: 1 Hz heartbeat (all states, not a state cue)
[SIM] simulation build: preset fixed at 5 min, auto-start after 60 s idle
[0] jumpers 000 (ignored in simulation)
[2001] BOOT -> IDLE  free RAM 1250 B
[SIM] auto-start armed: 60 s without a press
[62007] [SIM] no press for 60 s - simulating Start
[62007] IDLE -> RUNNING  preset=5 min, ends at 362007  free RAM 1215 B
[62007] 5:00
[63008] 4:59
...
[362008] RUNNING -> ALARM  free RAM 1215 B
[362008] relay ON  (buzzer sounds)
[365009] relay OFF
[365009] ALARM -> IDLE  free RAM 1240 B
[SIM] auto-start armed: 60 s without a press
```

A real press always wins — pressing the button during the idle minute starts the countdown
immediately (and the simulated press is skipped), and pressing while it counts still aborts.
If `SIMULATION` is on and `DEBUG_SERIAL` is off the compiler emits a warning, because the
run would be silent.

---

## 6. Tuning

| Constant | Effect | Default |
|---|---|---|
| `PRESET_MINUTES[8]` | Preset table for the 8 jumper combinations | 3…30 min |
| `PIN_CFG[3]` | Jumper pins, table column 1 → 3 | `{7, 6, 5}` |
| `RELAY_ON` / `RELAY_OFF` | Relay trigger levels (flip for active‑LOW modules) | `HIGH` / `LOW` |
| `RELAY_MS` | Buzzer on-time at 0:00 | 3000 ms |
| `BOOT_MS` | Splash duration | 2000 ms |
| `BLINK_MS` | Half-period of the alarm `0:00` blink | 500 ms |
| `LED_HEARTBEAT_MS` | Half-period of the D13 firmware heartbeat (all states) | 500 ms |
| `DEBOUNCE_MS` | Button debounce window | 25 ms |
| `LONG_PRESS_MS` | Hold time that turns a press into a reset | 700 ms |
| `SIMULATION` | 1 = ignore jumpers, fixed preset, auto-start when idle | `1` in this build |
| `SIM_PRESET_MINUTES` | Preset used while simulating | `5` min |
| `SIM_AUTO_START_MS` | Idle time before the simulated Start press | `60000` ms |
| `VERSION` | String shown on the splash | `"1.0"` |

---

## 7. Troubleshooting

| Symptom | Likely cause |
|---|---|
| Blank display, relay silent | OLED not at `0x3C`, SDA/SCL swapped, 5 V rail missing |
| `Timer: nn min` does not follow the jumpers | Jumper not to GND, missing/broken 10 kΩ pull-up (pin floats at 1–3 V instead of ~5 V), or the header order is mirrored (adjust `PIN_CFG`) |
| Numbers jitter or clip at the edges | A different U8g2 font was substituted; re-measure the width |
| Relay clicks at power‑up | Module is active LOW – swap `RELAY_ON` / `RELAY_OFF` |
| OLED resets or flickers when the relay closes | 5 V rail sagging: check C1/C2, that the CKCS BS01 can deliver the ~100 mA relay peak, and the battery charge |
| Buzzer never sounds | Relay wired to `NC` instead of `NO`, or the horn's control pair identified incorrectly ([CIRCUIT.md §6](CIRCUIT.md)) |
