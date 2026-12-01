# ArdTimer – Circuit Documentation

Countdown timer built on an Arduino Pro Mini (ATmega328P, 5 V / 16 MHz) with a 128×64
SSD1306 OLED, one push button, three preset jumpers, and a relay that sounds a USB‑C
rechargeable electronic horn (the "buzzer") for 3 seconds at 0:00.

Firmware: [ArdTimer.ino](ArdTimer.ino)
Buzzer reference photo: [images/Buzzer.JPEG](images/Buzzer.JPEG)

---

## 1. Block diagram

![ArdTimer circuit diagram](circuit-diagram.svg)

*Full vector schematic: [circuit-diagram.svg](circuit-diagram.svg) — nets are colour coded and the
legend is inside the drawing. The tables in §3–§6 hold the same information as text.*

```mermaid
graph LR
    USB["USB-C charger / USB-C inlet<br/>(VBUS +5 V, GND)"]
    TP["TP4056 USB-C charger module<br/>(Li-ion, OUT+/OUT-)"]
    BAT["18650 Li-ion cell<br/>3.0–4.2 V"]
    BOOST["Mini Boost step-up<br/>CKCS BS01, preset 5 V"]
    PRO["Arduino Pro Mini 5 V / 16 MHz"]
    OLED["SSD1306 OLED 128×64<br/>I2C 0x3C"]
    BTN["Start / Reset button<br/>tap = start or +1 min<br/>hold = reset"]
    CFG["3 preset jumpers<br/>to GND"]
    RELAY["5 V relay module<br/>(active HIGH, IN = D4)"]
    HORN["USB-C horn / buzzer<br/>(wired-control leads)"]

    USB --> TP --> BAT
    BAT --> BOOST --> PRO
    USB -. "charges" .-> HORN
    PRO --> OLED
    BTN --> PRO
    CFG --> PRO
    PRO --> RELAY
    RELAY -. "dry contact closes<br/>for 3 s at 0:00" .-> HORN
```

The USB-C charger feeds two things at the same time:

1. the **TP4056**, which charges the **18650** cell, and
2. the **buzzer's own USB-C charging inlet**.

The relay behaves like the wired push-button of the horn: it only shorts the horn's
`D+` and `GND` control leads, so the horn sounds while the relay contact is closed
(3 s at 0:00). The relay contact is **dry** – the horn side is not connected to the
ArdTimer supply.

---

## 2. Bill of materials

| Ref | Part | Notes |
|-----|------|-------|
| U1 | Arduino Pro Mini, ATmega328P **5 V / 16 MHz** | FTDI header for programming |
| DS1 | SSD1306 OLED 128×64, I2C | Address `0x3C`, 4 pins (VCC, GND, SDA, SCL) |
| K1 | 5 V relay module, 1 channel, **active HIGH** | Opto-isolated module; `IN` = HIGH → contact closed |
| U2 | TP4056 USB-C charging module | Prefer the version with DW01 + FS8205 protection (OUT+/OUT−) |
| U3 | Mini Boost step-up module **CKCS BS01** | Preset **5 V** output – required because a 5 V/16 MHz Pro Mini cannot run from 4.2 V |
| BT1 | 18650 Li-ion cell | Protected cell recommended; observe polarity |
| SW1 | Push button – **Start / +1 min / Reset** | Momentary; tap starts or adds a minute, hold ≥ 0.7 s resets |
| JP1–JP3 | 3 × 2-pin jumper headers | Preset select (see §5) |
| R1–R3 | 3 × 10 kΩ, ¼ W | Pull-ups from `D7`/`D6`/`D5` to +5 V (0.5 mA per closed jumper) |
| C1, C2 | 100 µF / 10 V (C1), 100 nF (C2) | Buffer across the 5 V rail near Pro Mini + relay |
| — | USB-C inlet + breakout board | VBUS / GND / CC1 / CC2 broken out |
| — | USB-C rechargeable horn (buzzer) | 5 wire-set modes, wired control button ("Button 1") |

> **Why the boost converter:** an 18650 delivers 3.0–4.2 V. The 16 MHz ATmega328P is only
> specified down to 4.5 V for 16 MHz operation, and feeding 4.2 V into `RAW` leaves the
> onboard regulator far below 5 V. Use the CKCS BS01 boost module (5 V preset); the
> alternative is a 3.3 V / 8 MHz Pro Mini wired straight to `OUT+`.

---

## 3. Power wiring

