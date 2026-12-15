// SPDX-License-Identifier: CERN-OHL-S-2.0
// Which Uno pin goes where. The same on both boards. Joint arrays list joints 1 to 6.
// D0 and D1 are left for USB. D13 is left empty: the Uno flashes it while starting up.
// Board B's tool pins (D2, D3, D5, D6, D9, A0) are in tool.h.
#pragma once

const int STEP_PIN[3] = {4, 7, 8};
const int DIR_PIN[3] = {10, 11, 12};
const int LIMIT_PIN[3] = {A1, A2, A3};
const int ESTOP_PIN = A4;

// flip if a joint runs backwards
const bool INVERT_DIR[6] = {false, false, false, false, false, false};
// level when the switch or sensor is triggered. Micro and roller switches wired normally-closed to
// ground read HIGH when pressed (or when a wire breaks); sensors behind an optocoupler read LOW.
const int LIMIT_ACTIVE[6] = {LOW, HIGH, HIGH, HIGH, HIGH, LOW};

// Homing moves the arm by itself. Its angles and directions in config.h are guesses that
// could drive the arm into the desk. Measure them, correct config.h, then set 1.
// While 0, HOME is refused; JOG still works, so motors can be tested.
#ifndef HOMING_CHECKED
#define HOMING_CHECKED 0
#endif
