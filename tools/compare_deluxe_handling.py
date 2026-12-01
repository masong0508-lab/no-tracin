#!/usr/bin/env python3
"""Matched owner-private Deluxe map handling evaluation, not a cartridge build.

Only the exact locked geometry/model inputs are needed. The two unrelated
cow/race test fixture headers and soundtrack/flight assets are not consumed.
Do not use this subset check as a replacement for verify_release.py.
"""
import argparse
import csv
from concurrent.futures import ThreadPoolExecutor
import hashlib
import itertools
import json
import os
from pathlib import Path
import re
import statistics
import subprocess

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'src'
MODULES = ('menu', 'vr_cheats', 'car', 'rd_surface', 'rd_classic', 'render',
           'track', 'tune', 'vrd32x_study', 'vrd32x_sh2_scene', 'vrd32x_race', 'vrd32x_vehicle')
MODES = {'default': (), 'balanced': ('WITH_VRD_BALANCED_SETTLE',),
         'conservative': ('WITH_VRD_BALANCED_SETTLE', 'WITH_VRD_SETTLE_CONSERVE_FRAME'),
         'mirror': ('WITH_VRD_BALANCED_SETTLE', 'WITH_VRD_MIRROR_FRAME'),
         'brake': ('WITH_VRD_DELUXE_BRAKE_PRIORITY',)}
DRIVE_FIELDS = 'map kind motion profile turn bump lateral_q8 forward_q8 heading steer peak air hits blocks lost x z rpm gear disturbed'.split()
BRAKE_FIELDS = 'map kind motion profile rolling mismatched_ticks unsafe_brake unsafe_both throttle_brake throttle_both'.split()
CONFIGS = tuple(itertools.product(range(3, 8), range(3), range(3), range(4)))


