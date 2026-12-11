// =================================================================
// ROBOT DESK COMPANION + REVISION ASSISTANT
// Stage: Menu system + companion behaviour (v0.3)
//
// Hardware
//   OLED SSD1306 128x64 I2C : SDA -> A4, SCL -> A5, address 0x3C
//   BACK     -> D2  (INPUT_PULLUP, to GND)
//   PREVIOUS -> D3  (INPUT_PULLUP, to GND)
//   SELECT   -> D4  (INPUT_PULLUP, to GND)
//   NEXT     -> D5  (INPUT_PULLUP, to GND)
//   TTP223   -> D6  (active HIGH)
//
// Notes
//   - All timing uses millis(). There is no RTC, so there is no real
//     clock/date and timers reset if the board loses power.
//   - All menu text is stored in flash (F() / PROGMEM) because the
//     OLED buffer alone uses 1 KB of the Uno/Nano's 2 KB RAM.
// =================================================================

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <EEPROM.h>
#include <math.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

// Change to 0x3D if your module does not start with 0x3C.
#define OLED_ADDRESS 0x3C

// Serial Monitor debug messages (button presses, touches, timers).
// Off by default: Serial's buffers use ~180 bytes of the 2 KB RAM,
// and running out of RAM corrupts the screen and freezes the board.
// Set to 1 only for short debugging sessions.
#define DEBUG_SERIAL 0

#if DEBUG_SERIAL
  #define DEBUG_PRINT(x) Serial.print(x)
  #define DEBUG_PRINTLN(x) Serial.println(x)
#else
  #define DEBUG_PRINT(x)
  #define DEBUG_PRINTLN(x)
#endif

Adafruit_SSD1306 display(
  SCREEN_WIDTH,
  SCREEN_HEIGHT,
  &Wire,
  OLED_RESET
);


// =================================
// BUTTON INPUTS
// =================================

const byte BUTTON_BACK = 2;
const byte BUTTON_PREVIOUS = 3;
const byte BUTTON_SELECT = 4;
const byte BUTTON_NEXT = 5;
const byte TOUCH_PIN = 6;
bool lastTouchState = LOW;

// Index of each button inside buttons[] / buttonPressed[].
const byte BTN_BACK = 0;
const byte BTN_PREVIOUS = 1;
const byte BTN_SELECT = 2;
const byte BTN_NEXT = 3;


// =================================
// EXPRESSION SETTINGS
// (moved above all functions so every function can use the type)
// =================================

enum Expression {
  RESTING,
  SLEEPY,
  SLEEPING,
  ANGRY,
  SURPRISED,
  NEUTRAL,
  SAD,
  WINKING
};

Expression currentExpression = RESTING;

const unsigned long EXPRESSION_DURATION = 3000;

unsigned long expressionStart = 0;
unsigned long lastFrame = 0;

const int LEFT_EYE_X = 38;
const int RIGHT_EYE_X = 90;
const int EYE_Y = 29;

const int EYE_WIDTH = 11;
const int EYE_HEIGHT = 18;


// =================================
// MENU SYSTEM - SCREENS
// =================================

enum ScreenMode {
  HOME,
  MAIN_MENU,
  REVISION_MENU,
  TIMER_MENU,
  COMPANION_MENU,
  SETTINGS_MENU,
  VALUE_EDITOR,        // single number editor (study / break length)
  TIME_EDITOR,         // MM:SS editor (custom timer)
  COUNTDOWN,           // running / paused countdown
  COUNTDOWN_DONE,      // "Time's up" screen
  EXPRESSION_PREVIEW,  // full-screen expression from Companion
  BUTTON_TEST,
  TOUCH_TEST,
  ABOUT_SCREEN,
  RESET_CONFIRM
};

ScreenMode currentScreen = HOME;

const byte MENU_COUNT = 4;
byte selectedMenuItem = 0;

// Remembered selection inside each sub-menu.
byte selectedRevisionItem = 0;
byte selectedTimerItem = 0;
byte selectedCompanionItem = 0;
byte selectedSettingsItem = 0;

const byte LIST_VISIBLE_ROWS = 4;

// Builds the label / value text for one row of a list screen.
typedef void (*ListItemFn)(byte index, char* label, char* value);

// Last time any button was pressed (used by "Auto home").
unsigned long lastActivity = 0;

// Short message shown in place of the bottom guide (e.g. "Saved").
const __FlashStringHelper* toastText = NULL;
unsigned long toastUntil = 0;


// =================================
// MENU TEXT (stored in flash)
// =================================

const char MENU_REVISION[] PROGMEM = "Revision";
const char MENU_TIMER[] PROGMEM = "Timer";
const char MENU_COMPANION[] PROGMEM = "Companion";
const char MENU_SETTINGS[] PROGMEM = "Settings";

const char* const menuItems[] PROGMEM = {
  MENU_REVISION,
  MENU_TIMER,
  MENU_COMPANION,
  MENU_SETTINGS
};

const char EXP_RESTING[] PROGMEM = "Resting";
const char EXP_SLEEPY[] PROGMEM = "Sleepy";
const char EXP_SLEEPING[] PROGMEM = "Sleeping";
const char EXP_ANGRY[] PROGMEM = "Angry";
const char EXP_SURPRISED[] PROGMEM = "Surprised";
const char EXP_NEUTRAL[] PROGMEM = "Neutral";
const char EXP_SAD[] PROGMEM = "Sad";
const char EXP_WINKING[] PROGMEM = "Winking";

const char* const expressionNames[] PROGMEM = {
  EXP_RESTING,
  EXP_SLEEPY,
  EXP_SLEEPING,
  EXP_ANGRY,
  EXP_SURPRISED,
  EXP_NEUTRAL,
  EXP_SAD,
  EXP_WINKING
};

const char LEVEL_LOW[] PROGMEM = "Low";
const char LEVEL_MED[] PROGMEM = "Med";
const char LEVEL_HIGH[] PROGMEM = "High";
const char LEVEL_MAX[] PROGMEM = "Max";

const char* const brightnessNames[] PROGMEM = {
  LEVEL_LOW,
  LEVEL_MED,
  LEVEL_HIGH,
  LEVEL_MAX
};

const byte BRIGHTNESS_LEVELS = 4;
const byte brightnessContrast[BRIGHTNESS_LEVELS] PROGMEM = { 8, 64, 160, 255 };

// Auto-return-to-home options, in seconds (0 = off).
const byte AUTO_HOME_OPTIONS = 5;
const unsigned int autoHomeSeconds[AUTO_HOME_OPTIONS] PROGMEM = { 0, 30, 60, 120, 300 };

// Timer presets in minutes.
const byte TIMER_PRESET_COUNT = 9;
const byte timerPresets[TIMER_PRESET_COUNT] PROGMEM = { 1, 3, 5, 10, 15, 20, 30, 45, 60 };


// =================================
// MENU ICONS (8x8, stored in flash)
// =================================

const unsigned char ICON_REVISION[] PROGMEM = {   // open book
  0b00000000,
  0b01100110,
  0b10011001,
  0b10011001,
  0b10011001,
  0b10011001,
  0b11111111,
  0b00011000
};

const unsigned char ICON_TIMER[] PROGMEM = {      // hourglass
  0b11111111,
  0b01000010,
  0b00100100,
  0b00011000,
  0b00011000,
  0b00100100,
  0b01011010,
  0b11111111
};

const unsigned char ICON_COMPANION[] PROGMEM = {  // heart
  0b00000000,
  0b01100110,
  0b11111111,
  0b11111111,
  0b11111111,
  0b01111110,
  0b00111100,
  0b00011000
};

const unsigned char ICON_SETTINGS[] PROGMEM = {   // gear
  0b00011000,
  0b01011010,
  0b00111100,
  0b11100111,
  0b11100111,
  0b00111100,
  0b01011010,
  0b00011000
};

const unsigned char* const menuIcons[] PROGMEM = {
  ICON_REVISION,
  ICON_TIMER,
  ICON_COMPANION,
  ICON_SETTINGS
};


// =================================
// SAVED SETTINGS (EEPROM)
// =================================

const byte SETTINGS_MAGIC = 0xA7;

struct Settings {
  byte magic;
  byte brightness;   // 0..3  (Low, Med, High, Max)
  byte invert;       // 0 / 1
  byte autoHome;     // index into autoHomeSeconds[]
  byte studyMinutes; // revision study length
  byte breakMinutes; // revision break length
  byte customMinutes;
  byte customSeconds;
};

Settings settings;

const byte STUDY_MIN = 5;
const byte STUDY_MAX = 90;
const byte STUDY_STEP = 5;
const byte BREAK_MIN = 1;
const byte BREAK_MAX = 30;
const byte BREAK_STEP = 1;