| From | To | Notes |
|------|----|-------|
| USB-C inlet **VBUS** | TP4056 **IN+** | Also feeds the buzzer's USB-C inlet (same VBUS/GND) |
| USB-C inlet **GND** | TP4056 **IN−** | Same GND as buzzer inlet |
| USB-C inlet **VBUS / GND** | Buzzer USB-C **VBUS / GND** | Charging path for the horn's internal cell |
| TP4056 **B+** | 18650 **+** | Check module silkscreen; reversed polarity destroys the TP4056 |
| TP4056 **B−** | 18650 **−** | |
| TP4056 **OUT+** | Boost converter **VIN+** | |
| TP4056 **OUT−** | Boost converter **VIN−** | This node is the system ground |
| Boost **VOUT+** (5 V) | Pro Mini **VCC** | Do **not** connect anything to `RAW` |
| Boost **VOUT−** | Pro Mini **GND** | |
| Boost **VOUT+** | Relay module **VCC** | Coil supply |
| Boost **VOUT−** | Relay module **GND** | |
| Boost **VOUT+ / VOUT−** | C1 (100 µF) ∥ C2 (100 nF) | Close to the Pro Mini / relay |

All grounds in the ArdTimer side (TP4056 OUT−, boost VIN−/VOUT−, Pro Mini GND,
relay module GND, OLED GND, buttons, jumpers) are **one common node**.

On the TP4056 module `IN−` and `OUT−` are the same copper, so the charger ground and the
system ground are one node as well — which means the horn's USB-C inlet ground sits on the
same plane. The relay contact still only shorts the horn's own control pair (see §6).

The USB-C inlet must have 5.1 kΩ pull-downs on **CC1** and **CC2** (most breakout boards
include them) so a USB-C charger supplies 5 V. Do not tie the USB-C `D+`/`D−` to the
ArdTimer – they belong to the horn control line described in §6.

---

## 4. Arduino Pro Mini pin map

| Pro Mini pin | Direction | Connects to | Firmware constant |
|--------------|-----------|-------------|-------------------|
| `VCC` | power in | Boost 5 V | — |
| `GND` | power | System ground | — |
| `A4` (SDA) | I/O | OLED `SDA` | — |
| `A5` (SCL) | I/O | OLED `SCL` | — |
| `D2` | input, pull-up | **Start / +1 min / Reset** button → GND | `PIN_BUTTON` |
| `D4` | output | Relay module `IN` (HIGH = 3 s buzz) | `PIN_RELAY` |
| `D7` | input, 10 kΩ pull-up | Preset column 1 → GND (R1) | `PIN_CFG[0]` (MSB) |
| `D6` | input, 10 kΩ pull-up | Preset column 2 → GND (R2) | `PIN_CFG[1]` |
| `D5` | input, 10 kΩ pull-up | Preset column 3 → GND (R3) | `PIN_CFG[2]` (LSB) |
| `D13` | output | on-board LED, off at `0:00`, 1 Hz blink while counting | `PIN_LED` |

OLED `VCC` goes to the 5 V rail, OLED `GND` to system ground.
The single button relies on the internal pull-up only (short, local wiring). The three preset
inputs **also carry an external 10 kΩ pull-up** to +5 V (R1–R3): the AVR's internal pull-up
is only tens of kΩ and behaves poorly on a header plus a flying lead, so the external part
holds the open-jumper level solidly at ~5 V. The firmware still enables the internal
pull-up as a fallback (the two are simply in parallel, ≈6.6 kΩ), and reads a jumper/button
as `1` when it is closed to GND.

| Jumper | Pin | Pull-up | Open | Fitted |
|---|---|---|---|---|
| JP1 (bit 2) | D7 | R1 10 kΩ → +5 V | ~5 V → `0` | 0 V (0.5 mA) → `1` |
| JP2 (bit 1) | D6 | R2 10 kΩ → +5 V | ~5 V → `0` | 0 V (0.5 mA) → `1` |
| JP3 (bit 0) | D5 | R3 10 kΩ → +5 V | ~5 V → `0` | 0 V (0.5 mA) → `1` |

---

## 5. Preset jumpers (JP1–JP3)

A closed jumper (pin to GND) reads `1`, an open jumper reads `0`. Each column sits on a
10 kΩ pull-up to +5 V (R1–R3, see §4), so an open jumper is a hard logic high instead of a
floating input.

| D7 | D6 | D5 | Preset |
|----|----|----|--------|
| 0 | 0 | 0 | 3 min |
| 0 | 0 | 1 | 5 min |
| 0 | 1 | 0 | 7 min |
| 0 | 1 | 1 | 10 min |
| 1 | 0 | 0 | 15 min |
| 1 | 0 | 1 | 20 min |
| 1 | 1 | 0 | 25 min |
| 1 | 1 | 1 | 30 min |

