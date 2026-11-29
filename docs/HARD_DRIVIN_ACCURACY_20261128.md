# No Tracin' — Hard/Race Drivin' visibility and banked traffic (2026-11-28)

Private continuation of the Map Continuity checkpoint, focused on Speed & Stunt, Super Stunt and Autocross. Original roads, placement records, physics lookup data, model bank, palettes and all 32 soundtrack entries are unchanged. Includes the user's +4-semitone, 108%-tempo stereo arcade menu music. No donor ROMs are published or included separately.

## Implemented
- Traffic swept collision uses the same Q14 yaw, pitch and bank axes as the rendered source model. Original flat-case arithmetic retained; conservative rotation envelope prevents the former world-Y broad-phase from dropping sloped contacts. The relative translation sweep and candidate cache remain in use. Shape remains a model-bounds box, not exact individual body panels or an angular-motion sweep.
- Source road triangles use their existing horizontal bounds and actual vertical extrema in the pitched frustum. For each original scenery placement, the build derives a conservative ROM-only cylinder encompassing near and far meshes, half-unit residuals and ground offset. Geometry is not edited. The coarse road grouping is centered on the camera and conservatively covers the horizontal projection of the frustum. The configured far-depth limit is unchanged. Traffic uses a conservative volume for rendering as well.

## Verification
- 800 independently generated slope/bank sweeps: old 160/800, new 800/800; ASan/UBSan pass. These are bounded synthetic poses using a real source model, not all possible impacts.
- 516,800 road triangle and 90,400 placement/camera checks across the three source maps. Old algorithm rejected 438 potentially visible road triangles and 72 potentially visible scenery placements; new algorithm rejected none of those potentially visible cases in this sample. Candidates 25,741 -> 15,201 (40.94% fewer); this is a culling metric, not FPS.
- Moving-traffic cache: 43,200 equivalent full/cached queries. 144,000 actor ticks, 24 branch transitions; 3,258/3,258 structure centroid collision probes. Older scene traffic test initially expected a world-horizontal impact normal; updated to compare local axes and passed. Additional full-frame host harness initially omitted two linker modules; repaired and reran: 72 load/drive/render combinations, 936 frames.
- Full owner-data regression suite: 222 tests in 125.948s, OK with no skips. Includes all 72 stock-engine/street-tyre assisted loop cases and 144 live options/SRAM checks.
- Both linked ROMs passed 150-frame controller-driven functional checks for all three Genesis courses, plus menu stereo DMA checks. These are functional CPU probes, not cycle-accurate hardware or complete competitive races. The three gameplay captures show early-course frames and do not establish graphics parity.
- Both builds passed release-lock input/symbol checks; integrated 28,431,768 bytes, classic 26,745,364 bytes. Exact embedded PCM bank SHA256 a198a679c8762f9320b3037e065ae30da92deebf6e372ecbb1ed36ce15cdb351 in both variants. All previous protected inputs unchanged.

## Rebuild
From Source/ adjacent to PrivateBuildData/:
```
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/hard-integrated
AIRBORNE_PREVIEW=0 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/hard-classic
python tools/verify_release.py --archive /path/to/NoTracin_Hard_Drivin_Accuracy_Full.zip
```
Keep private source-derived build data private. Back up SRAM before replacing a ROM. The original donor and previous checkpoints remain in the Library.

## Limitations / next work
This is a geometry-visibility and collision-alignment pass, not new map extraction. Exact arcade physics, full scenery and terrain reconstruction, camera occlusion, complete challenge progression, original Airborne flight/scenery fidelity and physical GBA FPS remain unverified or incomplete. The Race Drivin' courses still use source-road free driving with adapted traffic and gate diagnostics; the original arcade challenge state machine is not replicated. No pitch or music changes.