// =================================
// VALUE / TIME EDITORS
// =================================

byte* editTarget = NULL;
byte editValue = 0;
byte editMin = 0;
byte editMax = 0;
byte editStep = 1;
const __FlashStringHelper* editTitle = NULL;
ScreenMode editReturnScreen = MAIN_MENU;

byte timeEditMinutes = 0;
byte timeEditSeconds = 0;
byte timeEditField = 0;   // 0 = minutes, 1 = seconds


// =================================
// COUNTDOWN (millis-based)
// =================================

enum CountdownKind {
  KIND_TIMER,
  KIND_STUDY,
  KIND_BREAK
};

CountdownKind countdownKind = KIND_TIMER;
unsigned long countdownTotal = 0;      // ms
unsigned long countdownEnd = 0;        // millis() value when it ends
unsigned long countdownRemaining = 0;  // ms left, used while paused
bool countdownPaused = false;
unsigned long doneStart = 0;
bool doneFlashState = false;

byte sessionsCompleted = 0;   // since power on


// =================================
// TEST SCREENS
// =================================

unsigned int buttonTestCounts[4] = { 0, 0, 0, 0 };
int8_t lastButtonTested = -1;
unsigned int singleTouchCount = 0;
unsigned int doubleTouchCount = 0;

// Expression preview (Companion menu)
bool previewAutoCycle = false;


// =================================
// DOUBLE TOUCH DETECTION
// =================================

const unsigned long DOUBLE_TOUCH_WINDOW = 1000;

bool pendingSingleTouch = false;
unsigned long firstTouchTime = 0;

// Event flags, true for one loop() pass only.
// Single touch = future "pet" interaction; double touch is unassigned.
bool singleTouchEvent = false;
bool doubleTouchEvent = false;

const unsigned long BUTTON_DEBOUNCE_MS = 35;

struct ButtonState {
  byte pin;
  const char* name;   // points to a PROGMEM string
  bool lastReading;
  bool stableState;
  unsigned long lastChange;
};

// Button names live in flash (PROGMEM) to save RAM.
const char NAME_BACK[] PROGMEM = "BACK";
const char NAME_PREVIOUS[] PROGMEM = "PREVIOUS";
const char NAME_SELECT[] PROGMEM = "SELECT";
const char NAME_NEXT[] PROGMEM = "NEXT";

ButtonState buttons[] = {
  { BUTTON_BACK, NAME_BACK, HIGH, HIGH, 0 },
  { BUTTON_PREVIOUS, NAME_PREVIOUS, HIGH, HIGH, 0 },
  { BUTTON_SELECT, NAME_SELECT, HIGH, HIGH, 0 },
  { BUTTON_NEXT, NAME_NEXT, HIGH, HIGH, 0 }
};

const byte BUTTON_COUNT = sizeof(buttons) / sizeof(buttons[0]);
bool buttonPressed[BUTTON_COUNT] = {false, false, false, false};


// =================================
// FUNCTION PROTOTYPES
// (declared explicitly so the order of definitions never matters)
// =================================

void drawFilledEllipse(int cx, int cy, int rx, int ry, uint16_t colour);
void drawNormalEyes(int height);
void drawClosedEyeCurves(float depth);
void drawFloatingZs();
void drawFace();
void updateExpression();
void drawSurprised();
void goTo(ScreenMode screen);
void goHome();
void showToast(const __FlashStringHelper* text);
void applyDisplaySettings();
void saveSettings();
void resetCompanionMood();


// =================================
// TOUCH SENSOR
// =================================

void updateTouchSensor() {

  unsigned long now = millis();
  bool touchState = digitalRead(TOUCH_PIN);

  singleTouchEvent = false;
  doubleTouchEvent = false;

  // Detect a new touch.
  if (touchState == HIGH && lastTouchState == LOW) {

    if (pendingSingleTouch &&
        now - firstTouchTime <= DOUBLE_TOUCH_WINDOW) {

      // Two touches within one second.
      DEBUG_PRINTLN(F("DOUBLE TOUCH DETECTED (UNASSIGNED)"));
      doubleTouchEvent = true;

      pendingSingleTouch = false;
    }

    else {

      // If the previous touch was too long ago,
      // confirm it as a single touch.
      if (pendingSingleTouch) {
        DEBUG_PRINTLN(F("SINGLE TOUCH DETECTED"));
        singleTouchEvent = true;
      }

      pendingSingleTouch = true;
      firstTouchTime = now;
    }
  }

  // Confirm a single touch after one second
  // without another touch.
  if (pendingSingleTouch &&
      now - firstTouchTime > DOUBLE_TOUCH_WINDOW) {

    DEBUG_PRINTLN(F("SINGLE TOUCH DETECTED"));
    singleTouchEvent = true;
    pendingSingleTouch = false;
  }

  lastTouchState = touchState;
}


// =================================
// BUTTONS
// =================================

void updateButtons() {

  unsigned long now = millis();

  for (byte i = 0; i < BUTTON_COUNT; i++) {

    buttonPressed[i] = false;

    bool reading = digitalRead(buttons[i].pin);

    if (reading != buttons[i].lastReading) {
      buttons[i].lastChange = now;
      buttons[i].lastReading = reading;
    }

    if (now - buttons[i].lastChange >= BUTTON_DEBOUNCE_MS) {

      if (reading != buttons[i].stableState) {

        buttons[i].stableState = reading;

        // INPUT_PULLUP means LOW = pressed.
        if (buttons[i].stableState == LOW) {

          buttonPressed[i] = true;

          DEBUG_PRINT(F("Button pressed: "));
          DEBUG_PRINTLN((const __FlashStringHelper*)buttons[i].name);
        }
      }
    }
  }
}

bool anyButtonPressed() {
  for (byte i = 0; i < BUTTON_COUNT; i++) {
    if (buttonPressed[i]) return true;
  }
  return false;
}



// =================================================================
// ORIGINAL FACE DRAWING + EXPRESSION LOGIC (unchanged)
// =================================================================

// =================================
// DRAW FILLED OVAL
// =================================

void drawFilledEllipse(
  int cx,
  int cy,
  int rx,
  int ry,
  uint16_t colour
) {
  if (ry < 1) ry = 1;

  for (int y = -ry; y <= ry; y++) {

    float ratio = 1.0 -
      ((float)(y * y) / (ry * ry));

    if (ratio < 0) ratio = 0;

    int x = rx * sqrt(ratio);

    display.drawFastHLine(
      cx - x,
      cy + y,
      x * 2 + 1,
      colour
    );
  }
}

// =================================
// DRAW NORMAL EYES
// =================================

void drawNormalEyes(int height = EYE_HEIGHT) {

  drawFilledEllipse(
    LEFT_EYE_X,
    EYE_Y,
    EYE_WIDTH,
    height,
    SSD1306_WHITE
  );

  drawFilledEllipse(
    RIGHT_EYE_X,
    EYE_Y,
    EYE_WIDTH,
    height,
    SSD1306_WHITE
  );
}

// =================================
// DRAW SMILE
// =================================

void drawSmile() {

  display.drawLine(60, 52, 64, 55, SSD1306_WHITE);
  display.drawLine(64, 55, 68, 52, SSD1306_WHITE);
}

// =================================
// DRAW STRAIGHT MOUTH
// =================================

void drawStraightMouth() {

  display.drawLine(60, 54, 68, 54, SSD1306_WHITE);
}

// =================================
// DRAW SAD MOUTH
// =================================

void drawSadMouth() {

  display.drawLine(60, 55, 64, 52, SSD1306_WHITE);
  display.drawLine(64, 52, 68, 55, SSD1306_WHITE);
}

// =================================
// DRAW OPEN MOUTH
// =================================

void drawOpenMouth() {

  display.drawCircle(
    64, 54,
    3,
    SSD1306_WHITE
  );
}

// =================================
// RESTING FACE
// =================================

void drawResting() {

  unsigned long elapsed = millis() - expressionStart;

  int height = EYE_HEIGHT;

  // Occasional gentle blink
  if (elapsed > 1800 && elapsed < 2100) {

    int phase = elapsed - 1800;

    if (phase < 100)
      height = map(phase, 0, 100, 18, 2);
    else
      height = map(phase, 100, 300, 2, 18);
  }

  drawNormalEyes(height);
  drawSmile();
}

// =================================
// SLEEPY FACE
// =================================

// Smooth animation easing
float smoothEase(float t) {
  t = constrain(t, 0.0, 1.0);
  return t * t * (3.0 - 2.0 * t);
}

// Smoothly interpolate between two eye heights
int smoothEyeHeight(
  int startHeight,
  int endHeight,
  float progress
) {
  float eased = smoothEase(progress);

  return startHeight +
    (endHeight - startHeight) * eased;
}



