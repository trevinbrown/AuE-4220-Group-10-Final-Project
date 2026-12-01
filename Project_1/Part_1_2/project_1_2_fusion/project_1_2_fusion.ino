/*
  AuE 4220 - Project 1.2: two-sensor ultrasonic Kalman fusion

  Front 1 HC-SR04: TRIG D13, ECHO D12
  Front 2 HC-SR04: TRIG D2,  ECHO D3
  External LED:      D6 -> 220-330 ohm resistor -> LED (+); LED (-) -> GND
  Both sensors use Arduino 5V and GND. Arduino Uno, 115200 baud.

  Calibration source: Documentation/ULTRASONIC_CALIBRATION.txt (2026-12-01)
  Each sensor has its own experimentally fitted echo-time-to-distance
  equation and distance-dependent measured echo-time noise variance.

  Grading mode output (DEBUG_MODE = 0):
    START
    <filtered distance mm>, <filtered distance variance mm^2>
    ...
    <elapsed time in milliseconds>

  Reset the Arduino between target distances. Keep both front sensors
  pointed at the same flat target and aligned at a common reference plane.
*/

#include <math.h>

#define DEBUG_MODE 0  // Set to 1 for troubleshooting ONLY; restore 0 for grading.

const byte NUM_SENSORS = 2;
const byte TRIG_PIN[NUM_SENSORS] = {13, 2};
const byte ECHO_PIN[NUM_SENSORS] = {12, 3};
const byte LED_PIN = 6;

const unsigned long ECHO_TIMEOUT_US = 12000UL;
const unsigned long BETWEEN_PINGS_MS = 60UL; // Reduces cross-talk.
const float MIN_VALID_DISTANCE_MM = 160.0f;   // Margin around 200-mm test minimum.
const float MAX_VALID_DISTANCE_MM = 1650.0f;  // Margin around 1500-mm test maximum.

// d_mm = SLOPE[sensor] * echo_time_us + OFFSET_MM[sensor]
const float SLOPE[NUM_SENSORS] = {
  0.175599522f,   // Front 1: independently measured
  0.175191808f    // Front 2: independently measured
};
const float OFFSET_MM[NUM_SENSORS] = {
   0.535558f,     // Front 1
  10.500271f      // Front 2
};

// Experimentally measured mean echo times [us] and echo-time variances [us^2].
// R is interpolated between the six measured calibration distances.
const byte CAL_POINTS = 6;
const float CAL_TIME_US[NUM_SENSORS][CAL_POINTS] = {
  {1154.79f, 1686.03f, 2827.44f, 4261.37f, 5733.98f, 8520.89f}, // F1
  {1114.95f, 1699.48f, 2731.69f, 4156.40f, 5674.94f, 8522.05f}  // F2
};
const float CAL_VARIANCE_US2[NUM_SENSORS][CAL_POINTS] = {
  {120.53f, 237.48f, 666.98f, 721.59f, 724.96f, 722.71f}, // F1
  {102.07f, 254.66f, 698.78f, 723.96f, 802.70f, 765.73f}  // F2
};

// RMS residuals of each sensor's six-point linear calibration [mm].
// Used as a pragmatic model-uncertainty allowance in addition to ping noise.
// These are fit residuals, NOT proof that systematic errors average away.
const float FIT_RMSE_MM[NUM_SENSORS] = {4.04172f, 8.00031f};

// One-dimensional stationary-target Kalman filter.
// State x: fused target distance [mm]. Covariance P: distance variance [mm^2].
const float PROCESS_Q_MM2_PER_CYCLE = 0.25f;
const float MAX_SENSOR_DISAGREEMENT_MM = 80.0f;
const float MIN_INNOVATION_GATE_MM = 60.0f;
const float CONVERGED_VARIANCE_MM2 = 5.0f;
const float CONVERGED_CHANGE_MM = 1.5f;
const byte STABLE_PAIRS_REQUIRED = 4;
const byte STARTUP_SAMPLES = 3;

unsigned long startMillis = 0;
bool finished = false;
bool initialized = false;
float fusedDistanceMm = 0.0f;
float fusedVarianceMm2 = 0.0f;
float previousDistanceMm = 0.0f;
byte stablePairs = 0;

