# No Tracin' — recovered complete development baseline

## Active user delivery rule — November 29, 2026

- Continue development on `main`; do not create pull requests or leave completed work only on another branch. The user explicitly authorized direct updates to main.
- Preserve all public history and recovered features. Fetch and compare the remote before pushing. Update main without force after relevant tests and both the public and complete private builds pass. Inspect the remote SHA and its CI checks after each push; fix failures before calling delivery complete.
- Source belongs in GitHub. Original assets, full ROMs, private evidence and recovery packages stay private. Only the existing standard custom-course `notracin.gba`, built without donor inputs, may be refreshed publicly.
- Save a private recovery checkpoint before lengthy validation so a workspace restart cannot erase pending work. Include exact Git source identity, private inputs, hashes, reproducible commands and honest verification limits.

## Read first
- `docs/LOCKED_FIXTURE_RECOVERY_20261201.md` provides the exact missing-header and nested archive recovery commands. Do not substitute guessed inputs or promote mode 4 before the full release gate.
- `docs/DELUXE_CONTROL_EVALUATION_20261201.md` records the matched native-map solver comparison, the independent opt-in brake-priority control fix and exact-input recovery procedure. The full release remains Driving Balance until both private cartridges pass.
- `docs/MIRROR_FRAME_EXPERIMENT_20261201.md` records the measured three-solver comparison and the separately selectable mode-3 frame experiment. Default builds remain Driving Balance.
- `docs/SETTLE_FRAME_CONSERVATION_20261201.md` records the previous measured synthetic results and the new separate frame-velocity-conservation experiment. Neither opt-in solver is yet a playable-release change.
- `docs/SETTLE_BOUNDED_ARITHMETIC_20261201.md` records the experimental solver's exact narrow arithmetic and extended synthetic driving evaluation; normal ROMs are unchanged.
- `docs/BALANCED_SETTLE_EXPERIMENT_20261201.md` describes an opt-in candidate, not a release. Do not enable it for normal builds until full private validation. `docs/SETTLE_ROUNDING_DIAGNOSTIC_20261201.md` records the preceding defect witness.
- `docs/DRIVING_BALANCE_20261130.md` records the latest steering/tyre and automatic shift refinement, including neutral-drift tradeoffs.
- `docs/NATIVE_PROJECTION_20261130.md` records the native projection optimization, RAW flight checks and remaining performance/steering limits.
- `CODEX_START.md` is the current workspace/runbook; `docs/CONTACT_FIDELITY_20261129.md` records the latest native Deluxe suspension and exact Airborne landing pass, following `docs/PERFORMANCE_REFINEMENT_20261129.md` and `docs/ACCURACY_REFINEMENT_20261128.md`. `Recovery/RECOVERED_RELEASE.md` is the recovered release report; `README.md` is the historical source README and includes superseded configurations. Do not mistake GitHub's standalone source-only branch for this full private build.
- This checkout starts with the private Camera Index lineage **plus** the original-plane contact implementation reconciled from GitHub PR #7 (`b2610313d9a85391f730c8b66304a5c578eb1662`). The original release manifest and recovery records remain under `Recovery/`. Game implementation files retain their repo-relative paths; extracted fixture tables belong in PrivateBuildData.

## Non-negotiable preservation rules
- Never reset to the older public GitHub main, PR #7, or a source-only demo. Do not replace private scene or vehicle assets with placeholders, disable build features, or remove content to make tests pass. No force pushes. Direct updates to main are authorized under the delivery rule above.
- `PrivateBuildData/`, `Donors/`, `Extraction/`, `ROMs/`, `Historical/`, `Audio/`, `Previews/`, `Evidence/` and `Recovery/` are owner-private; never upload them, derived donor data, commercial ROMs, music, captures or generated build files to public GitHub. The local source snapshot itself is not audited for public publication; review before pushing even source files. Keep private input assets and original releases unchanged. A deliberate asset revision requires explicit review and a new verified lock, not bypassing `release_lock.json`.
- The integrated build includes 11 driving courses (3 custom, 5 Deluxe, 3 Race Drivin') and 6 Airborne environments. Classic intentionally omits Airborne. Preserve the race/stunt garages, three vehicle classes, native source models, pit crew and intro animations, whole-session replays, source starts and US traffic, cheats, remaster renderer, original Genesis moo and corrected stereo soundtrack. The optional Genesis/SVP bank is preserved but not enabled in these builds. All 641 project Library files were recovered, including Stunt Garage and Map Fidelity. Their source and locked inputs were reconciled with the current tree; see docs/MAIN_CONTINUATION_20261128.md.
- Existing `release_lock.json` is the authority: 57 core, 7 Airborne, 3 music private inputs (all 64 original inputs plus three extracted tables); 142 protected linked sizes and 50 required feature symbols. Maintain the 32 MiB ROM limit, IWRAM stack safety and dedicated 4 KiB EWRAM stack. Do not loosen guards to pass builds.

## Workflow
1. Run `bash dev.sh verify` before work; use `bash dev.sh snapshot` to verify the untouched recovered baseline before making edits. Never use snapshot as a requirement for edited source; use release checks and regression tests instead.
2. Reproduce each issue in the actual game code. Add a regression fixture before fixing it. Keep source data and generated inputs separate. Use small verified commits on main and preserve the recovery history.
3. Run `bash dev.sh build all`, `bash dev.sh test`, and relevant `bash dev.sh smoke integrated` / `bash dev.sh smoke classic` before handing off ROMs. Treat skipped donor tests as gaps, not passes. Use fresh output dirs for new release builds; do not overwrite the original ROMs in `ROMs/`.
4. Record exact commands, compiler versions, hashes, results and remaining limitations. ARM instruction probes do not establish hardware FPS, audio audibility, or full playthroughs. Run actual mGBA/physical hardware tests when available.

## Current priorities
- Preserve the exact finite-face and representable Q8 Airborne contact contract, including supported natural-cell corners, original anchored depth and exact time ordering. All six actual Guided launch/landing routes pass. Expand coverage to Raw flight and additional routes without introducing permissive tolerances. The native Deluxe same-tick suspension correction removes the demonstrated mixed-time axle force, while alternate-mode residual drift remains a follow-up, including the documented Sand Park tradeoff.
- Verify full steered Race Drivin' courses and restore missing actual road/scenery geometry; preserve original post-intro starting poses and traffic placement. Investigate off-road recovery, all motion/handling modes and cockpit inversion.
- Diagnose audible output in a real emulator, including engine, cow, stereo menu music and replay, rather than treating register writes as proof of sound. Preserve +4 semitone / 108% arcade music arrangement unless explicitly requested otherwise.
- Improve source-faithful graphics, culling and actual frame pacing without degrading visual detail or changing physics speed. Retain Remaster, classic and other profiles; preserve original 32X exact road planes and deck continuity.
- Continue remaining original scenery/physics/DSP and Genesis/Atari soundtrack research. Keep prior camera and animation extractions. See release evidence for what is and is not verified.
