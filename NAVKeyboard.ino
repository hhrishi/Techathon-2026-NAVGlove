// #include <Wire.h>
// #include <BleKeyboard.h>

// // ============================================================
// //  HARDWARE
// // ============================================================
// const int MPU_ADDR = 0x68;

// // ============================================================
// //  IMU → WASD + Sprint
// // ============================================================
// const float wasdDeadzone   = 10.0f;
// const float sprintDeadzone = 35.0f;  // tilt further forward to sprint

// // Track which keys are currently held
// bool keyW = false, keyA = false, keyS = false, keyD = false, keyCtrl = false;

// // ============================================================
// //  FILTER
// // ============================================================
// const float alpha = 0.2f;
// float fPitch = 0, fRoll = 0;

// // ============================================================
// //  BLE
// // ============================================================
// BleKeyboard bleKeyboard("GloveKeys", "GloveTeam", 100);

// // ============================================================
// //  HELPERS
// // ============================================================
// bool readAngles(float &pitch, float &roll) {
//   Wire.beginTransmission(MPU_ADDR);
//   Wire.write(0x3B);
//   if (Wire.endTransmission(false) != 0) return false;

//   uint8_t n = Wire.requestFrom((uint8_t)MPU_ADDR, (uint8_t)6, (uint8_t)true);
//   if (n < 6) {
//     while (Wire.available()) Wire.read();
//     return false;
//   }

//   int16_t ax = (int16_t)(Wire.read() << 8 | Wire.read());
//   int16_t ay = (int16_t)(Wire.read() << 8 | Wire.read());
//   int16_t az = (int16_t)(Wire.read() << 8 | Wire.read());

//   pitch = atan2f((float)ay, (float)az) * 180.0f / PI;
//   roll  = atan2f((float)ax, (float)az) * 180.0f / PI;
//   return true;
// }

// bool initMPU() {
//   Wire.beginTransmission(MPU_ADDR);
//   Wire.write(0x6B);
//   Wire.write(0);
//   if (Wire.endTransmission() != 0) return false;

//   Wire.beginTransmission(MPU_ADDR);
//   Wire.write(0x1A);
//   Wire.write(0x04);
//   Wire.endTransmission();
//   return true;
// }

// // ============================================================
// //  Helper: press or release a key based on tilt vs. deadzone
// // ============================================================
// void updateKey(bool wantPressed, bool &isPressed, uint8_t key) {
//   if (wantPressed && !isPressed) {
//     bleKeyboard.press(key);
//     isPressed = true;
//   }
//   if (!wantPressed && isPressed) {
//     bleKeyboard.release(key);
//     isPressed = false;
//   }
// }

// // ============================================================
// //  SETUP
// // ============================================================
// void setup() {
//   Serial.begin(115200);
//   delay(500);
//   Serial.println("=== BOOT (Keyboard WASD) ===");

//   Wire.begin(21, 22);
//   Wire.setClock(100000);

//   Serial.print("Init MPU 0x68... ");
//   if (!initMPU()) { Serial.println("FAIL"); while (1) delay(1000); }
//   Serial.println("OK");

//   Serial.print("Warming filter... ");
//   for (int i = 0; i < 50; i++) {
//     float p, r;
//     if (readAngles(p, r)) {
//       fPitch = alpha * p + (1.0f - alpha) * fPitch;
//       fRoll  = alpha * r + (1.0f - alpha) * fRoll;
//     }
//     delay(10);
//   }
//   Serial.println("done");

//   Serial.print("Starting BLE Keyboard... ");
//   bleKeyboard.begin();
//   Serial.println("OK");
//   Serial.println("Waiting for connection...");
// }

// // ============================================================
// //  LOOP
// // ============================================================
// void loop() {
//   if (!bleKeyboard.isConnected()) {
//     if (keyW || keyA || keyS || keyD || keyCtrl) {
//       keyW = keyA = keyS = keyD = keyCtrl = false;
//     }
//     static unsigned long lastPrint = 0;
//     if (millis() - lastPrint > 3000) {
//       Serial.println("Waiting for BLE...");
//       lastPrint = millis();
//     }
//     delay(200);
//     return;
//   }

