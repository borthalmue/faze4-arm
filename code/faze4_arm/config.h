// SPDX-License-Identifier: CERN-OHL-S-2.0
// Limits, speeds and homing values in step pulses. Home angles and directions are guesses:
// measure them on the built arm before turning homing on (see SETUP.md).
#pragma once
namespace arm {
const int JOINTS = 3;                       // on each board
const float RAMP = 0.25f;
const uint32_t LINK_TIMEOUT_US = 500000;   // no word from the Mac for this long while moving: stop
const uint32_t STOP_US = 200000;           // time taken to come to a halt
const long LOWER[6] = {-18889, -11400, -1833, -2303, -1283, -3731};
const long JOG_MAX[6] = {1600, 1600, 400, 400, 400, 400};
const long UPPER[6] = {18889, 11400, 1333, 2303, 1283, 3731};
const float MAX_SPEED[6] = {714.3, 714.3, 714.3, 714.3, 1000.0, 1000.0};
const float MAX_ACCEL[6] = {1111.1, 960.0, 666.7, 1053.0, 1222.2, 1705.8};
const float HOME_SPEED[6] = {285.7, 285.7, 285.7, 285.7, 400.0, 400.0};
const long HOME_POSITION[6] = {0, -10800, -1667, 0, -1222, 0};
const long BACK_OFF[6] = {222, 240, 33, 26, 24, 43};
const bool HOME_FORWARD[6] = {false, false, false, false, false, false};
}  // namespace arm
