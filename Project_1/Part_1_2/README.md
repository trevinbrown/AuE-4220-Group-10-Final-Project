# Project 1.2 — Two-sensor ultrasonic Kalman fusion

**Sketch:** `project_1_2_fusion/project_1_2_fusion.ino`

Uses Front 1 (TRIG D13, ECHO D12) and Front 2 (TRIG D2, ECHO D3), with the convergence LED on D6.

Both front sensors use separate experimentally fitted calibration equations and measured echo-time variance curves documented in [ULTRASONIC_CALIBRATION.txt](../../Documentation/ULTRASONIC_CALIBRATION.txt). The filter combines calibrated **distance** observations with a one-dimensional Kalman update. A per-sensor regression-fit residual allowance is added to measurement noise when calculating Kalman measurement variance.

**Arduino Uno:** 115200 baud. Place the target in front of both sensors before resetting. Output in grading mode (DEBUG_MODE = 0) is:
```text
START
<distance_mm (2 decimals)>, <filtered_distance_variance_mm2 (2 decimals)>
...
<elapsed_milliseconds>
```

A median of three initial readings reduces the impact of a transient echo. The sketch can keep reporting using one valid sensor, but convergence requires repeated accepted measurements **from both front sensors**, after which it flashes D6 and stops output. This helps troubleshoot the earlier START-only condition; a missing or misaligned sensor still prevents two-sensor convergence.

To troubleshoot, temporarily set `#define DEBUG_MODE 1` in the sketch to see individual sensor readings. **Restore to 0 before grading** to preserve the required output format.

**Status:** Source committed and checked in a host-side C++/Arduino API simulation (including normal operation and a missing-sensor scenario). The final Arduino Uno compilation, live two-sensor behavior, actual convergence accuracy, and LED operation still require physical validation. The code has not been demonstrated on the group's vehicle yet.

For the full grading requirements see [REQUIREMENTS.md](../../Documentation/REQUIREMENTS.md).
