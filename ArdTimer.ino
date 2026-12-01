/*
  ArdTimer - countdown timer
  Target: Arduino Pro / Pro Mini (ATmega328P, 5 V, 16 MHz)

  Hardware
    SSD1306 128x64 OLED (I2C, addr 0x3C)  SDA = A4, SCL = A5
    Start/Reset button D2 -> GND (internal pull-up, press = LOW)
    Relay module IN D4  (active HIGH: HIGH = relay closed for 3 s at 0:00)
    Preset jumpers  D7  D6  D5 -> GND, one 10 kOhm pull-up each to +5 V
                    (closed jumper = 1; the 10k keeps the open state solid,
                     the AVR pull-up stays enabled as a fallback)
    On-board LED    D13: off while idle at 0:00, blinks at 1 Hz while counting

  Preset table (D7 D6 D5, 1 = jumper fitted)
    0 0 0 = 3 min     1 0 0 = 15 min
    0 0 1 = 5 min     1 0 1 = 20 min
    0 1 0 = 7 min     1 1 0 = 25 min
    0 1 1 = 10 min    1 1 1 = 30 min

  Behaviour (one button, no separate reset)
    Power up   : splash "ArdTimer" / "1.0" / "Rel: 2026-Nov-30" for 2 s
    Idle       : steady 0:00; the top line shows "Timer: nn min" for 7 s and then
                 "Black button to START" for 3 s, repeating
    Press      : at 0:00 the preset is latched and the countdown starts
    Short press while counting : one more minute, capped at the preset - tapping
                 when it would overrun wraps back to the preset and counts from there
    Long press (>= LONG_PRESS_MS) while counting : reset back to 0:00 (no relay)
    0:00       : relay closes for 3 s, then back to idle (a press ends the buzz)

  Serial debug
    Set DEBUG_SERIAL to 1 and rebuild to trace buttons, jumpers, state changes,
    countdown and relay switching at 115200 baud. Set it to 0 for release builds:
    all debug code (and its flash strings) is then compiled out.

  Simulation (bench runs without touching the board)
    SIMULATION 1 ignores the jumper header (preset fixed at SIM_PRESET_MINUTES) and
    presses Start by itself once SIM_AUTO_START_MS of idle has passed. Everything
    after that is the normal path, so the relay still fires for 3 s at 0:00 and the
    cycle re-arms itself when it returns to idle.
*/

#include <U8g2lib.h>

#define DEBUG_SERIAL 0        // 1 = build with serial debug, 0 = release build
#define DEBUG_BAUD 115200

// Bench simulation: run the whole cycle without touching the hardware.
//   - jumper settings are ignored, the preset is forced to SIM_PRESET_MINUTES
//   - if the button is not pressed within SIM_AUTO_START_MS of going idle,
//     a Start press is simulated
//   - at 0:00 everything stays normal (relay closed for 3 s, back to idle)
// Combine with DEBUG_SERIAL 1 to watch the trace on the serial monitor.
#define SIMULATION 0
#if SIMULATION
#define SIM_PRESET_MINUTES 5
#define SIM_AUTO_START_MS 60000UL
#endif

#if SIMULATION && !DEBUG_SERIAL
#warning "SIMULATION=1 without DEBUG_SERIAL: the simulation runs without a trace"
#endif

// Page buffered driver: 128 bytes of RAM instead of a 1 KB framebuffer.
U8G2_SSD1306_128X64_NONAME_1_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);

const char VERSION[] = "1.0";
const char RELEASE[] = "Rel: 2026-Nov-30";

static const uint8_t PIN_BUTTON = 2;   // start at 0:00, abort while running
static const uint8_t PIN_RELAY = 4;
static const uint8_t PIN_LED = 13;     // on-board LED, no wiring needed
// On-board LED polarity: this board lights the LED while D13 is HIGH (the LED sits
// between the pin and GND). Boards that tie the LED to VCC instead - some Pro Mini
// clones do - light it on LOW: set LED_ACTIVE_HIGH to false for those.
static const bool LED_ACTIVE_HIGH = true;
static const uint8_t LED_ON = LED_ACTIVE_HIGH ? HIGH : LOW;
static const uint8_t LED_OFF = LED_ACTIVE_HIGH ? LOW : HIGH;
// Preset columns are wired left to right as in the table above, D7 first (MSB).
// Each column has an external 10 kOhm pull-up to +5 V; the internal pull-up is kept
// enabled so the input still has a defined level if a resistor is missing.
static const uint8_t PIN_CFG[3] = {7, 6, 5};

