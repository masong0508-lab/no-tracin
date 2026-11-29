# Suspension and Airborne contact fidelity — November 29, 2026

This pass continues the complete game from main `084ec660678c536397f8deb96fafdf055c2d5aea`. It corrects a second, mode-specific suspension imbalance in native Deluxe driving and certifies finite-face Airborne landings at the coordinates the game can actually store. The preceding rendering improvements, source assets, courses and features remain present. Development follows the user's direct-main instruction, with no new pull request or history rewrite.

## Native Deluxe suspension

The native Deluxe suspension previously calculated an axle's first wheel against its partner's previous compression, then calculated the second wheel against the first wheel's current compression. Even when the two wheels compressed or extended together, this mixed-time comparison generated unequal loads. The existing native Race Drivin' path already resolved both wheels before calculating their paired force.

Native-scale Deluxe now uses that same current-tick prepass. Each attached hub resolves its height and local projection once; a valid pair produces one equal-and-opposite anti-roll force. The original spring, damper and anti-roll coefficients, previous damper history, wheel impulse order and simulation rate remain unchanged. Detached wheels cannot supply a fictitious partner. Native Race Drivin', adapted-scale and custom-course behavior retain their existing paths.

For the synthetic compression witness, all four current compressions are 480 and all previous compressions are 416. The old loads alternate 506 and 472; the corrected loads are 472 on all wheels. The corresponding extension witness changes alternating 227/262 loads to 262 throughout. Unchanged compression still produces 367 throughout. Signed grade, cross-slope, rounding and missing-wheel cases pass independently.

The 144-case Formula matrix covers 12 map entries, four handling modes and three motion modes. Thirty native Deluxe recorded traces change; all 114 other recorded traces remain byte-identical, including all 36 native Race Drivin' cases. Separate 60-case Stock and Prototype matrices each change the same 30 native Deluxe combinations. Every case remains grounded with zero steering, collision or boundary blockage. Original loop witnesses retain their exact traces: 72 assisted cases, 18 boosted cases, 18 stock unassisted attempts and the retained tuned unassisted witness. Source-derived yaw, position and placed-vertex checks also pass.

These fixes do not establish zero drift in every mode. Measurements use two deliberately separate starts:

| Observation | Previous | Corrected |
| --- | ---: | ---: |
| Host map-reset Highland, Formula, RD Classic + Soft-Body/Arcade, lateral movement after 120 throttle ticks | +10.3477 units | +1.4219 units |
| Same host Highland witness, heading change | +384 angle units | 0 |
| Host map-reset Sand Park, same alternate motion/handling, lateral movement | +0.4180 units | +4.9141 units |
| Actual mGBA Highland Free Run, RD Classic + Soft-Body, lateral movement relative to settled heading | −0.3866 units | −0.1797 units |
| Same actual cartridge witness, forward movement | 479.3543 units | 479.5156 units |
| Same actual cartridge witness, heading change from settled start | −64 angle units | 0 |

Positive and negative lateral values denote opposite sides in the measured local frame. The actual game starts on its source grid and settles for 61 observed physics ticks before 120 throttle ticks. The host fixture starts from its map-reset pose. They are different experiments. The final cartridge witness and its fresh repeat have identical telemetry, remain grounded and have no steering, collision or emulator diagnostics. The worsening Sand Park alternate-mode endpoint remains documented for follow-up; no steering offset or forced heading lock hides it. The source RD Classic short-pulse signed shift also remains unchanged.

## Exact, representable Airborne landings

The old sweep rounded a crossing time before testing polygon membership. Near an edge that could admit an outside crossing, miss a valid crossing or reverse two contacts that shared one Q16 time bin. Independently, a geometrically valid rational crossing could round to a stored horizontal point outside the supporting face.

The contact path now tests the exact rational plane crossing against the original finite polygon, orders distinct crossings by their exact times, and returns certified horizontal coordinates with the face and height. Equal times retain a deterministic face-ID tie break. The world-state consumer stores those returned coordinates and evaluates the original anchored plane height there.

The standalone geometry API uses native integer coordinates. Gameplay uses the native-32 lattice required by its Q8 world representation. A contact must be a supported corner of the exact containing grid cell, with a representable signed-32 anchored depth. The previous rounded point is kept when it meets that contract; otherwise the nearest eligible corner is chosen, with lower Y and then lower X breaking equal distances. An exactly aligned axis has no extra neighboring candidate. An invalid corner does not suppress other eligible corners, and a face without any eligible corner does not mask a later valid face. Each horizontal correction is strictly less than one grid quantum. No expanded polygon or permissive epsilon is used.

The existing indexed candidate lookup remains in place. The arithmetic retains the movement and slope bounds, uses a guarded 64-bit fast path for the locked source edges and a defined two-limb fallback for wider generic geometry. Production does not require host `__int128`. No persistent buffer, replay layout or save-state field changes were introduced.

