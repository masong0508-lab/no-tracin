#!/usr/bin/env bash
# Run from Source/; first argument is the portable libmgba.so.0.10 path.
set -euo pipefail
DLL=$(realpath "${1:?specify portable libmgba.so.0.10}")
OUT=${2:-build/arm-selftest}
mkdir -p "$OUT"
clang --target=arm-none-eabi -mcpu=arm7tdmi -marm -O2 -ffreestanding -fno-builtin -c tests/arm_raster_division_selftest.c -o "$OUT/test.o"
for f in crt0 fill arm_runtime; do clang --target=arm-none-eabi -mcpu=arm7tdmi -c "src/$f.s" -o "$OUT/$f.o"; done
ld.lld -T gba.ld "$OUT/test.o" "$OUT/crt0.o" "$OUT/fill.o" "$OUT/arm_runtime.o" -o "$OUT/test.elf" --gc-sections
llvm-objcopy -O binary "$OUT/test.elf" "$OUT/test.gba"
python tools/fixheader.py "$OUT/test.gba"
LD_LIBRARY_PATH="$(dirname "$DLL")${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" python tools/test_arm_raster_division.py --elf "$OUT/test.elf" --rom "$OUT/test.gba" --dll "$DLL" --out "$OUT/results.json"