static const uint8_t RELAY_ON = HIGH;
static const uint8_t RELAY_OFF = LOW;

static const uint16_t PRESET_MINUTES[8] = {3, 5, 7, 10, 15, 20, 25, 30};

static const uint16_t BOOT_MS = 2000;
static const uint16_t RELAY_MS = 3000;
static const uint16_t BLINK_MS = 500;            // 0:00 display blink, half period (1 Hz)
static const uint16_t LED_BLINK_MS = 500;        // D13 countdown blink, half period (1 Hz)
static const uint16_t LONG_PRESS_MS = 700;       // held this long while counting = reset
static const uint16_t IDLE_LABEL_MS = 7000;      // idle top line: preset shown this long
static const uint16_t IDLE_HINT_MS = 3000;       // ... then the "press the button" hint
static const uint8_t DEBOUNCE_MS = 25;

// Layout: "MM:SS" is 123 x 42 px, so 2 px margins left/right, label above it.
static const uint8_t SCREEN_W = 128;
static const uint8_t LABEL_BASELINE = 10;
static const uint8_t TIME_BASELINE = 62;
// Splash: title, then the version lifted up to leave room for the release line.
static const uint8_t SPLASH_TITLE_BASELINE = 9;
static const uint8_t SPLASH_VERSION_BASELINE = 52;
// logisoso42 advances 27 px per digit and 15 px for the colon: the time is always
// 123 px wide, so the digits are placed on fixed cells and can never shift.
static const uint8_t DIGIT_ADV = 27;
static const uint8_t COLON_ADV = 15;
static const uint8_t TIME_WIDTH = 4 * DIGIT_ADV + COLON_ADV;   // 123 px
static const uint8_t TIME_X = (SCREEN_W - TIME_WIDTH) / 2;     // 2 px

enum State : uint8_t { BOOT, IDLE, RUNNING, ALARM };

enum ButtonEvent : uint8_t { BTN_NONE, BTN_PRESS, BTN_RELEASE };

struct Button {
  uint8_t pin;
  bool stable;          // debounced state, true = pressed
  bool lastRead;
  uint32_t lastReadAt;
};

static Button button = {PIN_BUTTON, false, false, 0};

static State state = BOOT;
static uint32_t stateSince = 0;
static uint32_t endAt = 0;          // millis() value at which the countdown ends
static uint16_t presetMinutes = 0;  // snapshot taken when the button is pressed
static uint32_t lastFrameKey = 0xFFFFFFFFUL;

// Short/long press discrimination while counting.
static uint32_t holdAt = 0;
static bool holdDone = false;       // current press already resolved (start or reset)

#if DEBUG_SERIAL
static int8_t dbgLastCfg = -1;
static uint16_t dbgLastShown = 0xFFFF;
static bool dbgLastRelay = false;

static void dbgStateName(State s) {
  switch (s) {
    case BOOT:    Serial.print(F("BOOT"));    break;
    case IDLE:    Serial.print(F("IDLE"));    break;
    case RUNNING: Serial.print(F("RUNNING")); break;
    case ALARM:   Serial.print(F("ALARM"));   break;
  }
}

// Stack space still free at the moment of the call (AVR has only 2 KB of RAM).
static int dbgFreeRam() {
  extern int __heap_start, *__brkval;
  int probe;
  return (int)&probe - (__brkval == 0 ? (int)&__heap_start : (int)__brkval);
}
#endif

void relayWrite(bool on) {
  digitalWrite(PIN_RELAY, on ? RELAY_ON : RELAY_OFF);
#if DEBUG_SERIAL
  if (on != dbgLastRelay) {
    dbgLastRelay = on;
    Serial.print(F("["));
    Serial.print(millis());
    Serial.println(on ? F("] relay ON  (buzzer sounds)") : F("] relay OFF"));
  }
#endif
}

