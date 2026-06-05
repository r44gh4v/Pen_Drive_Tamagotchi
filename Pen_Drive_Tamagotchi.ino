#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// DISPLAY MODE CONSTANTS  (do not edit)
#define TEXT 0
#define IMAGE 1
#define GIF 2

// ========================================================
//          STATE ASSET CONFIGURATION
//
// For each state set:
//   _H      - the .h file to include
//   _MODE   - TEXT / IMAGE / GIF
//
// TEXT  also needs: _LABEL  and  _FACE  strings
// IMAGE also needs: _IMAGE  (bitmap variable from the .h)
// GIF   also needs: _FRAMES (frames array from the .h)
//                   _FPS    (playback speed)
// ========================================================

// ===== BOOT =====
// IMAGE example — omori.h defines: const unsigned char omori []
#define BOOT_H      "omori.h"
#define BOOT_MODE   IMAGE
#define BOOT_IMAGE  omori
// -----------------------------------
// #define BOOT_LABEL  "Booting..."
// #define BOOT_FACE   "( U _ U )"
// -----------------------------------
// #define BOOT_FRAMES  boot_frames
// #define BOOT_FPS     10

// ===== SLEEP =====
// GIF example — toothless.h defines: const unsigned char* toothless_array[37]
#define SLEEP_H      "toothless.h"
#define SLEEP_MODE   GIF
#define SLEEP_FRAMES toothless_array
#define SLEEP_FPS    10
// -----------------------------------
// #define SLEEP_LABEL  "Zzz..."
// #define SLEEP_FACE   "( z _ z )"
// -----------------------------------
// #define SLEEP_IMAGE   sleep_image

// ===== AWAKE =====
#define AWAKE_H      "img_awake.h"
#define AWAKE_MODE   TEXT
#define AWAKE_LABEL  "Idle"
#define AWAKE_FACE   "( ^ _ ^ )"
// -----------------------------------
// #define AWAKE_IMAGE   awake_image
// -----------------------------------
// #define AWAKE_FRAMES  awake_frames
// #define AWAKE_FPS     10

// ===== ACTIVE =====
#define ACTIVE_H      "img_active.h"
#define ACTIVE_MODE   TEXT
#define ACTIVE_LABEL  "Active!"
#define ACTIVE_FACE   "!( O _ O )!"
// -----------------------------------
// #define ACTIVE_IMAGE   active_image
// -----------------------------------
// #define ACTIVE_FRAMES  active_frames
// #define ACTIVE_FPS     10

// ==========================================
//    ASSET INCLUDES  (auto - do not edit)
// ==========================================
#include BOOT_H
#include SLEEP_H
#include AWAKE_H
#include ACTIVE_H

// ==========================================
//    PIN & DISPLAY CONFIGURATION
// ==========================================
#define SIGNAL_PIN 3
#define SDA_PIN 2
#define SCL_PIN 1

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// ==========================================
//    SIGNAL CONFIGURATION
// ==========================================
#define THRESHOLD 1200
#define SAMPLE_WINDOW 200  // ms between window evaluations

// ==========================================
//    STATE MACHINE
// ==========================================
enum PenDriveState { BOOTING,
                     SLEEP,
                     AWAKE,
                     ACTIVE };
PenDriveState currentState = BOOTING;

// ==========================================
//    SIGNAL TRACKING
// ==========================================
int lastSoftwareState = 0;
int transitionCount = 0;
unsigned long previousMillis = 0;
unsigned long totalTicks = 0;
int awakeTicksLeft = 0;
int activeTicksLeft = 0;
int activeConfirmCount = 0;

// ==========================================
//    GIF ANIMATION STATE
// ==========================================
const uint8_t *const *activeGifFrames = nullptr;
int activeGifFrameCount = 0;
unsigned long gifFrameDelay = 100;
int gifCurrentFrame = 0;
unsigned long gifLastFrameMs = 0;

// ==========================================
//    SETUP & LOOP
// ==========================================
void setup() {
  Serial.begin(115200);
  delay(1000);  // Hardware power stabilization

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(800000);  // reduce display.display() I2C block time (~20ms → ~12ms per frame)
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("ERROR: SSD1306 not found");
    while (true);
  }
  display.setRotation(2);
  display.clearDisplay();
  display.display();

  triggerStateChange(currentState);
}