//   // ==========================================================
//   //  Read IMU
//   // ==========================================================
//   float p, r;
//   if (readAngles(p, r)) {
//     fPitch = alpha * p + (1.0f - alpha) * fPitch;
//     fRoll  = alpha * r + (1.0f - alpha) * fRoll;
//   }

//   // ==========================================================
//   //  WASD + Sprint
//   //
//   //  Tilt forward a little  → W (walk)
//   //  Tilt forward a lot     → W + Ctrl (sprint)
//   //  Tilt back              → S
//   //  Tilt left              → A  (works while sprinting)
//   //  Tilt right             → D  (works while sprinting)
//   // ==========================================================
//   updateKey(fPitch >  wasdDeadzone,   keyW,    'w');
//   updateKey(fPitch < -wasdDeadzone,   keyS,    's');
//   updateKey(fRoll  < -wasdDeadzone,   keyA,    'a');
//   updateKey(fRoll  >  wasdDeadzone,   keyD,    'd');
//   updateKey(fPitch >  sprintDeadzone, keyCtrl, KEY_LEFT_CTRL);  // sprint

//   // --- Debug (every 1s) ---
//   static unsigned long lastDbg = 0;
//   if (millis() - lastDbg > 1000) {
//     lastDbg = millis();
//     Serial.printf("P:%.1f R:%.1f | %c%c%c%c%s\n",
//                   fPitch, fRoll,
//                   keyW ? 'W' : '.', keyA ? 'A' : '.',
//                   keyS ? 'S' : '.', keyD ? 'D' : '.',
//                   keyCtrl ? " SPRINT" : "");
//   }

//   delay(20);
// }

#include <Wire.h>
#include <BleKeyboard.h>

// ============================================================
//  HARDWARE
// ============================================================
const int MPU_ADDR = 0x68;
const int FLEX_PIN = 14;  // GPIO14 = ADC16 (VP) — spacebar (jump)

// ============================================================
//  FLEX SENSOR → Spacebar
// ============================================================
const int flexThreshold = 300;
const int holdDelayMs   = 300;
const int debounceMs    = 50;

unsigned long pressStartTime = 0;
bool wasPressed = false;
bool isHolding  = false;

bool  shortClickPending = false;
unsigned long shortClickAt = 0;
const unsigned long SHORT_CLICK_MS = 60;

// ============================================================
//  IMU → WASD + Sprint
// ============================================================
const float wasdDeadzone   = 10.0f;
const float sprintDeadzone = 35.0f;

bool keyW = false, keyA = false, keyS = false, keyD = false, keyCtrl = false;

// ============================================================
//  FILTER
// ============================================================
const float alpha = 0.2f;
float fPitch = 0, fRoll = 0;

// ============================================================
//  BLE
// ============================================================
BleKeyboard bleKeyboard("GloveKeys", "GloveTeam", 100);

// ============================================================
//  HELPERS
// ============================================================
bool readAngles(float &pitch, float &roll) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;

  uint8_t n = Wire.requestFrom((uint8_t)MPU_ADDR, (uint8_t)6, (uint8_t)true);
  if (n < 6) {
    while (Wire.available()) Wire.read();
    return false;
  }

  int16_t ax = (int16_t)(Wire.read() << 8 | Wire.read());
  int16_t ay = (int16_t)(Wire.read() << 8 | Wire.read());
  int16_t az = (int16_t)(Wire.read() << 8 | Wire.read());

  pitch = atan2f((float)ay, (float)az) * 180.0f / PI;
  roll  = atan2f((float)ax, (float)az) * 180.0f / PI;
  return true;
}

bool initMPU() {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x6B);
  Wire.write(0);
  if (Wire.endTransmission() != 0) return false;

  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x1A);
  Wire.write(0x04);
  Wire.endTransmission();
  return true;
}

void updateKey(bool wantPressed, bool &isPressed, uint8_t key) {
  if (wantPressed && !isPressed) {
    bleKeyboard.press(key);
    isPressed = true;
  }
  if (!wantPressed && isPressed) {
    bleKeyboard.release(key);
    isPressed = false;
  }
}