void enterState(State next, uint32_t now) {
#if DEBUG_SERIAL
  if (next != state) {
    Serial.print(F("["));
    Serial.print(now);
    Serial.print(F("] "));
    dbgStateName(state);
    Serial.print(F(" -> "));
    dbgStateName(next);
    if (next == RUNNING) {
      Serial.print(F("  preset="));
      Serial.print(presetMinutes);
      Serial.print(F(" min, ends at "));
      Serial.print(endAt);
    }
    Serial.print(F("  free RAM "));
    Serial.print(dbgFreeRam());
    Serial.println(F(" B"));
  }
#if SIMULATION
  if (next == IDLE) {
    Serial.print(F("[SIM] auto-start armed: "));
    Serial.print(SIM_AUTO_START_MS / 1000UL);
    Serial.println(F(" s without a press"));
  }
#endif
  dbgLastShown = 0xFFFF;   // force a first countdown line for the new run
#endif
  state = next;
  stateSince = now;
  if (next == RUNNING) {
    // The press that started the run is not a hold: ignore it until released.
    holdAt = now;
    holdDone = true;
  }
}

uint8_t readPresetIndex() {
  uint8_t idx = 0;
  for (uint8_t i = 0; i < 3; i++) {
    idx = (idx << 1) | (digitalRead(PIN_CFG[i]) == LOW ? 1 : 0);
  }
  return idx;
}

// Effective preset: the jumper table, or the fixed value in a simulation build.
uint16_t presetMinutesFor(uint8_t cfg) {
#if SIMULATION
  (void)cfg;
  return SIM_PRESET_MINUTES;
#else
  return PRESET_MINUTES[cfg];
#endif
}

// True when the simulated Start press should fire instead of a real one.
bool simAutoStart(uint32_t now) {
#if SIMULATION
  return (now - stateSince) >= SIM_AUTO_START_MS;
#else
  (void)now;
  return false;
#endif
}

// Status LED on the on-board LED: dark while the timer waits at 0:00 (and on the
// splash / alarm), 1 Hz blink while the countdown runs. It mirrors the countdown
// only, so it is driven from its own constant and never from the display blink.
void statusLed(State s, uint32_t now) {
  static int8_t phase = -1;
  int8_t next = (s == RUNNING && ((now / LED_BLINK_MS) & 1) == 0) ? 1 : 0;
  if (next != phase) {
    phase = next;
    digitalWrite(PIN_LED, next ? LED_ON : LED_OFF);
  }
}

// Returns the debounced edge (if any) that happened since the last call.
ButtonEvent pollButton(Button &btn, uint32_t now) {
  bool raw = (digitalRead(btn.pin) == LOW);
  if (raw != btn.lastRead) {
    btn.lastRead = raw;
    btn.lastReadAt = now;
  }
  if (raw != btn.stable && now - btn.lastReadAt >= DEBOUNCE_MS) {
    btn.stable = raw;
#if DEBUG_SERIAL
    Serial.print(F("["));
    Serial.print(now);
    Serial.print(F("] D"));
    Serial.print(btn.pin);
    Serial.println(raw ? F(" pressed") : F(" released"));
#endif
    return raw ? BTN_PRESS : BTN_RELEASE;
  }
  return BTN_NONE;
}

// Rounds up so the display starts at the full preset (15:00, not 14:59).
uint16_t remainingSeconds(uint32_t now) {
  int32_t left = (int32_t)(endAt - now);
  if (left <= 0) {
    return 0;
  }
  return (uint16_t)((left + 999UL) / 1000UL);
}

// Idle top line alternates: the preset for IDLE_LABEL_MS, then the press hint.
uint8_t idleLabelPage(uint32_t now) {
  uint32_t cycle = (now - stateSince) % (IDLE_LABEL_MS + IDLE_HINT_MS);
  return cycle < IDLE_LABEL_MS ? 0 : 1;
}

// Short press while counting: one more minute on the running timer, capped at the
// jumper preset. If that minute would overrun the preset, the countdown instead
// wraps back to the full preset and keeps counting down from there.
void addMinute(uint32_t now) {
  uint16_t left = remainingSeconds(now);
  bool wrap = (left + 60) > (uint16_t)(presetMinutes * 60);
  if (wrap) {
    endAt = now + (uint32_t)presetMinutes * 60000UL;
  } else {
    endAt += 60000UL;
  }
#if DEBUG_SERIAL
  Serial.print(F("["));
  Serial.print(now);
  Serial.print(F("] short press - "));
  Serial.print(wrap ? F("wrap to preset, ") : F("+1 min, "));
  Serial.print(remainingSeconds(now) / 60);
  Serial.println(F(" min left"));
#endif
}

