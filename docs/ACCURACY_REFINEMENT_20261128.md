# Accuracy refinement — November 28, 2026

This continues the complete recovered main release at `35351b359a05e43e9c50a0bf383e921cc7d667dd`. Development remains on main. Private release metadata records the delivered commit, ROM identities and exact-head CI results. The preceding release and historical evidence remain available.

## Road contacts and native traffic

The previous finite-edge calculation quantized the closest point to 1/256 of an edge's length, introducing an artificial component along long kerbs into the collision normal. Verified exterior road edges longer than 128 world units now use 1/4096 interpolation with symmetric midpoint rounding. Short edges retain their established calculation because their old interpolation bin fits within the source's half-unit coordinate resolution. Internal seams and existing structure contacts also retain their previous behavior.

The fixed source strip ordering identifies exterior edges in constant time. An independent unordered endpoint-incidence check verified this across all 3,876 road triangle-edge incidences. Arithmetic checks cover endpoints, reversal, ties and larger prospective geometry. The normal interior path retains one division, with bounded signed arithmetic and a wide-integer fallback for larger edges.

A broader prototype refined every edge and regressed existing loop witnesses. It was rejected. The final correction passes all 72 original assisted-loop witnesses and the unchanged wheel-supported inversion/exit test. No controller, handling constant, practice start or playability threshold changed.

Of 1,694 sampled positions returning contacts before and after, 1,673 aligned with the intended exposed edge: 927 on Speed & Stunt and 746 on Super Stunt. Their maximum unwanted normal component along the edge fell from 26.7% to 1.8%; none remained above 10%. Twenty-one positions selected another nearby surface and were excluded from that comparison. Autocross had no elevated geometry qualifying for this sample; topology and collision parity cover it separately.

Settled traffic contacts now select the nearest of all six expanded model-box faces. Previously a node one unit into a traffic roof resolved one unit upward on entry but thirteen units sideways at the same stationary position. Roof and underside exits are now considered, preserving lateral tie ordering, dimensions, orientation and swept-contact behavior. All 2,002 oriented checks pass. The scene fixture also validates 12 actors, 144,000 actor ticks and independent penetration/normal expectations.

## Scenery visibility and raster work

The old ideal frustum could reject polygons still visible under fixed-point projection. Indexed and ordinary submission now share a conservative lateral envelope covering reciprocal truncation and integer near clipping. True depth, near/far decisions, winding, final clipping, group selection, draw distance and queue capacity remain unchanged.

Eight independent synthetic cases fail on baseline and pass through both submission paths, covering screen edges, near crossing in both windings and reciprocal-table boundaries. Across 2,000 constructed views of all five Deluxe courses, the new renderer matches the projection reference on every face count and all 76.8 million framebuffer bytes. Baseline differed on 264 face counts and 26 displayed frames, totaling 107 pixels. These are scenery comparisons, not exhaustive gameplay coverage.

The Remaster ARM span walker loads polygon-constant row rotation once and uses already-aligned endpoints directly. All 10,240 independent pixel-and-guard cases pass. The legacy full, half and fine walkers remain byte-identical.

A separate synthetic span-only ROM isolates the assembly change. Across 244 matched draws covering all 11 driving courses and six Airborne banks, raster instructions fell from 35,590,091 to 34,379,302: **3.402% fewer**. All matched output hashes agree. There were 59 distinct context/input combinations; eight unmatched inputs were excluded. The benchmark now recognizes music-enabled menu navigation and rejects empty comparisons. An earlier zero-coverage attempt is retained as invalid evidence.

These are instruction counts, not hardware FPS. Actual mGBA Remaster/Fine, full-range, 760-video-frame throttle windows produced:

| Deluxe course | Previous rendered frames | Refined rendered frames |
| --- | ---: | ---: |
| Big Forest | 74 | 74 |
| Bay Bridge | 75 | 75 |
| Acropolis | 69 | 68 |
| Highland | 62 | 63 |
| Sand Park | 86 | 88 |

The aggregate is 366 to 368. Simulation sampling differs at video boundaries; there is no universal FPS improvement claim. Detailed Remaster rendering remains expensive.

## Checkpoint music

