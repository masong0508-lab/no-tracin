# Rendering and Physics Refinement Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** Remove systematic leftward steering bias, speed up full-detail rendering, and restore accurate visible/supporting geometry in native and Airborne levels.

**Architecture:** Keep the current fixed-point GBA engine and original input data. Correct order-dependent tyre impulses and integer yaw damping, move the exact span kernel into existing spare IWRAM, reuse native road transforms, and correct Airborne candidate selection. A separate finite-face landing investigation is retained as an explicitly deferred task.

**Tech Stack:** C, ARM7TDMI assembly, Python host tests, LLVM 17.0.6 full builds, GNU ARM standard build, mGBA 0.10.5.

**Spec:** `docs/superpowers/specs/2026-11-29-rendering-physics-design.md`

## Global Constraints

- Preserve all 67 locked private inputs, 142 linked-size guards and 50 required feature symbols.
- Preserve 11 driving courses, six Integrated Airborne environments, garages, vehicles, source starts, source traffic, music, replay and the prior delivered release.
- Keep the 32 MiB ROM limit, `__bss_end <= 0x03007B00`, `__ewram_end <= 0x0203F000` and dedicated 4 KiB system stack. No guard relaxation.
- Preserve original geometry, fill patterns, palettes, draw distance, queue capacity and simulation speed. Render work may be reused or relocated, not hidden by dropping detail.
- Original assets and full ROMs remain private; source and the standard custom-course cartridge go to GitHub. No force push or new pull request.

## Review Focus

- Neutral steering after a left or right input must settle equally; tyre order must depend on simulation state and reset/replay consistently.
- Native loop traversal must remain possible under all 72 existing combinations, with unchanged physical acceptance bounds and transparently recalibrated controller inputs.
- Banked/inverted horizon pixels, odd/even endpoints and legacy profile output must follow their respective exact or paired rules.
- Native road reuse must retain mixed face attributes, Q4 residuals, near-plane clipping, queue boundaries and unpaired fallback behavior.
- Extra Airborne groups must not displace the original near set or change its queue-pressure feedback; total measured rendering work must still control adaptive range. The finite-polygon landing redesign is deferred because exact membership alone does not establish a valid Q8 output contact.

---

### Task 1: Correct steering bias

**Files:** `src/softbody.c`, `src/car.c`, `tests/steering_symmetry_host.c`, `tests/test_steering_symmetry.py`; controller-only calibration in `tools/rd_loop_aid_witnesses.json` and `tools/test_rd_native_loop_host.py` where demonstrated necessary.

**Interfaces:** Preserve `car_step` and `sb_step`, replay/save layouts and every runtime tuning value. Use the existing soft-body simulation step for side order; no new wall-clock counter or countersteering input.

- [x] Add and run a failing flat-course regression: throttle-only 240 steps from four cardinal headings, lateral drift at most four world units; include mirrored real steering and reset determinism.
- [x] Add and run a failing regression: ten steering steps followed by neutral control settle yaw to exactly zero in Arcade and native ground profiles, without heading creep after settling; cover both directions.
- [x] Implement alternate left/right order within each axle and sign-symmetric integer yaw relaxation. Preserve traction calculation, source controls and all physical parameters.
- [x] Run targeted physics/replay/native-option tests and sanitizer checks. Verify the 144 actual source-map/handling/motion combinations with explicit drift measurements.
- [x] Preserve old loop-controller evidence, recalibrate only steering-controller inputs as needed, and pass all 72 original assisted-loop acceptance checks plus the 18 timed-boost witnesses without changing boost/grip/engine settings.
- [x] Obtain independent specification and quality review before integration.

### Task 2: Fast exact spans and banked horizon pixels

**Files:** `src/fill.s`; only `draw_banked_backdrop` and related explanatory comment in `src/render.c`; `tests/remaster_pixel_host.c`, its Python test, and a bounded ARM symbol-placement regression.