void drawSmallCentered(const char *text, uint8_t baseline) {
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr((SCREEN_W - oled.getStrWidth(text)) / 2, baseline, text);
}

// Fixed-cell rendering: every glyph gets the same x, so a narrow '1' (or any other
// digit) can never move the string. getStrWidth() cannot be used here because it
// replaces the last glyph's advance with its ink width - with a trailing '1' that
// shortens the string by 5 px and the whole "MM:SS" jumps 2 px to the right.
void drawTime(uint16_t totalSeconds) {
  uint8_t mm = totalSeconds / 60;
  uint8_t ss = totalSeconds % 60;

  oled.setFont(u8g2_font_logisoso42_tn);
  uint8_t x = TIME_X;
  oled.drawGlyph(x, TIME_BASELINE, '0' + mm / 10);
  x += DIGIT_ADV;
  oled.drawGlyph(x, TIME_BASELINE, '0' + mm % 10);
  x += DIGIT_ADV;
  oled.drawGlyph(x, TIME_BASELINE, ':');
  x += COLON_ADV;
  oled.drawGlyph(x, TIME_BASELINE, '0' + ss / 10);
  x += DIGIT_ADV;
  oled.drawGlyph(x, TIME_BASELINE, '0' + ss % 10);
}

void drawPresetLabel(uint8_t minutes) {
  char text[16] = "Timer: ";
  uint8_t n = 7;
  if (minutes >= 10) {
    text[n++] = '0' + minutes / 10;
  }
  text[n++] = '0' + minutes % 10;
  text[n++] = ' ';
  text[n++] = 'm';
  text[n++] = 'i';
  text[n++] = 'n';
  text[n] = '\0';
  drawSmallCentered(text, LABEL_BASELINE);
}

void drawScreen() {
  uint32_t now = millis();
  bool blinkOn = ((now / BLINK_MS) & 1) == 0;

  switch (state) {
    case BOOT:
      drawSmallCentered("ArdTimer", SPLASH_TITLE_BASELINE);
      oled.setFont(u8g2_font_logisoso42_tn);
      oled.drawStr((SCREEN_W - oled.getStrWidth(VERSION)) / 2, SPLASH_VERSION_BASELINE, VERSION);
      drawSmallCentered(RELEASE, TIME_BASELINE);
      break;

    case IDLE:
      if (idleLabelPage(now) == 0) {
        drawPresetLabel(presetMinutesFor(readPresetIndex()));
      } else {
        drawSmallCentered("Black button to START", LABEL_BASELINE);
      }
      drawTime(0);             // steady while waiting for a press, no blink
      break;

    case RUNNING:
      drawPresetLabel(presetMinutes);
      drawTime(remainingSeconds(now));
      break;

    case ALARM:
      drawSmallCentered("Done", LABEL_BASELINE);
      if (blinkOn) {
        drawTime(0);
      }
      break;
  }
}

void showFrame() {
  oled.firstPage();
  do {
    drawScreen();
  } while (oled.nextPage());
}

void setup() {
  digitalWrite(PIN_RELAY, RELAY_OFF);   // latch low before the pin starts driving the relay
  pinMode(PIN_RELAY, OUTPUT);

  pinMode(PIN_BUTTON, INPUT_PULLUP);
  for (uint8_t i = 0; i < 3; i++) {
    pinMode(PIN_CFG[i], INPUT_PULLUP);
  }

  digitalWrite(PIN_LED, LED_OFF);   // idle LED is dark
  pinMode(PIN_LED, OUTPUT);

  button.lastRead = button.stable = (digitalRead(PIN_BUTTON) == LOW);

  oled.begin();

#if DEBUG_SERIAL
  Serial.begin(DEBUG_BAUD);
  Serial.println();
  Serial.print(F("ArdTimer "));
  Serial.print(VERSION);
  Serial.print(F(" | free RAM "));
  Serial.print(dbgFreeRam());
  Serial.println(F(" B"));
  Serial.print(F("Button D"));
  Serial.print(PIN_BUTTON);
  Serial.print(F(", Relay D"));
  Serial.println(PIN_RELAY);
  Serial.println(F("On-board LED D13: off at 0:00, 1 Hz blink while counting"));
#if SIMULATION
  Serial.print(F("[SIM] simulation build: preset fixed at "));
  Serial.print(SIM_PRESET_MINUTES);
  Serial.print(F(" min, auto-start after "));
  Serial.print(SIM_AUTO_START_MS / 1000UL);
  Serial.println(F(" s idle"));
#endif
#endif

  enterState(BOOT, millis());
  showFrame();
}