Deluxe paid gates now advance the checkpoint event counter inside the existing once-per-payment guard. The game loop uses a retriggerable automatic one-shot event. Ordinary automatic requests retain idempotence, mute and manual-playback contracts. Duplicate gate visits do not produce duplicate payments or events.

Exact-contact and legacy-contact five-course, three-lap fixtures pass with six events per race. All 55 recorded race transition and finish lines match baseline. Music tests cover completion, active restart, equal IDs, mute/unmute, invalid/zero cues and disabled automatic mode.

Controller-only mGBA runs on both variants reached Big Forest's first two paid gates at race ticks 1265 and 2467. Both reactivated cue `0x85`, index 4, with distinct start clocks after the previous instance finished. Four captures contain about 1.607 seconds of varying, unclipped stereo PCM, with zero emulator errors or warnings. NO ENGINE retains other effects. An exploratory raw-reference correlation reached 0.577 against a 0.95 target, so exact waveform parity is not claimed. Linked original PCM is separately verified byte-for-byte.

### Cow capture through actual traffic

The previous audio driver assumed an unobstructed approach completed within 1,800 video frames and used a blind 18-frame hold near the cow. Real source traffic delayed the new runs. Near the trigger boundary, continuous Q8 distance could also be inside 105 units while the game's integer-coordinate test remained outside.

The harness now recomputes the same steering law every four frames, records contiguous PCM through actual entry, and requires both the original continuous radius/height checks and the native integer trigger. Its approach is bounded to 3,600 frames. Matching starts, no resets, five-unit paired-entry separation, original-waveform correlation of at least 0.95 in both channels and the mute limit remain enforced.

Paired checks on both previous ROMs and both candidates pass with this reviewed driver. Candidate Integrated enters at frame 2,244 and Classic at 2,492, with equal positions between sound modes. Correlations are 0.997709 and 0.992746 respectively, and muted samples are zero. These are one-placement controller/emulator checks, not every cow reached by driving. The original failed approach and rejected fixed-hold attempt are retained with the diagnosis.

## Builds, preservation and checks

All 67 private inputs remain unchanged. Both full builds preserve 142 protected linked sizes, 50 required feature symbols, the 32 MiB ROM limit and dedicated 4 KiB EWRAM stack. The original 15,561,776-byte soundtrack and 48,072-byte cow payloads match the preceding linked release exactly. Static EWRAM endpoints are unchanged. IWRAM use increases by 84 bytes per variant, within its guard.

| Variant | ROM bytes | SHA-256 |
| --- | ---: | --- |
| Integrated | 31,673,048 | `7a8d5000f8cfff5117553bd68aaa50fe0c5bd914bf7f5072badcc3c6578ddf6b` |
| Classic | 29,986,264 | `795f184228c4c1c965b311ab338e6abf2dc3d3510bfbba0ee30eb1c8f81255df` |

- Full private suite: **263 tests passed, zero skips**, in 168.545 seconds.
- Public-only suite: **263 cases, successful with 86 explicit private-input skips**. GNU ARM GCC standard cartridge built successfully.
- Six native fixtures passed AddressSanitizer and UndefinedBehaviorSanitizer. Independent review checked another 2,000 directed/reversed projections, including 91 exact ties and 1,115 wide projections.
- Fresh checked ARM execution passed 11 maps per ROM and all six Integrated Airborne launch/landing/recovery/reentry scenarios. Minimum free stack: 1,288 bytes Integrated; 1,280 Classic.
- The unchanged actual mGBA controller protocol reached an inverted apex at tick 199, upright exit at tick 282 and exact practice-start roof recovery at tick 648, with zero emulator errors.

LLVM 17.0.6 built both complete cartridges. A concurrent Classic compilation was killed by the shared environment's memory limit; its sequential rebuild passed. Attempt logs are retained. Fresh audio-suite results, final source identity and CI results are recorded in private release metadata under `Evidence/AccuracyRefinement`.

## Limits and next work

This preserves the recovered baseline and original data. It does not establish complete arcade-physics equivalence, exhaustive course/scenery coverage, full native race laps or physical GBA performance. Super Stunt's complete loop remains verified by host witnesses rather than a completed mGBA traversal. Longer replay density and original traffic timing remain research work.

Continue verified direct main updates, exact build identities and original-input preservation. GitHub's standard custom-course cartridge is separate from these complete private builds.
