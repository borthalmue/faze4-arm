// SPDX-License-Identifier: CERN-OHL-S-2.0
// Faze4 arm firmware for two Arduino Uno R3 boards: the board-specific half. The logic is in core.h.
// NOT TESTED ON HARDWARE. Read SETUP.md before uploading.

// CHANGE THIS ONE LINE between the two uploads:
#ifndef ARM_BOARD
#define ARM_BOARD 0   // 0 = board A (joints 1, 2, 3)    1 = board B (joints 4, 5, 6 and the tool)
#endif

#include <Arduino.h>

#include "core.h"
#include "pins.h"
#if ARM_BOARD == 1
#include "tool.h"
#endif

struct Pins : arm::Board {
  void pulse(int j) override {
    digitalWrite(STEP_PIN[j], HIGH);
    delayMicroseconds(5);
    digitalWrite(STEP_PIN[j], LOW);
  }
  void direction(int j, bool forward) override {
    digitalWrite(DIR_PIN[j], forward != INVERT_DIR[arm::FIRST + j] ? HIGH : LOW);
    delayMicroseconds(10);
  }
  // The drivers' ENA terminals are left unwired, so they hold whenever they have power: the arm
  // cannot be dropped by a reset or a command. To let a joint go, switch the motor supply off.
  void enable(bool) override {}
  bool limit_active(int j) override { return digitalRead(LIMIT_PIN[j]) == LIMIT_ACTIVE[arm::FIRST + j]; }
  bool estop_active() override { return digitalRead(ESTOP_PIN) == HIGH; }
  bool homing_allowed() override { return HOMING_CHECKED; }
} board;

arm::Controller controller(board);
char line[64];
size_t length = 0;
bool too_long = false;
char reply[112];
size_t sent = 0, waiting = 0;   // how much of the reply has gone, and how much there is
uint32_t worst_us = 0;          // longest pass of loop() while a motor was moving

// Sending is done a few bytes a pass: a blocking print would hold up the step pulses.
void send_some() {
  while (sent < waiting && Serial.availableForWrite() > 0) Serial.write(reply[sent++]);
}

void answer() {
  if (!strcmp(line, "TIMING")) {
    snprintf(reply, sizeof reply - 2, "OK worst_us=%lu", (unsigned long)worst_us);
    worst_us = 0;
  }
#if ARM_BOARD == 1
  else if (tool_command(line, reply, sizeof reply - 2)) {}
#endif
  else controller.command(line, reply, sizeof reply - 2);
  strcat(reply, "\r\n");
  sent = 0;
  waiting = strlen(reply);
}

void setup() {
  for (int j = 0; j < arm::JOINTS; j++) {
    pinMode(STEP_PIN[j], OUTPUT);
    pinMode(DIR_PIN[j], OUTPUT);
    pinMode(LIMIT_PIN[j], INPUT_PULLUP);
  }
  // E-stop sense contact is closed to ground while released: a broken wire reads as pressed.
  pinMode(ESTOP_PIN, INPUT_PULLUP);
#if ARM_BOARD == 1
  tool_setup();
#endif
  Serial.begin(115200);
}

void loop() {
  uint32_t now = micros();
  bool timed = controller.busy();
  controller.tick(now);
  send_some();
  while (sent >= waiting && Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (too_long) { strcpy(reply, "ERR line too long\r\n"); sent = 0; waiting = strlen(reply); }
      else if (length) { line[length] = 0; answer(); }
      length = 0;
      too_long = false;
    } else if (length < sizeof line - 1) line[length++] = c;
    else too_long = true;
  }
  if (timed && micros() - now > worst_us) worst_us = micros() - now;
}