The jumpers are re-read continuously while idle, so the `Timer: nn min` line on the OLED
follows the header without a power cycle. The value is latched when the button is pressed.
If you want the table to run the other way round, swap the `PIN_CFG[]` order in
[ArdTimer.ino](ArdTimer.ino) or mirror the header wiring (`D5` = column 1).

---

## 6. Buzzer + relay wiring

The horn has an internal rechargeable cell and a **wired control** lead ("Button 1" in
[images/Buzzer.JPEG](images/Buzzer.JPEG)). Pressing that button shorts two conductors;
the same two conductors are brought out to the relay so the ArdTimer can sound the horn
electrically. In this harness they are the `D+` and `GND` pins of the horn's USB-C
connector/harness.

| Relay module terminal | Connects to | Notes |
|-----------------------|-------------|-------|
| `COM` | Horn `D+` lead | Dry contact, no polarity requirement |
| `NO` | Horn `GND` lead | Contact closes for 3 s at 0:00 |
| `NC` | – | Not used |
| `VCC` | 5 V rail | |
| `GND` | System ground | |
| `IN` | Pro Mini `D4` | HIGH = relay energised (module is active HIGH) |

**Wiring rules**

* Use `COM` + `NO` so the horn is off when the ArdTimer is unpowered or in reset.
* Keep the horn side floating: do not connect horn `D+`/`GND` to ArdTimer ground or to
  the 5 V rail. Only the relay contact bridges them.
* Verify the identification of the two control conductors with a continuity test on the
  wired button before soldering: a USB-C receptacle also carries VBUS, D−, CC1/CC2, and
  shorting the wrong pair can destroy the horn. If the horn's control line turns out to
  be a pull-up sense input, the "switch to GND" behaviour described above still applies.
* The horn sounds only while the contact is closed. `RELAY_MS = 3000` in the sketch sets
  the buzz length; some horns mute themselves while charging – check that behaviour with
  a charger attached if you rely on the alarm during charging.
* If the relay module is **active LOW** instead of active HIGH, invert the two constants
  `RELAY_ON` / `RELAY_OFF` in [ArdTimer.ino](ArdTimer.ino).

---

## 7. Assembly order

1. Solder the headers for `VCC`, `GND`, `A4`, `A5`, `D2`–`D7` on the Pro Mini.
2. Wire the OLED to `VCC` / `GND` / `A4` / `A5`.
3. Wire the button between `D2` and ground, and the three jumper headers between
   `D7`/`D6`/`D5` and ground.
4. Fit the pull-ups R1–R3 (10 kΩ) from `D7`, `D6`, `D5` to the 5 V rail — one per column,
   close to the Pro Mini so the lead to the header stays the long part.
5. Wire the relay module: `VCC`, `GND`, `IN` → `D4`.
6. Build the power chain: USB-C inlet → TP4056 → 18650 → CKCS BS01 boost (5 V preset) → Pro Mini `VCC`.
7. Add C1 (100 µF) and C2 (100 nF) across the 5 V rail, close to the Pro Mini and relay.
8. Wire the horn: charger VBUS/GND in parallel to TP4056 `IN+/IN−` and the horn's USB-C
   inlet; relay `COM`/`NO` across the horn's control leads.
9. Program the Pro Mini over the FTDI header (`arduino:avr:pro:cpu=16MHzatmega328`),
   disconnect the FTDI adapter, then power up from the battery.

---

## 8. Bring-up checklist

1. **Before inserting the cell:** power the boost from a bench supply or the cell and measure its
   output – the CKCS BS01 module is preset, it must read 4.9–5.1 V.
2. Power up: the OLED shows `ArdTimer`, `1.0` and `Rel: 2026-Nov-30` for 2 s, then a steady
   `0:00` whose top line alternates between `Timer: nn min` and `Black button to START`.
   The relay must stay released (no click) and the on-board LED D13 must stay dark.
3. Change a jumper – the `Timer: nn min` line must follow immediately. With the jumper
   removed, `D5`/`D6`/`D7` must sit at ~5 V (10 kΩ to +5 V); with it fitted, at 0 V.
   A pin that hangs around 1–3 V means a missing or wrong pull-up.
4. Press the button: the big `MM:SS` counts down once per second; the label keeps the preset
   and the on-board LED D13 blinks at 1 Hz.
5. Tap it while counting: the timer gains a minute, and a tap that would pass the preset
   wraps back to the preset instead. Hold it ≥ 0.7 s: back to a steady `0:00`, relay never
   clicks.
