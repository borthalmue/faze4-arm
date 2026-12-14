// SPDX-License-Identifier: CERN-OHL-S-2.0
// The tool end, on board B: the same commands as tool-end/tool_controller, with TOFF for "all off"
// (STOP belongs to the arm, and stopping the arm must not drop what the tool is holding).
//   S <0-180>  SOFF  OUT <1|2> <0-255>  IN  TOFF
#pragma once
#include <Servo.h>

const int SERVO_PIN = 9;
const int OUT_PIN[] = {5, 6};  // PWM pins, each to a MOSFET gate
const int IN_PIN[] = {2, 3};   // switches to ground
const int SENSE_PIN = A0;

Servo servo;

void tool_off() {
  for (int i = 0; i < 2; i++) analogWrite(OUT_PIN[i], 0);
  servo.detach();
}

void tool_setup() {
  for (int i = 0; i < 2; i++) {
    pinMode(OUT_PIN[i], OUTPUT);
    pinMode(IN_PIN[i], INPUT_PULLUP);
  }
  tool_off();
}

// True if the line was a tool command; the reply is then written.
bool tool_command(const char *line, char *reply, size_t size) {
  long a, b;
  char extra;
  if (!strcmp(line, "IN")) {
    snprintf(reply, size, "OK d1=%d d2=%d a=%d", digitalRead(IN_PIN[0]) == LOW,
             digitalRead(IN_PIN[1]) == LOW, analogRead(SENSE_PIN));
  } else if (!strcmp(line, "SOFF")) {
    servo.detach();
    snprintf(reply, size, "OK");
  } else if (!strcmp(line, "TOFF")) {
    tool_off();
    snprintf(reply, size, "OK");
  } else if (!strncmp(line, "S ", 2)) {
    if (sscanf(line + 2, "%ld %c", &a, &extra) == 1 && a >= 0 && a <= 180) {
      if (!servo.attached()) servo.attach(SERVO_PIN);
      servo.write((int)a);
      snprintf(reply, size, "OK");
    } else snprintf(reply, size, "ERR");
  } else if (!strncmp(line, "OUT ", 4)) {
    if (sscanf(line + 4, "%ld %ld %c", &a, &b, &extra) == 2 && a >= 1 && a <= 2 && b >= 0 && b <= 255) {
      analogWrite(OUT_PIN[a - 1], (int)b);
      snprintf(reply, size, "OK");
    } else snprintf(reply, size, "ERR");
  } else return false;
  return true;
}
