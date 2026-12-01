#include <Servo.h>

Servo esc;

void setup() {
  esc.attach(11);                // ESC signal connected to pin 11
  esc.writeMicroseconds(1500);   // Neutral throttle
  delay(1000);                   // Allow ESC to arm
}

void loop() {
  esc.writeMicroseconds(1700);   // Forward
  delay(2000);

  esc.writeMicroseconds(1500);   // Brake/neutral
  delay(2000);

  esc.writeMicroseconds(1300);   // Reverse
  delay(2000);

  esc.writeMicroseconds(1500);   // Brake/neutral
  delay(2000);
}