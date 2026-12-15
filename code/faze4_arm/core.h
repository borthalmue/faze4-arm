// SPDX-License-Identifier: CERN-OHL-S-2.0
// The arm firmware's logic, with no board-specific code, so the Mac can compile and test it.
// Two Arduino Unos run it: board A moves joints 1-3, board B moves joints 4-6 (ARM_BOARD 0 or 1).
// Positions are whole step pulses from the zero pose. Nothing here has run on hardware.
//
// Written for an 8-bit Uno: all fractions are float (its "double" is no bigger), and a running move
// needs only a little float work and whole-number sums on each pass.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"

#ifndef ARM_BOARD
#define ARM_BOARD 0
#endif

namespace arm {

const int FIRST = ARM_BOARD * JOINTS;   // this board's first joint, counted 0..5
const int JOG_SPEED = 200;              // pulses a second, for bench tests
const uint32_t TRACK_TIMEOUT_US = 250000;  // following: no new target for this long, come to a halt
const uint32_t TRACK_STEP_US = 5000;       // how often the following speeds are worked out

// What the logic needs from the board (or from the fake one on the Mac). Joints are 0..2 here.
struct Board {
  virtual void pulse(int joint) = 0;                 // one step pulse
  virtual void direction(int joint, bool forward) = 0;
  virtual void enable(bool on) = 0;                  // all drivers
  virtual bool limit_active(int joint) = 0;          // home switch or sensor
  virtual bool estop_active() = 0;
  virtual bool homing_allowed() { return true; }
};

enum State { IDLE, MOVING, HOMING, JOGGING, ESTOP, FAULT, TRACKING };
enum Seek { TOWARD, AWAY, CREEP };

class Controller {
 public:
  explicit Controller(Board &board) : board_(board) {
    // A joint that fell behind (the board was busy) catches up at no more than 1.5 times its top speed.
    for (int j = 0; j < JOINTS; j++) gap_[j] = (uint32_t)(1e6f / (1.5f * MAX_SPEED[FIRST + j]));
  }

  bool busy() const { return state_ == MOVING || state_ == HOMING || state_ == JOGGING || state_ == TRACKING; }

  // Call as often as possible with the microsecond clock.
  void tick(uint32_t now) {
    uint32_t dt = started_ ? now - last_tick_ : 0;   // unsigned: survives the clock wrapping
    last_tick_ = now;
    started_ = true;
    if (board_.estop_active()) {                     // power is cut by hardware: position is lost
      if (state_ != ESTOP) { state_ = ESTOP; homed_ = 0; staged_ = false; enabled_ = false; board_.enable(false); }
      return;
    }
    if ((state_ == MOVING && !bench_) || state_ == HOMING) {  // jog and spin are bounded: no Mac needed
      since_line_ += dt;
      if (since_line_ > LINK_TIMEOUT_US && !stopping_) { link_lost_ = true; begin_stop(); }
    }
    if (state_ == MOVING) advance_move(dt);
    else if (state_ == HOMING) advance_home(dt);
    else if (state_ == JOGGING) advance_jog(dt);
    else if (state_ == TRACKING) advance_track(dt);
  }