void loop() {
  uint32_t now = millis();
  ButtonEvent ev = pollButton(button, now);
  uint8_t cfg = readPresetIndex();

#if DEBUG_SERIAL
  if ((int8_t)cfg != dbgLastCfg) {
    dbgLastCfg = (int8_t)cfg;
    Serial.print(F("["));
    Serial.print(now);
    Serial.print(F("] jumpers "));
    for (uint8_t i = 0; i < 3; i++) {
      Serial.print(bitRead(cfg, 2 - i) ? '1' : '0');
    }
#if SIMULATION
    Serial.println(F(" (ignored in simulation)"));
#else
    Serial.print(F(" = "));
    Serial.print(PRESET_MINUTES[cfg]);
    Serial.println(F(" min"));
#endif
  }
#endif

  switch (state) {
    case BOOT:
      if (now - stateSince >= BOOT_MS) {
        enterState(IDLE, now);
      }
      break;

    case IDLE:
      if (ev == BTN_PRESS || simAutoStart(now)) {
#if SIMULATION && DEBUG_SERIAL
        if (ev != BTN_PRESS) {
          Serial.print(F("["));
          Serial.print(now);
          Serial.print(F("] [SIM] no press for "));
          Serial.print(SIM_AUTO_START_MS / 1000UL);
          Serial.println(F(" s - simulating Start"));
        }
#endif
        presetMinutes = presetMinutesFor(cfg);
        endAt = now + (uint32_t)presetMinutes * 60000UL;
        enterState(RUNNING, now);
      }
      break;

    case RUNNING:
      if (remainingSeconds(now) == 0) {
        enterState(ALARM, now);
        relayWrite(true);
        break;
      }
      if (ev == BTN_PRESS) {
        holdAt = now;
        holdDone = false;
      }
      if (!holdDone && button.stable && (now - holdAt) >= LONG_PRESS_MS) {
        holdDone = true;                 // long press: abort to 0:00, relay untouched
#if DEBUG_SERIAL
        Serial.print(F("["));
        Serial.print(now);
        Serial.println(F("] long press - reset to 0:00"));
#endif
        enterState(IDLE, now);
      } else if (ev == BTN_RELEASE && !holdDone) {
        holdDone = true;
        addMinute(now);                  // short press: +1 min, or wrap to the preset
      }
      break;

    case ALARM:
      if (now - stateSince >= RELAY_MS || ev == BTN_PRESS) {
        relayWrite(false);
        enterState(IDLE, now);
      }
      break;
  }

  statusLed(state, now);

  uint8_t phase = (state == ALARM) ? (uint8_t)((now / BLINK_MS) & 1) : 0;
  uint8_t page = (state == IDLE) ? idleLabelPage(now) : 0;
  uint16_t shown = (state == RUNNING) ? remainingSeconds(now) : 0;
  uint32_t key = ((uint32_t)state << 24) | ((uint32_t)cfg << 20) | ((uint32_t)shown << 8) |
                 ((uint32_t)page << 1) | phase;

#if DEBUG_SERIAL
  if (state == RUNNING && shown != dbgLastShown) {
    dbgLastShown = shown;
    Serial.print(F("["));
    Serial.print(now);
    Serial.print(F("] "));
    Serial.print(shown / 60);
    Serial.print(':');
    if (shown % 60 < 10) {
      Serial.print('0');
    }
    Serial.println(shown % 60);
  }
#endif

  if (key != lastFrameKey) {
    lastFrameKey = key;
    showFrame();
  }
}
