# No Tracin' — Original Playable Start & US Traffic Lanes (2026-11-28)
Owner-private continuation of Native Traffic Road. Earlier checkpoints remain in the Library. Do not publish commercial donors or private build data.

## Source findings and changes
- The original USA Race Drivin' Genesis course loader initializes an introductory pose, but the caller at $68A9E subsequently invokes the actual playable start routine at $6BEBE. Executing the numerical body with authentic source section records gives section 3 for Speed & Stunt/Super Stunt and section 0 for Autocross. Region selection uses the US lane layout ($FFF9D2=1; copied to $FFF9D0). The prior loader-coordinate placement and improvised road apron were incorrect for playable race entry.
- The new owner-private header retains all 3 start positions at Q8 precision, including native half-unit X/Z values; headings are converted to 65536 units per turn. Reset, respawn and boundary recovery use the same original playable spawn. Practice spawn is unchanged. Map markers use the new positions, while the gate and intro metadata remain separate and unchanged. The old authored start apron is removed.
- The original US traffic routine mirrors the lane weighting relative to the previous implementation. Correct lane orientation is applied for forward and reverse traffic. No road mesh asset was altered. Original first controllable traffic phase and complete choreography remain unverified.

## Verification
- Full source/host suite: **234 tests passed, zero failures or skips** (192.808 seconds). New red/green evidence: all 3 previous start poses differed; corrected poses match. All 400 original test poses previously differed under the USA lane flag; 4,000/4,000 corrected poses match 1,003,879 original 68000 instructions on sampled non-junction sections.
- Linked ARM binary functional probes: all three courses on both builds, exact reset pose at function return; after initial suspension settling X/Z remain exact, Y changed by 5-6 Q8 units at the sampled frames, yaw changed by at most 28 units out of 65536. Countdown held position. The 85-frame integrated throttle-only check showed initial progress on all three maps. In the 180-frame Autocross check the car crossed a boundary and reset; longer unsteered driving on other courses can leave the road. These are not full driven races or an emulator/hardware FPS benchmark. See Evidence/PlayableStart (failed initial strict post-settle checks preserved as well).
- All three actual playable starts are supported by source road triangles. All 18 near-road pressure fixture faces survive; 2,584,000 conservative visibility checks passed. No invented starting pavement remains.
- Release locks: 52 common private inputs including the new header, 7 optional Airborne and 3 optional music inputs, 142 protected linked asset/state sizes and 49 feature symbols. Both ROMs contain the exact preceding 15,561,776-byte music bank and 48,072-byte moo payload. Linked menu and cow audio-control probes passed. These do not produce an audible waveform; no hardware/emulator sound confirmation was possible.
- Previews/Playable_Start_Frames.png shows actual linked-ROM framebuffer captures, at start and after short straight-throttle checks. The renderer still does not reproduce all original scenery, road continuity or graphical details. These are not full emulator screenshots.

## Rebuild and regenerate
From Source/ with sibling PrivateBuildData/:
```
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/nt-start-integrated
AIRBORNE_PREVIEW=0 bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData /tmp/nt-start-classic
python tools/extract_rd_playable_start.py --rom /private/Race_Drivin_USA.md --data ../PrivateBuildData --output /tmp/start.h --trace /tmp/poses.json
cmp /tmp/start.h ../PrivateBuildData/racedrivin_playable_start.h
python tests/test_rd_traffic_pose_native.py --rom /private/Race_Drivin_USA.md --data ../PrivateBuildData --count 4000
```
Set donor environment variables as described in Source/docs/ORIGINAL_GENESIS_COW_20261128.md, including RD_ROM, RACE_DRIVIN_ROM, RD_DATA, VR_ROM, VR32X_ROM and COURSE_VGM_DIR. `python -m unittest discover -s tests -v` runs the suite. Save structure is unchanged; back up saves before testing.

## Outstanding
Recover complete original traffic staging and phase progression, actual missing road/scenery geometry (not merely face-selection tests), full-course steering and physics, audible output and original arcade timing/physical GBA FPS. No new music or audio engine changes this pass. The source-derived playable initialization is distinct from complete original physics or exact first controllable traffic placement.

## ROM SHA-256
- Classic: 26,796,140 bytes; `c387cd34306f5bfe2e5f0d5db6e629dca2bbfab66fa7349d535e7535ee6a4eab`
- Integrated: 28,482,712 bytes; `d1a46d1bff50c79b4bb49c0392e465a9d7b24e26cdc492c7f331d4fc2e0b8a04`