  // Handle one command line; always writes one reply starting "OK" or "ERR".
  void command(const char *line, char *reply, size_t size) {
    since_line_ = 0;
    char word[12] = {0};
    int used = 0;
    if (sscanf(line, "%11s %n", word, &used) < 1) { snprintf(reply, size, "ERR empty"); return; }
    const char *rest = line + used;
    if (!strcmp(word, "PING")) snprintf(reply, size, "OK faze4 2 %c", 'A' + ARM_BOARD);
    else if (!strcmp(word, "STATUS")) status(reply, size);
    else if (!strcmp(word, "STOP")) { staged_ = false; if (busy()) begin_stop(); ok(reply, size); }
    else if (!strcmp(word, "CLEAR")) {
      if (board_.estop_active()) snprintf(reply, size, "ERR estop is still pressed");
      else { if (state_ == ESTOP || state_ == FAULT) state_ = IDLE; fault_ = "none"; ok(reply, size); }
    } else if (state_ == ESTOP) snprintf(reply, size, "ERR estop: release it, then CLEAR");
    else if (state_ == FAULT) snprintf(reply, size, "ERR fault %s: CLEAR first", fault_);
    else if (!strcmp(word, "TRACK")) track(rest, reply, size);
    else if (state_ != IDLE) snprintf(reply, size, "ERR busy");
    else if (!strcmp(word, "ENABLE")) {
      enabled_ = atoi(rest) != 0;
      staged_ = false;
      if (!enabled_) homed_ = 0;                     // a loose arm can move: home again
      board_.enable(enabled_);
      ok(reply, size);
    } else if (!enabled_) snprintf(reply, size, "ERR motors are off: ENABLE 1");
    else if (!strcmp(word, "INVERT")) {            // joints wired backwards: one bit each
      if (busy() || homed_) snprintf(reply, size, "ERR INVERT only when stopped and not homed");
      else { invert_ = (uint8_t)atol(rest); ok(reply, size); }
    }
    else if (!strcmp(word, "HOME")) start_home(rest, reply, size);
    else if (!strcmp(word, "JOG")) start_jog(rest, reply, size);
    else if (!strcmp(word, "MOVE")) stage_move(rest, reply, size);
    else if (!strcmp(word, "GO")) go(reply, size);
    else if (!strcmp(word, "SPIN")) spin(rest, reply, size);
    else snprintf(reply, size, "ERR unknown command");
  }

 private:
  static const uint32_t ONE = 1UL << 24;             // a whole move, as a whole number

  Board &board_;
  State state_ = IDLE;
  const char *fault_ = "none";
  bool enabled_ = false, started_ = false, stopping_ = false, link_lost_ = false, staged_ = false, bench_ = false;
  uint8_t homed_ = 0;
  uint8_t invert_ = 0;
  void turn(int j, bool forward) { board_.direction(j, forward != (bool)(invert_ >> j & 1)); }
  uint32_t last_tick_ = 0, since_line_ = 0, step_wait_ = 0, stop_time_ = 0;
  long position_[JOINTS] = {0}, from_[JOINTS] = {0}, delta_[JOINTS] = {0}, target_[JOINTS] = {0};
  uint32_t gap_[JOINTS] = {0}, last_step_[JOINTS] = {0};
  uint32_t move_time_ = 0, move_length_ = 0;
  float per_us_ = 0;
  int home_joint_ = 0;
  Seek seek_ = TOWARD;
  long travelled_ = 0, released_ = 0, jog_left_ = 0;
  float speed_[JOINTS] = {0}, brake_[JOINTS] = {0};
  uint32_t rate_[JOINTS] = {0}, phase_[JOINTS] = {0}, track_wait_ = 0, track_quiet_ = 0;
  bool forward_[JOINTS] = {false};

  static void ok(char *reply, size_t size) { snprintf(reply, size, "OK"); }

  void status(char *reply, size_t size) {
    static const char *names[] = {"idle", "moving", "homing", "jogging", "estop", "fault", "tracking"};
    int limits = 0;
    for (int j = 0; j < JOINTS; j++) limits |= board_.limit_active(j) ? 1 << j : 0;
    snprintf(reply, size, "OK state=%s fault=%s enabled=%d homed=%d limits=%d pos=%ld,%ld,%ld",
             names[state_], fault_, enabled_ ? 1 : 0, homed_, limits, position_[0], position_[1], position_[2]);
  }

  void step(int joint, bool forward) {
    board_.pulse(joint);
    position_[joint] += forward ? 1 : -1;
  }

  void begin_stop() {
    if (state_ == TRACKING) { if (!stopping_) begin_track_stop(); return; }
    if (!stopping_) { stopping_ = true; stop_time_ = 0; }
  }

  void fail(const char *why) {
    state_ = FAULT;
    fault_ = why;
    stopping_ = false;
  }

  void finish() {
    state_ = IDLE;
    stopping_ = false;
    if (link_lost_) { link_lost_ = false; fail("link"); }
  }

  // The joint number in a command (1..6) as this board's 0..2, or -1.
  static int local(long number) {
    long joint = number - 1 - FIRST;
    return joint >= 0 && joint < JOINTS ? (int)joint : -1;
  }

