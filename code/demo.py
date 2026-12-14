#!/usr/bin/env python3
# SPDX-License-Identifier: CERN-OHL-S-2.0
"""Runs the arm firmware on your computer with a pretend arm. No Arduino or motors needed.

    python3 demo.py

It compiles host_sim.cpp (the same logic the two Unos run) twice, once per board, then pings,
homes, moves and emergency-stops the pretend arm. It needs Python 3 and a C++ compiler
(Mac: xcode-select --install. Linux: g++. Windows: g++ from MinGW-w64).

This is a test of the logic only. None of it has run on a real board or motor.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent


class Board:
    """One pretend Uno: lines go in, one reply comes back for each."""

    def __init__(self, folder, number, compiler):
        program = Path(folder) / f"board{number}.exe"
        subprocess.run([compiler, "-std=c++17", "-O2", f"-DARM_BOARD={number}",
                        str(HERE / "host_sim.cpp"), "-o", str(program)], check=True)
        self.name = "AB"[number]
        self.process = subprocess.Popen([str(program)], stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, text=True)

    def ask(self, line, show=True):
        self.process.stdin.write(line + "\n")
        self.process.stdin.flush()
        reply = self.process.stdout.readline().strip()
        if show and not line.startswith("@"):
            print(f"  {self.name} < {line:<28} > {reply}")
        return reply

    def close(self):
        self.process.stdin.close()
        self.process.wait()


def wait_until_idle(boards):
    """Keep asking, as the computer must: a board stops by itself after 0.5 s of silence."""
    for _ in range(6000):
        for board in boards:
            board.ask("@ms 100")               # pretend time passes
        replies = [board.ask("STATUS", show=False) for board in boards]
        if not any(word in reply for reply in replies
                   for word in ("state=moving", "state=homing")):
            return
    sys.exit("the arm never stopped")


def main():
    compiler = shutil.which("c++") or shutil.which("clang++") or shutil.which("g++")
    if not compiler:
        sys.exit("No C++ compiler found. See the notes at the top of this file.")
    with tempfile.TemporaryDirectory() as folder:
        a, b = boards = [Board(folder, n, compiler) for n in (0, 1)]

        print("1. Which board is which")
        a.ask("PING")
        b.ask("PING")

        print("2. Turn on. A move is refused until the arm has found its switches")
        for board in boards:
            board.ask("ENABLE 1")
        a.ask("MOVE 0 0 0 1000")

        print("3. Homing, wrist first")
        # Put each pretend joint a few degrees away from its switch. These are step pulses.
        for joint, start in ((1, 444), (2, -10320), (3, -1601), (4, 52), (5, -1174), (6, 86)):
            boards[(joint - 1) // 3].ask(f"@at {joint} {start}")
        for joint in (4, 5, 6, 3, 2, 1):
            board = boards[(joint - 1) // 3]
            board.ask(f"HOME {joint}")
            wait_until_idle([board])
        a.ask("STATUS")
        b.ask("STATUS")

        print("4. A move on all six joints. Both boards check it, then both start")
        a.ask("MOVE 2000 -9000 -1400 8000")   # positions of joints 1-3, then milliseconds
        b.ask("MOVE 500 -900 800 8000")       # joints 4-6
        a.ask("GO")
        b.ask("GO")
        wait_until_idle(boards)
        a.ask("STATUS")
        b.ask("STATUS")

        print("5. Emergency stop: the position is forgotten")
        for board in boards:
            board.ask("@estop 1")
        a.ask("STATUS")
        a.ask("CLEAR")
        for board in boards:
            board.ask("@estop 0")
            board.ask("CLEAR")

        for board in boards:
            board.close()


if __name__ == "__main__":
    main()
