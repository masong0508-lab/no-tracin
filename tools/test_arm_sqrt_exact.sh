#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${1:-/tmp/nt_sqrt_exact};mkdir -p "$OUT"
for f in crt0 fill arm_runtime; do clang --target=arm-none-eabi -mcpu=arm7tdmi -c "src/$f.s" -o "$OUT/$f.o"; done
cc -O3 -Wall -Wextra -Werror tools/arm_checked_smoke.c -o "$OUT/probe"
for v in old new; do
  extra=();if [[ $v == old ]];then extra=(-DOLD_SQRT);fi
  clang --target=arm-none-eabi -mcpu=arm7tdmi -marm -O2 -ffreestanding -fno-builtin "${extra[@]}" -c tests/arm_sqrt_exact_selftest.c -o "$OUT/$v.o"
  ld.lld -T gba.ld "$OUT/$v.o" "$OUT/crt0.o" "$OUT/fill.o" "$OUT/arm_runtime.o" -o "$OUT/$v.elf" --gc-sections
  llvm-objcopy -O binary "$OUT/$v.elf" "$OUT/$v.gba"
  python tools/fixheader.py "$OUT/$v.gba"
  sym(){ nm "$OUT/$v.elf" | awk -v s="$1" '$3==s{print "0x"$1}'; }
  printf '%s ' "$v"
  NT_SQRT_SELFTEST=$(sym sqrt_test) "$OUT/probe" "$OUT/$v.gba" 0 0 0 0 0 "$(sym __bss_end)" "$(sym __ewram_end)" "$(sym __stack_bottom)" "$(sym __stack_top)" 0 1
done
