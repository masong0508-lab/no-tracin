#!/usr/bin/env bash
# Owner-private reproduction of the final linked functional test matrix.
# Run from Source/. Synthetic timers are NOT hardware FPS measurements.
set -euo pipefail
DATA=${1:-../PrivateBuildData}
BUILD=${2:-/tmp/nt-validated}
EVIDENCE=${3:-/tmp/nt-validated-evidence}
mkdir -p "$EVIDENCE"
AIRBORNE_PREVIEW=1 bash tools/build_sh2_gba_llvm.sh "$DATA" "$BUILD"
ROM="$BUILD/NoTracin_Original_SH2_Maps.gba"
ELF="$BUILD/notracin.elf"
python tools/run_airborne_smoke.py --rom "$ROM" --elf "$ELF" --output "$EVIDENCE/arcade" --require-landing --jobs 3
for p in 1 2 3 4 5; do
    python tools/run_airborne_smoke.py --rom "$ROM" --elf "$ELF" --output "$EVIDENCE/preset-$p" --require-landing --preset "$p" --jobs 3
done
python tools/run_airborne_smoke.py --rom "$ROM" --elf "$ELF" --output "$EVIDENCE/free" --require-landing --free --preset-by-bank --jobs 3
python tools/run_arm_checked_smoke.py --rom "$ROM" --elf "$ELF" --output "$EVIDENCE/legacy" --maps 0 1 2 3 4 5 6 7 8 9 10 --drive-frames 210 --jobs 3
python tools/run_arm_checked_smoke.py --rom "$ROM" --elf "$ELF" --output "$EVIDENCE/pause" --pause --maps 8 9 10 --drive-frames 220 --jobs 3
for c in 0 1 2; do
    python tools/run_arm_checked_smoke.py --rom "$ROM" --elf "$ELF" --output "$EVIDENCE/pit-class-$c" --pit --source-clock --crew-class "$c" --maps 3 4 5 6 7 --drive-frames 220 --jobs 3
done
RD_DATA="$DATA" python -m unittest discover -s tests -v