| Geometry and physics verification | Result |
| --- | --- |
| Public synthetic exact-contact cases | 13,120 checks, zero mismatches against an independent wider-integer oracle |
| Six-bank directed boundary population | 5,815 sweeps, 11,632 checks, zero mismatches; no sampled geometric crossing lacked an eligible corner |
| Independent indexed versus exhaustive sweep comparison | 7,448 sweeps; all 5,212 hits reproduce the certified stored pose and height in the real consumer |
| Original support selection | 29,784 checks |
| Ordinary production state trace | 31,830 steps byte-identical to the preceding baseline |
| Existing flight and replay controls | Six takeoff/landing routes, 30,000 randomized steps, six Guided edge controls and replay/traffic checks pass |

The preserved diagnosis includes 21 old false admissions, 25 old misses, 51 whole-bank disagreements, 305 unsupported rounded world points and 38 points outside the natural cell. These counts describe different checks and must not be added together as independent failures.

### Actual flight in the final cartridge

Each of the six Integrated environments was booted fresh in mGBA 0.10.5 and driven through the real menus using controller input only. The route used Remaster, Fine Dots, Full view range, normal simulation speed and Guided flight. Every bank started from its source-initialized tick-zero spawn, deployed the wings fully, became airborne and finished grounded with exactly one launch, one landing and zero recoveries.

The first grounded landing was observed at native ticks 228, 210, 229, 242, 240 and 235 for displayed banks 1 through 6. These are video-frame observations; a frame can contain multiple simulation steps. The largest observed input-segment overshoot was seven ticks. All six fresh-process replays reproduced the 4,514 recorded responses and 24 raw framebuffer captures exactly. Every run and replay had zero emulator errors or warnings and empty stderr. Separate checked ARM scenarios also cover explicit recovery and return to legacy driving.

## Rendering and measured timing

This release adds no speculative renderer change. A diagnostic relocation of the exact 32-byte left-edge loop into IWRAM preserved all 68 paired queue/framebuffer samples but reduced the measured Speed & Stunt window from 54 to 52 draws. It was rejected. The retained profile attributes 63.65% of direct non-wait instructions to rendering, 24.13% to physics/contact and 6.81% to shared arithmetic. These are instruction samples, not cycle shares or hardware frame rates. Native vehicle skinning remains a possible future target requiring its own equivalence and timing proof.

The unchanged 14-course benchmark compares the final Integrated cartridge with the exact preceding Performance release. Both use a fresh start, 240 settling video frames, then 760 video frames holding throttle, normal speed, Remaster, Fine Dots and Full range. Script, emulator library and capture executable identities match the preserved baseline.

| Family | Preceding Performance release: draws | Contact Fidelity: draws | Change |
| --- | ---: | ---: | ---: |
| Five Deluxe courses | 427 | 427 | 0% |
| Three native driving courses | 246 | 244 | −0.81% |
| Six Airborne environments | 809 | 809 | 0% |

Thirteen windows retain their rendered-frame counts. Autocross changes from 89 to 87 draws, or 6.9944 to 6.8372 displayed frames per emulated second. Speed & Stunt stays at 54 draws while completing 540 rather than 544 simulation steps. Autocross completes 726 rather than 730. Those two native windows have different sampled poses, so the full-cartridge comparison cannot isolate an individual routine's cost. All other windows match the preceding start/end poses and camera values. The sampled effective range endpoints match across releases; they do not bound the range between those samples. All 684 emulator run commands report zero errors or warnings, and all 14 stderr logs are empty. No additional rendering speedup is claimed for this accuracy pass.

## Cartridge, runtime and memory verification

The final complete private suite passes 293 tests with no skips. The source-only suite discovers the same 293 tests: 205 pass and 88 explicitly skip missing private inputs. This includes the 19 new audio-harness regressions added after the initial 274-test cartridge pass. The separate standard cartridge builds with GNU ARM 14.2.1. Both complete cartridges use LLVM 17.0.6 and pass every applicable locked-input check, all 142 protected linked sizes and all 50 required feature symbols.

Both complete cartridges pass all 11 checked ARM course runs. Integrated also passes all six checked Airborne launch/landing/recovery/reentry scenarios. These are functional ARM probes, separate from actual mGBA timing. Observed minimum free stack is 1,272 bytes in Integrated and 1,264 in Classic in those course runs.

The actual native loop controller retains its previous settings and crosses all 17 source sections with a supported inverted apex, upright exit and four loaded wheels. Roof recovery uses the previous controller and reaches the source spawn after 154 distinct roof-contact ages, with maximum recovery counter 151. No physical acceptance thresholds were loosened.

The exact linked stack audit includes caller frames, interworking and arithmetic helpers. The new Airborne landing path uses at most 1,664 bytes on the six locked banks, leaving 2,432 of the dedicated 4,096-byte system stack. Generic large-edge fallback raises that path to 1,752 bytes. An unchanged indexed-scenery replay/clipping path leaves 536 bytes in Integrated and 528 in Classic. The earlier 664-byte bound remains correct for the separate paired-road replay path; it is not a global minimum. These are bounds on the inspected paths, not an exhaustive proof over every game mode.

