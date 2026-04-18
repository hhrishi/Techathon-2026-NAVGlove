#include <Wire.h>
#include <BleMouse.h>

BleMouse bleMouse("MinecraftGlove", "GloveTeam", 100);

const int MPU_ADDR = 0x68;
const int rightClickPin = 4;    // right click (place block)
const int scrollUpPin = 15;     // scroll up
const int thumbPin = 34;        // thumb — freeze screen + punch

// Pressure sensor settings
const int threshold = 250;
const int thumbThreshold = 300;
const int scrollThreshold = 300;
const int scrollCooldownMs = 300;
const int rightClickCooldownMs = 200;

bool scrollUpWasPressed = false;
unsigned long lastScrollUpTime = 0;

bool rightClickWasPressed = false;
unsigned long lastRightClickTime = 0;

// ============================================================
//  PUNCH / MINING STATE (thumb + motion)
// ============================================================
bool thumbDown = false;
bool isPunching = false;
const float punchAccelThreshold = 1.5f;

// ============================================================
//  TILT-TO-VELOCITY CONTROLS
// ============================================================
const float sensitivityX = 3.0f;
const float sensitivityY = 5.0f;
const float deadzoneDeg = 3.0f;
const float deadzoneDegY = 5.0f;

const float alpha = 0.2f;

float filteredPitch = 0;
float filteredRoll  = 0;

void setup() {
  Serial.begin(115200);

  Wire.begin(21, 22);
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x6B);
  Wire.write(0);
  if (Wire.endTransmission() != 0) {
    Serial.println("Error: Could not connect to MPU6050 over I2C");
    while (1);
  }
  Serial.println("MPU6050 Initialized!");

  bleMouse.begin();

  // Warm up the filter
  for (int i = 0; i < 50; i++) {
    Wire.beginTransmission(MPU_ADDR);
    Wire.write(0x3B);
    Wire.endTransmission(false);
    Wire.requestFrom(MPU_ADDR, 6, true);
    int16_t ax = Wire.read() << 8 | Wire.read();
    int16_t ay = Wire.read() << 8 | Wire.read();
    int16_t az = Wire.read() << 8 | Wire.read();

    float pitch = atan2(ay, az) * 180.0f / PI;
    float roll  = atan2(ax, az) * 180.0f / PI;
    filteredPitch = alpha * pitch + (1.0f - alpha) * filteredPitch;
    filteredRoll  = alpha * roll  + (1.0f - alpha) * filteredRoll;
    delay(10);
  }
  Serial.println("Ready!");
}

