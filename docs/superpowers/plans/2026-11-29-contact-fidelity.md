# Contact Fidelity and Rendering Efficiency Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Correct proven residual suspension and Airborne landing defects, and reduce measured full-detail rendering cost while preserving the complete game.

**Architecture:** Extend the existing native suspension prepass to Deluxe native rigs, certify exact finite-face crossings and their stored Q8 contact poses, and relocate a small exact raster loop only after a matched performance comparison. Keep the current C/ARM engine and all original inputs.

**Tech Stack:** C, ARM7TDMI assembly, Python host tests, LLVM 17.0.6 full builds, GNU ARM standard build, mGBA 0.10.5.

**Spec:** `docs/superpowers/specs/2026-11-29-contact-fidelity-design.md`

## Global Constraints

- Preserve all 67 locked private inputs, 142 linked-size guards and 50 required feature symbols.
- Preserve 11 driving courses, six Integrated Airborne environments, garages, vehicles, source starts, source traffic, music, replay and prior releases.
- Keep the 32 MiB ROM limit, `__bss_end <= 0x03007B00`, `__ewram_end <= 0x0203F000` and dedicated 4 KiB system stack. Do not relax guards.
- Preserve source geometry, fill patterns, palettes, draw distance, queue capacity, simulation speed, spring/grip/engine parameters and physical regression acceptance limits.
- Original assets, complete ROMs and private evidence remain private. Publish implementation and the standard custom-course cartridge to the existing GitHub main without force pushes or new pull requests.

## Review Focus

- Wheel detachment, one-sided contact and pure heave must not create a fictitious anti-roll pair or stale data read.
- Distinct plane crossings within one Q16 time bin must select the actual earliest representable face; shared edges and equal times need deterministic IDs.
- Negative coordinates, exact lattice boundaries, nonconvex/degenerate polygons and extreme signed values need defined arithmetic and supported output.
- The stored Airborne pose must use the returned horizontal contact coordinates and matching height, including reset, replay, edge departure and six-bank recovery.
- The raster relocation must preserve register/stack state, clipping and all final pixels, with enough linked memory and actual runtime stack headroom.

---

### Task 1: Use same-tick axle compression on native Deluxe chassis

**Files:** Modify `src/softbody.c`; create `tests/deluxe_suspension_host.c` and `tests/test_deluxe_suspension.py`. Keep source-derived probes and matrix traces private.

**Interfaces:** Preserve `sb_step`, `car_step`, source contact APIs, runtime tuning and save/replay layouts. Reuse the existing local prepass arrays for native contact, local projection and axle forces. Root alone commits and publishes.

- [x] Add a failing production-suspension pure-heave fixture: equal current left/right compression and equal previous compression must yield equal axle loads when both compress or both extend. Record the failure against unchanged main.
- [x] Extend the existing native synchronous path to a native-scale Deluxe rig. Resolve the same height/grade/kerb contact exactly once per wheel and retain the existing same-tick native RD path. Compute one sign-symmetric axle force from valid paired current compressions. Do not change force coefficients or impulse order.
- [x] Pass heave, unchanged-compression, signed cross-slope, signed grade, missing-wheel and reset/replay controls. Verify conditional builds without native assets and existing physics regressions.
- [x] Reproduce and compare the retained 144 map/motion/handling endpoints, including Highland RD Classic Soft-Body/Arcade. Record every changed and unchanged family and any worsening course; do not hide trajectory changes with modified acceptance thresholds.
- [x] Obtain independent specification and quality review; report precise files, red/green commands, source hashes and remaining limits.

### Task 2: Certify exact and representable Airborne contacts

**Files:** Modify `src/airborne_geometry.c`, `src/airborne_geometry.h` and the `sweep_floor` consumer in `src/airborne_play.c`; create `tests/airborne_contact_host.c`, `tests/airborne_contact_oracle.h` and `tests/test_airborne_contact.py`; update the independent sweep expectation in `tests/airborne_stability_host.c` and its existing Python harness only if needed. Native fixture data stays private.

**Interfaces:** Preserve `air_face_contact` and `air_sweep_contact` signatures. Extend `AirContact` with native horizontal `x` and `y` coordinates; retain `time`, `depth` and `face` meanings. The pure helper uses native integer resolution; the world-state sweep uses the documented native-32 lattice. Keep precise rational time internally for ordering; the public time is floor Q16. Root alone commits and publishes.

- [x] Finish the bounded arithmetic/representation design review using the private diagnosis and independent oracle before production changes. Record the movement, slope and source-geometry bounds and the generic fallback.
- [x] Add failing synthetic regressions for premature rounded-time admission, missed admission, supported stored pose, signed lattice cases, exact endpoints and distinct crossings sharing one Q16 time bin. Demonstrate old failures for existing observable behavior before extending the output fields.
- [x] Implement exact rational face admission and time ordering. Preserve the old horizontal point only when it is a supported corner of the exact containing cell; otherwise choose the nearest supported corner, with lower Y then X on equal distance. Require signed-32 original anchored depth before a candidate corner is eligible, retry other corners after an invalid depth, and reject a face only if no eligible corner exists. Evaluate original anchored depth at the returned point.
- [x] Change `sweep_floor` to consume the certified coordinates with exact source/world conversion. Keep `allow_start`, bounded movement, slope eligibility and above-to-below direction rules; reject misaligned horizontal gameplay endpoints while keeping arbitrary native integer endpoints valid for the pure helper.
- [x] Compare against an independent wider-integer oracle on synthetic convex/nonconvex/degenerate, overflow, order and lattice cases and the retained 5,815 private boundary crossings. Audit all six banks and report any geometric intersection lacking a supported cell corner.
- [x] Pass existing six-bank launch/landing/edge-departure/recovery/reentry and replay checks; verify ARM compilation and stack cost. Obtain independent specification and quality review.

