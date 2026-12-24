#ifdef USE_TINYUSB
#error Select Tools > USB Stack > Pico SDK.
#endif
#include <Wire.h>
#include <Joystick.h>
#include <USB.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_NeoPixel.h>
#include <stdio.h>
#include "logo.h"

// Wreckless Robotics 5402 — 30-switch FRC USB joystick.
// GPIO map traced from the supplied FORGE and button-box KiCad PCBs.
// Bottom connector U1 numbering is reversed relative to FORGE J2.
// Requires the Earle Philhower RP2040 core, Tools > USB Stack > Pico SDK.

constexpr char FIRMWARE_VERSION[] = "1.2.0";
constexpr uint8_t ROWS = 5, COLS = 6, BUTTONS = 30;
const uint8_t ROW_PINS[ROWS] = {0, 2, 5, 8, 11};
const uint8_t COL_PINS[COLS] = {24, 23, 17, 12, 13, 14};
// First physical panel button for electrical columns 1..6.
// Panel groups use columns 3, 2, 1, 4, 5, 6; each group has five rows.
const uint8_t COLUMN_FIRST_BUTTON[COLS] = {11, 6, 1, 16, 21, 26};
constexpr uint8_t OLED_SDA_PIN = 26, OLED_SCL_PIN = 27;
constexpr uint8_t FORGE_RGB_PIN = 25;
// GP29 drives the repaired button-box RGB LED.
constexpr uint8_t OLED_HEIGHT = 32; // Set to 64 only if the physical OLED is 128x64.
constexpr uint8_t OLED_ADDRESS = 0x3C; // Tries 0x3D if not found here.
constexpr uint16_t DEBOUNCE_MS = 8;
constexpr uint16_t SCAN_MS = 2;
constexpr uint16_t OLED_REFRESH_MS = 150;
constexpr bool OLED_ENABLED = true;
constexpr bool BOX_RGB_ENABLED = true;
constexpr uint8_t OLED_CHUNK_BYTES = 8;
constexpr uint16_t I2C_TIMEOUT_MS = 3;
constexpr uint16_t RGB_FRAME_MS = 16;
constexpr uint8_t BOX_RGB_PIN = 29;
constexpr uint8_t RGB_BRIGHTNESS = 24; // Same dim level as last week's magma.
constexpr uint16_t RGB_BOOT_MS = 1200;
constexpr uint16_t RGB_RELEASE_MS = 220;
constexpr float FLICKER_DEPTH = 0.12f;
constexpr uint32_t ERUPTION_GAP_MIN_MS = 1200;
constexpr uint32_t ERUPTION_GAP_MAX_MS = 2600;
static_assert(ROWS * COLS == BUTTONS, "Matrix size must match button count.");
static_assert(OLED_HEIGHT == 32 || OLED_HEIGHT == 64, "Use a 32 or 64 pixel OLED.");

