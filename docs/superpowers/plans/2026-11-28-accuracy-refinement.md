# Accuracy Refinement Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** Correct demonstrated contact, checkpoint audio and screen-edge accuracy defects while reducing equivalent raster work.

**Architecture:** Preserve the existing game and private data. Make independent changes in native contact resolution, checkpoint events and the shared renderer; validate production behavior before rebuilding both complete cartridges.

**Tech Stack:** C, ARM7TDMI assembly, Python unittest, LLVM 17.0.6, GNU ARM GCC, mGBA 0.10.5.

**Spec:** `docs/superpowers/specs/2026-11-28-accuracy-refinement-design.md`

## Global Constraints

- Develop directly on main; no new PRs, force pushes or discarded history.
- Preserve all 67 current private input hashes, all 142 protected linked sizes and all 50 feature symbols.
- Retain 11 driving courses in both variants and six Airborne environments in Integrated.
- Keep source geometry, vehicles, soundtrack, cow audio, replay, menus, rendering profiles and physics timing.
- Maintain the 32 MiB ROM limit and existing IWRAM/EWRAM/stack guards.
- Original cartridges, extracted tables, full ROMs and private evidence remain private. Public tests use synthetic inputs or load protected inputs at runtime.
- Report instruction reductions as instruction reductions; do not infer console FPS or exact original parity from them.

## Review Focus

- Long or reversed finite edges must not overflow or introduce an artificial tangent normal; cover endpoint clamping and a longer-than-current geometry fallback.
- A resting traffic contact must agree with entry through the same face, including roof/underside and rotated actors; lateral ties remain stable.
- Repeated same-ID checkpoint events must replay once each, while regular automatic requests, mute, invalid cues and disabled auto mode retain their contracts.
- Near-crossing and reciprocal-boundary polygons must keep visible edge pixels; true depth and near/far decisions must not change.
- Odd/even one-pixel spans, empty/off-screen spans and both dither phases must preserve neighboring pixels, guard bytes and ARM calling conventions.

### Task 1: Native contact accuracy

**Files:** `src/rd_surface.c`, `tests/rd_scene_traffic_host.c`, native surface host fixtures and their Python runners.

**Interfaces:** Preserve all exported contact signatures and hit formats. Only finite-edge closest-point precision and nearest interior traffic-box face change.

- [x] Reproduce the artificial road-edge tangent and inconsistent settled roof/underside contacts with real production code.
- [x] Add independent finite-segment normal tests, endpoint/reversal/large-edge tests and six-face traffic witnesses.
- [x] Implement bounded finer closest-point interpolation on verified exterior road edges longer than 128 world units; preserve internal seams, short edges and structure contacts. Keep one routine division and a safe large-geometry path.
- [x] Include vertical faces in interior traffic-box nearest-exit selection after existing lateral tie checks.
- [x] Run targeted host checks and preserve exact commands, pre-fix failures and results for review.

### Task 2: Reliable checkpoint music events

**Files:** `src/race.c`, `src/main.c`, `src/source_music.c`, `src/source_music.h`, `tests/vrd32x_race_host.c`, `tests/source_music_host.c` and their runners if needed.

**Interfaces:** Keep `music_auto_cue(s32 id, s32 loop)` idempotent. Add `music_auto_event(s32 id)` for explicit automatic one-shot events.

- [x] Assert the first paid source gate increments `cp_given`, duplicate payment does not, and a three-lap source race produces six events.
- [x] Add repeated same-ID event tests, including playback completion, active retrigger, mute, invalid cues and disabled automatic music.
- [x] Increment the event counter only inside the existing payment guard; use the event API only for the checkpoint event branch.
- [x] Run the full five-course gate fixture and source-music tests, retaining previous timing/finish and automatic request behavior.

### Task 3: Conservative visibility and equivalent raster optimization

**Files:** `src/vrd32x_sh2_scene.h`, `src/render.c`, `src/fill.s`, `tests/render_clipping_host.c`, relevant culling/renderer tests and exact ARM span regression if required.

**Interfaces:** Preserve `r_source_outcode`, `in_view` behavior outside conservative lateral bounds and all span calling conventions. Keep true camera depth encoded in outcodes.

- [x] Add synthetic visible-edge polygons and compare indexed and ordinary submission to projection/rasterization with only broad culling bypassed. Test both sides, vertical edges, reciprocal boundaries and near crossing.
- [x] Widen the shared broad frustum conservatively to include the fixed-point projection envelope; preserve all final clipping/depth/range rules.
- [x] Record exact ARM span baseline and reduce per-row constant rotation/aligned endpoint work.
- [x] Run independent exact-pixel/guard ARM span tests; measure old/new executed raster instructions using matched queues and backgrounds.
- [x] Compare actual source-scene witnesses privately, identifying intended restored edge pixels separately from the raster equivalence claim.

### Task 4: Review, rebuild and deliver

**Files:** continuation report, `CODEX_START.md`, release metadata, private evidence and new release packages.

- [x] Review each scoped diff and resolve important correctness findings.
- [ ] Save a private checkpoint before lengthy validation; current source is preserved through the authorized main workflow and recorded patches until publishing.
- [x] Run the complete private test suite, both fresh full builds, public-only tests/build and relevant runtime regressions.
- [x] Verify unchanged inputs, protected linked assets/features, memory reservations and ROM limits; check final ROM hashes.
- [ ] Push verified source directly to main, confirm the exact remote commit and both CI checks, and resolve any failures.
- [ ] Save and deliver fresh Integrated/Classic ROMs, combined ROM ZIP and private recovery package with exact-source restoration and evidence.
