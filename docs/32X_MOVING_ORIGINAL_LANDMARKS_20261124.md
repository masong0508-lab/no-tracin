# Original 32X landmarks — full motion reconstruction

Continues the private indexed SH-2 original map build, not the old approximation. All five source courses keep the same 27,534 static display polygons, 28,081 total first-pose polygons, source collision routes and palette values. The 15 original six-pose gantries remain animated. Four previously frozen moving components now use the original local SH-2 model vertices, parent yaw, and child/world pivots.

## Source evidence and port decisions

The verified U.S. owner cartridge has SHA-256 `cc2917895842ba42ce871a07a327c5467a5b5df8b7999ccc4b7b5bea9d4caf6b`. Original 68000 code at file offsets $3872, $389C–$38B0, $3988, $3ABE and $3ADA provides the wheel counter increment (+3), shared pirate swing counter/sine, Bay increment (+30), Highland increment (+60), and Highland Y-axis field. The source SH-2 sine table is at $025B84, and the banked 68000 quarter sine table at ROM $130000. The latter has amplitude 256, so the source multiply by four makes a +/-1024-unit swing (45 degrees). These locations were confirmed against the donor bytes, with public reverse-engineering references for the 68000 routines and SH-2 transforms:

- [VRD Enhanced renderer, pinned source](https://github.com/PokaMilkTea/VirtuaRacingDeluxeEnhanced/blob/99b5ff98473d958b4e6d3d987bce0ec16c57a869/src/hle.c)
- [68000 wheel/ship routine](https://github.com/matiaszanolli/sega-vr-disasm/blob/HEAD/disasm/modules/68k/game/collision/proximity_check_with_sine_billboard.asm)
- [68000 Bay motion routine](https://github.com/matiaszanolli/sega-vr-disasm/blob/HEAD/disasm/modules/68k/game/render/sprite_param_setup.asm)
- [68000 sine quadrant lookup](https://github.com/matiaszanolli/sega-vr-disasm/blob/HEAD/disasm/modules/68k/game/physics/sine_cosine_quadrant_lookup.asm)

The new renderer rotates original vertices around their local pivots before applying parent yaw; Highland rotates around Y rather than being misclassified as a Z-axis prop. The source angular counters advance once per two GBA simulation ticks (30 Hz adaptation). Native 32X real-time cadence has not been measured, and initial phase is reset when starting a course. The original source pose tables remain ROM-only, and the existing camera-space cache is reused. The importer uses a conservative sphere around each true pivot so a moving component cannot disappear because its original stationary bounds were too small.

## Validation

Compiled production C motion code with UBSan and an identity camera transform. Compared every unique source-counter state against independent floating-point evaluation of the original lookup words and pivot geometry: 8,192 wheel, 256 pirate, 4,096 Bay, and 2,048 Highland states (14,592). Worst coordinate error 0.508 GBA world units; no bounds violation. On the actual host-compiled GBA C rasterizer, sampled 991 original route nodes × four modeled camera poses × three animation times = 11,892 new views. No blank frames or map polygon reserve exhaustion; highest queue 525 of 640 (80 reserved for other objects). The 53 first-pose differences across the moving-geometry courses arise from the corrected motion pivots/bounds/rounding. Acropolis and Sand Park remained pixel-identical at all sampled phases. Source-backed route, identity and overpass test suites: 11 passed. Earlier screenshot evidence in this package is retained as historical baseline; `moving-landmark-validation.json` and `Original_Moving_Landmarks_Preview.png` are new.

## Rebuild / test

From `Source/`, generate private headers using your own verified cartridge and the included prior collision manifest:

```sh
python3 tools/build_vrd32x_sh2_scene.py --rom '/private/Virtua Racing Deluxe (USA).32x' --manifest ../PrivateBuildData/study-manifest.json --out ../PrivateBuildData/vrd32x_sh2_scene_data.h
bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/motion
```

For source-backed tests, unzip the previous Animated Indexed package to OLD and run:

```sh
python3 tools/test_sh2_moving_landmarks.py --package .. --old OLD --rom '/private/Virtua Racing Deluxe (USA).32x' --out ../Evidence
```

The compiler is LLVM ARM7TDMI, no emulation available locally. Actual hardware boot, GBA FPS, original Mega Drive background layers, original course checkpoints/lap/AI and dynamic scenery collision still require verification/integration. This remains original-source Free Drive, not a completed Deluxe competitive race. Donor bytes and generated meshes must not be committed to a public repository; original cartridge not included.
