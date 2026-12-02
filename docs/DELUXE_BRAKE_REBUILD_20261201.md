# Deluxe Brake — rebuilt complete cartridges, December 1, 2026

This recovery continues main `31d7d6b020fe9ea38114f20685115c01d2d02ca4` and the native-map control evaluation in `DELUXE_CONTROL_EVALUATION_20261201.md`. The full mode-4 brake-priority cartridges are now available as playable owner-private builds. The ordinary mode-0 build remains Driving Balance; the other settling experiments are not activated. Full release recertification remains a separate gate.

## Restore without losing content

65 of the 67 input files match the original release lock byte for byte. The two missing private C headers were reconstructed from `NoTracin_Recovered_Complete_Full.zip`: both pre-separation archived source files match its verified release manifest. All six original cow placements match the locked model bank and the prior Contact Fidelity linked payload exactly. The Highland test fixture retains the original sampled-height witnesses and additionally checks exact-contact heights at those same coordinates, computed independently from the original 32X ROM's first accepting BSP plane. Both actual production host fixture variants pass, and the route-cache and five-course gate tests pass. No runtime asset or road was regenerated approximately.

The original lock is retained unchanged at `docs/locks/release_lock_pre_fixture_reserialization.json`. The revised lock changes exactly the two header serialization hashes; every other protected input, linked-size expectation, required symbol, build flag and guard is unchanged. `tools/restore_fixture_serialization.py` can reproduce both new headers into a fresh directory from the authenticated archive, original donor, locked model bank and original linked reference. It validates the revised hashes before writing. Retain original header bytes if they are found later. This is a reviewed serialization migration, not a claim that the missing raw text bytes were recovered or an exception to the input checks.

With Swift Clang/LLD/objcopy 17.0.0, both complete default builds reproduce the previous Driving Balance ROMs byte-for-byte:

| Variant | Driving Balance baseline SHA-256 | Mode-4 brake revision SHA-256 |
| --- | --- | --- |
| Integrated | `8fe57186e93e725f5e82c6853f33f27a1f8ac47da42b478a8449867f80b308e9` | `2fcbb37f477e505a73c5f8e79aef17b159a844f30b2c7481e66e4d06c1ecdb58` |
| Classic | `96c9b27f19270859a3d03888566294d5fa32bbf7191ca44489591f7b6b59eff6` | `7c94235e33f7bcc8da44b632d77f3eddbc2f1e4e5039c08817d47411894f76df` |

Both mode-4 variants relink only the changed `car.o` compiled with `WITH_VRD_DELUXE_BRAKE_PRIORITY` using the freshly reproduced complete baseline objects. Every other linked object is byte-identical. The first fresh mode-4 compile was interrupted by the execution limit; the incremental relink is recorded, not represented as a fresh full candidate compilation. The resulting ROM sizes are 31,683,924 and 29,992,632 bytes. The 142 protected linked sizes, 50 required symbols, original ROM and stack guards all pass. All 11 driving maps in each variant and six optional Airborne launch/land/recovery/reentry scenarios pass the checked linked ARM probes. The prior actual-map comparison (360 brake pairs, 21,600 ticks, 420 unchanged single-button/disturbance endpoints) remains applicable to the same control code. Real mGBA 0.10.5 controller-only tests on two Deluxe courses in each ROM compare A+B with B after identical driving prefixes: 44 common observed native ticks (11 each), exact 224-byte Car states, no fatal/error events. These are not every simulation tick or full laps. The original linked cow cue, all six placements, timer/stop, mute and scope checks pass on both ROMs. The first 24 completed private test modules passed 132 tests with no skips; the wider suite was interrupted. Additional release-lock/recovery checks and both Highland fixtures pass. Full private regression recertification, stereo PCM suite, full-course playthrough, hardware FPS and the original historical 16-file donor/auxiliary manifest remain outstanding. No claim of new FPS improvement.

## Split private delivery

Keep the original large recovery archive intact. The new smaller parts are independently verified ZIPs: Source and all 67 locked inputs, Donors and auxiliary assets, and the ROM/debug/evidence part. Extract to a new directory, never merge over edited source or replace the historical recovery. The donor part preserves 13 exact files authenticated by the earlier Tempo Precision checkpoint, plus two previously supplied VGM source logs; it is not the full historical master inventory. The included split verification receipt checks the transported files. `bash dev.sh verify` continues to require the complete historical master manifest; it has not been weakened. To rebuild from the split inputs, check the revised input lock directly and use the existing full-build scripts, with all features and optional music enabled:

```sh
AIRBORNE_PREVIEW=1 SOURCE_MUSIC=1 python3 tools/verify_release.py --data PrivateBuildData
AIRBORNE_PREVIEW=1 SOURCE_MUSIC=1 NT_EXPERIMENT_BALANCED_SETTLE=4 bash tools/build_sh2_gba_llvm.sh PrivateBuildData build/experiment-deluxe-brake-integrated
AIRBORNE_PREVIEW=0 SOURCE_MUSIC=1 NT_EXPERIMENT_BALANCED_SETTLE=4 bash tools/build_sh2_gba_llvm.sh PrivateBuildData build/experiment-deluxe-brake-classic
```

The explicitly named experimental output protects the previous full default build. The delivered cartridges preserve all 11 driving courses; Integrated includes all six Airborne environments. Original vehicle, music, camera, race and replay assets remain locked. Keep all old releases, original archives and source history. The user asked for a working cartridge and smaller recovery pieces; the revised fixture serialization and split packaging are the decisions made to achieve that without guessed asset replacements.
