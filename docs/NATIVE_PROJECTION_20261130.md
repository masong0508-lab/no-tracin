# Native projection refinement — November 30, 2026

Continues Contact Fidelity at ea798a97aa87ce40c35811cd82783c5ed7238ee0. The production change is limited to exact native Race Drivin' vehicle skin projection. It is not a steering, map geometry or landing physics rewrite.

## Rendering

Generate an immutable three-component signed halfword offset table for the 515 original player-model vertices at build time. First regenerate the original skin and compare it byte for byte against the locked original header; stop on mismatch. The table uses the existing signed nearest rounding and calibrated wheel offsets. The runtime selects it only for the actual source mesh, vertex count and calibrated wheel deltas, with the legacy path retained for other cases. Original deformation, detached wheels, rim and steering transforms, projected geometry, and visibility flags remain intact. Derived tables stay in private build output. No original input or persistent RAM change.

The host comparison checks 32,960 vertices and outcodes across the three native models, displaced and detached wheels, and camera orientations. All match. The 24 linked ARM projection cases match exactly, with 675,675 -> 548,755 executed instructions (18.78% fewer in the tested projection routine). These are instruction counts, not physical FPS. Two alternative scale-arithmetic implementations cost more instructions, and a proposed Airborne visibility optimization reduced matched live draws; they were rejected.

Matched Integrated builds use Swift LLVM 17.0.0, not the preceding release's LLVM 17.0.6. The unchanged baseline ROM SHA256 is dbaab25d6be6bfe007d45eeaa0bcb12500da607d6e87d09bd0011225e1e805b8. At normal speed, Remaster, Fine Dots, Full range, each 760-video-frame mGBA window had:

| Native course | Baseline draws | Candidate draws |
| --- | ---: | ---: |
| Speed & Stunt | 54 | 52 |
| Super Stunt | 105 | 107 |
| Autocross | 89 | 91 |
| Total | 248 | 250 |

The whole-game result is mixed: two additional draws overall and a Speed & Stunt regression of two draws. Different ROM layouts and sampled simulation states affect timing; no claim of an 18.78% game-wide FPS gain. The isolated projection improvement is retained without changing detail or physics. Sand Park alternate-mode residual steering drift remains open.

## Validation and content

- All 9,028 preceding recovery manifest entries verified before restoration. All 67 locked private build inputs and 16 donor inputs pass. No lock relaxation.
- Both private cartridges pass all 142 protected linked-size/state checks and 50 feature checks. Integrated: 31,683,636 bytes, SHA256 3b16af2ccba1de447a9493ca9505f7aa9e6a8fe42efda4868b3aadae74952f0c. Classic: 29,992,336 bytes, SHA256 3c955f63a40976ab4b6b35500227725fe3c082e0b12646c778c606a41a088e79.
- The 293-test private suite completed with 292 successes and one test-fixture compile error because the full-flag host fixture did not generate the new table. That fixture was corrected and the affected test passed on rerun, including 144 option combinations and SRAM round trip. No skipped private tests; this is a split verification, not a single clean full-suite run after the fixture correction.
- The public standard build succeeds and its ROM is byte-identical to the preceding public standard build.
- All 11 checked ARM driving maps pass for each private variant. Six checked Airborne launch/land/recovery/reentry scenarios pass.
- Six real mGBA RAW flights each take off once and land once with no automatic recovery resets or emulator diagnostics. These are controller-driven test routes, not exhaustive flight verification.
- Both cartridges pass stereo title/menu, engine isolation, mute and replay checks. Classic passes the full original cow approach and waveform test. Integrated's original four-frame feedback route fails to reach the cow staging radius, while the same-compiler unmodified baseline passes. A private two-frame feedback route (135-unit lookahead, original 4.5/5 speed thresholds and doubled heading-change damping coefficient) reaches the trigger on the candidate, preserves all matched-state and geometry/audio requirements and produces PCM correlation 0.997685 in each channel with the muted run silent. A slower alternative route also passes. The original failure remains in evidence, not hidden by relaxing thresholds. No game audio or collision code was changed.

Integrated retains 11 driving courses and six Airborne environments; Classic retains 11 driving courses. All prior locked vehicle, garage, scenery, soundtrack, replay and other assets remain. Optional SVP/Genesis content is not enabled. No additional map reconstruction or steering fixes in this pass.

Continue with profiling actual slow Speed & Stunt views, residual Sand Park drift, full steered course runs, and further original scene verification. Physical hardware FPS, complete laps and listening verification remain open. Preserve the previous Contact Fidelity release and its full recovery archive. The new private handoff nests that archive intact, includes matching new ROMs, ELFs and a source snapshot, and records the exact GitHub source identity. Do not publish private data or generated model offsets.
