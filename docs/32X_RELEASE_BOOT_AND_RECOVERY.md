# Release boot and recovery pass

- Standard GBA boot header identification sequence (as used by devkitPro gbafix) and complement; explicit Mode 4 affine identity, interrupt and DMA reset state, masked interrupts during startup.
- The title screen and course selector now default to the five authentic 32X display meshes. L/R still changes to the custom course set. Original scenery animates during the title/menu flyover.
- High/low/high timer reads prevent torn samples across cascaded timer rollovers.
- START > Recover Car uses the existing safe pose and does not refund race time or grant gates. A fall into unsupported terrain below the saved elevation now recovers early, in both Arcade and Free Drive.
- Experimental soft-body changes were rejected after full-course tests failed to show improvement. The proven Arcade handling remains the default for new saves.

Rebuild with `bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/replica` from Source/. The owner-private headers are unchanged from the previous gate-racing milestone.

`tests/arm_boot_smoke.c` is a narrow ARM instruction/MMIO harness, NOT a complete GBA emulator. It models the instructions executed by this build, memory, immediate DMA, and synthetic VCOUNT/timers; it does not run a BIOS or model cycle-accurate hardware/audio/sprites. It starts with dirty RAM, selects each source course through synthetic controller keys, and checks rendered frames, active race state, progress and memory writes. For this exact build, run:

```
cc -O3 tests/arm_boot_smoke.c -o build/arm_boot_smoke
for i in 0 1 2 3 4; do
  a=$(printf '%08x' $((0x0808b968+(i+3)*0x44)))
  build/arm_boot_smoke build/replica/NoTracin_Original_SH2_Maps.gba 03003980 0300423c "$a" 03004290 03003984 "$i"
done
```

If code changes, obtain symbol addresses from `llvm-objdump -t build/replica/notracin.elf` and derive the expected track pointer from the `g_tracks` symbol and struct size. See previous gate-racing document for host race tests. All five new executable-level smoke sessions passed, all 15 complete host-controller laps passed, and ten legacy host regressions passed. Real emulator/physical GBA FPS and BIOS compatibility are not certified. The original background layers, original vehicles and Sega competition logic remain incomplete.