void drawSleepy() {

  unsigned long elapsed = millis() - expressionStart;

  int height = EYE_HEIGHT;

  // Stage 1: Half close, then reopen
  if (elapsed < 2700) {

    if (elapsed < 1050) {

      height = smoothEyeHeight(
        18, 9, elapsed / 1050.0
      );

    } else {

      height = smoothEyeHeight(
        9, 18, (elapsed - 1050) / 1650.0
      );
    }
  }

  // Stage 2: Close 3/4, then reopen
  else if (elapsed < 5400) {

    if (elapsed < 3900) {

      height = smoothEyeHeight(
        18, 4, (elapsed - 2700) / 1200.0
      );

    } else {

      height = smoothEyeHeight(
        4, 18, (elapsed - 3900) / 1500.0
      );
    }
  }

  // Draw the normal oval eyes throughout stages 1 and 2.
  if (elapsed < 5400) {
    drawNormalEyes(height);
  }

  // Stage 3: Slowly fall asleep.
  // First flatten the oval eyes, then smoothly bend them into
  // the exact closed-eye shape used by drawSleeping().
  else {

    float progress = constrain(
      (elapsed - 5400) / 4200.0,
      0.0,
      1.0
    );

    if (progress < 0.75) {
      height = smoothEyeHeight(
        18, 1, progress / 0.75
      );
      drawNormalEyes(height);
    } else {
      float curveProgress = smoothEase(
        (progress - 0.75) / 0.25
      );
      drawClosedEyeCurves(5.0 * curveProgress);
    }
  }

  // The Zs begin drifting in during the final part of falling asleep,
  // then continue seamlessly into the sleeping expression.
  if (elapsed >= 7000) {
    drawFloatingZs();
  }

  // Use sleeping mouth
  drawOpenMouth();
}



// =================================
// SLEEPING FACE
// =================================

// Draw the closed-eye curves. 'depth' smoothly changes them from
// a flat line (0) into the relaxed sleeping curve (5).
void drawClosedEyeCurves(float depth) {

  int middleY = 29 + (int)(depth + 0.5);

  // Left eye
  display.drawLine(27, 29, 32, 29 + (int)(depth * 0.8), SSD1306_WHITE);
  display.drawLine(32, 29 + (int)(depth * 0.8), 38, middleY, SSD1306_WHITE);
  display.drawLine(38, middleY, 44, 29 + (int)(depth * 0.8), SSD1306_WHITE);
  display.drawLine(44, 29 + (int)(depth * 0.8), 49, 29, SSD1306_WHITE);

  // Right eye
  display.drawLine(79, 29, 84, 29 + (int)(depth * 0.8), SSD1306_WHITE);
  display.drawLine(84, 29 + (int)(depth * 0.8), 90, middleY, SSD1306_WHITE);
  display.drawLine(90, middleY, 96, 29 + (int)(depth * 0.8), SSD1306_WHITE);
  display.drawLine(96, 29 + (int)(depth * 0.8), 101, 29, SSD1306_WHITE);
}


// Draw Zs on independent, continuous loops. Their positions are based
// on millis(), not expressionStart, so they do not reset at transitions.
void drawFloatingZs() {

  const unsigned long cycle = 2200;
  const int riseDistance = 64;

  static const int xPositions[] = { 104, 113, 96 };
  static const unsigned long offsets[] = { 0, 730, 1460 };

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  for (int i = 0; i < 3; i++) {
    unsigned long phase = (millis() + offsets[i]) % cycle;
    int y = 56 - (int)((phase * riseDistance) / cycle);

    display.setCursor(xPositions[i], y);
    display.print("Z");
  }
}


void drawSleeping() {

  // Match the final frame of the sleepy-to-sleeping transition.
  drawClosedEyeCurves(5.0);

  // Relaxed open mouth
  drawOpenMouth();

  // A continuous stream of floating Zs
  drawFloatingZs();
}


// =================================
// DRAW A FILLED POLYGON
// Used for the angular wedge-shaped angry eyes.
// =================================

void drawFilledPolygon(
  const int* xPoints,
  const int* yPoints,
  int pointCount,
  uint16_t colour
) {
  int minY = yPoints[0];
  int maxY = yPoints[0];

  for (int i = 1; i < pointCount; i++) {
    if (yPoints[i] < minY) minY = yPoints[i];
    if (yPoints[i] > maxY) maxY = yPoints[i];
  }

  // Find where each horizontal scan line crosses the polygon edges.
  for (int y = minY; y <= maxY; y++) {
    float intersections[10];
    int intersectionCount = 0;

    for (int i = 0; i < pointCount; i++) {
      int next = (i + 1) % pointCount;

      int x1 = xPoints[i];
      int y1 = yPoints[i];
      int x2 = xPoints[next];
      int y2 = yPoints[next];

      if ((y1 <= y && y2 > y) || (y2 <= y && y1 > y)) {
        float xCross = x1 +
          ((float)(y - y1) * (x2 - x1)) / (y2 - y1);

        if (intersectionCount < 10) {
          intersections[intersectionCount++] = xCross;
        }
      }
    }

    // Sort the intersections from left to right.
    for (int i = 0; i < intersectionCount - 1; i++) {
      for (int j = i + 1; j < intersectionCount; j++) {
        if (intersections[j] < intersections[i]) {
          float temp = intersections[i];
          intersections[i] = intersections[j];
          intersections[j] = temp;
        }
      }
    }

    // Fill between pairs of intersections.
    for (int i = 0; i + 1 < intersectionCount; i += 2) {
      int left = (int)ceil(intersections[i]);
      int right = (int)floor(intersections[i + 1]);

      if (right >= left) {
        display.drawFastHLine(left, y, right - left + 1, colour);
      }
    }
  }
}

// =================================
// ANGRY FACE
// =================================

void drawAngry() {

  // Left wedge: high at the outside, tapered down toward the centre.
  static const int leftEyeX[] = { 29, 30, 32, 53, 56, 56, 54, 32, 30 };
  static const int leftEyeY[] = { 29, 26, 25, 39, 42, 44, 46, 43, 38 };

  // Right wedge mirrors the narrower left eye.
  static const int rightEyeX[] = { 99, 98, 96, 75, 72, 72, 74, 96, 98 };
  static const int rightEyeY[] = { 29, 26, 25, 39, 42, 44, 46, 43, 38 };

  drawFilledPolygon(leftEyeX, leftEyeY, 9, SSD1306_WHITE);
  drawFilledPolygon(rightEyeX, rightEyeY, 9, SSD1306_WHITE);

  // Keep the existing straight mouth; no eyebrows.
  drawStraightMouth();
}

// =================================
// SURPRISED FACE
// =================================

void drawSurprised() {

  drawNormalEyes();

  // Small open mouth
  display.drawCircle(
    64, 54,
    3,
    SSD1306_WHITE
  );
}

// =================================
// NEUTRAL FACE
// =================================

void drawNeutral() {

  drawNormalEyes();

  drawStraightMouth();
}

// =================================
// SAD FACE
// =================================

void drawSad() {

  drawNormalEyes();

  drawSadMouth();
}

// =================================
// WINKING FACE
// =================================


void drawWinking() {

  unsigned long elapsed = millis() - expressionStart;

  // Left eye stays completely open
  drawFilledEllipse(
    LEFT_EYE_X,
    EYE_Y,
    EYE_WIDTH,
    EYE_HEIGHT,
    SSD1306_WHITE
  );

  // Right eye animation
  int winkHeight = EYE_HEIGHT;

  // Wink closes after a short pause
  if (elapsed < 500) {

    winkHeight = 18;
  }

  // Smoothly close
  else if (elapsed < 850) {

    winkHeight = smoothEyeHeight(
      18, 2, (elapsed - 500) / 350.0
    );
  }

  // Briefly hold the wink
  else if (elapsed < 1200) {

    winkHeight = 2;
  }

  // Smoothly reopen
  else if (elapsed < 1650) {

    winkHeight = smoothEyeHeight(
      2, 18, (elapsed - 1200) / 450.0
    );
  }

  // Return to normal
  else {

    winkHeight = 18;
  }

  drawFilledEllipse(
    RIGHT_EYE_X,
    EYE_Y,
    EYE_WIDTH,
    winkHeight,
    SSD1306_WHITE
  );

  drawSmile();
}


// =================================
// EXPRESSION CONTROLLER
// =================================


void updateExpression() {

  unsigned long now = millis();

  unsigned long duration = EXPRESSION_DURATION;

  // Give sleepy animation enough time
  if (currentExpression == SLEEPY) {
    duration = 9600;
  }

  if (now - expressionStart >= duration) {

    expressionStart = now;

    int next = (int)currentExpression + 1;

    if (next > WINKING)
      next = RESTING;

    currentExpression = (Expression)next;
  }
}