void loop() {
  // ===== 1) Fast signal read =====
  int rawValue = analogRead(SIGNAL_PIN);
  int currentSoftState = (rawValue > THRESHOLD) ? 1 : 0;

  if (currentSoftState != lastSoftwareState) {
    transitionCount++;
    lastSoftwareState = currentSoftState;
  }

  // ===== 2) GIF tick (non-blocking) =====
  tickGif();

  // ===== 3) Window evaluation =====
  unsigned long now = millis();
  if (now - previousMillis < SAMPLE_WINDOW)
    return;

  previousMillis = now;
  totalTicks++;

  // ===== Signal filtering =====
  if (transitionCount >= 80) {
    awakeTicksLeft = 6;
    activeTicksLeft = 0;
    activeConfirmCount = 0;
  } else if (transitionCount == 1 || transitionCount == 2) {
    activeConfirmCount++;
    if (activeConfirmCount >= 2) {
      activeTicksLeft = 10;
      awakeTicksLeft = 0;
    }
  } else {
    if (activeConfirmCount > 0) activeConfirmCount--;
  }

  transitionCount = 0;

  // ===== State resolution =====
  PenDriveState intendedState;

  if (totalTicks <= 25) intendedState = BOOTING;
  else if (awakeTicksLeft > 0) intendedState = AWAKE;
  else if (activeTicksLeft > 0) intendedState = ACTIVE;
  else intendedState = SLEEP;

  if (awakeTicksLeft > 0) awakeTicksLeft--;
  if (activeTicksLeft > 0) activeTicksLeft--;

  if (intendedState != currentState) {
    currentState = intendedState;
    triggerStateChange(currentState);
  }
}

// ==========================================
//    STATE TRIGGER
// ==========================================
void triggerStateChange(PenDriveState newState) {
  switch (newState) {
    case BOOTING: onBoot(); break;
    case SLEEP: onSleep(); break;
    case AWAKE: onAwake(); break;
    case ACTIVE: onActive(); break;
  }
}

// ==========================================
//    STATE HANDLERS  (auto - do not edit)
//    Configure assets in the section above.
// ==========================================
void onBoot() {
  Serial.println("EVENT -> BOOTING");
#if BOOT_MODE == GIF
  startGif(BOOT_FRAMES, sizeof(BOOT_FRAMES) / sizeof(BOOT_FRAMES[0]), BOOT_FPS);
#elif BOOT_MODE == IMAGE
  drawImage(BOOT_IMAGE);
#else
  drawText(BOOT_LABEL, BOOT_FACE);
#endif
}

void onSleep() {
  Serial.println("EVENT -> SLEEPING");
#if SLEEP_MODE == GIF
  startGif(SLEEP_FRAMES, sizeof(SLEEP_FRAMES) / sizeof(SLEEP_FRAMES[0]), SLEEP_FPS);
#elif SLEEP_MODE == IMAGE
  drawImage(SLEEP_IMAGE);
#else
  drawText(SLEEP_LABEL, SLEEP_FACE);
#endif
}

void onAwake() {
  Serial.println("EVENT -> IDLE");
#if AWAKE_MODE == GIF
  startGif(AWAKE_FRAMES, sizeof(AWAKE_FRAMES) / sizeof(AWAKE_FRAMES[0]), AWAKE_FPS);
#elif AWAKE_MODE == IMAGE
  drawImage(AWAKE_IMAGE);
#else
  drawText(AWAKE_LABEL, AWAKE_FACE);
#endif
}

void onActive() {
  Serial.println("EVENT -> ACTIVE");
#if ACTIVE_MODE == GIF
  startGif(ACTIVE_FRAMES, sizeof(ACTIVE_FRAMES) / sizeof(ACTIVE_FRAMES[0]), ACTIVE_FPS);
#elif ACTIVE_MODE == IMAGE
  drawImage(ACTIVE_IMAGE);
#else
  drawText(ACTIVE_LABEL, ACTIVE_FACE);
#endif
}

// ==========================================
//    DISPLAY ENGINE
// ==========================================
void drawText(const char *label, const char *face) {
  activeGifFrames = nullptr;  // stop any running GIF

  display.clearDisplay();

  display.setTextSize(2);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(5, 5);
  display.print(label);

  display.setTextSize(1);
  display.setCursor(5, 40);
  display.print(face);

  display.display();
}

void drawImage(const uint8_t *bitmap) {
  activeGifFrames = nullptr;  // stop any running GIF

  display.clearDisplay();
  display.drawBitmap(0, 0, bitmap, SCREEN_WIDTH, SCREEN_HEIGHT, SSD1306_WHITE);
  display.display();
}

void startGif(const uint8_t *const *frames, int frameCount, int fps) {
  if (frames == nullptr || frameCount <= 0 || fps <= 0) return;
  activeGifFrames = frames;
  activeGifFrameCount = frameCount;
  gifFrameDelay = 1000 / fps;
  gifCurrentFrame = 0;
  gifLastFrameMs = 0;  // force immediate first frame
}

// Advances one GIF frame if enough time has elapsed - called every loop()
void tickGif() {
  if (activeGifFrames == nullptr)
    return;

  unsigned long now = millis();
  if (now - gifLastFrameMs < gifFrameDelay)
    return;

  display.clearDisplay();
  display.drawBitmap(0, 0, activeGifFrames[gifCurrentFrame], SCREEN_WIDTH, SCREEN_HEIGHT, SSD1306_WHITE);
  display.display();

  gifCurrentFrame = (gifCurrentFrame + 1) % activeGifFrameCount;
  gifLastFrameMs = now;
}