| Static resource | Integrated | Classic |
| --- | ---: | ---: |
| IWRAM BSS end | `0x03007898` | `0x03007864` |
| Free below unchanged IWRAM guard | 616 bytes | 668 bytes |
| EWRAM static end | `0x0203EECC` | `0x0203EE7C` |
| Gap below dedicated system stack | 308 bytes | 388 bytes |
| ROM space remaining below 32 MiB | 1,875,628 bytes | 3,567,084 bytes |

### Audio acceptance timing

The first Integrated audio run exposed a timing assumption in the harness. Equal video-frame counts sampled native race ticks 240 and 243 for SOUND ON and NO ENGINE. Every byte of the 224-byte car and 116-byte race states matched when compared at the same native tick. The previous release happened to reach tick 245 in both sessions at that video boundary. Cycle-accounted catch-up and differing audio work make equal video counts insufficient to establish equal simulation age.

A bounded read-only preflight now finds predetermined native ticks 80 and 260. A fresh session reproduces both endpoints and records one continuous PCM window. All 340 car/race bytes must match the preflight and the other sound mode at both ends, and the original direct captured-telemetry comparisons remain. Skipped ticks, backward clocks, timeouts, unexpected music/course/state and nondeterministic replay fail explicitly. The enabled engine produces unclipped varying PCM; NO ENGINE produces digital silence. The same correction passes on the prior Integrated cartridge. No game physics, audio code or signal threshold changed to satisfy this test.

The cow check exposed a separate control issue. Two independently sampled feedback drivers issued different buttons at the same native game tick, eventually crossing the trigger 28.6485 units apart. The car poses were still identical when the game's own replay first recorded differing inputs. Both sessions now drive the same NO ENGINE prefix, reach an outside-trigger staging point, change the sound setting through the actual pause/options menu while verifying that all car/race bytes remain frozen, and use identical final throttle input. Contiguous capture observes the final approach once per video frame. The original 105-unit radius, 56-unit height limit, five-unit entry comparison, reset/crash checks, silence threshold and 0.95 reference-correlation floor are retained.

Both complete audio suites pass on the final implementation: stereo title/menu music, completed title cue, mute/unmute, original stale-menu navigation reproduction, Deluxe and native driving, idle engine isolation, replay pause/resume/exit and the source Speed & Stunt cow. Cow entries and their complete recorded approach traces match exactly across the two sound settings in both cartridges. The original linked waveform matches with Pearson correlation 0.997733 in Integrated and 0.996541 in Classic, independently in both channels; muted captures are silent. The suites execute 1,770 and 1,768 emulator run commands respectively, with zero errors or warnings and empty stderr in all 16 processes. Nineteen source-only timing and controller regressions cover the harness failure conditions. Original failed runs, diagnostic controls and the previous release comparison remain preserved.

## Preservation, identities and delivery

All 5,610 original private files, totaling 796,721,763 bytes, were restored and independently hash-checked before this pass. An isolated build reproduced the preceding Integrated ROM and ELF byte-for-byte. The 67 locked inputs and 16 donor/auxiliary files remain unchanged. All earlier releases and evidence remain preserved. Current source belongs in GitHub; the recovery archive carries private inputs, cartridges, evidence and exact Git commit/tree references.

Integrated retains 11 driving courses and all six Airborne environments. Classic retains all 11 driving courses. The race/stunt garages, three vehicle classes, native models, pit crew and intro animations, full-session replay, source starts and traffic, cheats, Remaster profiles, soundtrack and original cow assets remain present. The optional Genesis/SVP bank remains preserved but is not enabled in these two cartridges.

| Cartridge | Bytes | SHA-256 |
| --- | ---: | --- |
| Contact Fidelity Integrated | 31,678,804 | `ea71e371be9a56b618d75cdb18aba92532f5735eee1dfdf59aaaf64347162010` |
| Contact Fidelity Classic | 29,987,348 | `dee2705f2d8e620b2dab416cc4e11d4dc2ac6cf37d68101fa1c2601150db7d4e` |
| Public standard custom-course build | 365,972 | `5b08e6899052979bb89c4f627eb620100d974661a7b72d9b4d22f7732089359f` |

The production build inputs are pinned by reviewed checkpoints `80c5a37dbc994b4071ba869bf46bd42ef93d9a47` and `da7a69d6e7ac965be77ffa84cdda847d211c750d`. Final delivery metadata records the published commit/tree, exact-head CI, toolchain versions, ROM/ELF/map hashes, commands, archive identities, original-file preservation and restoration result. Final documentation and harness changes do not alter cartridge build inputs. A recoverable source/evidence checkpoint was saved before lengthy validation.

Private evidence includes `contact-pass` task reports, independent reviews, original failures, exact controller traces, full PCM captures, stack disassembly and rejected rendering experiments. The complete recovery preserves these under its dated Evidence and Recovery folders. See `CODEX_START.md` for build/test commands and the fresh-destination restore workflow.

This evidence covers the stated fixtures and emulator routes. Full steered course completion, additional Raw flight routes, exhaustive all-mode contact coverage, human listening and physical GBA measurements remain open. Alternate-mode residual drift and native scene/frame-pacing work should continue from this complete baseline without removing content or relaxing existing physical and asset guards.
