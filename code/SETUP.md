# Running the arm on two Arduino Unos

**Nothing here has been built, wired or loaded onto a real Uno.** The motion logic runs compiled on a
computer (`demo.py`); the code has not been compiled for a Uno. Expect to fix something on first contact.

## What runs where

| Board | Label it | Does |
| --- | --- | --- |
| Uno 1 | **A** | Joints 1, 2, 3 (base, shoulder, elbow) |
| Uno 2 | **B** | Joints 4, 5, 6 (wrist) and the tool on the end |

Each board has its own USB cable to the computer. This is for the **Uno R3** (ATmega328P).

## Pins (the same motor pins on both boards)

| Uno pin | Board A | Board B | Goes to |
| --- | --- | --- | --- |
| D4 | J1 STEP | J4 STEP | driver PUL+ |
| D7 | J2 STEP | J5 STEP | driver PUL+ |
| D8 | J3 STEP | J6 STEP | driver PUL+ |
| D10 | J1 DIR | J4 DIR | driver DIR+ |
| D11 | J2 DIR | J5 DIR | driver DIR+ |
| D12 | J3 DIR | J6 DIR | driver DIR+ |
| GND | all | all | every driver's PUL- and DIR- |
| A1 | J1 sensor | J4 switch | |
| A2 | J2 switches | J5 switch | |
| A3 | J3 switch | J6 sensor | |
| A4 | E-stop sense | E-stop sense | one contact to both boards, other side to GND |
| D0, D1, D13 | leave empty | leave empty | used by USB and start-up |

Driver ENA+ and ENA-: leave unconnected. To loosen a joint, support the arm and switch motor power off.

Board B's tool pins: D9 servo signal, D5 and D6 MOSFET gates, D2 and D3 switches to GND, A0 analog
sensor. The servo gets its own 5 V supply (never the Uno's 5V pin), with the grounds joined.

## Drivers and motors

Set each driver's current to **your motor's rating** and its microstep switches to the last column,
or angles will be wrong.

| Joint | Designer's peak current | Supply | Pulses per motor turn |
| --- | --- | --- | --- |
| 1 | 2.7 A (the listed 1.5 A motor: set about 1.7 A peak) | 24 V | 1600 |
| 2 | 2.7 A | 36 V | 1600 |
| 3 | 2.2 A | 24 V | 400 |
| 4 | 1.2 A | 24 V | 400 |
| 5 | 1.2 A | 24 V | 400 |
| 6 | 0.7 A | 24 V | 400 |

Find each motor's coil pairs with a meter. Never plug or unplug a motor while its driver is powered.

## Emergency stop: it must cut BOTH motor supplies

Use two DC relays with 24 V coils.

| Connect | To |
| --- | --- |
| 24 V supply + | E-stop contact 1 (NC), then both relay coils side by side, then 24 V ground |
| 24 V supply + | relay 1 contact (NO), then + of the drivers for joints 1, 3, 4, 5, 6 |
| 36 V supply + | relay 2 contact (NO), then + of the joint 2 driver |
| Each relay coil | a diode across it, striped end to the + side |
| A4 on both Unos | E-stop contact 2 (NC), then GND |

- The button needs two NC contacts. A "1 NO + 1 NC" button is not enough.
- Relay contacts must be rated for DC at the supply's voltage and current. Both poles go in series.
- Before connecting motors, press the button and check with a meter that both relay outputs fall to 0 V.
- **Cutting power lets the arm fall.** There are no brakes. Keep hands out from under it.
- **Mains wiring can kill.** The supplies and power inlet have bare mains terminals. A qualified adult
  must wire them.

## Switches and sensors

Micro switches (joints 2 to 5): COM and **NC** contacts between the Uno pin and GND, so a broken wire
reads as pressed. Joint 2's two switches go in series.

Inductive sensors (joints 1 and 6) run on 24 V. **Never connect 24 V or their output straight to a
Uno.** Put a PC817 optocoupler between them (see the wiring PDF).

## Load each board

1. Install the Arduino IDE from arduino.cc.
2. Open `faze4_arm/faze4_arm.ino`. Tools > Board > Arduino Uno. Plug in only board A.
3. Check the line near the top says `#define ARM_BOARD 0`. Press Upload.
4. Unplug A, plug in B, change the line to `#define ARM_BOARD 1`, press Upload.
5. Label the boards A and B.

## First test: boards alone, no motor power

Temporarily connect A4 to GND with a jumper on each board. Open the Serial Monitor at **115200**,
line ending "Newline".

| Type | A should answer | B should answer |
| --- | --- | --- |
| `PING` | `OK faze4 2 A` | `OK faze4 2 B` |
| `STATUS` | `state=idle ...` | `state=idle ...` |
| pull the A4 jumper, `STATUS` | `state=estop` | same |
| refit it, `CLEAR`, `ENABLE 1` | `OK`, `OK` | same |
| `SPIN 4000`, wait 5 s, `TIMING` | `OK worst_us=...` | same |

`worst_us` should be under 500. If it is higher, lower the speeds in `config.h` before going on.

## Second test: one motor on the bench

Wire one driver and motor (joint 1 is D4 and D10 on board A). Tape a flag on the shaft.

| Type | Expect |
| --- | --- |
| `ENABLE 1` then `JOG 1 1600` | one turn in 8 s (joints 3 to 6: use 400) |
| `JOG 1 -1600` | one turn back |
| `STOP` during a jog | stops at once |
| `JOG 1 1600`, press the E-stop | stops, power cut, `STATUS` says `estop` |

## Before homing the built arm

Homing is **switched off** (`HOMING_CHECKED 0` in `pins.h`), because the switch angles and directions
in `config.h` are guesses that could drive the arm into the desk.

1. Use `JOG` on each joint, with the arm supported, to find which way is positive. Change `INVERT_DIR`
   in `pins.h` if needed.
2. Measure where each switch triggers and correct `HOME_POSITION` and `HOME_FORWARD` in `config.h`
   (positions are step pulses from the straight-up zero pose). Check `LOWER` and `UPPER` too.
3. Set `HOMING_CHECKED 1`, upload both boards again, keep a hand on the E-stop.

## Not included

There is no finished program on the computer side for driving real boards. It would send the commands
`demo.py` shows, keep asking for `STATUS` while the arm moves (each board stops after 0.5 s of silence),
and send `STOP` to both boards if either refuses or goes quiet. Running moves are not checked against
the switches, and there are no encoders, so a skipped step goes unnoticed until the next homing.