// =================================
// DRAW CURRENT EXPRESSION
// =================================

void drawFace() {

  display.clearDisplay();

  switch (currentExpression) {

    case RESTING:
      drawResting();
      break;

    case SLEEPY:
      drawSleepy();
      break;

    case SLEEPING:
      drawSleeping();
      break;

    case ANGRY:
      drawAngry();
      break;

    case SURPRISED:
      drawSurprised();
      break;

    case NEUTRAL:
      drawNeutral();
      break;

    case SAD:
      drawSad();
      break;

    case WINKING:
      drawWinking();
      break;
  }

  display.display();
}


// =================================================================
// =================================================================
//  MENU STAGE CODE
//  Everything below is new. The face functions above are unchanged.
// =================================================================
// =================================================================


// =================================
// EXPRESSION HELPERS
// =================================

// Restart the current expression's animation when it finishes,
// without moving on to the next expression. Used on the home
// screen (so Resting keeps blinking) and in Companion previews.
void replayExpressionWhenFinished() {

  unsigned long duration = EXPRESSION_DURATION;

  if (currentExpression == SLEEPY) {
    duration = 9600;
  }

  if (millis() - expressionStart >= duration) {
    expressionStart = millis();
  }
}

void setExpression(Expression expression) {
  currentExpression = expression;
  expressionStart = millis();
}


// =================================
// SMALL TEXT HELPERS
// =================================

void copyFlashString(char* out, const char* const* table, byte index) {
  strcpy_P(out, (const char*)pgm_read_word(&table[index]));
}

// "25m"
void formatMinutes(char* out, byte minutes) {
  utoa(minutes, out, 10);
  strcat_P(out, PSTR("m"));
}

// "07:30"
void formatMMSS(char* out, unsigned int minutes, byte seconds) {
  out[0] = '0' + (minutes / 10) % 10;
  out[1] = '0' + minutes % 10;
  out[2] = ':';
  out[3] = '0' + seconds / 10;
  out[4] = '0' + seconds % 10;
  out[5] = '\0';
}

void printCentered(const char* text, int y, byte size) {
  int width = strlen(text) * 6 * size;
  display.setTextSize(size);
  display.setCursor((SCREEN_WIDTH - width) / 2, y);
  display.print(text);
  display.setTextSize(1);
}

void printCenteredF(const __FlashStringHelper* text, int y) {
  int width = strlen_P((const char*)text) * 6;
  display.setTextSize(1);
  display.setCursor((SCREEN_WIDTH - width) / 2, y);
  display.print(text);
}

// Standard screen header: clears, draws the title and a divider.
void beginScreen(const __FlashStringHelper* title) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.print(title);
  display.drawFastHLine(0, 9, SCREEN_WIDTH, SSD1306_WHITE);
}

void printAt(int x, int y, const __FlashStringHelper* text) {
  display.setCursor(x, y);
  display.print(text);
}

// Standard footer: shows a toast if one is active, otherwise the
// given hint, then sends the frame to the OLED.
void finishScreen(const __FlashStringHelper* hint) {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  if (toastText != NULL && millis() < toastUntil) {
    printCenteredF(toastText, 56);
  } else {
    printAt(1, 56, hint);
  }
  display.display();
}

// Bottom navigation guide for menus (or a toast), then show the frame.
// CP437 glyphs: 0x18 = up arrow, 0x19 = down arrow, 0xFB = tick.
void finishMenuScreen() {
  finishScreen(F("\x18 \x19 Navigate \xFB Select"));
}

void showToast(const __FlashStringHelper* text) {
  toastText = text;
  toastUntil = millis() + 1500;
}


// =================================
// SETTINGS STORAGE
// =================================

void loadDefaultSettings() {
  settings.magic = SETTINGS_MAGIC;
  settings.brightness = 2;      // High
  settings.invert = 0;
  settings.autoHome = 0;        // Off
  settings.studyMinutes = 25;
  settings.breakMinutes = 5;
  settings.customMinutes = 10;
  settings.customSeconds = 0;
}

void loadSettings() {

  EEPROM.get(0, settings);

  bool valid =
    settings.magic == SETTINGS_MAGIC &&
    settings.brightness < BRIGHTNESS_LEVELS &&
    settings.invert <= 1 &&
    settings.autoHome < AUTO_HOME_OPTIONS &&
    settings.studyMinutes >= STUDY_MIN && settings.studyMinutes <= STUDY_MAX &&
    settings.breakMinutes >= BREAK_MIN && settings.breakMinutes <= BREAK_MAX &&
    settings.customMinutes <= 99 &&
    settings.customSeconds <= 59;

  if (!valid) {
    loadDefaultSettings();
    saveSettings();
  }
}

// EEPROM.put() only rewrites bytes that changed, which limits wear.
void saveSettings() {
  EEPROM.put(0, settings);
}

void applyDisplaySettings() {

  byte contrast = pgm_read_byte(&brightnessContrast[settings.brightness]);

  display.ssd1306_command(SSD1306_SETCONTRAST);
  display.ssd1306_command(contrast);

  // A lower pre-charge makes the "Low" level noticeably dimmer.
  display.ssd1306_command(SSD1306_SETPRECHARGE);
  display.ssd1306_command(settings.brightness == 0 ? 0x22 : 0xF1);

  display.invertDisplay(settings.invert);
}


// =================================
// SCREEN NAVIGATION
// =================================

void goTo(ScreenMode screen) {

  currentScreen = screen;
  lastActivity = millis();

  // Undo any "time's up" flashing.
  display.invertDisplay(settings.invert);
}

void goHome() {
  previewAutoCycle = false;
  resetCompanionMood();
  goTo(HOME);
}

// Previous = up, Next = down, wrapping at both ends.
void navigateList(byte& selected, byte count) {

  if (buttonPressed[BTN_PREVIOUS]) {
    selected = (selected == 0) ? count - 1 : selected - 1;
  }

  if (buttonPressed[BTN_NEXT]) {
    selected = (selected + 1 >= count) ? 0 : selected + 1;
  }
}

void checkAutoHome() {

  unsigned int seconds = pgm_read_word(&autoHomeSeconds[settings.autoHome]);

  if (seconds == 0) return;

  bool isMenuScreen =
    currentScreen == MAIN_MENU ||
    currentScreen == REVISION_MENU ||
    currentScreen == TIMER_MENU ||
    currentScreen == COMPANION_MENU ||
    currentScreen == SETTINGS_MENU ||
    currentScreen == VALUE_EDITOR ||
    currentScreen == TIME_EDITOR ||
    currentScreen == ABOUT_SCREEN ||
    currentScreen == RESET_CONFIRM;

  if (isMenuScreen &&
      millis() - lastActivity >= (unsigned long)seconds * 1000UL) {
    goHome();
  }
}


// =================================
// LIGHTWEIGHT ROUNDED BOX
// (Adafruit's round-rect / fill-circle functions cost ~1.5 KB of
//  flash, so this draws a box with 1-pixel cut corners instead.)
// =================================

void drawBox(int x, int y, int w, int h, bool filled, uint16_t colour) {

  if (filled) {
    display.fillRect(x + 1, y, w - 2, h, colour);
    display.drawFastVLine(x, y + 1, h - 2, colour);
    display.drawFastVLine(x + w - 1, y + 1, h - 2, colour);
  } else {
    display.drawFastHLine(x + 2, y, w - 4, colour);
    display.drawFastHLine(x + 2, y + h - 1, w - 4, colour);
    display.drawFastVLine(x, y + 2, h - 4, colour);
    display.drawFastVLine(x + w - 1, y + 2, h - 4, colour);
    display.drawPixel(x + 1, y + 1, colour);
    display.drawPixel(x + w - 2, y + 1, colour);
    display.drawPixel(x + 1, y + h - 2, colour);
    display.drawPixel(x + w - 2, y + h - 2, colour);
  }
}

void printNumber(unsigned int number) {
  char text[6];
  utoa(number, text, 10);
  display.print(text);
}


// =================================
// GENERIC LIST SCREEN (sub-menus)
// =================================