void loop() {
  if (!bleMouse.isConnected()) {
    Serial.println("Waiting for Bluetooth...");
    delay(500);
    return;
  }

  // --- READ ALL SENSORS ---
  int rightClickRaw = 0;
  for (int s = 0; s < 10; s++) rightClickRaw += analogRead(rightClickPin);
  rightClickRaw /= 10;

  int scrollRaw = 0;
  for (int s = 0; s < 10; s++) scrollRaw += analogRead(scrollUpPin);
  scrollRaw /= 10;

  int thumbRaw = 0;
  for (int s = 0; s < 10; s++) thumbRaw += analogRead(thumbPin);
  thumbRaw /= 10;

  thumbDown = (thumbRaw > thumbThreshold);

  // --- READ FULL IMU ---
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);
  Wire.endTransmission(false);
  Wire.requestFrom(MPU_ADDR, 14, true);

  int16_t ax = Wire.read() << 8 | Wire.read();
  int16_t ay = Wire.read() << 8 | Wire.read();
  int16_t az = Wire.read() << 8 | Wire.read();
  int16_t tempRaw = Wire.read() << 8 | Wire.read();
  int16_t gx = Wire.read() << 8 | Wire.read();
  int16_t gy = Wire.read() << 8 | Wire.read();
  int16_t gz = Wire.read() << 8 | Wire.read();

  float accelX = ax / 16384.0f;
  float accelY = ay / 16384.0f;
  float accelZ = az / 16384.0f;
  float totalAccel = sqrt(accelX * accelX + accelY * accelY + accelZ * accelZ);
  float motionAccel = abs(totalAccel - 1.0f);

  unsigned long now = millis();

  // ==========================================================
  //  PUNCH STATE MACHINE (thumb pressed + motion = left click)
  // ==========================================================
  if (thumbDown && motionAccel > punchAccelThreshold && !isPunching) {
    isPunching = true;
    bleMouse.press(MOUSE_LEFT);
    Serial.println(">>> PUNCH MINING START");
  }

  if (isPunching && !thumbDown) {
    isPunching = false;
    bleMouse.release(MOUSE_LEFT);
    Serial.println(">>> PUNCH STOP (thumb released)");
  }

  // ==========================================================
  //  RIGHT CLICK + SCROLL (only when thumb is NOT pressed)
  // ==========================================================
  if (!thumbDown && !isPunching) {
    // --- RIGHT CLICK (pin 4, hold while pressed) ---
    bool rightClickPressed = rightClickRaw > threshold;

    if (rightClickPressed && !rightClickWasPressed && (now - lastRightClickTime > rightClickCooldownMs)) {
      bleMouse.press(MOUSE_RIGHT);
      Serial.println(">>> RIGHT CLICK (place block)");
      lastRightClickTime = now;
    }
    if (!rightClickPressed && rightClickWasPressed) {
      bleMouse.release(MOUSE_RIGHT);
      Serial.println(">>> RIGHT CLICK RELEASED");
    }
    rightClickWasPressed = rightClickPressed;

    // --- SCROLL UP (pin 15) ---
    bool scrollPressed = scrollRaw > scrollThreshold;
    if (scrollPressed && !scrollUpWasPressed && (now - lastScrollUpTime > scrollCooldownMs)) {
      bleMouse.move(0, 0, 1);
      Serial.println(">>> SCROLL UP");
      lastScrollUpTime = now;
    }
    scrollUpWasPressed = scrollPressed;
  }

  // ==========================================================
  //  MOUSE MOVEMENT
  //  Thumb down = FREEZE screen (no movement)
  //  Thumb up   = normal tilt-to-move
  // ==========================================================
  float pitch = atan2(ay, az) * 180.0f / PI;
  float roll  = atan2(ax, az) * 180.0f / PI;

  filteredPitch = alpha * pitch + (1.0f - alpha) * filteredPitch;
  filteredRoll  = alpha * roll  + (1.0f - alpha) * filteredRoll;

  if (!thumbDown) {
    float deadPitch = (abs(filteredPitch) > deadzoneDegY)
                        ? filteredPitch - (filteredPitch > 0 ? deadzoneDeg : -deadzoneDeg)
                        : 0;
    float deadRoll  = (abs(filteredRoll) > deadzoneDeg)
                        ? filteredRoll - (filteredRoll > 0 ? deadzoneDeg : -deadzoneDeg)
                        : 0;

    int moveX = (int)(deadRoll  * sensitivityX);
    int moveY = (int)(deadPitch * sensitivityY);

    if (moveX != 0 || moveY != 0) {
      bleMouse.move(moveX, moveY);
    }
  }

  // --- DEBUG OUTPUT ---
  Serial.printf("RClick: %d | Scroll: %d | Thumb: %d (%s) | Punch: %s | Motion: %.2fg\n",
                rightClickRaw, scrollRaw, thumbRaw,
                thumbDown ? "DOWN" : "up",
                isPunching ? "MINING" : "no",
                motionAccel);

  delay(20);
}

//***********************VERSION 2*******************************************
// #include <Wire.h>
// #include <BleMouse.h>

// BleMouse bleMouse("MinecraftGlove", "GloveTeam", 100);

// const int MPU_ADDR = 0x68;
// const int rightClickPin = 4;    // right click (place block)
// const int scrollUpPin = 15;     // scroll up + used for fist detection
// const int thumbpin = 34;

// // Pressure sensor settings
// const int threshold = 250;
// const int scrollThreshold = 300;
// const int scrollCooldownMs = 300;
// const int rightClickCooldownMs = 200;

// bool scrollUpWasPressed = false;
// unsigned long lastScrollUpTime = 0;

// bool rightClickWasPressed = false;
// unsigned long lastRightClickTime = 0;

// // ============================================================
// //  PUNCH / MINING STATE
// // ============================================================
// bool fistClosed = false;
// bool isPunching = false;
// const float punchAccelThreshold = 1.5f;
// const float punchStopThreshold = 0.8f;
// const int punchCooldownMs = 200;

// // ============================================================
// //  TILT-TO-VELOCITY CONTROLS
// // ============================================================
// const float sensitivityX = 3.0f;
// const float sensitivityY = 5.0f;
// const float deadzoneDeg = 3.0f;
// const float deadzoneDegY = 5.0f;

// const float alpha = 0.2f;

// float filteredPitch = 0;
// float filteredRoll  = 0;

// void setup() {
//   Serial.begin(115200);

