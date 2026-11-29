NO TRACIN' — 16-CAR ORIGINAL COURSE ACCURACY PASS

Open ROM/NoTracin_16_Car.gba. A gas, B brake/reverse, D-pad steer, START pause/recover, SELECT camera. Original courses are selected by default. Both Arcade and Soft Body handling are supported.

Original course Arcade field increased from seven to fifteen opponents. Uses the source cartridge's four paths per course and 15 base speed words from ROM offset $138F2E (68k load at $A7E2). The speed mapping, passing rules, staggered grid positions and GBA collision handling remain adapted, not exact original Sega AI or starting grids. Course geometry and other original extracted headers are unchanged. Local road widths, same-level pose checks, traffic spacing and soft-body fresh-spawn reset improve consistency. Nearest four middle-detail rival models are allowed where display-list room permits; remaining visible rivals use original far-detail models. Custom circuits retain seven rivals.

Verified: 30 full physics-driven laps across the five original courses, 136,609 physics steps, zero recorded player road misses or crashes during those laps. Soft Body had 250 airborne steps across the five complete runs. All 16 starting centers passed pairwise separation checks; gate-driven tests confirmed all rival centers supported by road samples. 18,000 edge-stress steps yielded no unsupported road positions or invalid ground heights on non-crash steps; intentional Sand Park steering errors did trigger a crash/recovery. 900 ARM/MMIO smoke frames, 23 additional regression tests passed, 2 skipped. In aggressive straight-throttle driving some car bodies still partly intersect or are obscured by barriers; center-based collision is not full polygon collision.

The ARM harness is not a full emulator (no BIOS, hardware timing or sprite compositor). Physical GBA FPS and full-emulator boot are unverified.

ROM bytes 3848572; SHA-256 03cee0afa4606aa777e4299946bd99f893c709447611e28d3287bae4c2c5aeed. Header and independent byte-identical rebuild verified.
Rebuild from Source/: bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/replica
Private extracted data; original commercial donor cartridge is not included. Evidence from older releases is historical; only accuracy-* logs and Accuracy_16_Car_Preview.png describe this pass.