void drawListScreen(
  const __FlashStringHelper* title,
  byte count,
  byte selected,
  ListItemFn itemFn
) {
  char label[18];
  char value[8];

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  // Title and position, e.g. "Timer        3/10"
  display.setCursor(0, 0);
  display.print(title);

  utoa(selected + 1, value, 10);
  strcat_P(value, PSTR("/"));
  utoa(count, label, 10);
  strcat(value, label);
  display.setCursor(SCREEN_WIDTH - strlen(value) * 6, 0);
  display.print(value);

  display.drawFastHLine(0, 9, SCREEN_WIDTH, SSD1306_WHITE);

  byte top = (selected >= LIST_VISIBLE_ROWS)
    ? selected - LIST_VISIBLE_ROWS + 1
    : 0;

  for (byte row = 0; row < LIST_VISIBLE_ROWS; row++) {

    byte index = top + row;
    if (index >= count) break;

    int y = 11 + row * 11;

    label[0] = '\0';
    value[0] = '\0';
    itemFn(index, label, value);

    if (index == selected) {
      display.fillRect(0, y, 123, 10, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK, SSD1306_WHITE);
    } else {
      display.setTextColor(SSD1306_WHITE);
    }

    display.setCursor(3, y + 1);
    display.print(label);

    if (value[0] != '\0') {
      display.setCursor(120 - strlen(value) * 6, y + 1);
      display.print(value);
    }
  }

  display.setTextColor(SSD1306_WHITE);

  // Scroll bar when the list is longer than the screen.
  if (count > LIST_VISIBLE_ROWS) {
    const int trackTop = 11;
    const int trackHeight = 43;
    int thumbHeight = (trackHeight * LIST_VISIBLE_ROWS) / count;
    int thumbY = trackTop +
      ((trackHeight - thumbHeight) * top) / (count - LIST_VISIBLE_ROWS);

    display.drawFastVLine(126, trackTop, trackHeight, SSD1306_WHITE);
    display.fillRect(125, thumbY, 3, thumbHeight, SSD1306_WHITE);
  }

  finishMenuScreen();
}


// =================================
// MAIN MENU
// =================================

// Small companion shown beside the main menu.
// It blinks and glances towards the highlighted option.
void drawMiniCharacter() {

  const int headX = 93;
  const int headY = 5;
  const int headW = 33;
  const int headH = 40;
  const int centreX = headX + headW / 2;

  // Antenna
  display.drawFastVLine(centreX, headY - 3, 3, SSD1306_WHITE);
  display.fillRect(centreX - 1, headY - 5, 3, 2, SSD1306_WHITE);

  // Head
  drawBox(headX, headY, headW, headH, false, SSD1306_WHITE);

  // Look left (towards the menu) and up/down towards the selection.
  int lookX = -2;
  int lookY = (int)selectedMenuItem * 2 - 3;

  // Blink for 150 ms every 3.5 s.
  int eyeHeight = 5;
  if (millis() % 3500 > 3350) {
    eyeHeight = 1;
  }

  drawFilledEllipse(centreX - 7 + lookX, 21 + lookY, 3, eyeHeight, SSD1306_WHITE);
  drawFilledEllipse(centreX + 7 + lookX, 21 + lookY, 3, eyeHeight, SSD1306_WHITE);

  // Smile
  display.drawLine(centreX - 3, 34, centreX, 37, SSD1306_WHITE);
  display.drawLine(centreX, 37, centreX + 3, 34, SSD1306_WHITE);
}

void drawMainMenu() {

  char label[12];

  display.clearDisplay();
  display.setTextSize(1);

  for (byte i = 0; i < MENU_COUNT; i++) {

    int y = 2 + i * 12;
    uint16_t colour = SSD1306_WHITE;

    if (i == selectedMenuItem) {
      drawBox(0, y, 89, 11, true, SSD1306_WHITE);
      colour = SSD1306_BLACK;
    }

    const unsigned char* icon =
      (const unsigned char*)pgm_read_word(&menuIcons[i]);
    display.drawBitmap(4, y + 2, icon, 8, 8, colour);

    copyFlashString(label, menuItems, i);
    display.setTextColor(colour);
    display.setCursor(16, y + 2);
    display.print(label);
  }

  drawMiniCharacter();

  finishMenuScreen();
}

void handleMainMenu() {

  if (buttonPressed[BTN_BACK]) {
    goHome();
    return;
  }

  navigateList(selectedMenuItem, MENU_COUNT);

  if (buttonPressed[BTN_SELECT]) {
    switch (selectedMenuItem) {
      case 0: goTo(REVISION_MENU); break;
      case 1: goTo(TIMER_MENU); break;
      case 2: goTo(COMPANION_MENU); break;
      case 3: goTo(SETTINGS_MENU); break;
    }
  }
}


// =================================
// COUNTDOWN
// =================================

void startCountdown(CountdownKind kind, unsigned long durationMs) {

  if (durationMs == 0) return;

  countdownKind = kind;
  countdownTotal = durationMs;
  countdownEnd = millis() + durationMs;
  countdownRemaining = durationMs;
  countdownPaused = false;

  goTo(COUNTDOWN);
}

unsigned long countdownTimeLeft() {

  if (countdownPaused) return countdownRemaining;

  long left = (long)(countdownEnd - millis());
  return (left > 0) ? (unsigned long)left : 0;
}

ScreenMode countdownParentScreen() {
  return (countdownKind == KIND_TIMER) ? TIMER_MENU : REVISION_MENU;
}

void updateCountdown() {

  if (currentScreen != COUNTDOWN || countdownPaused) return;

  if (countdownTimeLeft() == 0) {

    if (countdownKind == KIND_STUDY && sessionsCompleted < 255) {
      sessionsCompleted++;
    }

    DEBUG_PRINTLN(F("COUNTDOWN FINISHED"));

    goTo(COUNTDOWN_DONE);
    doneStart = millis();
    doneFlashState = false;
    setExpression(SURPRISED);
  }
}

void drawCountdown() {

  char text[8];

  unsigned long left = countdownTimeLeft();

  // Round up so the display shows 00:01 until the very end.
  unsigned long totalSeconds = (left + 999) / 1000;

  beginScreen(countdownKind == KIND_STUDY ? F("Revision")
            : countdownKind == KIND_BREAK ? F("Break")
            : F("Timer"));

  if (countdownPaused && (millis() / 500) % 2 == 0) {
    printAt(SCREEN_WIDTH - 36, 0, F("PAUSED"));
  }

  formatMMSS(text, totalSeconds / 60, totalSeconds % 60);
  printCentered(text, 17, 3);

  // Progress bar
  display.drawRect(4, 44, 120, 7, SSD1306_WHITE);
  unsigned long elapsed = countdownTotal - left;
  int fill = (int)((elapsed * 116UL) / countdownTotal);
  display.fillRect(6, 46, fill, 3, SSD1306_WHITE);

  finishScreen(countdownPaused
    ? F("\xFB Resume  BACK Stop")
    : F("\xFB Pause   BACK Stop"));
}

void handleCountdown() {

  if (buttonPressed[BTN_BACK]) {
    goTo(countdownParentScreen());
    return;
  }

  if (buttonPressed[BTN_SELECT]) {

    if (countdownPaused) {
      countdownEnd = millis() + countdownRemaining;
      countdownPaused = false;
    } else {
      countdownRemaining = countdownTimeLeft();
      countdownPaused = true;
    }
  }
}

void drawCountdownDone() {

  unsigned long elapsed = millis() - doneStart;

  // Flash the screen for the first 3 seconds to grab attention.
  bool flash = elapsed < 3000 && (elapsed / 250) % 2 == 1;
  if (flash != doneFlashState) {
    doneFlashState = flash;
    display.invertDisplay(settings.invert ^ flash);
  }

  replayExpressionWhenFinished();

  display.clearDisplay();
  drawSurprised();

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  // Alternate the message and the controls at the top of the screen.
  if ((elapsed / 1500) % 2 == 0) {
    if (countdownKind == KIND_STUDY) printCenteredF(F("Study done!"), 1);
    else if (countdownKind == KIND_BREAK) printCenteredF(F("Break over!"), 1);
    else printCenteredF(F("Time's up!"), 1);
  } else {
    if (countdownKind == KIND_STUDY) printCenteredF(F("\xFB Break  BACK Menu"), 1);
    else if (countdownKind == KIND_BREAK) printCenteredF(F("\xFB Study  BACK Menu"), 1);
    else printCenteredF(F("\xFB Again  BACK Menu"), 1);
  }

  display.display();
}

void handleCountdownDone() {

  if (buttonPressed[BTN_BACK]) {
    goTo(countdownParentScreen());
    return;
  }

  if (buttonPressed[BTN_SELECT]) {

    if (countdownKind == KIND_STUDY) {
      startCountdown(KIND_BREAK, (unsigned long)settings.breakMinutes * 60000UL);
    }
    else if (countdownKind == KIND_BREAK) {
      startCountdown(KIND_STUDY, (unsigned long)settings.studyMinutes * 60000UL);
    }
    else {
      startCountdown(KIND_TIMER, countdownTotal);
    }
  }
}


// =================================
// VALUE EDITOR (single number in minutes)
// Previous (up arrow) = increase, Next (down arrow) = decrease.
// =================================