**Interfaces:** Existing span ABI and instruction sequence remain unchanged. Export the same `hspan_rows_pixel`; its dedicated `.iwram.hspan_rows_pixel` subsection must remain garbage-collectable in source-only builds.

- [x] Preserve the baseline placement failure and 150-pose independent per-pixel horizon failure.
- [x] Move the exact span walker to its IWRAM subsection and correct only Remaster crossing-pair pixels using the existing world-up equation.
- [x] Pass all existing 10,240 ARM pixel/guard comparisons; assert the symbol lies inside copied IWRAM and retain the absolute memory guards.
- [x] Compare three render profiles over 150 upright/inverted/vertical/oblique poses; exact Remaster must match its oracle and legacy profiles retain their output.
- [x] Measure isolated ROM/IWRAM control cartridges in actual mGBA with unchanged inputs, queue/framebuffer checks and all sampled families represented.
- [x] Obtain independent specification and quality review.

### Task 3: Airborne visible terrain and precise landings

**Files:** `src/airborne_geometry.c`, `src/airborne_play.c` only if required by a confirmed contact issue; scoped Airborne host fixtures and Python tests.

**Interfaces:** Preserve existing APIs, six bank identities, the nearest 56 selected groups, existing 640-face queue limit, palettes and original geometry. No additional persistent buffer allocation.

- [x] Preserve failing visible-terrain witnesses and compare full queue/framebuffer output against an uncapped candidate oracle under the same face limit.
- [x] Submit eligible groups beyond the initial near set only when capacity remains, retaining original near-set ordering and excluding duplicate groups.
- [x] Reproduce finite-face false admissions/misses with an independent rational oracle. **Correction deferred:** rational admission alone can leave the quantized contact unsupported; preserve current behavior pending an explicit representable-contact contract, with no tolerance or snap introduced.
- [x] Check all six banks, live/replay camera poses, queue-full and near-clipping cases, boundary/tie/degenerate arithmetic and existing launch/landing/reentry/recovery tests.
- [x] Obtain independent specification and quality review, including the primary-group queue-feedback fix; retain the unimplemented contact proposal and its evidence explicitly.

### Task 4: Reuse native road transforms

**Files:** `src/rd_surface.c`, `src/gba.h`, a helper adjacent to `r_rd_road_face` in `src/render.c`, and existing precise-road fixtures.

**Interfaces:** Preserve the existing single-face interface and fallback. Add a paired helper only if it can retain each original face's flags/material/order and queue reservation; two shared Q4 transforms must be reused without changing rounding.

- [x] Pin real source pair topology and establish baseline transform counts plus exact submission/framebuffer output on all three native maps.
- [x] Reuse shared view transforms for compatible consecutive offered pairs; keep both original culls and all fallback cases.
- [x] Compare submitted face records and final pixels for representative actual routes, pitch/roll, near-plane crossings, partial pairs, mixed settings and capacity boundaries.
- [x] Report eliminated transforms separately from emulator FPS and obtain independent specification and quality review.

### Task 5: Integrate, verify and deliver

**Files:** Release report, `AGENTS.md`, `CODEX_START.md`, public `notracin.gba`; private evidence and packaging outside tracked source.

- [x] Review the complete change and preserve a recoverable source/evidence checkpoint before lengthy final validation.
- [x] Run the complete private suite, public-only suite and standard build; build Integrated and Classic sequentially in fresh directories.
- [x] Verify every private-input, linked-feature and memory guard, matching original audio bytes, checked ARM maps/Airborne scenarios and controller-only actual mGBA driving/audio/replay behavior.
- [x] Measure final source ROM frame windows and compare with the prior release separately from isolated optimization measurements; capture useful before/after graphics evidence.
- [ ] Push reviewed source directly to main without force, verify exact remote identity and both successful CI jobs, and preserve the previous release.
- [ ] Package and save both new ROMs, combined ROM package and complete private recovery with exact source/ROM/ELF identities, evidence and honest limits.

The last two external delivery steps are recorded after execution in the private `performance-release.json`, the package receipts and the exact-head CI records. They are not marked prospectively in this source commit.