def sha(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def geometry_lock(data):
    lock = json.loads((ROOT / 'release_lock.json').read_text())['protected_data_sha256']
    unused = {'rd_cow_placements.h', 'vrd32x_race_fixture.h'}
    required = {name: digest for name, digest in lock.items() if name not in unused}
    for name, digest in required.items():
        if not (data / name).is_file() or sha(data / name) != digest:
            raise SystemExit(f'Geometry comparison blocked: missing or changed {name}')
    return required


def summarize_drive(rows):
    out = {}
    for bump in (0, 1):
        part = [r for r in rows if r['bump'] == bump]
        neutral = [r for r in part if r['turn'] == 0]
        index = {(r['map'], r['kind'], r['motion'], r['profile'], r['turn']): r for r in part}
        pairs = [(l, index[l['map'], l['kind'], l['motion'], l['profile'], 1])
                 for l in part if l['turn'] == -1]
        clean = lambda r: not any(r[k] for k in ('air', 'hits', 'blocks', 'lost', 'steer'))
        out[str(bump)] = {
            'routes': len(part), 'clean': sum(map(clean, part)),
            'neutral_cases': len(neutral),
            'neutral_mean_abs_lateral': statistics.mean(abs(r['lateral_q8']) / 256 for r in neutral),
            'neutral_max_abs_lateral': max(abs(r['lateral_q8']) / 256 for r in neutral),
            'neutral_mean_forward': statistics.mean(r['forward_q8'] / 256 for r in neutral),
            'neutral_max_abs_heading': max(abs(r['heading']) for r in neutral),
            'steering_pairs': len(pairs),
            'mean_paired_heading_mismatch': statistics.mean(abs(l['heading'] + r['heading']) for l, r in pairs),
            'mean_paired_lateral_mismatch': statistics.mean(abs(l['lateral_q8'] + r['lateral_q8']) / 256 for l, r in pairs),
            'mean_paired_forward_mismatch': statistics.mean(abs(l['forward_q8'] - r['forward_q8']) / 256 for l, r in pairs),
        }
    return out


def run(args):
    data = args.data.resolve(); out = args.out.resolve()
    required = geometry_lock(data)
    out.mkdir(parents=True, exist_ok=False)
    (out / 'gba_host.h').write_text((SRC / 'gba.h').read_text().replace('target("arm"), ', ''))
    for tool, source, target in (('build_vrd32x_vertical_bounds.py', 'vrd32x_sh2_scene_data.h', 'vrd32x_vertical_bounds.h'),
                                 ('build_rd_vertical_bounds.py', 'racedrivin_models.json', 'rd_vertical_bounds.h')):
        subprocess.run(['python3', str(ROOT / 'tools' / tool), str(data / source), str(out / target)], check=True)
    subprocess.run(['python3', str(ROOT/'tools/build_rd_native_skin_offsets.py'), '--models', str(data/'racedrivin_models.json'),
                    '--skin', str(data/'racedrivin_player_skin.h'), '--out', str(out/'racedrivin_native_skin_offsets.h')], check=True)
    flags = re.findall(r'-DWITH_\w+', (ROOT/'tools/build_sh2_gba_llvm.sh').read_text().split('FLAGS=')[1].splitlines()[0])
    common = [args.cc, '-O2', '-D_GNU_SOURCE', '-ffunction-sections', '-fdata-sections', '-Wno-pointer-to-int-cast',
              '-include', str(out/'gba_host.h'), '-I'+str(SRC), '-I'+str(data), '-I'+str(out), *flags]
    def obj(mod):
        path = out / (mod + '.o')
        subprocess.run([*common, '-c', str(SRC/(mod+'.c')), '-o', str(path)], check=True, timeout=120)
        return str(path)
    with ThreadPoolExecutor(max_workers=min(args.jobs, 3)) as pool:
        objects = dict(zip(MODULES, pool.map(obj, MODULES)))
    report = {'scope': 'owner-private host map reset, no cartridge build or emulator timing',
              'locked_geometry_inputs': required, 'compiler': subprocess.check_output([args.cc, '--version'], text=True).splitlines()[0],
              'source_sha256': {str(p.relative_to(ROOT)): sha(p) for p in [*(SRC/(m+'.c') for m in MODULES),
                   SRC/'softbody.c', ROOT/'tests/deluxe_map_handling_host.c', ROOT/'tests/rd_options_all_maps_host.c',
                   ROOT/'tools/build_sh2_gba_llvm.sh', Path(__file__).resolve()]}, 'modes': {}}
    all_rows = {}
    for mode in args.modes:
        extra = ['-D'+flag for flag in MODES[mode]]
        linked = objects.copy()
        if mode == 'brake':
            car = out/'brake-car.o'
            subprocess.run([*common, *extra, '-c', str(SRC/'car.c'), '-o', str(car)], check=True, timeout=120)
            linked['car'] = str(car)
        exe = out/mode
        subprocess.run([*common, *extra, '-Wl,--gc-sections', str(ROOT/'tests/deluxe_map_handling_host.c'),
                        *linked.values(), '-o', str(exe)], check=True, timeout=120)
        result = {}
        for operation in args.cases:
            if operation == 'drive':
                fields = DRIVE_FIELDS
                cases = [(*a, 0, bump) for a in CONFIGS for bump in (0, 1)]
                cases += [(*a, turn, bump) for a in itertools.product(range(3,8),range(3),(2,),(0,))
                          for turn in (-1,1) for bump in (0,1)]
            else:
                fields = BRAKE_FIELDS
                cases = [(*a, rolling) for a in CONFIGS for rolling in (0,1)]
            def one(case):
                run = subprocess.run([str(exe), operation, *map(str, case)], check=True,
                                     capture_output=True, text=True, timeout=30)
                values = list(map(int, run.stdout.strip().split(',')))
                if len(values) != len(fields):
                    raise ValueError(f'Unexpected output from {mode}: {run.stdout}')
                return dict(zip(fields, values))
            with ThreadPoolExecutor(max_workers=args.jobs) as pool:
                rows = list(pool.map(one, cases))
            path = out/f'{mode}-{operation}.csv'
            with path.open('w') as stream:
                writer = csv.DictWriter(stream, fieldnames=fields); writer.writeheader(); writer.writerows(rows)
            all_rows[mode,operation] = rows
            metrics = summarize_drive(rows) if operation == 'drive' else {
                'pairs': len(rows), 'divergent_pairs': sum(r['mismatched_ticks'] != 0 for r in rows),
                'mismatched_ticks': sum(r['mismatched_ticks'] for r in rows),
                'unsafe_pairs': sum(bool(r['unsafe_brake'] or r['unsafe_both']) for r in rows)}
            result[operation] = {'csv_sha256':sha(path), 'metrics':metrics}
        report['modes'][mode] = result
        print(mode,json.dumps(result),flush=True)
    if ('default','drive') in all_rows and ('brake','drive') in all_rows:
        report['brake_candidate_normal_endpoints_equal'] = all_rows['default','drive'] == all_rows['brake','drive']
        if not report['brake_candidate_normal_endpoints_equal']:
            raise SystemExit('Brake candidate changed a single-button driving endpoint')
    if ('brake','brake') in all_rows:
        rows = all_rows['brake','brake']
        if any(r['mismatched_ticks'] or r['unsafe_brake'] or r['unsafe_both'] for r in rows):
            raise SystemExit('Brake candidate failed grounded command equivalence')
    (out/'summary.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data', type=Path, default=Path(os.environ.get('RD_DATA', ROOT/'PrivateBuildData')))
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--modes', nargs='+', choices=tuple(MODES), default=list(MODES))
    parser.add_argument('--cases', nargs='+', choices=('drive','brake'), default=['drive','brake'])
    parser.add_argument('--cc', default=os.environ.get('HOST_CC','cc'))
    parser.add_argument('--jobs', type=int, default=4)
    run(parser.parse_args())