void openValueEditor(
  const __FlashStringHelper* title,
  byte* target,
  byte minValue,
  byte maxValue,
  byte stepValue,
  ScreenMode returnScreen
) {
  editTitle = title;
  editTarget = target;
  editValue = *target;
  editMin = minValue;
  editMax = maxValue;
  editStep = stepValue;
  editReturnScreen = returnScreen;

  goTo(VALUE_EDITOR);
}

void drawValueEditor() {

  char text[6];

  beginScreen(editTitle);

  utoa(editValue, text, 10);

  int numberWidth = strlen(text) * 18;
  int totalWidth = numberWidth + 4 + 18;   // number + gap + "min"
  int x = (SCREEN_WIDTH - totalWidth) / 2;

  display.setTextSize(3);
  display.setCursor(x, 22);
  display.print(text);

  display.setTextSize(1);
  printAt(x + numberWidth + 4, 36, F("min"));

  // Up / down markers, hidden at the limits.
  int arrowX = x + numberWidth / 2 - 3;
  if (editValue < editMax) {
    display.setCursor(arrowX, 12);
    display.write(0x1E);
  }
  if (editValue > editMin) {
    display.setCursor(arrowX, 46);
    display.write(0x1F);
  }

  finishScreen(F("\x18+ \x19-  \xFB Save"));
}

void handleValueEditor() {

  if (buttonPressed[BTN_BACK]) {
    goTo(editReturnScreen);   // cancel, keep the old value
    return;
  }

  if (buttonPressed[BTN_PREVIOUS] && editValue + editStep <= editMax) {
    editValue += editStep;
  }

  if (buttonPressed[BTN_NEXT] && editValue >= editMin + editStep) {
    editValue -= editStep;
  }

  if (buttonPressed[BTN_SELECT]) {
    *editTarget = editValue;
    saveSettings();
    showToast(F("Saved"));
    goTo(editReturnScreen);
  }
}


// =================================
// TIME EDITOR (custom timer, MM:SS)
// =================================

void openTimeEditor() {
  timeEditMinutes = settings.customMinutes;
  timeEditSeconds = settings.customSeconds;
  timeEditField = 0;
  goTo(TIME_EDITOR);
}

void drawTimeEditor() {

  char text[6];

  beginScreen(F("Custom timer"));

  formatMMSS(text, timeEditMinutes, timeEditSeconds);

  // 5 characters at size 3 = 90 px wide, starting at x = 19.
  printCentered(text, 22, 3);

  int fieldX = (timeEditField == 0) ? 19 : 19 + 54;

  display.setCursor(fieldX + 15, 12);
  display.write(0x1E);
  display.fillRect(fieldX, 46, 34, 2, SSD1306_WHITE);

  finishScreen(timeEditField == 0
    ? F("\x18+ \x19-  \xFB Seconds")
    : F("\x18+ \x19-  \xFB Start"));
}

void handleTimeEditor() {

  if (buttonPressed[BTN_BACK]) {
    if (timeEditField == 1) {
      timeEditField = 0;
    } else {
      goTo(TIMER_MENU);
    }
    return;
  }

  if (timeEditField == 0) {
    // Minutes 0..99, wrapping.
    if (buttonPressed[BTN_PREVIOUS]) {
      timeEditMinutes = (timeEditMinutes >= 99) ? 0 : timeEditMinutes + 1;
    }
    if (buttonPressed[BTN_NEXT]) {
      timeEditMinutes = (timeEditMinutes == 0) ? 99 : timeEditMinutes - 1;
    }
  } else {
    // Seconds 0..55 in steps of 5, wrapping.
    if (buttonPressed[BTN_PREVIOUS]) {
      timeEditSeconds = (timeEditSeconds >= 55) ? 0 : timeEditSeconds + 5;
    }
    if (buttonPressed[BTN_NEXT]) {
      timeEditSeconds = (timeEditSeconds < 5) ? 55 : timeEditSeconds - 5;
    }
  }

  if (buttonPressed[BTN_SELECT]) {

    if (timeEditField == 0) {
      timeEditField = 1;
      return;
    }

    unsigned long durationMs =
      (unsigned long)timeEditMinutes * 60000UL +
      (unsigned long)timeEditSeconds * 1000UL;

    if (durationMs == 0) {
      showToast(F("Set a time first"));
      return;
    }

    settings.customMinutes = timeEditMinutes;
    settings.customSeconds = timeEditSeconds;
    saveSettings();

    startCountdown(KIND_TIMER, durationMs);
  }
}


// =================================
// REVISION MENU
// =================================

const byte REVISION_ITEM_COUNT = 5;

void revisionItem(byte index, char* label, char* value) {

  switch (index) {
    case 0:
      strcpy_P(label, PSTR("Start revision"));
      break;
    case 1:
      strcpy_P(label, PSTR("Study length"));
      formatMinutes(value, settings.studyMinutes);
      break;
    case 2:
      strcpy_P(label, PSTR("Break length"));
      formatMinutes(value, settings.breakMinutes);
      break;
    case 3:
      strcpy_P(label, PSTR("Start break"));
      break;
    case 4:
      strcpy_P(label, PSTR("Sessions done"));
      utoa(sessionsCompleted, value, 10);
      break;
  }
}

void handleRevisionMenu() {

  if (buttonPressed[BTN_BACK]) {
    goTo(MAIN_MENU);
    return;
  }

  navigateList(selectedRevisionItem, REVISION_ITEM_COUNT);

  if (!buttonPressed[BTN_SELECT]) return;

  switch (selectedRevisionItem) {
    case 0:
      startCountdown(KIND_STUDY, (unsigned long)settings.studyMinutes * 60000UL);
      break;
    case 1:
      openValueEditor(F("Study length"), &settings.studyMinutes,
                      STUDY_MIN, STUDY_MAX, STUDY_STEP, REVISION_MENU);
      break;
    case 2:
      openValueEditor(F("Break length"), &settings.breakMinutes,
                      BREAK_MIN, BREAK_MAX, BREAK_STEP, REVISION_MENU);
      break;
    case 3:
      startCountdown(KIND_BREAK, (unsigned long)settings.breakMinutes * 60000UL);
      break;
    case 4:
      // Information only.
      break;
  }
}


// =================================
// TIMER MENU
// =================================

const byte TIMER_ITEM_COUNT = TIMER_PRESET_COUNT + 1;   // presets + Custom

void timerItem(byte index, char* label, char* value) {

  if (index < TIMER_PRESET_COUNT) {
    utoa(pgm_read_byte(&timerPresets[index]), label, 10);
    strcat_P(label, PSTR(" min"));
  } else {
    strcpy_P(label, PSTR("Custom"));
    formatMMSS(value, settings.customMinutes, settings.customSeconds);
  }
}

void handleTimerMenu() {

  if (buttonPressed[BTN_BACK]) {
    goTo(MAIN_MENU);
    return;
  }

  navigateList(selectedTimerItem, TIMER_ITEM_COUNT);

  if (!buttonPressed[BTN_SELECT]) return;

  if (selectedTimerItem < TIMER_PRESET_COUNT) {
    byte minutes = pgm_read_byte(&timerPresets[selectedTimerItem]);
    startCountdown(KIND_TIMER, (unsigned long)minutes * 60000UL);
  } else {
    openTimeEditor();
  }
}


// =================================
// COMPANION MENU
// =================================

const byte COMPANION_ITEM_COUNT = 9;   // Auto cycle + 8 expressions

void companionItem(byte index, char* label, char* value) {

  (void)value;   // companion rows have no value text

  if (index == 0) {
    strcpy_P(label, PSTR("Auto cycle"));
  } else {
    copyFlashString(label, expressionNames, index - 1);
  }
}

void handleCompanionMenu() {

  if (buttonPressed[BTN_BACK]) {
    goTo(MAIN_MENU);
    return;
  }

  navigateList(selectedCompanionItem, COMPANION_ITEM_COUNT);

  if (!buttonPressed[BTN_SELECT]) return;

  if (selectedCompanionItem == 0) {
    previewAutoCycle = true;
    setExpression(RESTING);
  } else {
    previewAutoCycle = false;
    setExpression((Expression)(selectedCompanionItem - 1));
  }

  goTo(EXPRESSION_PREVIEW);
}

void drawExpressionPreview() {

  if (previewAutoCycle) {
    updateExpression();              // original cycling behaviour
  } else {
    replayExpressionWhenFinished();  // loop the chosen expression
  }

  drawFace();
}

void handleExpressionPreview() {

  if (buttonPressed[BTN_BACK]) {
    previewAutoCycle = false;
    setExpression(RESTING);
    goTo(COMPANION_MENU);
  }
}


// =================================
// SETTINGS MENU
// =================================

