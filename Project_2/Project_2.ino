#include <Servo.h>

Servo steering;
Servo esc;

// DEBUG
const bool DEBUG_NO_THROTTLE = false;

// Ultrasonic pins
const int front1Trig = 13;
const int front1Echo = 12;

const int front2Trig = 2;
const int front2Echo = 3;

const int leftTrig = 4;
const int leftEcho = 5;

const int rightTrig = 7;
const int rightEcho = 8;

// Steering settings
const float STEER_KP = 3.5;

const int STEER_CENTER = 1500;
const int STEER_MIN = 1150;
const int STEER_MAX = 1850;

const float STEER_SMOOTHING = 0.70;

// Throttle settings
const int FORWARD_MIN = 1575;
const int FORWARD_MAX = 1650;
const int REVERSE = 1410;
const int NEUTRAL = 1500;

const float SPEED_START_DISTANCE = 1000.0;
const float SPEED_MAX_DISTANCE = 1500.0;

float smoothSteering = 1500;

unsigned long lastPrint = 0;

// Read calibrated distance in mm
float readDistance(int trig, int echo, float slope, float offset) {
  digitalWrite(trig, LOW);
  delayMicroseconds(2);

  digitalWrite(trig, HIGH);
  delayMicroseconds(10);
  digitalWrite(trig, LOW);

  unsigned long t = pulseIn(echo, HIGH, 14000UL);

  if (t == 0) return -1;

  return t * slope + offset;
}

void setup() {
  Serial.begin(115200);

  pinMode(front1Trig, OUTPUT);
  pinMode(front1Echo, INPUT);

  pinMode(front2Trig, OUTPUT);
  pinMode(front2Echo, INPUT);

  pinMode(leftTrig, OUTPUT);
  pinMode(leftEcho, INPUT);

  pinMode(rightTrig, OUTPUT);
  pinMode(rightEcho, INPUT);

  steering.attach(10);
  esc.attach(11);

  steering.writeMicroseconds(1500);
  esc.writeMicroseconds(1500);

  delay(3000); // Arm ESC
}

void loop() {

  // Read front sensor 1
  float front1 = readDistance(
    front1Trig, front1Echo,
    0.175599522, 0.535558
  );

  delay(60);

  // Read front sensor 2
  float front2 = readDistance(
    front2Trig, front2Echo,
    0.175191808, 10.500271
  );

  delay(60);

  // Read left sensor
  float left = readDistance(
    leftTrig, leftEcho,
    0.177702365, -9.375126
  );

  delay(60);

  // Read right sensor
  float right = readDistance(
    rightTrig, rightEcho,
    0.170757795, 18.221966
  );

  // Calculate average front distance
  float front = -1;

  if (front1 > 0 && front2 > 0) {
    front = (front1 + front2) / 2.0;
  }
  else if (front1 > 0) {
    front = front1;
  }
  else if (front2 > 0) {
    front = front2;
  }

  // Lane-centering steering controller
  float targetSteering = STEER_CENTER;

  if (left > 0 && right > 0) {
    float error = right - left;

    targetSteering = STEER_CENTER + STEER_KP * error;
  }

  targetSteering = constrain(
    targetSteering, STEER_MIN, STEER_MAX
  );

  // Smooth steering movement
  smoothSteering += STEER_SMOOTHING *
    (targetSteering - smoothSteering);

  int steer = (int)smoothSteering;

  steering.writeMicroseconds(steer);

  // Adaptive throttle control
  int throttle = NEUTRAL;

  if (front > 0) {

    if (front < 250) {
      throttle = REVERSE;
    }
    else if (front <= 350) {
      throttle = NEUTRAL;
    }
    else if (front <= SPEED_START_DISTANCE) {
      throttle = FORWARD_MIN;
    }
    else {

      // Linear throttle increase from 1000 to 1500 mm
      float ratio =
        (front - SPEED_START_DISTANCE) /
        (SPEED_MAX_DISTANCE - SPEED_START_DISTANCE);

      ratio = constrain(ratio, 0.0, 1.0);

      throttle = FORWARD_MIN +
        (int)((FORWARD_MAX - FORWARD_MIN) * ratio);
    }
  }

  // Disable throttle in debug mode
  if (DEBUG_NO_THROTTLE) {
    throttle = NEUTRAL;
  }

  esc.writeMicroseconds(throttle);

  // Serial output every second
  if (millis() - lastPrint >= 1000UL) {
    lastPrint = millis();

    Serial.print("Front 1: ");
    Serial.print(front1, 0);

    Serial.print(" | Front 2: ");
    Serial.print(front2, 0);

    Serial.print(" | Average: ");
    Serial.print(front, 0);

    Serial.print(" | Left: ");
    Serial.print(left, 0);

    Serial.print(" | Right: ");
    Serial.print(right, 0);

    Serial.print(" | Steering: ");
    Serial.print(steer);

    Serial.print(" | Throttle: ");
    Serial.println(throttle);
  }

  delay(60);
}