// ============================================================
//  SETUP
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("=== BOOT (Keyboard WASD + Jump) ===");

  Wire.begin(21, 22);
  Wire.setClock(100000);

  Serial.print("Init MPU 0x68... ");
  if (!initMPU()) { Serial.println("FAIL"); while (1) delay(1000); }
  Serial.println("OK");

  Serial.print("Warming filter... ");
  for (int i = 0; i < 50; i++) {
    float p, r;
    if (readAngles(p, r)) {
      fPitch = alpha * p + (1.0f - alpha) * fPitch;
      fRoll  = alpha * r + (1.0f - alpha) * fRoll;
    }
    delay(10);
  }
  Serial.println("done");

  Serial.print("Starting BLE Keyboard... ");
  bleKeyboard.begin();
  Serial.println("OK");
  Serial.println("Waiting for connection...");
}

// ============================================================
//  LOOP
// ============================================================
void loop() {
  if (!bleKeyboard.isConnected()) {
    if (keyW || keyA || keyS || keyD || keyCtrl) {
      keyW = keyA = keyS = keyD = keyCtrl = false;
    }
    static unsigned long lastPrint = 0;
    if (millis() - lastPrint > 3000) {
      Serial.println("Waiting for BLE...");
      lastPrint = millis();
    }
    delay(200);
    return;
  }

  // ==========================================================
  //  FLEX SENSOR → Spacebar (jump)
  // ==========================================================
  int raw = 0;
  for (int s = 0; s < 10; s++) raw += analogRead(FLEX_PIN);
  raw /= 10;

  bool isPressed = raw > flexThreshold;

  // Press started
  if (isPressed && !wasPressed) {
    pressStartTime = millis();
    isHolding = false;
  }
  // Hold → hold spacebar
  if (isPressed && wasPressed && !isHolding) {
    if (millis() - pressStartTime > (unsigned long)holdDelayMs) {
      isHolding = true;
      bleKeyboard.press(' ');
      Serial.println(">>> HOLD SPACE");
    }
  }
  // Released
  if (!isPressed && wasPressed) {
    if (isHolding) {
      bleKeyboard.release(' ');
      Serial.println(">>> RELEASE SPACE");
    } else if (millis() - pressStartTime > (unsigned long)debounceMs) {
      bleKeyboard.press(' ');
      shortClickPending = true;
      shortClickAt = millis();
      Serial.println(">>> TAP SPACE");
    }
    isHolding = false;
  }
  wasPressed = isPressed;

  // Deferred short-click release
  if (shortClickPending && millis() - shortClickAt >= SHORT_CLICK_MS) {
    bleKeyboard.release(' ');
    shortClickPending = false;
  }

  // ==========================================================
  //  Read IMU
  // ==========================================================
  float p, r;
  if (readAngles(p, r)) {
    fPitch = alpha * p + (1.0f - alpha) * fPitch;
    fRoll  = alpha * r + (1.0f - alpha) * fRoll;
  }

  // ==========================================================
  //  WASD + Sprint
  // ==========================================================
  updateKey(fPitch >  wasdDeadzone,   keyW,    'w');
  updateKey(fPitch < -wasdDeadzone,   keyS,    's');
  updateKey(fRoll  < -wasdDeadzone,   keyA,    'a');
  updateKey(fRoll  >  wasdDeadzone,   keyD,    'd');
  updateKey(fPitch >  sprintDeadzone, keyCtrl, KEY_LEFT_CTRL);

  // --- Debug (every 1s) ---
  static unsigned long lastDbg = 0;
  if (millis() - lastDbg > 1000) {
    lastDbg = millis();
    Serial.printf("P:%.1f R:%.1f | %c%c%c%c%s | flex=%d\n",
                  fPitch, fRoll,
                  keyW ? 'W' : '.', keyA ? 'A' : '.',
                  keyS ? 'S' : '.', keyD ? 'D' : '.',
                  keyCtrl ? " SPRINT" : "",
                  raw);
  }

  delay(20);
}