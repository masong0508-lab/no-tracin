# Main continuation — November 28, 2026

## Provenance and delivery rule

The user requires verified direct updates to `main` and no new pull requests. The original public main, `880cdefc088551342063f4fe6e1e96809400da89`, was advanced without force to `b2610313d9a85391f730c8b66304a5c578eb1662` after its checks passed, preserving all 157 intervening commits.

All seven historical PR heads are ancestors of that commit. Reviews, comments and inline threads were checked; none contained outstanding feedback. PR #1 became merged through the fast-forward. The six obsolete stacked PRs were closed after ancestry verification. Their branches and history remain intact. This continuation adds the complete recovered implementation and repairs on that history.

The delivered private release metadata records the exact main SHA and Actions results. `git rev-parse HEAD` identifies the source commit containing this report. Earlier recovery reports remain historical evidence.

## Content preserved

All **641 original project Library files**, totaling **8,740,373,095 bytes**, were recovered and checked against their listed byte lengths. The original 1,212-payload recovery snapshot was verified before edits. Stunt Garage and Map Fidelity archives previously unavailable are now recovered and reconciled.

- All 261 Map Fidelity source paths and all 199 Stunt Garage source paths remain present. Some implementations evolved; original bytes remain in historical archives.
- All 2,383 Map Fidelity manifest entries were verified. No historical locked input path, required feature symbol or build flag is missing.
- All 67 files exclusive to the public branch remain alongside the 465-file recovered source lineage.
- All 64 original private inputs are unchanged. Three extracted tables are additional private inputs: 57 core + 7 Airborne + 3 music = 67.
- Both full builds retain 142 protected linked sizes and 50 feature symbols. The 32 MiB ROM limit, IWRAM exception reserve and dedicated 4 KiB EWRAM stack remain enforced.