//   Wire.begin(21, 22);
//   Wire.beginTransmission(MPU_ADDR);
//   Wire.write(0x6B);
//   Wire.write(0);
//   if (Wire.endTransmission() != 0) {
//     Serial.println("Error: Could not connect to MPU6050 over I2C");
//     while (1);
//   }
//   Serial.println("MPU6050 Initialized!");

//   bleMouse.begin();

//   // Warm up the filter
//   for (int i = 0; i < 50; i++) {
//     Wire.beginTransmission(MPU_ADDR);
//     Wire.write(0x3B);
//     Wire.endTransmission(false);
//     Wire.requestFrom(MPU_ADDR, 6, true);
//     int16_t ax = Wire.read() << 8 | Wire.read();
//     int16_t ay = Wire.read() << 8 | Wire.read();
//     int16_t az = Wire.read() << 8 | Wire.read();

//     float pitch = atan2(ay, az) * 180.0f / PI;
//     float roll  = atan2(ax, az) * 180.0f / PI;
//     filteredPitch = alpha * pitch + (1.0f - alpha) * filteredPitch;
//     filteredRoll  = alpha * roll  + (1.0f - alpha) * filteredRoll;
//     delay(10);
//   }
//   Serial.println("Ready!");
// }

// void loop() {
//   if (!bleMouse.isConnected()) {
//     Serial.println("Waiting for Bluetooth...");
//     delay(500);
//     return;
//   }

//   // --- READ BOTH SENSORS ---
//   int rightClickRaw = 0;
//   for (int s = 0; s < 10; s++) rightClickRaw += analogRead(rightClickPin);
//   rightClickRaw /= 10;

//   int scrollRaw = 0;
//   for (int s = 0; s < 10; s++) scrollRaw += analogRead(scrollUpPin);
//   scrollRaw /= 10;

//   // --- READ FULL IMU ---
//   Wire.beginTransmission(MPU_ADDR);
//   Wire.write(0x3B);
//   Wire.endTransmission(false);
//   Wire.requestFrom(MPU_ADDR, 14, true);

//   int16_t ax = Wire.read() << 8 | Wire.read();
//   int16_t ay = Wire.read() << 8 | Wire.read();
//   int16_t az = Wire.read() << 8 | Wire.read();
//   int16_t tempRaw = Wire.read() << 8 | Wire.read();
//   int16_t gx = Wire.read() << 8 | Wire.read();
//   int16_t gy = Wire.read() << 8 | Wire.read();
//   int16_t gz = Wire.read() << 8 | Wire.read();

//   float accelX = ax / 16384.0f;
//   float accelY = ay / 16384.0f;
//   float accelZ = az / 16384.0f;
//   float totalAccel = sqrt(accelX * accelX + accelY * accelY + accelZ * accelZ);
//   float motionAccel = abs(totalAccel - 1.0f);

//   unsigned long now = millis();

//   // --- FIST DETECTION (both sensors squeezed) ---
//   fistClosed = (rightClickRaw > threshold) && (scrollRaw > threshold);

//   // --- PUNCH STATE MACHINE ---
//   if (fistClosed && motionAccel > punchAccelThreshold && !isPunching) {
//     isPunching = true;
//     bleMouse.press(MOUSE_LEFT);
//     Serial.println(">>> PUNCH MINING START");
//   }

//   if (isPunching) {
//     if (!fistClosed) {
//       isPunching = false;
//       bleMouse.release(MOUSE_LEFT);
//       Serial.println(">>> PUNCH STOP (fingers opened)");
//     }
//     // Skip right click, scroll, and mouse movement while punching
//   }

//   if (!isPunching) {
//     // --- RIGHT CLICK (pin 4, single click on press) ---
//     bool rightClickPressed = rightClickRaw > threshold;
//     bool scrollPressed = scrollRaw > threshold;

//     // Only right click if JUST pin 4 is pressed (not both — both = fist)
//     if (rightClickPressed && !scrollPressed && !rightClickWasPressed && (now - lastRightClickTime > rightClickCooldownMs)) {
//       bleMouse.press(MOUSE_RIGHT);
//       Serial.println(">>> RIGHT CLICK (place block)");
//       lastRightClickTime = now;
//     }
//     if (!rightClickPressed && rightClickWasPressed) {
//       bleMouse.release(MOUSE_RIGHT);
//       Serial.println(">>> RIGHT CLICK RELEASED");
//     }
//     rightClickWasPressed = rightClickPressed;