const byte SETTINGS_ITEM_COUNT = 7;

void settingsItem(byte index, char* label, char* value) {

  switch (index) {
    case 0:
      strcpy_P(label, PSTR("Brightness"));
      copyFlashString(value, brightnessNames, settings.brightness);
      break;
    case 1:
      strcpy_P(label, PSTR("Invert screen"));
      strcpy_P(value, settings.invert ? PSTR("On") : PSTR("Off"));
      break;
    case 2: {
      strcpy_P(label, PSTR("Auto home"));
      unsigned int seconds = pgm_read_word(&autoHomeSeconds[settings.autoHome]);
      if (seconds == 0) {
        strcpy_P(value, PSTR("Off"));
      } else if (seconds < 60) {
        utoa(seconds, value, 10);
        strcat_P(value, PSTR("s"));
      } else {
        utoa(seconds / 60, value, 10);
        strcat_P(value, PSTR("m"));
      }
      break;
    }
    case 3:
      strcpy_P(label, PSTR("Button test"));
      break;
    case 4:
      strcpy_P(label, PSTR("Touch test"));
      break;
    case 5:
      strcpy_P(label, PSTR("About"));
      break;
    case 6:
      strcpy_P(label, PSTR("Reset settings"));
      break;
  }
}

void handleSettingsMenu() {

  if (buttonPressed[BTN_BACK]) {
    goTo(MAIN_MENU);
    return;
  }

  navigateList(selectedSettingsItem, SETTINGS_ITEM_COUNT);

  if (!buttonPressed[BTN_SELECT]) return;

  switch (selectedSettingsItem) {

    case 0:   // Select cycles Low -> Med -> High -> Max
      settings.brightness = (settings.brightness + 1) % BRIGHTNESS_LEVELS;
      applyDisplaySettings();
      saveSettings();
      break;

    case 1:
      settings.invert = !settings.invert;
      applyDisplaySettings();
      saveSettings();
      break;

    case 2:   // Off -> 30s -> 1m -> 2m -> 5m
      settings.autoHome = (settings.autoHome + 1) % AUTO_HOME_OPTIONS;
      saveSettings();
      break;

    case 3:
      for (byte i = 0; i < 4; i++) buttonTestCounts[i] = 0;
      lastButtonTested = -1;
      goTo(BUTTON_TEST);
      break;

    case 4:
      singleTouchCount = 0;
      doubleTouchCount = 0;
      goTo(TOUCH_TEST);
      break;

    case 5:
      goTo(ABOUT_SCREEN);
      break;

    case 6:
      goTo(RESET_CONFIRM);
      break;
  }
}


// =================================
// BUTTON TEST
// All four buttons are shown live, so BACK is held to exit.
// =================================

const unsigned long BUTTON_TEST_EXIT_HOLD = 1000;
const char BUTTON_SHORT_NAMES[] PROGMEM = "BKPRSENX";