float startupTime[NUM_SENSORS][STARTUP_SAMPLES];
byte startupCount[NUM_SENSORS] = {0, 0};

struct Measurement {
  bool valid;
  float echoUs;
  float distanceMm;
  float varianceMm2;
};

float median3(float a, float b, float c) {
  if (a > b) { const float t = a; a = b; b = t; }
  if (b > c) { const float t = b; b = c; c = t; }
  if (a > b) { const float t = a; a = b; b = t; }
  return b;
}

float timeVariance(byte sensor, float echoUs) {
  if (echoUs <= CAL_TIME_US[sensor][0])
    return CAL_VARIANCE_US2[sensor][0];

  if (echoUs >= CAL_TIME_US[sensor][CAL_POINTS - 1])
    return CAL_VARIANCE_US2[sensor][CAL_POINTS - 1];

  for (byte j = 0; j < CAL_POINTS - 1; j++) {
    if (echoUs <= CAL_TIME_US[sensor][j + 1]) {
      const float fraction =
        (echoUs - CAL_TIME_US[sensor][j]) /
        (CAL_TIME_US[sensor][j + 1] - CAL_TIME_US[sensor][j]);
      return CAL_VARIANCE_US2[sensor][j] + fraction *
        (CAL_VARIANCE_US2[sensor][j + 1] - CAL_VARIANCE_US2[sensor][j]);
    }
  }
  return CAL_VARIANCE_US2[sensor][CAL_POINTS - 1];
}

float measurementVariance(byte sensor, float echoUs) {
  const float slope = SLOPE[sensor];
  const float timeNoiseMm2 = slope * slope * timeVariance(sensor, echoUs);
  const float fitAllowanceMm2 = FIT_RMSE_MM[sensor] * FIT_RMSE_MM[sensor];
  return timeNoiseMm2 + fitAllowanceMm2;
}

Measurement readSensor(byte sensor) {
  Measurement m;
  m.valid = false;
  m.echoUs = 0.0f;
  m.distanceMm = 0.0f;
  m.varianceMm2 = 0.0f;

  digitalWrite(TRIG_PIN[sensor], LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN[sensor], HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN[sensor], LOW);

  const unsigned long t = pulseIn(ECHO_PIN[sensor], HIGH, ECHO_TIMEOUT_US);
  if (t == 0UL) return m;

  const float distance = SLOPE[sensor] * (float)t + OFFSET_MM[sensor];
  if (distance < MIN_VALID_DISTANCE_MM || distance > MAX_VALID_DISTANCE_MM)
    return m;

  m.valid = true;
  m.echoUs = (float)t;
  m.distanceMm = distance;
  m.varianceMm2 = measurementVariance(sensor, m.echoUs);
  return m;
}

void kalmanUpdate(const Measurement &m) {
  const float gain = fusedVarianceMm2 / (fusedVarianceMm2 + m.varianceMm2);
  fusedDistanceMm += gain * (m.distanceMm - fusedDistanceMm);
  fusedVarianceMm2 *= (1.0f - gain);
}

void printEstimate() {
  Serial.print(fusedDistanceMm, 2);
  Serial.print(F(", "));
  Serial.println(fusedVarianceMm2, 2); // DISTANCE variance [mm^2]
}

void indicateConvergenceAndFinish() {
  finished = true;
  const unsigned long elapsedMs = millis() - startMillis;
  for (byte i = 0; i < 3; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(90);
    digitalWrite(LED_PIN, LOW);
    delay(90);
  }
  Serial.println(elapsedMs); // Last output: elapsed ms ONLY.
}

void setup() {
  for (byte i = 0; i < NUM_SENSORS; i++) {
    pinMode(TRIG_PIN[i], OUTPUT);
    pinMode(ECHO_PIN[i], INPUT);
    digitalWrite(TRIG_PIN[i], LOW);
  }
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  Serial.begin(115200);
  Serial.println(F("START"));
  startMillis = millis();
}