//     // --- SCROLL UP (pin 15, only if just scroll sensor pressed) ---
//     if (scrollPressed && !rightClickPressed && !scrollUpWasPressed && (now - lastScrollUpTime > scrollCooldownMs)) {
//       bleMouse.move(0, 0, 1);
//       Serial.println(">>> SCROLL UP");
//       lastScrollUpTime = now;
//     }
//     scrollUpWasPressed = scrollPressed;
//   }

//   // --- MOUSE MOVEMENT (disabled while punching) ---
//   float pitch = atan2(ay, az) * 180.0f / PI;
//   float roll  = atan2(ax, az) * 180.0f / PI;

//   filteredPitch = alpha * pitch + (1.0f - alpha) * filteredPitch;
//   filteredRoll  = alpha * roll  + (1.0f - alpha) * filteredRoll;

//   if (!isPunching) {
//     float deadPitch = (abs(filteredPitch) > deadzoneDegY)
//                         ? filteredPitch - (filteredPitch > 0 ? deadzoneDeg : -deadzoneDeg)
//                         : 0;
//     float deadRoll  = (abs(filteredRoll) > deadzoneDeg)
//                         ? filteredRoll - (filteredRoll > 0 ? deadzoneDeg : -deadzoneDeg)
//                         : 0;

//     int moveX = (int)(deadRoll  * sensitivityX);
//     int moveY = (int)(deadPitch * sensitivityY);

//     if (moveX != 0 || moveY != 0) {
//       bleMouse.move(moveX, moveY);
//     }
//   }

//   // --- DEBUG OUTPUT ---
//   Serial.printf("RClick: %d | Scroll: %d | Fist: %s | Punching: %s | Motion: %.2fg\n",
//                 rightClickRaw, scrollRaw,
//                 fistClosed ? "YES" : "no",
//                 isPunching ? "MINING" : "no",
//                 motionAccel);

//   delay(20);
// }



//*************VERSION 1****************
// #include <Wire.h>
// #include <BleMouse.h>

// BleMouse bleMouse("MinecraftGlove", "GloveTeam", 100);

// const int MPU_ADDR = 0x68;
// const int clickPin = 4;
// const int scrollUpPin = 15;

// // Pressure sensor settings
// const int threshold = 300;
// const int scrollThreshold = 300;
// const int scrollCooldownMs = 300;

// bool scrollUpWasPressed = false;
// unsigned long lastScrollUpTime = 0;

// // ============================================================
// //  PUNCH / MINING STATE
// // ============================================================
// bool fistClosed = false;          // both sensors squeezed
// bool isPunching = false;          // fist closed + motion detected
// const float punchAccelThreshold = 0.19f;  // g-force to trigger punch (tweak this)
// const float punchStopThreshold = 0.8f;   // g-force below which punch ends
// const int punchCooldownMs = 200;
// unsigned long lastPunchCheck = 0;

// // ============================================================
// //  TILT-TO-VELOCITY CONTROLS
// // ============================================================
// const float sensitivityX = 3.0f;
// const float sensitivityY = 5.0f;
// const float deadzoneDeg = 3.0f;
// const float deadzoneDegY = 5.0f;

// const float alpha = 0.2f;

// float filteredPitch = 0;
// float filteredRoll  = 0;

// void setup() {
//   Serial.begin(115200);

//   Wire.begin(21, 22);
//   Wire.beginTransmission(MPU_ADDR);
//   Wire.write(0x6B);
//   Wire.write(0);
//   if (Wire.endTransmission() != 0) {
//     Serial.println("Error: Could not connect to MPU6050 over I2C");
//     while (1);
//   }
//   Serial.println("MPU6050 Initialized!");

//   bleMouse.begin();

//   // Warm up the filter
//   for (int i = 0; i < 50; i++) {
//     Wire.beginTransmission(MPU_ADDR);
//     Wire.write(0x3B);
//     Wire.endTransmission(false);
//     Wire.requestFrom(MPU_ADDR, 6, true);
//     int16_t ax = Wire.read() << 8 | Wire.read();
//     int16_t ay = Wire.read() << 8 | Wire.read();
//     int16_t az = Wire.read() << 8 | Wire.read();

//     float pitch = atan2(ay, az) * 180.0f / PI;
//     float roll  = atan2(ax, az) * 180.0f / PI;
//     filteredPitch = alpha * pitch + (1.0f - alpha) * filteredPitch;
//     filteredRoll  = alpha * roll  + (1.0f - alpha) * filteredRoll;
//     delay(10);
//   }
//   Serial.println("Ready!");
// }

// void loop() {
//   if (!bleMouse.isConnected()) {
//     Serial.println("Waiting for Bluetooth...");
//     delay(500);
//     return;
//   }