  // ----- moving: every joint follows the same speed-up, cruise, slow-down shape -----
  // MOVE only checks and remembers; GO starts. So one board refusing never leaves the other moving.
  void stage_move(const char *rest, char *reply, size_t size) {
    long target[JOINTS];
    long milliseconds;
    staged_ = false;
    if (sscanf(rest, "%ld %ld %ld %ld", &target[0], &target[1], &target[2], &milliseconds) != JOINTS + 1) {
      snprintf(reply, size, "ERR need three positions and a time in ms");
      return;
    }
    if (homed_ != (1 << JOINTS) - 1) { snprintf(reply, size, "ERR not homed"); return; }
    for (int j = 0; j < JOINTS; j++) {
      int n = FIRST + j;
      if (target[j] < LOWER[n] || target[j] > UPPER[n]) {
        snprintf(reply, size, "ERR joint %d outside its limits", n + 1);
        return;
      }
    }
    if (!possible(target, milliseconds, reply, size)) return;
    staged_ = true;
    ok(reply, size);
  }

  // Checks the time and speeds of a move from here, and remembers it.
  bool possible(const long *target, long milliseconds, char *reply, size_t size) {
    if (milliseconds < 1 || milliseconds > 600000) { snprintf(reply, size, "ERR bad time"); return false; }
    float seconds = milliseconds / 1000.0f;
    for (int j = 0; j < JOINTS; j++) {
      int n = FIRST + j;
      float distance = labs(target[j] - position_[j]);
      float peak = distance / (seconds * (1.0f - RAMP));
      if (peak > MAX_SPEED[n] * 1.001f || peak / (seconds * RAMP) > MAX_ACCEL[n] * 1.001f) {
        snprintf(reply, size, "ERR joint %d too fast", n + 1);
        return false;
      }
    }
    for (int j = 0; j < JOINTS; j++) target_[j] = target[j];
    move_length_ = (uint32_t)milliseconds * 1000UL;
    return true;
  }

  // Bench test of a real move before anything is homed: all three motors turn once, together.
  void spin(const char *rest, char *reply, size_t size) {
    staged_ = false;
    if (homed_) { snprintf(reply, size, "ERR a joint is homed: use MOVE"); return; }
    long target[JOINTS];
    for (int j = 0; j < JOINTS; j++) target[j] = position_[j] + JOG_MAX[FIRST + j];
    if (!possible(target, atol(rest), reply, size)) return;
    staged_ = true;
    go(reply, size);
    bench_ = true;
  }

  void go(char *reply, size_t size) {
    if (!staged_) { snprintf(reply, size, "ERR nothing to go to: MOVE first"); return; }
    staged_ = false;
    bench_ = false;
    for (int j = 0; j < JOINTS; j++) {
      from_[j] = position_[j];
      delta_[j] = target_[j] - position_[j];
      last_step_[j] = last_tick_ - gap_[j];
      if (delta_[j] != 0) turn(j, delta_[j] > 0);
    }
    move_time_ = 0;
    per_us_ = 1.0f / move_length_;
    stopping_ = false;
    state_ = MOVING;
    ok(reply, size);
  }

  // Share of the move done after share t of its time: constant acceleration at both ends.
  static float shape(float t) {
    const float top = 1.0f / (1.0f - RAMP);
    if (t < RAMP) return t * t * (0.5f * top / RAMP);
    if (t > 1.0f - RAMP) return 1.0f - (1.0f - t) * (1.0f - t) * (0.5f * top / RAMP);
    return top * (t - 0.5f * RAMP);
  }

  void advance_move(uint32_t dt) {
    if (stopping_) {                                 // let the move's own clock run down to a halt
      stop_time_ += dt;
      if (stop_time_ >= STOP_US) { finish(); return; }
      dt = (uint32_t)(dt * (1.0f - (float)stop_time_ / STOP_US));
    }
    move_time_ += dt;
    bool done = move_time_ >= move_length_;
    uint32_t share = done ? ONE : (uint32_t)(shape(move_time_ * per_us_) * (float)ONE);
    if (share > ONE) share = ONE;
    bool behind = false;
    for (int j = 0; j < JOINTS; j++) {
      uint32_t whole = (uint32_t)labs(delta_[j]);    // under 65536 pulses, so none of this overflows
      uint32_t gone = (whole * (share >> 8) + ((whole * (share & 0xff)) >> 8) + 0x8000UL) >> 16;
      long wanted = from_[j] + (delta_[j] < 0 ? -(long)gone : (long)gone);
      if (wanted != position_[j]) {
        if (last_tick_ - last_step_[j] >= gap_[j]) {
          step(j, wanted > position_[j]);            // at most one pulse a pass
          last_step_[j] = last_tick_;
        }
        behind = behind || wanted != position_[j];
      }
    }
    if (done && !behind) finish();
  }

