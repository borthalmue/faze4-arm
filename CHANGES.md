# What was changed from Faze4 (13 December 2026)

14 December 2026: the wooden electronics box was replaced by a printed base that the arm's main base bolts
onto, and a wire plan was added.

The starting point is Faze4's `STL_V2.zip` from https://github.com/Source-Robotics/Faze4-Robotic-arm

**None of these changed parts has been assembled or tested.** Sizes in mm, in each part's own coordinates.

| File | Change |
| --- | --- |
| Forearm main case - wide motor plug | motor socket notch 10 x 5 made 18 x 10 (x 29.5..47.5, y 26.5..36.5, z 0..18) |
| Wrist cover - cable exit wide | cable slot added, 16 x 7.5 |
| Elbow lid - plug window | window through the end wall for the joint 4 motor plug (x 71.5..88.5, y 70.9..90.9, z 81..88) |
| Wire harness - wide bore | base exit bore 16 made 18 |
| Forearm wires lid - from Faze4 model | the lid file in the download is a copy of the upper arm lid; this one was taken from Faze4's assembled model |
| Tool plate - universal | new part for the joint 6 output |
| camera_plate, claw_plate | new, optional tool mounts (source: `mounts.py`) |
| all other STL files | Faze4's parts unchanged in shape; some are turned to the printing direction |

The firmware, the wiring drawings, the printed base, the wire plan and the parts list are new, written for this build
around Faze4's mechanical design. The wrist parts, firmware and base have not been tried on hardware.

Faze4 assembly manual, step 3 (page 39) shows a 35 x 47 x 7 bearing where the part takes 50 x 65 x 7.
Buy 9 of 50 x 65 x 7.