void loop() {
  if (finished) return;

  Measurement m[NUM_SENSORS];
  m[0] = readSensor(0);
  delay(BETWEEN_PINGS_MS);
  m[1] = readSensor(1);
  delay(BETWEEN_PINGS_MS);

#if DEBUG_MODE
  Serial.print(F("DEBUG F1: "));
  if (m[0].valid) Serial.print(m[0].distanceMm, 1);
  else Serial.print(F("INVALID"));
  Serial.print(F(" | F2: "));
  if (m[1].valid) Serial.println(m[1].distanceMm, 1);
  else Serial.println(F("INVALID"));
#endif

  if (!initialized) {
    for (byte i = 0; i < NUM_SENSORS; i++) {
      if (m[i].valid && startupCount[i] < STARTUP_SAMPLES)
        startupTime[i][startupCount[i]++] = m[i].echoUs;
    }

    const bool ready0 = (startupCount[0] >= STARTUP_SAMPLES);
    const bool ready1 = (startupCount[1] >= STARTUP_SAMPLES);
    if (!ready0 && !ready1) return;

    // Use the median of three echoes to reject an isolated startup spike.
    // When both sensors are ready, fuse BOTH medians using inverse variance.
    const byte first = ready0 ? 0 : 1;
    const float tFirst = median3(startupTime[first][0],
                                 startupTime[first][1],
                                 startupTime[first][2]);
    fusedDistanceMm = SLOPE[first] * tFirst + OFFSET_MM[first];
    fusedVarianceMm2 = measurementVariance(first, tFirst);

    if (ready0 && ready1) {
      const float tOther = median3(startupTime[1][0],
                                   startupTime[1][1],
                                   startupTime[1][2]);
      const float otherDistance = SLOPE[1] * tOther + OFFSET_MM[1];
      const float otherVariance = measurementVariance(1, tOther);
      if (fabsf(otherDistance - fusedDistanceMm) <= MAX_SENSOR_DISAGREEMENT_MM) {
        Measurement other;
        other.valid = true;
        other.echoUs = tOther;
        other.distanceMm = otherDistance;
        other.varianceMm2 = otherVariance;
        kalmanUpdate(other);
      }
    }

    initialized = true;
    previousDistanceMm = fusedDistanceMm;
    printEstimate(); // Still prints if just one sensor initially responds.
    return;
  }

  bool accepted[NUM_SENSORS] = {false, false};
  const bool pairAgrees = m[0].valid && m[1].valid &&
    fabsf(m[0].distanceMm - m[1].distanceMm) <= MAX_SENSOR_DISAGREEMENT_MM;

  // Predict once per two-sensor acquisition cycle.
  fusedVarianceMm2 += PROCESS_Q_MM2_PER_CYCLE;
  for (byte i = 0; i < NUM_SENSORS; i++) {
    if (!m[i].valid) continue;

    // A gross false echo cannot drag the filter far from its prior estimate.
    const float gate = 6.0f * sqrtf(fusedVarianceMm2 + m[i].varianceMm2);
    const float allowedDifference = (gate > MIN_INNOVATION_GATE_MM) ?
                                     gate : MIN_INNOVATION_GATE_MM;
    if (fabsf(m[i].distanceMm - fusedDistanceMm) > allowedDifference)
      continue;

    // If two sensors see different surfaces, do not combine the pair.
    // The closer-to-prediction sensor can still keep the estimate updated.
    if (!pairAgrees && m[1 - i].valid &&
        fabsf(m[i].distanceMm - fusedDistanceMm) >
        fabsf(m[1 - i].distanceMm - fusedDistanceMm))
      continue;

    kalmanUpdate(m[i]);
    accepted[i] = true;
  }

  if (!accepted[0] && !accepted[1]) {
    stablePairs = 0;
    return;
  }

  printEstimate();

  // Converge ONLY after a run of good pairs incorporating BOTH sensors.
  if (accepted[0] && accepted[1] && pairAgrees &&
      fusedVarianceMm2 <= CONVERGED_VARIANCE_MM2 &&
      fabsf(fusedDistanceMm - previousDistanceMm) <= CONVERGED_CHANGE_MM) {
    if (stablePairs < STABLE_PAIRS_REQUIRED) stablePairs++;
  } else {
    stablePairs = 0;
  }
  previousDistanceMm = fusedDistanceMm;

  if (stablePairs >= STABLE_PAIRS_REQUIRED)
    indicateConvergenceAndFinish();
}
