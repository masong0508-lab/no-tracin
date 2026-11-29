#!/usr/bin/env python3
"""Search guidance inputs only: stock engine/grip/lab, no boost, official spawn.

This is a finite host-only search; unsuccessful trials do not prove the
absence of an unboosted driving solution. No pose/velocity injection is used.
"""
import argparse
import itertools
import json
import tempfile
from pathlib import Path
import test_rd_native_loop_host as m


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        exe = m.compile_probe(args.data.resolve(), Path(work))
        all_rows, best = [], []
        for case in sorted(m.WITNESSES):
            records = []
            for look, damp, deadzone in itertools.product([40,60,80,100,120], [0,4,8], [1,3,6]):
                row = m.run(exe, case, (look,99999,38), 0, 0,
                            steer_damp=damp, steer_deadzone=deadzone)
                records.append(row)
                if row['completion']:
                    break
            all_rows.extend(records)
            b = max(records, key=lambda r: (r['completion'], int(r['reached'].split('/')[0]), r['peak'], -r['error']))
            best.append(b)
            print(case, 'pass', sum(r['completion'] for r in records), 'trials', len(records), 'best', b['reached'], b['peak'], flush=True)
    report = dict(host_only=True, stock_engine=True, stock_lab=True, stock_grip=True,
                  boost=False, official_spawn=True, total_trials=len(all_rows),
                  completed_combinations=sum(r['completion'] for r in best),
                  best_by_combination=best, trials=all_rows)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=2)+'\n')
    print('RESULT', report['completed_combinations'], report['total_trials'], flush=True)


if __name__ == '__main__':
    main()