// The core's built-in USB joystick exposes buttons 1..32; we use 1..30.
// Keep the Adafruit initialization/graphics and standard Wire1 bus.
Adafruit_SSD1306 display(128, OLED_HEIGHT, &Wire1, -1, 100000, 100000);
Adafruit_NeoPixel forge(1, FORGE_RGB_PIN, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel boxRgb(1, BOX_RGB_PIN, NEO_GRB + NEO_KHZ800);
bool oledOK = false, oledFault = false;
uint8_t oledAddress = 0;
bool flushActive = false, windowPending = false;
uint16_t flushOffset = 0;
bool splashDone = false, logoSent = false;
uint32_t bootStartedAt = 0, logoAt = 0;
bool pitMode = false;
uint32_t lastScanUs = 0, maxScanGapUs = 0;
bool haveScanned = false;
bool logEvents = false;
struct ButtonEvent { uint32_t at; uint8_t number; bool down; };
ButtonEvent eventQueue[64];
uint8_t eventHead = 0, eventTail = 0;
uint32_t droppedLogs = 0;
int8_t statsLine = -1;
bool helpPending = false, serialWasOpen = false;
void queueButtonEvent(uint8_t number, bool down, uint32_t now);

bool candidate[BUTTONS] = {};
bool stable[BUTTONS] = {};
bool physicalStable[BUTTONS] = {};
uint32_t candidateSince[BUTTONS] = {};
uint8_t pressedCount = 0;
int8_t lastButton = -1;
bool lastWasPressed = false;
uint32_t lastScan = 0, lastOled = 0;
bool oledDirty = true;
bool hidDirty = true;
uint32_t lastHid = 0;

uint32_t lastRgbFrame = 0, rgbStartedAt = 0;
uint32_t eruptionStart = 0, gapStart = 0, gapDuration = 450;
uint32_t eruptionDuration = 1200, noiseSeed = 0;
uint32_t releaseStartedAt = 0;
bool erupting = false, rgbWasHeld = false, releaseFading = false;
bool rgbWritten = false, rgbBootDone = false;
float currentHeat = 0.18f, swellPeak = 0.94f;
uint32_t magmaColor = 0, previousRgbColor = 0;

// Diode cathodes connect to columns; anodes connect through switches to rows.
// Select one LOW column, read pulled-up rows, leave other columns floating.
void scanMatrix(uint32_t now) {
  for (uint8_t c = 0; c < COLS; ++c) {
    digitalWrite(COL_PINS[c], LOW);
    pinMode(COL_PINS[c], OUTPUT);
    delayMicroseconds(5);
    for (uint8_t r = 0; r < ROWS; ++r) {
      const uint8_t i = r * COLS + c;
      const bool raw = digitalRead(ROW_PINS[r]) == LOW;
      if (raw != candidate[i]) {
        candidate[i] = raw;
        candidateSince[i] = now;
      } else if (raw != stable[i] && (uint32_t)(now - candidateSince[i]) >= DEBOUNCE_MS) {
        stable[i] = raw;
        if (raw) ++pressedCount;
        else --pressedCount;
        const uint8_t physicalButton = COLUMN_FIRST_BUTTON[c] + r;
        physicalStable[physicalButton - 1] = raw;
        lastButton = physicalButton - 1;
        lastWasPressed = raw;
        Joystick.button(physicalButton, raw);
        hidDirty = true;
        oledDirty = true;
        queueButtonEvent(physicalButton, raw, now);
      }
    }
    pinMode(COL_PINS[c], INPUT);
  }
}

float clamp01(float value) {
  if (value < 0.0f) return 0.0f;
  if (value > 1.0f) return 1.0f;
  return value;
}

float smooth01(float value) {
  value = clamp01(value);
  return value * value * (3.0f - 2.0f * value);
}

float noisePoint(uint32_t index, uint32_t salt) {
  uint32_t value = index ^ salt ^ noiseSeed;
  value ^= value >> 16;
  value *= 0x7feb352dUL;
  value ^= value >> 15;
  value *= 0x846ca68bUL;
  value ^= value >> 16;
  return (value & 0xffffUL) / 65535.0f;
}

float flowingNoise(uint32_t now, uint32_t period, uint32_t salt) {
  uint32_t step = now / period;
  float blend = smooth01((now % period) / float(period));
  float a = noisePoint(step, salt);
  float b = noisePoint(step + 1, salt);
  return a + (b - a) * blend;
}

// ============================================================
// HEAT PALETTE
// Deep red -> red-orange -> molten orange.
// No blue, white or yellow peaks. The red-orange contrast carries
// the effect instead of a large jump in brightness.
// ============================================================

struct HeatStop {
  float heat;
  uint8_t red;
  uint8_t green;
  uint8_t blue;
};

const HeatStop HEAT_PALETTE[] = {
  {0.00f,  12,   0,  0},
  {0.25f,  64,   0,  0},
  {0.50f, 138,   4,  0},
  {0.72f, 210,  18,  0},
  {0.88f, 240,  46,  0},
  {1.00f, 255,  80,  0}
};


uint32_t heatColor(float heat, uint32_t now) {
  heat = clamp01(heat);
  const float glow = 1.0f - FLICKER_DEPTH
                   + FLICKER_DEPTH * flowingNoise(now, 75, 1217);
  for (uint8_t i = 1; i < sizeof(HEAT_PALETTE) / sizeof(HEAT_PALETTE[0]); ++i) {
    if (heat <= HEAT_PALETTE[i].heat) {
      const HeatStop &a = HEAT_PALETTE[i - 1], &b = HEAT_PALETTE[i];
      const float t = (heat - a.heat) / (b.heat - a.heat);
      return forge.Color(uint8_t((a.red + (int(b.red) - a.red) * t) * glow),
                         uint8_t((a.green + (int(b.green) - a.green) * t) * glow),
                         uint8_t((a.blue + (int(b.blue) - a.blue) * t) * glow));
    }
  }
  return 0; // Palette covers every clamped heat value.
}

uint32_t blendColor(uint32_t a, uint32_t b, float t) {
  t = clamp01(t);
  uint32_t result = 0;
  for (uint8_t shift = 0; shift <= 16; shift += 8) {
    const int from = (a >> shift) & 255;
    const int to = (b >> shift) & 255;
    result |= uint32_t(uint8_t(from + (to - from) * t)) << shift;
  }
  return result;
}

// Calculate once and write the same frame to both independent data pins.
// Cache the color so a steady held button does not retransmit LED data.
void writeRgb(uint32_t color) {
  if (rgbWritten && color == previousRgbColor) return;
  forge.setPixelColor(0, color);
  forge.show();
  if (BOX_RGB_ENABLED) {
    boxRgb.setPixelColor(0, color);
    boxRgb.show();
  }
  previousRgbColor = color;
  rgbWritten = true;
}

float eruptionEnvelope(float phase) {
  if (phase < 0.38f) return smooth01(phase / 0.38f);
  return 1.0f - smooth01((phase - 0.38f) / 0.62f);
}

void advanceMagma(uint32_t now) {
  if (!erupting && uint32_t(now - gapStart) >= gapDuration) {
    erupting = true;
    eruptionStart = now;
    eruptionDuration = uint32_t(random(1050, 1701));
    swellPeak = random(88, 98) / 100.0f;
  }

  // A red ember bed with faster overlapping rolls of heat.
  float heat = 0.30f
    + 0.22f * flowingNoise(now, 1700, 101)
    + 0.13f * flowingNoise(now, 650, 307)
    + 0.045f * flowingNoise(now, 140, 509);

  // Occasional darker crust moving over the molten glow.
  float crust = flowingNoise(now, 1400, 911);
  heat -= 0.16f * smooth01((crust - 0.45f) / 0.55f);

  if (erupting) {
    uint32_t elapsed = uint32_t(now - eruptionStart);
    if (elapsed >= eruptionDuration) {
      erupting = false;
      gapStart = now;
      gapDuration = uint32_t(random(ERUPTION_GAP_MIN_MS,
                                    ERUPTION_GAP_MAX_MS + 1));
    } else {
      float phase = elapsed / float(eruptionDuration);
      float swell = eruptionEnvelope(phase);
      heat += (swellPeak - heat) * swell;
    }
  }

  // Soften small changes instead of producing a spark/strobe effect.
  currentHeat += (clamp01(heat) - currentHeat) * 0.10f;
  magmaColor = heatColor(currentHeat, now);
}

// Green follows the debounced aggregate state, including during startup.
// Releasing one of several held buttons cannot clear the green indication.
void updateLighting(uint32_t now) {
  const bool held = pressedCount != 0;
  const bool changed = held != rgbWasHeld;
  const bool frameDue = uint32_t(now - lastRgbFrame) >= RGB_FRAME_MS;
  if (!frameDue && !changed && rgbWritten) return;
  if (frameDue || !rgbWritten) {
    lastRgbFrame = now;
    advanceMagma(now);
  }

  if (changed) {
    if (held) releaseFading = false;
    else { releaseStartedAt = now; releaseFading = true; }
    rgbWasHeld = held;
  }
  const uint32_t green = forge.Color(0, 180, 0);
  if (held) {
    writeRgb(green);
    return;
  }

  uint32_t idleColor = magmaColor;
  const uint32_t bootAge = uint32_t(now - rgbStartedAt);
  if (bootAge >= RGB_BOOT_MS) rgbBootDone = true;
  if (!rgbBootDone) {
    // Smooth ember ignition, molten swell, then settle into live magma.
    const float t = bootAge / float(RGB_BOOT_MS);
    const float heat = 0.18f + 0.74f * eruptionEnvelope(t);
    idleColor = blendColor(heatColor(heat, now), magmaColor,
                          smooth01((t - 0.65f) / 0.35f));
    idleColor = blendColor(0, idleColor, smooth01(t / 0.18f));
  }
  if (releaseFading) {
    const uint32_t age = uint32_t(now - releaseStartedAt);
    if (age >= RGB_RELEASE_MS) releaseFading = false;
    else idleColor = blendColor(green, idleColor,
                                smooth01(age / float(RGB_RELEASE_MS)));
  }
  writeRgb(idleColor);
}

uint8_t findOledAddress() {
  const uint8_t choices[2] = {OLED_ADDRESS, OLED_ADDRESS == 0x3C ? 0x3D : 0x3C};
  for (uint8_t address : choices) {
    Wire1.beginTransmission(address);
    if (Wire1.endTransmission() == 0) return address;
  }
  return 0;
}

void queueButtonEvent(uint8_t number, bool down, uint32_t now) {
  if (!logEvents) return;
  const uint8_t next = (eventHead + 1) % 64;
  if (next == eventTail) { ++droppedLogs; return; }
  eventQueue[eventHead] = {now, number, down};
  eventHead = next;
}

void startOledFrame() {
  flushOffset = 0;
  windowPending = true;
  flushActive = true;
}

void disableOled() {
  oledOK = false;
  oledFault = true;
  flushActive = false;
}

// One small standard Wire transfer per call. No direct SDK display driver.
// Draw only between frames so the Adafruit buffer stays unchanged in transit.
void serviceOledTransfer(uint32_t now) {
  if (!oledOK || !flushActive) return;
  Wire1.beginTransmission(oledAddress);
  if (windowPending) {
    const uint8_t commands[] = {0x00, 0x21, 0, 127, 0x22, 0, OLED_HEIGHT / 8 - 1};
    if (Wire1.write(commands, sizeof(commands)) != sizeof(commands)) {
      Wire1.endTransmission(); disableOled(); return;
    }
    if (Wire1.endTransmission() != 0) { disableOled(); return; }
    windowPending = false;
    return;
  }
  const uint16_t totalBytes = 128 * OLED_HEIGHT / 8;
  const uint16_t remaining = totalBytes - flushOffset;
  const uint8_t count = remaining < OLED_CHUNK_BYTES ? remaining : OLED_CHUNK_BYTES;
  const bool controlWritten = Wire1.write(uint8_t(0x40)) == 1;
  const bool dataWritten = Wire1.write(display.getBuffer() + flushOffset, count) == count;
  const uint8_t status = Wire1.endTransmission();
  if (!controlWritten || !dataWritten || status != 0) { disableOled(); return; }
  flushOffset += count;
  if (flushOffset == totalBytes) {
    flushActive = false;
    if (!logoSent) { logoSent = true; logoAt = now; }
  }
}

void drawOled(uint32_t now) {
  if (!oledOK || !splashDone || flushActive || !oledDirty) return;
  if ((uint32_t)(now - lastOled) < OLED_REFRESH_MS) return;
  lastOled = now;
  oledDirty = false;
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setTextWrap(false);
  if (pitMode) {
    display.setCursor(0, 0);
    display.print("PIT "); display.print(pressedCount); display.print(" ON");
    if (lastButton >= 0) { display.print(" B"); display.print(lastButton + 1); }
    // Physical groups left-to-right, buttons 1..5 top-to-bottom, then 6..10, etc.
    for (uint8_t group = 0; group < 6; ++group) {
      for (uint8_t row = 0; row < 5; ++row) {
        const uint8_t i = group * 5 + row;
        const int x = 4 + group * 20;
        const int y = 10 + row * (OLED_HEIGHT == 32 ? 4 : 10);
        const int h = OLED_HEIGHT == 32 ? 3 : 8;
        if (physicalStable[i]) display.fillRect(x, y, 16, h, SSD1306_WHITE);
        else display.drawRect(x, y, 16, h, SSD1306_WHITE);
      }
    }
  } else {
    display.setCursor(0, 0); display.print("WRECKLESS 5402");
    display.setCursor(0, 8); display.print("v"); display.print(FIRMWARE_VERSION);
    display.print("  "); display.print(pressedCount); display.print(" ON");
    display.setCursor(0, 16);
    if (lastButton < 0) display.print("READY - TEST A SWITCH");
    else { display.print("BTN "); display.print(lastButton + 1);
           display.print(lastWasPressed ? " DOWN" : " UP"); }
    for (uint8_t i = 0; i < BUTTONS; ++i) {
      const int x = 2 + (i % 15) * 8;
      const int y = OLED_HEIGHT == 32 ? 26 + (i / 15) * 3 : 30 + (i / 15) * 10;
      const int h = OLED_HEIGHT == 32 ? 2 : 8;
      if (physicalStable[i]) display.fillRect(x, y, 6, h, SSD1306_WHITE);
      else display.drawRect(x, y, 6, h, SSD1306_WHITE);
    }
    if (OLED_HEIGHT == 64) {
      display.setCursor(0, 54); display.print("LOCAL READY - NOT DS");
    }
  }
  startOledFrame();
}

void serviceSerial() {
  if (!Serial) {
    eventTail = eventHead;
    serialWasOpen = false;
    statsLine = -1;
    return;
  }
  if (!serialWasOpen) { serialWasOpen = true; statsLine = 0; helpPending = true; }
  for (uint8_t i = 0; i < 8 && Serial.available(); ++i) {
    const char command = Serial.read();
    if (command == 'd') { pitMode = !pitMode; oledDirty = true; }
    else if (command == 'n') { pitMode = false; oledDirty = true; }
    else if (command == 's') statsLine = 0;
    else if (command == 'l') logEvents = true;
    else if (command == 'q') { logEvents = false; eventTail = eventHead; }
    else if (command == 'h') helpPending = true;
  }
  char line[64];
  int length = 0;
  if (helpPending) length = snprintf(line, sizeof(line), "d=pit n=normal s=stats l=logs q=quiet h=help\r\n");
  else if (statsLine >= 0) {
    if (statsLine == 0) length = snprintf(line, sizeof(line), "Wreckless 5402 v%s held=%u\r\n", FIRMWARE_VERSION, pressedCount);
    if (statsLine == 1) length = snprintf(line, sizeof(line), "max_scan_gap_us=%lu target=2000\r\n", (unsigned long)maxScanGapUs);
    if (statsLine == 2) length = snprintf(line, sizeof(line), "OLED=%s address=0x%02X\r\n", !OLED_ENABLED ? "DISABLED" : (oledOK ? "ON" : "FAULT/OFF"), oledAddress);
    if (statsLine == 3) length = snprintf(line, sizeof(line), "dropped_logs=%lu watchdog=OFF\r\n", (unsigned long)droppedLogs);
  } else if (eventTail != eventHead) {
    const ButtonEvent &e = eventQueue[eventTail];
    length = snprintf(line, sizeof(line), "%lu B%02u %s\r\n", (unsigned long)e.at, e.number, e.down ? "DOWN" : "UP");
  }
  if (length <= 0 || length >= (int)sizeof(line) || Serial.availableForWrite() < length) return;
  if (Serial.write((const uint8_t *)line, length) != (size_t)length) return;
  if (helpPending) helpPending = false;
  else if (statsLine >= 0) { if (++statsLine == 4) statsLine = -1; }
  else eventTail = (eventTail + 1) % 64;
}

void setup() {
  USB.disconnect();
  USB.setProduct("BUTTONBOX");
  USB.setManufacturer("Wreckless Robotics 5402");
  Serial.begin(115200);
  Joystick.begin();
  Joystick.useManualSend(true);
  for (uint8_t i = 1; i <= 32; ++i) Joystick.button(i, false);
  USB.connect();
  for (uint8_t r = 0; r < ROWS; ++r) pinMode(ROW_PINS[r], INPUT_PULLUP);
  for (uint8_t c = 0; c < COLS; ++c) pinMode(COL_PINS[c], INPUT);

  if (BOX_RGB_ENABLED) {
    boxRgb.begin(); boxRgb.setBrightness(RGB_BRIGHTNESS); boxRgb.clear(); boxRgb.show();
  }

  forge.begin();
  forge.setBrightness(RGB_BRIGHTNESS);
  forge.clear();
  forge.show();
  randomSeed(micros());
  noiseSeed = uint32_t(random(1, 0x7fffffffL));

  // GP26/GP27 belong to I2C1. Reject incompatible pins instead of using defaults.
  const bool sdaOK = Wire1.setSDA(OLED_SDA_PIN);
  const bool sclOK = Wire1.setSCL(OLED_SCL_PIN);
  if (OLED_ENABLED && sdaOK && sclOK) {
    Wire1.begin();
    Wire1.setClock(100000);
    Wire1.setTimeout(I2C_TIMEOUT_MS);
    const uint8_t oledAddr = findOledAddress();
    oledAddress = oledAddr;
    if (oledAddr) oledOK = display.begin(SSD1306_SWITCHCAPVCC, oledAddr, false, false);
  }
  if (oledOK) {
    display.clearDisplay();
    display.setTextWrap(false);
    display.drawBitmap(0, 0, OLED_HEIGHT == 32 ? WRECKLESS_LOGO_32 : WRECKLESS_LOGO_64,
                       128, OLED_HEIGHT, SSD1306_WHITE);
    startOledFrame();
  } else if (OLED_ENABLED) oledFault = true;
  bootStartedAt = millis();
  rgbStartedAt = bootStartedAt;
  eruptionStart = gapStart = lastRgbFrame = rgbStartedAt;
  magmaColor = heatColor(currentHeat, rgbStartedAt);
}

void loop() {
  const uint32_t now = millis();
  if ((uint32_t)(now - lastScan) >= SCAN_MS) {
    lastScan = now;
    const uint32_t scanUs = micros();
    if (haveScanned && (uint32_t)(scanUs - lastScanUs) > maxScanGapUs) maxScanGapUs = scanUs - lastScanUs;
    haveScanned = true;
    lastScanUs = scanUs;
    scanMatrix(now);
  }
  // Resend periodically so reconnecting USB receives the current button state.
  if (hidDirty || (uint32_t)(now - lastHid) >= 20) {
    Joystick.send_now();
    lastHid = now;
    hidDirty = false;
  }
  updateLighting(now);
  if (!splashDone) {
    const bool elapsed = logoSent ? (uint32_t)(now - logoAt) >= 1000 :
                                   (!oledOK && (uint32_t)(now - bootStartedAt) >= 1000);
    if (elapsed || (!logoSent && (uint32_t)(now - bootStartedAt) >= 3000)) {
      splashDone = true; oledDirty = true;
    }
  }
  serviceSerial();
  drawOled(now);
  // Healthy 100kHz/8-byte transfers take about 0.9 ms; leave some scan margin.
  if ((uint32_t)(micros() - lastScanUs) < 600) serviceOledTransfer(now);
}
