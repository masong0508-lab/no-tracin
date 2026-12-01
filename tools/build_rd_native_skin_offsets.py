#!/usr/bin/env python3
"""Derive exact half-scale render offsets from the existing locked skin bank.
The derived header is private build output, not a replacement for the original
skin or physics model. Its values use the legacy signed nearest rounding.
"""
import argparse
import json
import tempfile
from pathlib import Path
from build_rd_player_skin import build_skin, generate as generate_original_skin


def scale(value):
    q = (2 * abs(value) + 2) // 5
    return -q if value < 0 else q


def generate(bank, out):
    ids = bank['player_model_ids']
    if ids != [68, 69, 70]:
        raise ValueError('unexpected native model order')
    with out.open('w') as f:
        f.write('/* Owner-private derived render offsets; exact legacy scale. */\n')
        for model_id in ids:
            skin = build_skin(bank['models'][model_id - 1])
            pivots = skin['pivots']
            # rd_wheel_geometry returns the source pivot only when the
            # original tread lies below it. Fail closed if the bank changes.
            for w in range(4):
                tread = min(v['offset'][1] for v in skin['vertices'] if v['wheel'] == w)
                if tread >= pivots[w][1]:
                    raise ValueError('invalid native wheel calibration')
            f.write(f'static const s16 rd_native_offsets_{model_id}[][3]={{\n')
            for v in skin['vertices']:
                pivot = pivots[v['wheel']] if v['wheel'] >= 0 else (0, 0, 0)
                row = [scale(c - p) for c, p in zip(v['offset'], pivot)]
                if any(not -32768 <= x <= 32767 for x in row):
                    raise ValueError('native render offset exceeds signed halfword')
                f.write('{' + ','.join(map(str, row)) + '},\n')
            f.write('};\n')
        f.write('static const s16 (*const rd_native_offsets[3])[3]={' +
                ','.join(f'rd_native_offsets_{i}' for i in ids) + '};\n')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--models', type=Path, required=True)
    p.add_argument('--skin', type=Path, required=True, help='locked original skin header')
    p.add_argument('--out', type=Path, required=True)
    args = p.parse_args()
    # Verify that the independently regenerated input is exactly the skin
    # that will be linked; a future generator change must not silently
    # reinterpret any protected vertex or pivot.
    with tempfile.TemporaryDirectory() as tmp:
        original = Path(tmp) / 'skin.h'
        generate_original_skin(args.models, original)
        if original.read_bytes() != args.skin.read_bytes():
            raise ValueError('regenerated skin does not match locked source header')
    generate(json.loads(args.models.read_text()), args.out)