Retained game content includes 11 driving courses (three custom, five Deluxe, three Race Drivin'), six Integrated Airborne environments, Stunt Garage's four vehicles and rotating preview, three race vehicle classes, original models/starts/traffic, pit crew and intro animation, whole-session replay, cheats, remaster/classic rendering, original cow audio and stereo music. Classic intentionally omits Airborne. The separate Genesis/SVP bank is preserved in source but not enabled in these two full builds.

The private preservation audit contains detailed archive and asset comparisons. Path, hash and linked-symbol checks do not constitute an exhaustive playthrough of every historical feature.

## Repairs

### Native-course roof recovery

Race Drivin' bypassed generic tipped-car recovery, leaving a car resting on its chassis with no loaded wheels stuck indefinitely. A real `car_step` fixture reproduced sustained roof support. A second fixture exposed contact gaps that defeated the first consecutive-only timer.

The final timer accumulates upward chassis support while the car is slow, tipped and has no loaded wheels. Brief gaps decay it; wheel contact or faster movement clears it. Recovery occurs only while supported. Existing non-native recovery remains intact.

Four regression cases cover sustained support, intermittent support, legitimate wheel-supported inversion and airborne inversion. The mGBA Speed & Stunt cockpit run exits its loop upright at driving tick 281. The roof-stall run returns to its exact selected practice pose at tick 648. Both report zero emulator errors.

### Public and recovered compatibility

The standard GNU ARM GCC build exposed a missing `cockpit_pose` declaration and IWRAM overflow. The camera header is now included in both configurations, and the face queue uses EWRAM without reducing capacity or rendering features.

The contact reader supports both the private separate exact-contact header and the public inline layout, including packed height scale 32. Route/deck sampling uses its caller's reference height without altering the player reference. Public exporter/importer contracts and recovered private outputs are retained.

Private cow, loop and Highland fixture tables are separated from public code. Other original instruction tables use exact length/hash checks. The same donor facts are validated, without substitute assets or weaker release guards.

### Verification tools

The public mGBA harness now uses the actual Drive-tab rows and short presses that avoid key repeat. The existing `32x-only` selector, five Deluxe slots, help and `drive_window` telemetry remain available. Source tests install declared dependencies and explicitly skip unavailable private inputs. CI packages tracked source with `git archive`.

The first main CI run exposed one host-fixture portability error under fortified libc: its global `__attribute__` override stripped required system-header inline attributes. The host compatibility header now disables only GBA-specific code/data placement. The affected transform and clearance tests explicitly compile with `_FORTIFY_SOURCE=3`; production source and both complete ROM hashes remain unchanged.

The private mGBA harness captures stereo PCM for title/menu music, mute, idle engine, replay and a controller-driven original cow encounter. Both cow runs must start with matching recorded states, keep their reset counters, reach the same private placement and enter within five world units. Correlation with the linked original sample must exceed 0.95 in each channel; muted approach and playback must stay within one PCM LSB. Exact full-trace equality and maximum divergence remain diagnostics.

The moving-landmark `--motion-only` check now includes its timing dependency and isolates the required renderer functions. Four objects passed 14,592 source update states with worst coordinate error below 0.508 world units and no bound violations. Historical raster head-to-head comparison was not rerun.

## Build identities

| Variant | ROM bytes | SHA-256 |
| --- | ---: | --- |
| Integrated | 31,671,564 | `540583aed4fd0ef272515a0f7cd4e249bc6722e2f19bd2c5b9e15828227a6aad` |
| Classic | 29,984,796 | `447b19f5c0360adeea363258e3568f796298d4dd02380c14b62ebf9bf035e51c` |

Both use Clang, LLD and LLVM objcopy 17.0.6. Actual emulator validation uses mGBA 0.10.5. The local standard build uses GNU ARM GCC 12.2.1. Other compiler versions may change binaries and must still pass the same guards.

A workspace restart interrupted final validation. The original archives and already-pushed history remained intact. Pending changes were reconstructed from recorded edits, saved in a private checkpoint and rebuilt. Both final ROMs matched their pre-restart hashes exactly. Fresh emulator captures were then produced on these binaries.

## Verification record

The private recovery package contains command logs, emulator PCM/images/traces, JSON summaries, inventory, preservation audit and delivered GitHub identity. Final host totals and CI results are recorded in its release metadata.

- Source-only suite: 261 cases, successful with 85 explicit private-input skips.
- Full owner suite: all 261 unique cases passed, with no private-input skips; details are recorded in `final-private-test-summary.json`. A shared-volume-full stdout interruption required resuming the remaining cases on unchanged source; both logs are retained.
- All 11 driving selections passed checked ARM execution in each full variant: 22 map checks with movement and stack guards.
- All six Integrated Airborne banks passed launch, landing, recovery and legacy-mode reentry with positive stack headroom.
- Speed & Stunt cockpit loop and roof recovery passed actual mGBA.
- Actual audio suites passed both complete variants with the reviewed private-input harness.
- Separate probes verify native starts/countdown behavior and all six linked cow placements. The public-only build passed five mGBA handling/motion cases. The legacy standalone Deluxe selector is preserved and reviewed; it assumes the older cartridge starts on the custom tab, while full SH2 builds start on Deluxe and use their own harness.

Complete build commands are `bash dev.sh verify`, `bash dev.sh build all`, `bash dev.sh test`, and `bash dev.sh smoke integrated|classic`. A separate public-only directory validates `make`, mGBA controller navigation and strict probe compilation without private headers.

## Limits and next work

Actual loop coverage is Speed & Stunt practice. Super Stunt has host witnesses; a complete mGBA loop was not established. Full race laps, complete scenery coverage, every cow reached by real driving, physical GBA performance and exact arcade physics remain unverified.

Captured PCM establishes emulator audio output, stereo separation and mute behavior, not physical speaker playback or equal frame pacing between sound modes. Classic's two cow traces diverged by up to 37.388351 world units at a shared video frame but entered only 0.565071 units apart. Sampling different simulation steps at a video boundary is a possible explanation, not a measured timing conclusion. Integrated's traces matched exactly.

Keep this complete source as the baseline, preserve original inputs/archives, continue through verified direct main updates, and extend actual course coverage without reducing detail or replacing source assets.