//   // --- READ BOTH SENSORS ---
//   int clickRaw = 0;
//   for (int s = 0; s < 10; s++) clickRaw += analogRead(clickPin);
//   clickRaw /= 10;

//   int scrollRaw = 0;
//   for (int s = 0; s < 10; s++) scrollRaw += analogRead(scrollUpPin);
//   scrollRaw /= 10;

//   // --- READ FULL IMU (accel + gyro) ---
//   Wire.beginTransmission(MPU_ADDR);
//   Wire.write(0x3B);
//   Wire.endTransmission(false);
//   Wire.requestFrom(MPU_ADDR, 14, true);

//   int16_t ax = Wire.read() << 8 | Wire.read();
//   int16_t ay = Wire.read() << 8 | Wire.read();
//   int16_t az = Wire.read() << 8 | Wire.read();
//   int16_t tempRaw = Wire.read() << 8 | Wire.read();  // skip temp
//   int16_t gx = Wire.read() << 8 | Wire.read();
//   int16_t gy = Wire.read() << 8 | Wire.read();
//   int16_t gz = Wire.read() << 8 | Wire.read();

//   // Convert accel to g-force
//   float accelX = ax / 16384.0f;
//   float accelY = ay / 16384.0f;
//   float accelZ = az / 16384.0f;

//   // Total acceleration magnitude (subtract 1g for gravity)
//   float totalAccel = sqrt(accelX * accelX + accelY * accelY + accelZ * accelZ);
//   float motionAccel = abs(totalAccel - 1.0f);  // remove gravity baseline

//   // --- FIST DETECTION (both sensors squeezed) ---
//   fistClosed = (clickRaw > threshold) && (scrollRaw > threshold);

//   // --- PUNCH STATE MACHINE ---
//   unsigned long now = millis();

//   if (fistClosed && motionAccel > punchAccelThreshold && !isPunching) {
//     // Fist is closed and hand is moving — start punching
//     isPunching = true;
//     bleMouse.press(MOUSE_LEFT);
//     Serial.println(">>> PUNCH MINING START");
//   }

//   if (isPunching) {
//     if (!fistClosed) {
//       // Fingers opened — stop punching
//       isPunching = false;
//       bleMouse.release(MOUSE_LEFT);
//       Serial.println(">>> PUNCH STOP (fingers opened)");
//     }
//     // Mouse movement is disabled while punching (we skip the move below)
//   }

//   // --- SCROLL (only when NOT punching, and only from scrollUpPin) ---
//   if (!isPunching) {
//     bool scrollUpPressed = scrollRaw > scrollThreshold;
//     bool clickPressed = clickRaw > threshold;

//     // Only scroll if JUST the scroll sensor is pressed (not both)
//     if (scrollUpPressed && !clickPressed && !scrollUpWasPressed && (now - lastScrollUpTime > scrollCooldownMs)) {
//       bleMouse.move(0, 0, 1);
//       Serial.println(">>> SCROLL UP");
//       lastScrollUpTime = now;
//     }
//     scrollUpWasPressed = scrollUpPressed;
//   }

//   // --- MOUSE MOVEMENT (disabled while punching) ---
//   float pitch = atan2(ay, az) * 180.0f / PI;
//   float roll  = atan2(ax, az) * 180.0f / PI;

//   filteredPitch = alpha * pitch + (1.0f - alpha) * filteredPitch;
//   filteredRoll  = alpha * roll  + (1.0f - alpha) * filteredRoll;

//   if (!isPunching) {
//     float deadPitch = (abs(filteredPitch) > deadzoneDegY)
//                         ? filteredPitch - (filteredPitch > 0 ? deadzoneDeg : -deadzoneDeg)
//                         : 0;
//     float deadRoll  = (abs(filteredRoll) > deadzoneDeg)
//                         ? filteredRoll - (filteredRoll > 0 ? deadzoneDeg : -deadzoneDeg)
//                         : 0;

//     int moveX = (int)(deadRoll  * sensitivityX);
//     int moveY = (int)(deadPitch * sensitivityY);

//     if (moveX != 0 || moveY != 0) {
//       bleMouse.move(moveX, moveY);
//     }
//   }

//   // --- DEBUG OUTPUT ---
//   Serial.printf("Click: %d | Scroll: %d | Fist: %s | Punching: %s | Motion: %.2fg\n",
//                 clickRaw, scrollRaw,
//                 fistClosed ? "YES" : "no",
//                 isPunching ? "MINING" : "no",
//                 motionAccel);

//   delay(20);
// }

