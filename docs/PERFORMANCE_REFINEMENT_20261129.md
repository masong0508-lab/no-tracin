# Rendering and steering refinement — November 29, 2026

This pass continues the complete recovered game from main `46e2b977904cd31cf5c93abd698d747acd611132`. It corrects the demonstrated leftward pull and residual yaw, accelerates exact full-detail drawing, improves banked horizon pixels and restores visible Airborne terrain that the previous group cap omitted. Source is published directly to main under the user's standing instruction, with no new pull request or history rewrite.

## Steering and physics

The soft-body tyre solver applied wheel impulses sequentially with the left side first on every tick. Later wheels saw the earlier wheel's correction, creating a persistent side preference. Alternating the first side within each axle, using the existing simulation step, retains the sequential solver and front-axle order without adding a steering offset, new save state or a different simulation rate.

The 240-tick, flat-course throttle regression across four cardinal headings improves from 33.42–37.49 world units left to 0.62–1.86 units absolute lateral movement. Mirrored steering still turns the car; it is not a forced heading lock. Actual mGBA Big Forest Free Run, with the wheel centered for 152 race ticks, improves from 42.52 units left over 596.08 forward to 2.03 left over 599.00 forward. Both cartridge runs remain grounded without a collision.

Integer yaw damping also retained a small rate after release. Signed arithmetic now rounds symmetrically and the final damping step reaches zero. All six host left/right ground-profile cases settle at zero. In the cartridge Arcade check, opposite pulses settle to equal opposite headings and zero yaw through the measured 50-tick settled interval; the previous left pulse retained a negative one-unit yaw. Fresh-boot replays of the controller input reproduce every measured sample.

The production replay format and runtime tuning values are unchanged. All 72 stock-engine/street-tyre assisted loop cases retain their original physical acceptance bounds. Corrected trajectories required steering-only recalibration for 49 host controllers and ten of the 18 timed-boost witnesses. A single rollover input stage ends eight ticks earlier; the revised trace passes on both old and new solvers. Original controllers and failure traces are retained privately. Actual cartridge cockpit and roof tests pass with the previous release's controller settings: a supported inverted apex, upright exit with four loaded wheels, all 17 source sections and no loop reset; roof contact recovers to the source spawn after 158 distinct supported race ticks.

This does not prove perfectly straight motion under every configuration. All 144 host map/handling/motion observations (11 linked courses plus a flat city substitute, each with four handling and three motion settings) remain grounded with neutral wheels and no collision or boundary block, but one Deluxe course with the alternate RD Classic motion combination still shows 10.35 world units rightward after 120 ticks. The corrected general side bias and this remaining mode-specific deviation are separate findings.

## Rendering and graphics

The exact Remaster span walker is the same 292 bytes of ARM instructions as before, moved into initialized IWRAM. Its dedicated subsection can still be discarded in builds that do not use it. All 10,240 ARM pixel and boundary-guard comparisons pass. Integrated static IWRAM ends at `0x03007898`, leaving 616 bytes before the unchanged `0x03007B00` guard. EWRAM ends at `0x0203EECC`, below the dedicated 4 KiB system stack.

Banked Remaster horizons now classify both pixels at the crossing of a packed pair. The independent oracle found 4,535 mismatched pixels across 150 old frames and zero after correction. Compact Remaster and the three legacy styles retain their paired-pixel behavior, checked in 300 control frames. Geometry, colors and original fill patterns remain intact.

The native Hard/Race Drivin' road pipeline reuses two shared exact Q4 vertex transforms between compatible adjacent triangles. It preserves both faces' attributes, culling, clipping, source order and queue reservation; incompatible pairs or pairs with only one surviving candidate retain the old single-face route. Complete queue and framebuffer comparisons match across 2,584 sampled views and all four rendering profiles. The native fallback path performs 32.27–32.73% fewer vertex transforms in the measured source-road samples. This count describes that operation, not whole-game FPS.

Airborne retains the nearest 56 visible groups and submits additional eligible groups only while the original 640-face queue has room. The temporary candidate storage remains 224 bytes and no persistent buffer is added. All 2,634 sampled terrain outputs match the uncapped candidate reference under the same face limit. Fifteen baseline images omitted visible pixels, including live/replay views in banks 1 and 3; the largest witness gains 220 terrain pixels.

The adaptive distance controller uses queue headroom after the original near set, so supplemental terrain cannot by itself cause a false occupancy-triggered range cut. Timing still includes the entire draw and flush under the original work limits. Seventy-two six-bank Guided/RAW comparisons cover full queues, two false-shrink witnesses, two blocked-growth witnesses and 18 genuine primary-pressure cases. Independent review adds 2,016 matching comparisons with shaded terrain and edge overlays in three graphics styles.

## Actual emulator performance

