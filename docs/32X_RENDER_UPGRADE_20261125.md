NO TRACIN' — RENDER UPGRADE (2026-11-25)

Open ROM/NoTracin_Render_Upgrade.gba in mGBA. A gas, B brake/reverse, D-pad steer, START pause/recover, SELECT camera. All five original maps, 15 opponents, Formula wheel assemblies, source palettes, animated landmarks and previous Arcade barrier collision remain in the build.

OPTIONS > 32X VIEW RANGE: FULL (default, existing adaptive 1200+ world-unit range); BALANCED (960); FAST (720); TURBO (560, 240x80 compact 3D raster presented at 240x160 via hardware BG2 affine scale, more conservative original rival LOD). Sprite HUD and menus remain full resolution. Fast is the highest mean in the matched benchmark, while Turbo is faster on two courses and tied on Highland. Turbo is optional, not an assertion that it always outperforms Fast. All modes retain the same map data, physics and number of opponents.

OPTIMIZATION: pack shared projected depth and outcodes into one record, remove redundant polygon scan and face-budget lookup, use exact padded native terrain tiles with per-sample original Highland dual-layer selection, omit unnecessary frame pointers in ARM/Thumb builds, compact even-scanline raster and direct hardware scaling. The height halo adds 1,220,592 bytes of cartridge tables; no additional terrain RAM.

MATCHED 760-VIDEO-FRAME mGBA BENCHMARK: Full 11.36 -> 12.15 FPS, Balanced 12.45 -> 13.16, Fast 13.30 -> 14.18; Turbo 13.94. FPS counts distinct game-rendered frames per emulated second, not host display refresh.

TESTED: 15/15 Arcade laps in Full and 15/15 in Turbo; 145,746 controller-driven emulator race frames, zero emulator errors. 30/30 host Arcade/Soft Body laps, 135,066 physics steps, 18,000 steering stress steps. 928,592 exact native height comparisons; 3,964 unchanged full-detail rendered views, 3,964 sampled-row comparisons; 64,096 ARM-in-mGBA division/raster assertions. Real mGBA menu pause, resume and recover transitions passed. Rebuild identical SHA-256 579d2dadded41db6f0e46fafc6e23c86a145605ea4f6846c1f3df109d6699e40.

BUILD: from Source/, bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/release. Requires LLVM/clang ARM, lld, llvm-objcopy and Python 3. PrivateBuildData contains the owner-derived generated headers, including prior source mesh and terrain data. The original commercial Sega cartridge is not included. Keep this archive private.

REPRODUCE: from Source/, bash tools/test_vrd32x_race_accuracy_host.sh ../PrivateBuildData build/host-check; python tools/compare_allpass_renderer.py --old ../PreviousRenderer --data ../PrivateBuildData --out compare.json; python tools/test_vrd32x_half_lines.py --data ../PrivateBuildData --out half.json. For mGBA, use portable libmgba.so.0.10 and its dependencies (not bundled); set LD_LIBRARY_PATH to their directory. See Evidence/ and the corresponding tools for controller-only tests.

LIMITATIONS: Still below 30 FPS. Full and Turbo completed complete races; Balanced/Fast had short five-course smoke tests. Physical hardware and legacy courses not comprehensively verified. Exact Sega AI and absolute grid/collision behavior remain adaptations from previous releases. Host comparison shows exact full-detail views under matched poses, not identical entire race frames when rendering cadence changes.
