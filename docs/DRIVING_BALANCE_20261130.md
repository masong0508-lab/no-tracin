# Driving balance refinement — November 30, 2026

Continues the complete Native Projection release at 5a0f413922be97aeb77e46667ee39766b58faa7b. Tested implementation checkpoint: 285f8cab99948f0b626b4fe687677d6f1d816e47. No course, original asset, replay layout, game speed, spring coefficient, friction envelope, or original donor numerical branch was removed or retuned.

## Steering and tyre contact

The adapted Deluxe chassis using RD Classic motion used a signed arithmetic shift in the donor yaw request: a short negative input could have a larger wheel-lock request than its mirrored positive input. The new Deluxe-only adapter rounds the magnitude of the quarter-step request and coasting/braking assist, then restores the sign. First nonzero demand is at magnitude two in either direction. The exact native RD contact adapter, donor steering ramp and native transmission functions remain available and unchanged. At the outer driving-control entry, simultaneous left and right cancel, rather than secretly choosing one direction. Separate Airborne controls are unchanged.

The Deluxe lateral slip stop force now rounds signed magnitudes equally. The prior floor shift rounded the negative impulse away from zero, so opposing slips with equal magnitude could differ by one fixed-point unit. Existing contact order, wheel load, force limits and friction-circle calculations remain. Other chassis retain the previous lateral rounding.

Matched host tests use the actual private map loader and chassis, all five Deluxe maps, all three classes, stock tuning and each of the three motion/four handling combinations. After 60 settling ticks, 120 throttle ticks:

| Neutral result, 180 configurations | Native Projection | Driving Balance |
| --- | ---: | ---: |
| Mean absolute lateral motion (world units) | 0.727669 | 0.787652 |
| Maximum absolute lateral motion | 4.914063 | 4.210938 |
| Sand Park, Formula, RD Classic/Soft-Body lateral motion | +4.914063 | +2.855469 |
| Sand Park, Formula, RD Classic/Soft-Body heading change (Q16 angle units) | +64 | 0 |
| Grounded, zero-hit, zero-boundary-block traces | 180 | 180 |

The mean residual drift increases slightly. Two other rounded-force experiments were rejected after comparing the complete configuration matrix. Do not characterize this as a universal drift reduction or introduce heading locks or steering offsets.

A separate matrix drives a ten-tick left or right pulse after 20 throttle ticks, then releases steering, for each map/class with RD Classic motion and Soft-Body handling. Across 15 mirrored pairs, average absolute sum of the two heading changes falls from 460.8 to 34.1333 Q16 units, and average absolute sum of the two lateral offsets falls from 24.5578 to 2.0307 world units. Mean difference in peak wheel angles falls from 9 to 0. Grounded/no-hit/no-boundary traces improve from 28/30 to 30/30. These are source-map witnesses, not all possible trajectories or a claim of exact reflected geometry.

Actual mGBA controller-only Sand Park Free Run uses Formula, RD Classic/Soft-Body, settled source grid and 120 measured throttle ticks, with short steering pulses selected by observed simulation age. These are distinct from the host map-reset pose:

| End state | Previous | Updated |
| --- | ---: | ---: |
| Left pulse heading delta | -448 | -384 |
| Right pulse heading delta | +192 | +320 |
| Absolute paired heading discrepancy | 256 | 64 |
| Centered lateral displacement | +0.15625 | -1.28125 |

All six emulator runs remain grounded, return to zero steer, and have no hits or emulator diagnostics. The actual-grid neutral result worsens: do not hide it. Residual fixed-point drift needs further investigation. No physical GBA handling or timing measurement.

## Ordinary automatic shift control

The non-donor automatic gearbox now honors the existing 8-tick upshift and 4-tick downshift intervals before accepting another gear change. Reverse motion selects reverse independently of throttle, preventing a fast backwards slide from requesting a forward upshift. During a shift, the running RPM target cannot dip below idle; the integer smoother reaches its target instead of hanging a few RPM short. Gear-top tables and longitudinal driving force are unchanged. This corrects transmission state, RPM and shift feedback, not a new manual or torque-coupled transmission. The donor RD Classic drivetrain retains its original automatic/manual reference arithmetic; the game still uses its existing automatic adapter. The opposing-steering and overlapping-shift tests both failed before implementation and pass afterward.

## Release checks

The complete private test discovery ran in isolated per-module processes: 296 tests pass with no skips. Six standalone script-only test modules contain zero discoverable unittest cases (exit code 5 when run alone); they are not counted as tests. The original steering/drivetrain donor scripts were also executed directly: 404 direct source steering cases, 1,829 donor table words, 20,000 supported drivetrain reference comparisons, and 12,000 original-CPU drivetrain comparisons (1,761,650 instructions). All pass.

All 72 assisted native loop combinations, the 144 live-options/SRAM cases, both private variants' 11 checked ARM course probes, and six Airborne launch/land/explicit recovery/reentry probes pass. Observed system-stack headroom is at least 1,224 bytes in the checked paths. The original replay and exact landing tests remain. No new full-course or hardware FPS claim.

The actual audio suite passes on both cartridges (stereo menu/title, engine isolation, mute, replay and cow PCM). Integrated uses the prior successful two-video-frame steering feedback route, not the four-frame original route; Classic uses the original route. Both match cow entry and pre-entry pose traces between audio settings exactly. Linked-waveform correlation is 0.997542 Integrated, 0.997129 Classic, both channels; original silence and state thresholds remain.

Both complete ROMs were incrementally rebuilt from the previously verified Native Projection object sets using the same Swift LLVM 17.0.0 flags. Every changed production translation unit (car, softbody, rd_classic) was recompiled; the header change adds only a declaration. All unchanged objects were retained in separate fresh output directories. All 67 locked private inputs, 16 donor/auxiliary inputs, 142 protected linked-size/state checks and 50 required feature checks pass. No memory guard was relaxed.

| Cartridge | Bytes | SHA-256 |
| --- | ---: | --- |
| Driving Balance Integrated | 31,683,868 | 8fe57186e93e725f5e82c6853f33f27a1f8ac47da42b478a8449867f80b308e9 |
| Driving Balance Classic | 29,992,576 | 96c9b27f19270859a3d03888566294d5fa32bbf7191ca44489591f7b6b59eff6 |
| Standard custom-course (local public build) | 366,044 | 694f5504e933480db8c872f65a1a4de6adfffeb39965d6069a82b284656bfd5a |

Integrated static IWRAM ends at 0x0300785C, EWRAM at 0x0203EECC; Classic at 0x0300780C and 0x0203EE7C. The unchanged stack guards pass. The standard root binary in Git history is historical; use the current exact-head CI artifact or rebuild it, not that file, and do not mistake the standard cartridge for a complete private release.

The complete Integrated game retains 11 driving courses and six Airborne environments, Classic all 11 driving courses. All previous recovered materials remain in the preceding private recovery archive. The Driving Balance recovery package includes that archive intact, a new exact-source snapshot, ROMs, matching linked files, test evidence and safe restoration instructions. Future work: resolve residual drift without forcing headings, complete steered course routes, and improve native rendering/map accuracy. Maintain direct-to-main history and retain every prior release.
