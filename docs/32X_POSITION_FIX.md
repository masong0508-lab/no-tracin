NO TRACIN' — POSITION & DRIVING FIX

Open ROM/NoTracin_Position_Fix.gba. A gas, B brake/reverse, D-pad steer, START pause/recover, SELECT camera. Both Arcade and Soft Body handling are supported.

Changes: original-road surface and elevation-aware position constraints, soft-body wheel contact stabilization, recovery-camera reset, obstruction clearance and near-field chase-camera safeguards, and grounded vehicle shadows. Original extracted scene data is unchanged. The position constraints use a sampled native collision representation, not exact original Sega physics. Cockpit fallback is used when a safe chase view cannot be established; 275 of 8,919 sampled camera checks used that fallback.

Tests: 30 completed physics-driven laps (15 per handling profile), zero recorded road misses/crashes on those laps; 18,000 deliberate steering-error stress steps; 8,919 camera pose checks; 900 compiled ARM/MMIO smoke frames; host regression logs in Evidence/position-*. ARM harness does not certify full emulator boot, hardware FPS or exact Sega AI.

ROM bytes 3846388; SHA256 7fc49eb83f8898411c9a51c5e18360069f3ed3c692fa5d868befdadd63e2c6ee
Rebuild from Source/: bash tools/build_sh2_gba_llvm.sh ../PrivateBuildData build/replica
Owner-private extracted assets; original commercial cartridge not included. Prior release evidence and documentation are historical.