void drawButtonTest() {

  char text[6];

  beginScreen(F("Button test"));

  for (byte i = 0; i < BUTTON_COUNT; i++) {

    int x = 2 + i * 31;
    bool held = (buttons[i].stableState == LOW);

    if (held) {
      drawBox(x, 13, 28, 16, true, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
    } else {
      drawBox(x, 13, 28, 16, false, SSD1306_WHITE);
      display.setTextColor(SSD1306_WHITE);
    }

    // Short label: BK / PR / SE / NX
    display.setCursor(x + 8, 17);
    display.write(pgm_read_byte(&BUTTON_SHORT_NAMES[i * 2]));
    display.write(pgm_read_byte(&BUTTON_SHORT_NAMES[i * 2 + 1]));

    // Press count (useful for spotting bounce: one press = +1)
    display.setTextColor(SSD1306_WHITE);
    utoa(buttonTestCounts[i], text, 10);
    display.setCursor(x + 14 - strlen(text) * 3, 32);
    display.print(text);
  }

  printAt(0, 44, F("Last: "));
  if (lastButtonTested >= 0) {
    display.print((const __FlashStringHelper*)buttons[lastButtonTested].name);
  } else {
    display.print(F("-"));
  }

  finishScreen(F("Hold BACK to exit"));
}

void handleButtonTest() {

  for (byte i = 0; i < BUTTON_COUNT; i++) {
    if (buttonPressed[i]) {
      if (buttonTestCounts[i] < 999) buttonTestCounts[i]++;
      lastButtonTested = i;
    }
  }

  if (buttons[BTN_BACK].stableState == LOW &&
      millis() - buttons[BTN_BACK].lastChange >= BUTTON_TEST_EXIT_HOLD) {
    goTo(SETTINGS_MENU);
  }
}


// =================================
// TOUCH TEST
// =================================

void drawTouchTest() {

  bool touching = digitalRead(TOUCH_PIN) == HIGH;

  beginScreen(F("Touch test"));

  // Touch pad indicator: outline, filled while touching.
  display.drawCircle(24, 31, 14, SSD1306_WHITE);
  if (touching) {
    drawFilledEllipse(24, 31, 11, 11, SSD1306_WHITE);
  }

  display.setCursor(48, 16);
  display.print(touching ? F("Touching") : F("Released"));

  printAt(48, 28, F("Single: "));
  printNumber(singleTouchCount);

  printAt(48, 40, F("Double: "));
  printNumber(doubleTouchCount);

  finishScreen(F("BACK to exit"));
}

void handleTouchTest() {

  if (singleTouchEvent && singleTouchCount < 999) singleTouchCount++;
  if (doubleTouchEvent && doubleTouchCount < 999) doubleTouchCount++;

  if (buttonPressed[BTN_BACK]) {
    goTo(SETTINGS_MENU);
  }
}


// =================================
// ABOUT
// =================================

int freeRam() {
  extern int __heap_start, *__brkval;
  int v;
  return (int)&v - (__brkval == 0 ? (int)&__heap_start : (int)__brkval);
}

void drawAbout() {

  char text[10];
  unsigned long seconds = millis() / 1000;

  beginScreen(F("About"));

  printAt(0, 13, F("Desk Companion v0.3"));

  // Uptime since power on (millis-based, not a real clock).
  printAt(0, 24, F("Uptime: "));
  printNumber(seconds / 3600);
  formatMMSS(text, (seconds / 60) % 60, seconds % 60);
  display.print(':');
  display.print(text);

  printAt(0, 35, F("Free RAM: "));
  printNumber(freeRam());
  display.print(F(" B"));

  printAt(0, 46, F("No RTC - timers only"));

  finishScreen(F("BACK to exit"));
}

void handleAbout() {
  if (buttonPressed[BTN_BACK]) {
    goTo(SETTINGS_MENU);
  }
}


// =================================
// RESET CONFIRM
// =================================

void drawResetConfirm() {

  beginScreen(F("Reset settings"));

  printAt(0, 15, F("Restore brightness,"));
  printAt(0, 25, F("display and timer"));
  printAt(0, 35, F("lengths to default?"));

  finishScreen(F("\xFB Reset  BACK Cancel"));
}

void handleResetConfirm() {

  if (buttonPressed[BTN_BACK]) {
    goTo(SETTINGS_MENU);
    return;
  }

  if (buttonPressed[BTN_SELECT]) {
    loadDefaultSettings();
    saveSettings();
    applyDisplaySettings();
    sessionsCompleted = 0;
    showToast(F("Settings reset"));
    goTo(SETTINGS_MENU);
  }
}


// =================================
// HOME SCREEN + COMPANION BEHAVIOUR
//
// Rules (home screen only; menus ignore touch):
//   Happy (RESTING) + single tap  -> wink, then back to happy
//   Neutral         + single tap  -> happy
//   Sad             + double tap  -> happy
//   Any other tap or double tap   -> angry for 10 s, then back to
//                                    the previous mood
//   Happy for a random 45-120 s   -> drifts to neutral or sad
//   3 min with no interaction     -> sleepy -> sleeping -> screen off
//
// Waking up:
//   Touch while sleepy / asleep / screen off -> angry (rudely woken)
//   Any button while sleepy / asleep / off   -> happy (button is used
//                                               only to wake)
// =================================

const unsigned long HOME_IDLE_SLEEP_MS = 180000;  // 3 min idle -> sleepy
const unsigned long SLEEPY_DURATION_MS = 9600;    // matches drawSleepy()
const unsigned long SLEEP_TO_OFF_MS = 60000;      // asleep 1 min -> screen off
const unsigned long ANGRY_DURATION_MS = 10000;
const unsigned long WINK_DURATION_MS = 1800;      // wink animation + pause
const unsigned long HAPPY_MIN_MS = 45000;         // happy lasts 45-120 s
const unsigned long HAPPY_MAX_MS = 120000;

unsigned long lastHomeInteraction = 0;   // last button / touch on home
unsigned long moodStart = 0;             // when the current mood began
unsigned long happyDuration = HAPPY_MIN_MS;
Expression moodBeforeAngry = RESTING;
bool homeDisplayOff = false;

bool isCalmMood(Expression expression) {
  return expression == RESTING ||
         expression == NEUTRAL ||
         expression == SAD;
}

void setHomeDisplayPower(bool on) {
  if (on == !homeDisplayOff) return;
  homeDisplayOff = !on;
  display.ssd1306_command(on ? SSD1306_DISPLAYON : SSD1306_DISPLAYOFF);
  DEBUG_PRINTLN(on ? F("MOOD: screen on") : F("MOOD: screen off"));
}

// Switch to a new expression and remember when it started.
void enterMood(Expression expression) {

  setExpression(expression);
  moodStart = millis();

  if (expression == RESTING) {
    happyDuration = random(HAPPY_MIN_MS, HAPPY_MAX_MS + 1);
  }

  DEBUG_PRINT(F("MOOD: "));
  DEBUG_PRINTLN((int)expression);
}

void startAngry() {

  // Remember what to go back to afterwards. Re-tapping while angry
  // restarts the 10 s but keeps the original mood.
  if (currentExpression != ANGRY) {
    if (isCalmMood(currentExpression)) moodBeforeAngry = currentExpression;
    else if (currentExpression == WINKING) moodBeforeAngry = RESTING;
    else moodBeforeAngry = NEUTRAL;   // woken from sleep: a bit grumpy
  }

  enterMood(ANGRY);
}

// Called whenever the user arrives on the home screen.
void resetCompanionMood() {
  setHomeDisplayPower(true);
  lastHomeInteraction = millis();
  enterMood(RESTING);
}

bool isAsleep() {
  return homeDisplayOff ||
         currentExpression == SLEEPY ||
         currentExpression == SLEEPING;
}

void handleHomeTouch() {

  if (!singleTouchEvent && !doubleTouchEvent) return;

  lastHomeInteraction = millis();

  if (isAsleep()) {
    setHomeDisplayPower(true);
    startAngry();
    return;
  }

  if (singleTouchEvent) {
    if (currentExpression == RESTING) enterMood(WINKING);
    else if (currentExpression == NEUTRAL) enterMood(RESTING);
    else startAngry();
  }

  else if (doubleTouchEvent) {
    if (currentExpression == SAD) enterMood(RESTING);
    else startAngry();
  }
}

// Timed changes: wink ending, anger cooling off, mood drift, sleep.
void updateCompanionMood() {

  unsigned long now = millis();
  unsigned long inMood = now - moodStart;

  switch (currentExpression) {

    case WINKING:
      if (inMood >= WINK_DURATION_MS) enterMood(RESTING);
      break;

    case ANGRY:
      if (inMood >= ANGRY_DURATION_MS) enterMood(moodBeforeAngry);
      break;

    case RESTING:
      if (inMood >= happyDuration) {
        enterMood(random(2) == 0 ? NEUTRAL : SAD);
      }
      break;

    case SLEEPY:
      // drawSleepy() ends with the eyes closed and Zs floating,
      // which flows straight into the sleeping face.
      if (inMood >= SLEEPY_DURATION_MS) enterMood(SLEEPING);
      break;

    case SLEEPING:
      if (inMood >= SLEEP_TO_OFF_MS) setHomeDisplayPower(false);
      break;

    default:
      break;
  }

  if (isCalmMood(currentExpression) &&
      now - lastHomeInteraction >= HOME_IDLE_SLEEP_MS) {
    enterMood(SLEEPY);
  }
}

void drawHome() {

  if (homeDisplayOff) return;   // nothing to draw while the screen is off

  // Loop the blink while happy. Other moods are either still images
  // or are timed by updateCompanionMood().
  if (currentExpression == RESTING) {
    replayExpressionWhenFinished();
  }

  drawFace();
}

void handleHome() {

  if (anyButtonPressed()) {

    lastHomeInteraction = millis();

    // A button press while asleep only wakes it up.
    if (isAsleep()) {
      setHomeDisplayPower(true);
      enterMood(RESTING);
      return;
    }
  }

  // BACK opens the main menu.
  if (buttonPressed[BTN_BACK]) {
    goTo(MAIN_MENU);
    return;
  }

  handleHomeTouch();
  updateCompanionMood();
}


// =================================
// MENU BUTTON CONTROLS
// Only the handler for the current screen runs each pass.
// =================================

void handleMenuControls() {

  switch (currentScreen) {
    case HOME:               handleHome(); break;
    case MAIN_MENU:          handleMainMenu(); break;
    case REVISION_MENU:      handleRevisionMenu(); break;
    case TIMER_MENU:         handleTimerMenu(); break;
    case COMPANION_MENU:     handleCompanionMenu(); break;
    case SETTINGS_MENU:      handleSettingsMenu(); break;
    case VALUE_EDITOR:       handleValueEditor(); break;
    case TIME_EDITOR:        handleTimeEditor(); break;
    case COUNTDOWN:          handleCountdown(); break;
    case COUNTDOWN_DONE:     handleCountdownDone(); break;
    case EXPRESSION_PREVIEW: handleExpressionPreview(); break;
    case BUTTON_TEST:        handleButtonTest(); break;
    case TOUCH_TEST:         handleTouchTest(); break;
    case ABOUT_SCREEN:       handleAbout(); break;
    case RESET_CONFIRM:      handleResetConfirm(); break;
  }
}

void drawCurrentScreen() {

  switch (currentScreen) {
    case HOME:               drawHome(); break;
    case MAIN_MENU:          drawMainMenu(); break;
    case REVISION_MENU:
      drawListScreen(F("Revision"), REVISION_ITEM_COUNT,
                     selectedRevisionItem, revisionItem);
      break;
    case TIMER_MENU:
      drawListScreen(F("Timer"), TIMER_ITEM_COUNT,
                     selectedTimerItem, timerItem);
      break;
    case COMPANION_MENU:
      drawListScreen(F("Companion"), COMPANION_ITEM_COUNT,
                     selectedCompanionItem, companionItem);
      break;
    case SETTINGS_MENU:
      drawListScreen(F("Settings"), SETTINGS_ITEM_COUNT,
                     selectedSettingsItem, settingsItem);
      break;
    case VALUE_EDITOR:       drawValueEditor(); break;
    case TIME_EDITOR:        drawTimeEditor(); break;
    case COUNTDOWN:          drawCountdown(); break;
    case COUNTDOWN_DONE:     drawCountdownDone(); break;
    case EXPRESSION_PREVIEW: drawExpressionPreview(); break;
    case BUTTON_TEST:        drawButtonTest(); break;
    case TOUCH_TEST:         drawTouchTest(); break;
    case ABOUT_SCREEN:       drawAbout(); break;
    case RESET_CONFIRM:      drawResetConfirm(); break;
  }
}


// =================================
// SETUP
// =================================

void setup() {

#if DEBUG_SERIAL
  Serial.begin(9600);
#endif

  pinMode(BUTTON_BACK, INPUT_PULLUP);
  pinMode(BUTTON_PREVIOUS, INPUT_PULLUP);
  pinMode(BUTTON_SELECT, INPUT_PULLUP);
  pinMode(BUTTON_NEXT, INPUT_PULLUP);
  pinMode(TOUCH_PIN, INPUT);

  Wire.begin();

  // Without a timeout, one electrical glitch on SDA/SCL can hang the
  // board forever. 3 ms timeout, and reset the I2C hardware if it trips.
  Wire.setWireTimeout(3000, true);

  if (!display.begin(
    SSD1306_SWITCHCAPVCC,
    OLED_ADDRESS
  )) {

    DEBUG_PRINTLN(F("SSD1306 not found - try 0x3D"));

    while (true) {
      delay(100);
    }
  }

  // Use the correct CP437 character set for the arrow / tick symbols.
  display.cp437(true);

  // A0 is unconnected, so its noise gives a different random
  // sequence for the mood changes each time the board starts.
  randomSeed(analogRead(A0) ^ (micros() << 4));

  loadSettings();
  applyDisplaySettings();

  display.clearDisplay();
  display.display();

  lastActivity = millis();
  resetCompanionMood();
}


// =================================
// MAIN LOOP
// Non-blocking: no delay(), so buttons and animation stay responsive.
// =================================

void loop() {

  updateButtons();
  updateTouchSensor();

  if (anyButtonPressed()) {
    lastActivity = millis();
  }

  handleMenuControls();
  updateCountdown();
  checkAutoHome();

  if (millis() - lastFrame < 30)
    return;

  lastFrame = millis();

  drawCurrentScreen();
}
