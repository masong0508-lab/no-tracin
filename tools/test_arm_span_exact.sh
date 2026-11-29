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
read -r span_addr span_size < <(nm -S "$OUT/test.elf" | awk '$4=="hspan_rows_pixel"{print "0x"$1, "0x"$2}')
data_start=$(sym __data_start)
data_end=$(sym __data_end)
if ! (( span_size > 0 && span_addr >= data_start && span_addr + span_size <= data_end &&
        data_start >= 0x03000000 && data_end <= 0x03007b00 )); then
    echo "Remaster span walker outside the executable IWRAM budget: $span_addr + $span_size" >&2
    exit 1
fi
NT_SPAN_SELFTEST=$(sym span_test) "$OUT/probe" "$OUT/test.gba" 0 0 0 0 0 "$(sym __bss_end)" "$(sym __ewram_end)" "$(sym __stack_bottom)" "$(sym __stack_top)" 0 1