  // ----- following: each TRACK line gives a new target; speed and acceleration stay within limits -----
  void track(const char *rest, char *reply, size_t size) {
    long target[JOINTS];
    if (!enabled_) { snprintf(reply, size, "ERR motors are off: ENABLE 1"); return; }
    if (state_ != IDLE && state_ != TRACKING) { snprintf(reply, size, "ERR busy"); return; }
    if (state_ == TRACKING && stopping_) { snprintf(reply, size, "ERR stopping"); return; }
    if (sscanf(rest, "%ld %ld %ld", &target[0], &target[1], &target[2]) != JOINTS) {
      snprintf(reply, size, "ERR need three positions");
      return;
    }
    if (homed_ != (1 << JOINTS) - 1) { snprintf(reply, size, "ERR not homed"); return; }
    for (int j = 0; j < JOINTS; j++) {
      int n = FIRST + j;
      if (target[j] < LOWER[n] || target[j] > UPPER[n]) {
        snprintf(reply, size, "ERR joint %d outside its limits", n + 1);
        return;
      }
    }
    for (int j = 0; j < JOINTS; j++) target_[j] = target[j];
    if (state_ != TRACKING) {
      for (int j = 0; j < JOINTS; j++) {
        speed_[j] = 0;
        rate_[j] = 0;
        phase_[j] = 0;
        forward_[j] = true;
        turn(j, true);
      }
      track_wait_ = TRACK_STEP_US;
      stopping_ = false;
      staged_ = false;
      state_ = TRACKING;
    }
    track_quiet_ = 0;
    snprintf(reply, size, "OK %ld,%ld,%ld", position_[0], position_[1], position_[2]);
  }

  void begin_track_stop() {                        // halt within STOP_US, however fast it was going
    for (int j = 0; j < JOINTS; j++) {
      float needed = fabsf(speed_[j]) / (STOP_US * 1e-6f);
      brake_[j] = needed > MAX_ACCEL[FIRST + j] ? needed : MAX_ACCEL[FIRST + j];
    }
    stopping_ = true;
  }

  void plan_track(float seconds) {
    bool still = true;
    for (int j = 0; j < JOINTS; j++) {
      int n = FIRST + j;
      float error = (float)(target_[j] - position_[j]);
      float limit = MAX_ACCEL[n], wanted = 0;
      if (stopping_) limit = brake_[j];
      else if (error != 0) {
        wanted = sqrtf(1.6f * limit * fabsf(error));   // slow enough to stop on the target
        if (wanted > MAX_SPEED[n]) wanted = MAX_SPEED[n];
        if (error < 0) wanted = -wanted;
      }
      float change = wanted - speed_[j], most = limit * seconds;
      if (change > most) change = most;
      if (change < -most) change = -most;
      speed_[j] += change;
      if (error == 0 && fabsf(speed_[j]) <= most) speed_[j] = 0;
      bool forward = speed_[j] > 0 || (speed_[j] == 0 && forward_[j]);
      if (forward != forward_[j]) {
        forward_[j] = forward;
        phase_[j] = 0;
        turn(j, forward);
      }
      rate_[j] = (uint32_t)(fabsf(speed_[j]) * 1000.0f);   // thousandths of a pulse a second
      if (speed_[j] != 0) still = false;
    }
    if (stopping_ && still) finish();
  }

  void advance_track(uint32_t dt) {
    track_quiet_ += dt;
    if (track_quiet_ > TRACK_TIMEOUT_US && !stopping_) begin_track_stop();
    track_wait_ += dt;
    if (track_wait_ >= TRACK_STEP_US) {
      plan_track(track_wait_ > 4 * TRACK_STEP_US ? 4e-6f * TRACK_STEP_US : track_wait_ * 1e-6f);
      track_wait_ = 0;
      if (state_ != TRACKING) return;
    }
    if (dt > 1000) dt = 1000;                      // a long pass does not turn into a burst
    for (int j = 0; j < JOINTS; j++) {
      int n = FIRST + j;
      phase_[j] += rate_[j] * dt;
      if (phase_[j] < 1000000000UL) continue;      // one pulse's worth
      phase_[j] -= 1000000000UL;
      if (!stopping_ && position_[j] == target_[j] && rate_[j] < 40000UL) continue;
      if (forward_[j] ? position_[j] >= UPPER[n] : position_[j] <= LOWER[n]) continue;
      step(j, forward_[j]);
    }
  }

