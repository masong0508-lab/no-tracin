#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${1:-/tmp/nt_span_exact};mkdir -p "$OUT"
clang --target=arm-none-eabi -mcpu=arm7tdmi -marm -O2 -ffreestanding -fno-builtin -c tests/arm_span_exact_selftest.c -o "$OUT/test.o"
for f in crt0 fill arm_runtime; do clang --target=arm-none-eabi -mcpu=arm7tdmi -c "src/$f.s" -o "$OUT/$f.o"; done
ld.lld -T gba.ld "$OUT/test.o" "$OUT/crt0.o" "$OUT/fill.o" "$OUT/arm_runtime.o" -o "$OUT/test.elf" --gc-sections
llvm-objcopy -O binary "$OUT/test.elf" "$OUT/test.gba"
python tools/fixheader.py "$OUT/test.gba"
cc -O3 -Wall -Wextra -Werror tools/arm_checked_smoke.c -o "$OUT/probe"
sym(){ nm "$OUT/test.elf" | awk -v s="$1" '$3==s{print "0x"$1}'; }
NT_SPAN_SELFTEST=$(sym span_test) "$OUT/probe" "$OUT/test.gba" 0 0 0 0 0 "$(sym __bss_end)" "$(sym __ewram_end)" "$(sym __stack_bottom)" "$(sym __stack_top)" 0 1
