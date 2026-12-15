// SPDX-License-Identifier: CERN-OHL-S-2.0
// The firmware logic on the Mac, with a pretend board, driven through stdin and stdout.
// Compile with -DARM_BOARD=0 (joints 1-3) or 1 (joints 4-6). Joint numbers below are 1..6.
// Lines starting "@" steer the pretend world; every other line is a command to the firmware.
//   @ms N            let N milliseconds pass
//   @switch J POS    joint J's switch is triggered at physical position POS and beyond, homeward
//   @at J POS        put joint J physically at POS
//   @wiring J 1|-1   -1: joint J's motor is wired backwards
//   @estop 0|1       release or press the emergency stop
//   @where           the physical positions, counted from the pulses the board received
//   @servo           the last gripper angle sent to board B (-1: none). Tool lines are only noted.
#include <iostream>
#include <string>

#include "faze4_arm/core.h"

struct Fake : arm::Board {
  long at[arm::JOINTS] = {0};
  long switch_at[arm::JOINTS] = {0};
  bool forward[arm::JOINTS] = {false};
  bool estop = false, on = false;
  int wiring[arm::JOINTS] = {1, 1, 1};
  void pulse(int j) override { if (on) at[j] += forward[j] ? wiring[j] : -wiring[j]; }
  void direction(int j, bool f) override { forward[j] = f; }
  void enable(bool value) override { on = value; }
  bool limit_active(int j) override {
    return arm::HOME_FORWARD[arm::FIRST + j] ? at[j] >= switch_at[j] : at[j] <= switch_at[j];
  }
  bool estop_active() override { return estop; }
};

int main() {
  Fake board;
  for (int j = 0; j < arm::JOINTS; j++) board.switch_at[j] = arm::HOME_POSITION[arm::FIRST + j];
  arm::Controller controller(board);
  uint32_t now = 4294000000u;  // start near the 32-bit wrap, so the tests cross it
  controller.tick(now);
  std::string line;
  long servo = -1;
  while (std::getline(std::cin, line)) {
    long a = 0, b = 0;
    if (!line.empty() && line[0] == '@') {
      if (sscanf(line.c_str(), "@ms %ld", &a) == 1) {
        for (long i = 0; i < a * 10; i++) controller.tick(now += 100);
      } else if (sscanf(line.c_str(), "@switch %ld %ld", &a, &b) == 2) board.switch_at[a - 1 - arm::FIRST] = b;
      else if (sscanf(line.c_str(), "@at %ld %ld", &a, &b) == 2) board.at[a - 1 - arm::FIRST] = b;
      else if (sscanf(line.c_str(), "@wiring %ld %ld", &a, &b) == 2) board.wiring[a - 1 - arm::FIRST] = (int)b;
      else if (sscanf(line.c_str(), "@estop %ld", &a) == 1) { board.estop = a != 0; controller.tick(now += 50); }
      if (line == "@servo") std::cout << "OK " << servo << std::endl;
      else if (line == "@where") {
        std::cout << "OK " << board.at[0];
        for (int j = 1; j < arm::JOINTS; j++) std::cout << ',' << board.at[j];
        std::cout << std::endl;
      } else std::cout << "OK" << std::endl;
      continue;
    }
    if (arm::FIRST == 3 && (sscanf(line.c_str(), "S %ld", &servo) == 1 || line == "SOFF" || line == "TOFF")) {
      std::cout << "OK" << std::endl;
      continue;
    }
    char reply[110];
    controller.command(line.c_str(), reply, sizeof reply);
    std::cout << reply << std::endl;
  }
}