6. Let a short preset run out (or temporarily lower the preset): the relay clicks in,
   `Done` + `0:00` is shown, and the relay releases after 3 s. A press during the buzz
   silences it straight away.
7. Connect the USB-C charger: the TP4056 charge LED lights, the horn's charge indicator
   lights, and the ArdTimer keeps running.
8. If the relay chatters or the OLED resets when the relay clicks, the 5 V rail is sagging –
   check C1, that the CKCS BS01 can deliver the ~100 mA relay peak, and the battery state
   of charge.

---

## 9. Firmware ↔ hardware constants

| Constant in [ArdTimer.ino](ArdTimer.ino) | Meaning | Default |
|---|---|---|
| `PRESET_MINUTES[8]` | Preset table | 3, 5, 7, 10, 15, 20, 25, 30 min |
| `BOOT_MS` | Version splash time | 2000 ms |
| `RELAY_MS` | Horn on-time at 0:00 | 3000 ms |
| `BLINK_MS` | Half-period of the alarm 0:00 blink | 500 ms |
| `LONG_PRESS_MS` | Hold time that turns a press into a reset | 700 ms |
| `IDLE_LABEL_MS` | Idle top line: preset visible time | 7000 ms |
| `IDLE_HINT_MS` | Idle top line: "START" hint visible time | 3000 ms |
| `VERSION` / `RELEASE` | Splash strings | `"1.0"` / `"Rel: 2026-Nov-30"` |
| `DIGIT_ADV` / `COLON_ADV` | Fixed cell widths of the display font (must match the font) | 27 / 15 px |
| `LED_BLINK_MS` | Half-period of the D13 countdown blink (`RUNNING` only) | 500 ms |
| `LED_ACTIVE_HIGH` | D13 polarity: `true` = lights on HIGH, `false` = lights on LOW | `true` |
| `RELAY_ON` / `RELAY_OFF` | Relay trigger levels | `HIGH` / `LOW` |
| `PIN_CFG[3]` | Jumper pins, column 1 → 3 | `{7, 6, 5}` |
| `DEBUG_SERIAL` | Serial debug build switch | `0` (compiled out) |
| `DEBUG_BAUD` | Debug baud rate on the FTDI header | `115200` |
| `SIMULATION` | 1 = ignore jumpers, fixed preset, auto-start after idle | `0` |
| `SIM_PRESET_MINUTES` | Preset used while simulating | `5` min |
| `SIM_AUTO_START_MS` | Idle time before the simulated Start press | `60000` ms |

### Simulation build

`SIMULATION 1` turns the board into a self-running demo for bench testing: the jumper
header is ignored (`presetMinutesFor()` returns `SIM_PRESET_MINUTES`), and if no press
arrives within `SIM_AUTO_START_MS` of entering idle, `simAutoStart()` returns true and the
normal Start path runs. The relay, the 3 s alarm and the re-arming are untouched — only the
two inputs are faked. Keep `DEBUG_SERIAL 1` while simulating to see:

```
[SIM] simulation build: preset fixed at 5 min, auto-start after 60 s idle
[0] jumpers 000 (ignored in simulation)
[SIM] auto-start armed: 60 s without a press
[62007] [SIM] no press for 60 s - simulating Start
[62007] IDLE -> RUNNING  preset=5 min, ends at 362007
```

### Serial debug

`DEBUG_SERIAL` is a compile-time switch at the top of [ArdTimer.ino](ArdTimer.ino). With
`#define DEBUG_SERIAL 0` every trace statement and its flash strings are removed by the
preprocessor, so the release build stays at ~13.8 kB flash / 776 B RAM. Setting it to `1`
adds ~2.3 kB of flash and 128 B of serial buffers and traces:

```
ArdTimer 1.0 | free RAM 1123 B
Button D2, Relay D4
On-board LED D13: off at 0:00, 1 Hz blink while counting
[0] jumpers 000 = 3 min
[2002] BOOT -> IDLE  free RAM 1240 B
[5310] D2 pressed
[5336] D2 released
[5336] IDLE -> RUNNING  preset=3 min, ends at 185336  free RAM 1215 B
[5336] 3:00
[6337] 2:59
...
[185337] RUNNING -> ALARM  free RAM 1215 B
[185337] relay ON  (buzzer sounds)
[188338] relay OFF
[188338] ALARM -> IDLE  free RAM 1240 B
```

Open the serial monitor at 115200 baud (FTDI header: `TX`, `RX`, `GND`) to read it.
`free RAM` is the stack headroom left at the moment of the call – keep it above ~200 B.