### Task 3: Reduce exact Remaster edge traversal cost

**Files:** Scoped assembly changes in `src/fill.s` or its existing polygon assembly location; focused equivalence/placement checks in the existing raster test harness. Private matched ROM/mGBA measurements remain outside source.

**Interfaces:** Preserve the polygon/span ABI, exact arithmetic, row endpoints and memory writes. Use a separate garbage-collectable IWRAM subsection for a small proven hot loop, with an absolute return that preserves caller state. No extra persistent buffers and no quality or range reduction. Root alone commits and publishes.

- [x] Complete the matched ROM-versus-IWRAM prototype. Record exact code bytes, linked size, unchanged queue/framebuffer hashes, controller input and mGBA cycles/rendered frames.
- [x] **Not selected:** the measured benefit condition failed; do not implement this relocation. If the measured benefit is positive, add the placement regression and watch it fail on the baseline; reuse independent raster output and guard tests before implementing the relocation.
- [x] **Not selected after the failed performance condition.** Relocate only the proven left-edge loop, retaining identical loop arithmetic and output. Verify all rendering modes, clipping, degenerate polygons, odd/even endpoints and guarded pixels.
- [x] Confirm final linked IWRAM/EWRAM/stack margins and review the rejected experiment in the complete change review; no production raster diff requires a separate implementation review. If the matched experiment does not support a benefit, retain its evidence and make no speculative rendering change.

The 32-byte diagnostic relocation passed 68 paired raster comparisons but produced 52 rather than 54 draws in the matched 760-video-frame Speed & Stunt window. No renderer change is included. Its diagnostic ROMs and complete evidence remain private; the complete change review covers this decision.

### Task 4: Integrate, verify, publish and preserve the full release

**Files:** Release report, `AGENTS.md`, `CODEX_START.md`, public standard `notracin.gba`; dated private ROMs, evidence and recovery packaging.

- [x] Review the combined changes and save a recoverable source/evidence checkpoint before long final validation.
- [x] Run `bash dev.sh test`, a public-only suite and standard build; build Integrated and Classic sequentially in fresh directories. Keep all original and prior-release hashes unchanged.
- [x] Run checked ARM maps and all six Airborne cases, actual mGBA native loop/roof and physics witnesses, both complete audio/replay suites and precise ELF/ROM payload checks. Preserve test-controller physical acceptance limits.
- [x] Correct the diagnosed audio-check timing assumption: sample predetermined native race ticks in controller-only, fresh-session preflight and continuous PCM replay. Keep exact full car/race comparisons at both endpoints, bounded waits and explicit missing-tick/reproduction failures. Preserve the C bridge and game code. Add a focused harness regression, obtain review and rerun both complete audio suites.
- [x] Correct the separate cow-control timing divergence: drive both sessions under NO ENGINE to the same outside-trigger staging pose, freeze and verify full car/race state through real pause/options input, then compare NO ENGINE versus SOUND OFF with identical final throttle input and per-video-frame trigger observation. Preserve all spatial, state, reset, waveform and silence acceptance limits and the original failed traces. Add focused staging/controller regression checks and rerun both complete suites.
- [x] Run the unchanged 14-course controller benchmark against the exact Performance release, preserving normal speed, Remaster, Fine Dots and Full range. Separate isolated rendering evidence from physics-dependent full-game timings.
- [x] Complete a fresh whole-change review, fix confirmed blockers and inspect the exact final diff for private-data leakage. Refresh only the public standard cartridge in GitHub.
- [ ] Fetch current main, preserve later commits, publish without force, verify exact remote SHA and successful `gba` and `headless-mgba` checks.
- [ ] Save both fresh full ROMs, combined ROM package and complete private recovery; verify archive hashes, unique safe paths, complete preservation and one fresh restoration. Record exact source/ROM/ELF identities and delivery receipts.

External publication and delivery checkboxes are recorded after execution in the private release metadata and receipts, not asserted prospectively in the source commit.

The original audio check compared equal video-frame counts. On the new Integrated layout, those snapshots held different race ticks (240 versus 243), while the complete car/race state matched exactly at equal native ticks. The prior cartridge happened to reach tick 245 in both sessions. The read-only diagnosis and continuous PCM experiment establish a harness timing correction; they do not justify changing physics or loosening the audio/state acceptance checks.

The next gate exposed a distinct feedback-driver issue: independently piloting the whole cow route under different sound options produced different sampled ticks and then different controller commands, ending 28.6485 units apart. The original Integrated cow audio still matches its linked waveform and the muted route is silent. A shared NO ENGINE prefix, real menu setting change at a verified frozen pose, and common final throttle input yield identical trigger entries on current Integrated, current Classic and prior Integrated without relaxing the five-unit comparison or any audio limit.