These are complete Integrated release comparisons in mGBA 0.10.5. Each course uses identical controller inputs: a fresh start, 240 neutral settling video frames and 760 video frames holding throttle, normal simulation speed, Remaster, Fine Dots and the Full range option. The table sums rendered frames within each family.

| Family | Previous release | New release | Change |
| --- | ---: | ---: | ---: |
| Five Deluxe courses | 368 | 427 | +16.03% |
| Three native driving courses | 212 | 246 | +16.04% |
| Six Airborne environments | 728 | 809 | +11.13% |

Thirteen of fourteen windows improve; Speed & Stunt is unchanged at 54 frames (4.24 emulated FPS). Super Stunt rises from 5.97 to 8.09 emulated FPS. All six Airborne banks improve. Both releases execute 684 emulator commands with zero errors, warnings or stderr output. The sampled start/end effective range matches for all courses; these samples do not bound the range between those points.

These full releases differ in steering and simulation progress, so their final vehicle poses and workloads can differ. A separate controlled span-relocation experiment holds instructions, queue contents and framebuffer pixels constant and independently confirms the main Deluxe gain. The figures are emulator windows, not physical GBA measurements or whole-course average rates. Selected native cockpit and Airborne captures are retained with their camera/pose metadata; moving screenshots are not represented as exact-camera pixel comparisons.

## Preservation and verification

All 67 locked private inputs are unchanged; both full builds pass the 142 linked asset/state-size guards and 50 required feature-symbol checks. Integrated contains all 11 driving courses and six Airborne environments. Classic retains all 11 driving courses. Garages, vehicles, source starts, traffic, animations, replay, soundtrack and cow assets remain present. The original 15,561,776 soundtrack bytes and 48,072 linked cow bytes match the preceding release exactly. No private assets or full cartridges are published to GitHub.

| Cartridge | Bytes | SHA-256 |
| --- | ---: | --- |
| Performance Integrated | 31,673,916 | `12f8ea5c49f402ece370025ef1a22c3783c4d2bfbf62da82cecef7e228c75f1c` |
| Performance Classic | 29,987,028 | `2b8c8f433880ba23b21d3339b711f19e52406348c139067a67955678bc766872` |

Both use LLVM 17.0.6. The public standard cartridge is separately built without private inputs using GNU ARM 14.2.1. The preceding Integrated source rebuilt byte-for-byte to its original hash after restoration, establishing the comparison baseline. All 4,252 prior recovery payloads were verified before work. After this pass, all 4,250 restored private files (578,059,184 bytes) still match their original hashes; prior releases remain untouched.

The complete private suite passes all 266 tests with no skips. The source-only suite passes with 87 explicitly skipped private-input tests. Both builds pass 11 checked ARM course runs each, and Integrated passes all six Airborne launch/landing/recovery/reentry scenarios. The reviewed deepest native paired-road replay/clipping chain leaves 664 bytes of the 4 KiB system stack; observed ARM smoke headroom is at least 1,264 bytes and Airborne headroom is 1,272 bytes. These observed paths do not exhaust every possible stack path.

Both complete mGBA audio suites pass menu stereo, engine/mute isolation, manual replay play/pause/resume, native cow waveform and SOUND OFF checks. They execute 1,622 emulator commands with zero errors or warnings. The cow controller now follows the source start's half of the initial straight through traffic; the six original fork/final-approach waypoints and every audio/geometry acceptance limit are unchanged. This steering-only adjustment also passes on both prior cartridges. Final cow PCM correlations are 0.994849 and 0.996317 in both channels for Integrated and Classic respectively; muted samples are all zero and paired entry positions match exactly.

Two earlier full-suite attempts exposed missing Python dependencies in the newly restored environment (first NetworkX, then scikit-image). The final run imports all exact versions declared in `requirements-codex.txt` and passes. Failed runs and controller diagnostics remain in the private evidence. Final source/CI identities and delivery status are recorded in `performance-release.json`; the exact-head GitHub jobs are checked after the direct main update.

## Deliberate follow-up

A separate edge-concentrated Airborne landing probe found 21 false face admissions, 25 misses and 39 whole-bank contact disagreements among 5,815 constructed crossings. Those counts are not ordinary gameplay frequencies. Exact rational face membership alone can still yield an unsupported Q8-rounded output contact. No speculative tolerance, snap or collision change was shipped. Continue by defining the earliest valid representable-contact contract, then validate it against original six-bank flight paths.

The recovery package includes the new ROMs, matching ELFs and link maps, previous releases, private inputs, reports, controller traces, screenshots, audio and exact identities. Its restore script creates a fresh checkout pinned to the recorded GitHub commit and refuses existing destinations, including dangling symlinks. Current source and history remain in GitHub. `CODEX_START.md` contains the rebuild commands.
