
#include <Servo.h>

Servo steering;
Servo esc;

// DEBUG
const bool DEBUG_NO_THROTTLE = false;

// Ultrasonic pins
const int frontTrig = 13;
const int frontEcho = 12;

const int leftTrig = 4;
const int leftEcho = 5;

const int rightTrig = 7;
const int rightEcho = 8;

// Steering settings
const float STEER_KP = 3.5;

const int STEER_CENTER = 1500;
const int STEER_MIN = 1050;
const int STEER_MAX = 1950;

const float STEER_SMOOTHING = 0.9;

// Throttle settings
const int FORWARD = 1600;
const int HIGH_SPEED = 1650;
const int REVERSE = 1430;
const int NEUTRAL = 1500;

// Distance thresholds (mm)
const float SIDE_WALL_THRESHOLD = 370.0;
const float HIGH_SPEED_DISTANCE = 900.0;
const float EMERGENCY_FRONT_DISTANCE = 40.0;

const float NO_ECHO_DISTANCE = 1000.0;

float smoothSteering = 1500;

unsigned long lastPrint = 0;

// Read calibrated distance in mm
float readDistance(int trig, int echo, float slope, float offset) {
  digitalWrite(trig, LOW);
  delayMicroseconds(2);

  digitalWrite(trig, HIGH);
  delayMicroseconds(10);
  digitalWrite(trig, LOW);

  unsigned long t = pulseIn(echo, HIGH, 10000UL);

  if (t == 0) return NO_ECHO_DISTANCE;

  return t * slope + offset;
}

void setup() {
  Serial.begin(115200);

  pinMode(frontTrig, OUTPUT);
  pinMode(frontEcho, INPUT);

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

  // Read front sensor
  float front = readDistance(
    frontTrig, frontEcho,
    0.175599522, 0.535558
  );

  delay(30);

  // Read left sensor
  float left = readDistance(
    leftTrig, leftEcho,
    0.177702365, -9.375126
  );

  delay(30);

  // Read right sensor
  float right = readDistance(
    rightTrig, rightEcho,
    0.170757795, 18.221966
  );

  // Proportional lane-centering controller
  float targetSteering = STEER_CENTER;

  if (left > 0 && right > 0) {
    float error = right - left;

    targetSteering = STEER_CENTER + STEER_KP * error;
  }

  // Limit steering
  targetSteering = constrain(
    targetSteering, STEER_MIN, STEER_MAX
  );

  // Smooth steering
  smoothSteering += STEER_SMOOTHING *
    (targetSteering - smoothSteering);

  int steer = (int)smoothSteering;

  steering.writeMicroseconds(steer);

  // Check if both side walls are close
  bool bothWallsClose =
    (left <= SIDE_WALL_THRESHOLD &&
     right <= SIDE_WALL_THRESHOLD);

  // Throttle control
  int throttle = FORWARD;

  if (front <= EMERGENCY_FRONT_DISTANCE) {
    // Emergency reverse regardless of side walls
    throttle = REVERSE;
  }
  else if (bothWallsClose) {

    if (front < 350) {
      throttle = REVERSE;
    }
    else if (front <= 450) {
      throttle = NEUTRAL;
    }
    else if (front > HIGH_SPEED_DISTANCE) {
      // High speed when both walls are close
      throttle = HIGH_SPEED;
    }
    else {
      throttle = FORWARD;
    }
  }
  else {
    // Outside the narrow lane: normal forward speed
    throttle = FORWARD;
  }

  // Disable motor in debug mode
  if (DEBUG_NO_THROTTLE) {
    throttle = NEUTRAL;
  }

  esc.writeMicroseconds(throttle);

  // Serial output every second
  if (millis() - lastPrint >= 1000UL) {
    lastPrint = millis();

    Serial.print("Front: ");
    Serial.print(front, 0);

    Serial.print(" mm | Left: ");
    Serial.print(left, 0);

    Serial.print(" mm | Right: ");
    Serial.print(right, 0);

    Serial.print(" mm | Walls Close: ");
    Serial.print(bothWallsClose ? "YES" : "NO");

    Serial.print(" | Steering: ");
    Serial.print(steer);

    Serial.print(" | Throttle: ");
    Serial.println(throttle);
  }

  delay(30);
}