  // ----- jog: a few slow pulses on one joint that has not been homed, for bench tests -----
  void start_jog(const char *rest, char *reply, size_t size) {
    long number = 0, pulses = 0;
    if (sscanf(rest, "%ld %ld", &number, &pulses) != 2 || local(number) < 0) {
      snprintf(reply, size, "ERR JOG joint pulses, joint %d to %d", FIRST + 1, FIRST + JOINTS);
      return;
    }
    int j = local(number);
    if (homed_ & (1 << j)) { snprintf(reply, size, "ERR joint is homed: use MOVE"); return; }
    if (pulses == 0 || labs(pulses) > JOG_MAX[FIRST + j]) {
      snprintf(reply, size, "ERR at most %ld pulses", JOG_MAX[FIRST + j]);
      return;
    }
    home_joint_ = j;
    jog_left_ = pulses;
    step_wait_ = 0;
    staged_ = false;
    stopping_ = false;
    turn(j, pulses > 0);
    state_ = JOGGING;
    ok(reply, size);
  }

  void advance_jog(uint32_t dt) {
    if (stopping_) { finish(); return; }
    step_wait_ += dt;
    if (step_wait_ < 1000000UL / JOG_SPEED) return;
    step_wait_ = 0;
    bool forward = jog_left_ > 0;
    step(home_joint_, forward);
    jog_left_ += forward ? -1 : 1;
    if (jog_left_ == 0) finish();
  }

  // ----- homing: to the switch, off it, then back slowly -----
  void start_home(const char *rest, char *reply, size_t size) {
    int joint = local(atol(rest));
    if (joint < 0) { snprintf(reply, size, "ERR joint %d to %d", FIRST + 1, FIRST + JOINTS); return; }
    if (!board_.homing_allowed()) { snprintf(reply, size, "ERR homing is off: see pins.h"); return; }
    home_joint_ = joint;
    homed_ &= ~(1 << joint);
    staged_ = false;
    seek_ = board_.limit_active(joint) ? AWAY : TOWARD;
    travelled_ = released_ = 0;
    step_wait_ = 0;
    stopping_ = false;
    turn(joint, seek_ == TOWARD ? HOME_FORWARD[FIRST + joint] : !HOME_FORWARD[FIRST + joint]);
    state_ = HOMING;
    ok(reply, size);
  }

  void advance_home(uint32_t dt) {
    int j = home_joint_, n = FIRST + j;
    if (stopping_) { finish(); return; }             // homing is slow: stop at once
    step_wait_ += dt;
    uint32_t period = (uint32_t)(1e6f / (seek_ == CREEP ? HOME_SPEED[n] / 4.0f : HOME_SPEED[n]));
    if (step_wait_ < period) return;
    step_wait_ = 0;
    bool active = board_.limit_active(j);
    if (seek_ == TOWARD && active) {
      seek_ = AWAY;
      released_ = 0;
      turn(j, !HOME_FORWARD[n]);
      return;
    }
    if (seek_ == AWAY) {
      if (!active) released_++;
      if (released_ > BACK_OFF[n]) {
        seek_ = CREEP;
        turn(j, HOME_FORWARD[n]);
        return;
      }
    }
    if (seek_ == CREEP && active) {
      position_[j] = HOME_POSITION[n];
      homed_ |= 1 << j;
      finish();
      return;
    }
    // A switch that never triggers (broken wire, wrong direction) must not drive the joint into its end.
    if (++travelled_ > (UPPER[n] - LOWER[n]) * 5 / 4) { fail("home_switch_not_found"); return; }
    bool forward = seek_ == AWAY ? !HOME_FORWARD[n] : HOME_FORWARD[n];
    step(j, forward);
  }
};

}  // namespace arm
