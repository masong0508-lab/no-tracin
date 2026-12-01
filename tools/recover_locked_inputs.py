#!/usr/bin/env python3
"""Recover exact private build inputs from owner-supplied ZIP checkpoints.

Never change release_lock.json, extract archive paths, or replace a conflicting
existing file. This recovers only locked input bytes, not the full history.
"""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import zipfile

ROOT = Path(__file__).resolve().parents[1]
GROUPS = ('protected_data_sha256', 'optional_airborne_data_sha256', 'optional_source_music_sha256')
MAX_INPUT_BYTES = 128 * 1024 * 1024


def recover(lock, destination, archives):
    expected = {n: h for group in GROUPS for n, h in lock[group].items()}
    destination.mkdir(parents=True, exist_ok=True)
    remaining = set(expected)
    for name, digest in expected.items():
        if Path(name).name != name or name in ('.', '..'):
            raise ValueError(f'Invalid locked name: {name}')
        path = destination / name
        if path.is_symlink():
            raise ValueError(f'Refusing symlink: {path}')
        if path.exists():
            if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
                raise ValueError(f'Existing input differs from lock: {name}')
            remaining.remove(name)
    recovered = []
    for archive in archives:
        with zipfile.ZipFile(archive) as z:
            for info in z.infolist():
                name = PurePosixPath(info.filename).name
                if name not in remaining or info.is_dir() or info.file_size > MAX_INPUT_BYTES:
                    continue
                content = z.read(info)
                if hashlib.sha256(content).hexdigest() != expected[name]:
                    continue
                # Exclusive creation: no replacement, even if another restore races.
                with (destination / name).open('xb') as out:
                    out.write(content)
                recovered.append(name)
                remaining.remove(name)
    return {'locked':len(expected), 'verified':len(expected)-len(remaining),
            'recovered':sorted(recovered), 'missing':{n:expected[n] for n in sorted(remaining)}}


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--lock', type=Path, default=ROOT/'release_lock.json')
    p.add_argument('--data', type=Path, default=ROOT/'PrivateBuildData')
    p.add_argument('archives', type=Path, nargs='+')
    args = p.parse_args()
    result = recover(json.loads(args.lock.read_text()), args.data, args.archives)
    print(json.dumps(result,indent=2))
    raise SystemExit(2 if result['missing'] else 0)
