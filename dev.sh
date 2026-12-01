#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
cd "$ROOT"
if [[ -d "$ROOT/.venv/bin" ]]; then export PATH="$ROOT/.venv/bin:$PATH"; fi
# Paths are derived from this folder, not the former chat environment.
export RD_DATA="$ROOT/PrivateBuildData"
export VR32X_ROM="$ROOT/Donors/Virtua_Racing_Deluxe_USA.32x"
export VRD32X_ROM="$VR32X_ROM"
export RD_ROM="$ROOT/Donors/Race_Drivin_USA.md"
export RACE_DRIVIN_ROM="$RD_ROM"
export VR_ROM="$ROOT/Donors/Virtua_Racing_Genesis_USA.md"
export COURSE_VGM_DIR="$ROOT/Donors"
# Keep legacy fixture environments from inheriting build-only switches.
unset AIRBORNE_PREVIEW SOURCE_MUSIC NT_EXPERIMENT_BALANCED_SETTLE
need() { for tool in "$@"; do command -v "$tool" >/dev/null || { echo "Missing $tool. See CODEX_START.md" >&2; exit 2; }; done; }
verify() {
  need python3
  AIRBORNE_PREVIEW=1 SOURCE_MUSIC=1 python3 tools/verify_release.py --data "$RD_DATA"
  python3 tools/verify_codex_recovery.py --donors
}
build_one() {
  local variant=$1 airborne
  case "$variant" in integrated) airborne=1;; classic) airborne=0;; *) echo 'Choose integrated, classic, or all' >&2; return 2;; esac
  need clang ld.lld llvm-objcopy nm python3
  verify
  AIRBORNE_PREVIEW=$airborne SOURCE_MUSIC=1 bash tools/build_sh2_gba_llvm.sh "$RD_DATA" "$ROOT/build/$variant"
  echo "ROM: $ROOT/build/$variant/NoTracin_Original_SH2_Maps.gba"
}
case "${1:-help}" in
  verify) verify ;;
  snapshot) need python3; python3 tools/verify_codex_recovery.py --snapshot ;;
  build) case "${2:-all}" in all) build_one integrated; build_one classic;; *) build_one "$2";; esac ;;
  test) need cc python3; verify; python3 -m unittest discover -s tests -p 'test_*.py' -v ;;
  smoke)
    variant=${2:-integrated}; case "$variant" in integrated|classic) ;; *) echo 'Choose integrated or classic' >&2; exit 2;; esac
    out="$ROOT/build/$variant"
    [[ -f "$out/notracin.elf" && -f "$out/NoTracin_Original_SH2_Maps.gba" ]] || { echo 'Build the selected variant first.' >&2; exit 2; }
    python3 tools/run_arm_checked_smoke.py --rom "$out/NoTracin_Original_SH2_Maps.gba" --elf "$out/notracin.elf" --output "$out/smoke" --maps 0 1 2 3 4 5 6 7 8 9 10 --drive-frames 210 --jobs 3 ;;
  *) printf '%s\n' 'bash dev.sh verify | snapshot | build [all|integrated|classic] | test | smoke [integrated|classic]' ;;
esac
