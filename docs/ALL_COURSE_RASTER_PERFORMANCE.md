# No Tracin' — All-Course Performance Upgrade (November 27, 2026 US Central)

Owner-private continuation of Flight & Replay Refinement. Original commercial donor data and private build assets must not be publicly distributed. Retains all original models, tracks, race modes, pit crew, rendering styles, Airborne assistance options, replay, save layouts and geometry. No source asset or physics file was changed.

## ROMs
- NoTracin_All_Course_Performance_Integrated.gba: 12,827,420 bytes, SHA-256 `934000078f7c3448746a58f155b15d6106f6a63043f83fb3ba2515863275ee36`.
- NoTracin_All_Course_Performance_Classic.gba: 11,162,288 bytes, SHA-256 `102c7685e36e96f0e693b513b82a0ed4d06bd3305f62245e6ab88e1720b2e54b`.

## Changes
- `src/fill.s`: common ARM7TDMI clipped span walker uses signed pixel-pair coordinates before clamping (equivalent to the previous pixel-domain clamp/round). The short-span path reuses comparison flags, and the long-span count arithmetic eliminates redundant operations. Full and compact scanline modes keep exactly the former coverage. New fine-dot span walker rotates the repeating pixel pair on each row without a separate C-to-assembly function call for every scanline. Caller retains the exact starting row phase. No new framebuffer or per-face RAM allocation.
- `src/render.c`: skip two empty depth buckets at once using aligned packed heads; occupied bucket chains retain identical back-to-front order, with high half first on the GBA. Preserve the original row clipping, projection, fog, palettes, render ranges and full-resolution settings. Host fallback still uses the reference fine-dot implementation.
- All 49 core and 6 optional Airborne private data checks, all 142 protected linked asset/state sizes and 45 protected feature symbols passed. IWRAM end 0x03007ACC (below 0x03007B00 guard); EWRAM end 0x0203EE10. Classic IWRAM end 0x03007A7C, EWRAM end 0x0203EDC0. No memory guard changes. Final integrated independent rebuild byte-identical.

## Measured performance — not actual hardware FPS
Functional ARM instruction probe with exact matched face-queue semantic hashes, starting framebuffer hashes, range, raster style, and face count. Compare both old and new linked builds. Per-profile 264 matched r_flush calls: 12 per legacy course and Stunt City, 20 per Airborne bank. Two profiles: Remastered/Fine Dots (style 3, shading 2) and Genesis Fast/Smooth (style 0, shading 1). All 528 matched output framebuffer hashes agree; all 18 environments improved in both profiles. Stationary or settled scenes, not every possible camera pose. Airborne fixed range 960, source courses range 1200 in these samples, custom maps adaptive, RD range 1100 or 900 depending on style. No changes to draw-distance policy. No claim of a particular sustained range on hardware.

| Environment | Remaster / Fine Dots reduction | Genesis Fast / Smooth reduction | Matched frames |
|---|---:|---:|---:|
| Custom Big Forest | 8.60% | 8.73% | 24 |
| Custom Bay Bridge | 8.15% | 8.29% | 24 |
| Custom Acropolis | 9.18% | 9.34% | 24 |
| 32X Big Forest | 4.47% | 4.50% | 24 |
| 32X Bay Bridge | 4.75% | 4.78% | 24 |
| 32X Acropolis | 4.11% | 4.13% | 24 |
| 32X Highland | 4.19% | 4.22% | 24 |
| 32X Sand Park | 4.12% | 4.15% | 24 |
| Speed/Stunt | 7.88% | 6.57% | 24 |
| Super Stunt | 12.96% | 8.22% | 24 |
| Autocross | 11.96% | 6.22% | 24 |
| Airborne Bank 1 | 3.58% | 5.00% | 40 |
| Airborne Bank 2 | 9.70% | 4.98% | 40 |
| Airborne Bank 3 | 10.00% | 4.54% | 40 |
| Airborne Bank 4 | 6.55% | 6.67% | 40 |
| Airborne Bank 5 | 6.59% | 5.84% | 40 |
| Airborne Bank 6 | 6.36% | 5.82% | 40 |
| Stunt City | 10.31% | 10.48% | 24 |

Aggregate r_flush instructions: Remastered/Fine Dots 29,111,277 -> 27,068,332 (-7.02%); Genesis Fast/Smooth 27,246,348 -> 25,794,435 (-5.33%). All 528 output hash comparisons matched. Hashes check equality of bitmap bytes; hardware sprite overlays not included. These reductions apply to the rasterizer, not the full frame. Mean full active-frame Airborne instruction sums (six stationary bank means) reduced from 1,997,473 to 1,939,979 in Remastered/Fine Dots. This probe is not cycle accurate: no claim of real FPS or console timing. The exact quality-preserving benchmark compares queued raster content, not source geometry transformation speed.

## Verification
- 6,144 standalone linked ARM span equivalence cases (full, compact half-lines and fine-dot parity; signed edges, clipping, short/wide spans and sentinel words). All passed.
- Full final regression suite: 200 discovered, 186 passed, 14 skipped (unavailable separate Genesis Virtua Racing donor), zero failures. Intermediate suite also passed.
- Actual linked ARM controller tests: 11 existing courses driven, six Airborne banks take off/land/replay/manual recovery/legacy re-entry, three Hard/Race Drivin' replay checks, three Classic fallback course entries. All passed, no observed crash/invalid access. Flight test includes one deliberate manual recovery after successful landing. City and all 17 courses have benchmark entry/settle checks. No full human race playthrough or cycle-accurate FPS test. All prior missing scenery/physics/replay limitations remain; this is a performance pass, not a completed native Airborne port.

## Reproduction
From Source/:
```
bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/nt-perf-classic
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/nt-perf-integrated
bash tools/test_arm_span_exact.sh
python tools/benchmark_all_raster.py --old /path/to/previous-build --new /tmp/nt-perf-integrated --out /tmp/bench --city
python tools/benchmark_all_raster.py --old /path/to/previous-build --new /tmp/nt-perf-integrated --out /tmp/bench-solid --city --style 0 --dither 1
```
Use prior Flight & Replay full package to rebuild old integrated reference. Full private suite uses RD_DATA, RD_ROM, RACE_DRIVIN_ROM and VR32X_ROM; the missing Genesis VR_ROM is optional for the 14 skipped cases. `Evidence/` contains both matched-queue benchmark summaries and logs, final test logs and actual captures. Keep old checkpoint backups. This release retains the full source and private data for further work.
