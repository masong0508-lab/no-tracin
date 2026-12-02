#!/usr/bin/env python3
"""Recover exact locked private inputs from owner-supplied ZIP checkpoints.

This is an offline recovery tool, not a release verifier. Never publish the
archives or extracted data, modify release_lock.json, extract archive paths,
or replace a conflicting existing file. Optionally recover only named locked
members and export a small, hash-verified transport capsule.
"""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import stat
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
GROUPS = ('protected_data_sha256', 'optional_airborne_data_sha256', 'optional_source_music_sha256')
MAX_INPUT_BYTES = 128 * 1024 * 1024
MAX_NESTED_BYTES = 1024 * 1024 * 1024
DEFAULT_NESTED_BUDGET = 4 * 1024 * 1024 * 1024
MAX_CAPSULE_BYTES = 90 * 1024 * 1024
CHUNK = 1024 * 1024


def expected_inputs(lock, names=None):
    expected = {}
    for group in GROUPS:
        for name, digest in lock[group].items():
            if (Path(name).name != name or name in ('.', '..') or
                    '\\' in name or '/' in name):
                raise ValueError(f'Invalid locked name: {name}')
            if name in expected and expected[name] != digest:
                raise ValueError(f'Conflicting lock entries: {name}')
            expected[name] = digest
    if names is None:
        return expected
    names = set(names)
    if not names or not names <= expected.keys():
        raise ValueError(f'Unknown or empty requested lock subset: {sorted(names-expected.keys())}')
    return {name: expected[name] for name in sorted(names)}


def file_sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def ordinary_member(info):
    mode = info.external_attr >> 16
    return not info.is_dir() and not stat.S_ISLNK(mode)


def read_bounded(source, target, size, maximum):
    """Copy to scratch, never using an archive-supplied path."""
    if not 0 <= size <= maximum:
        raise ValueError('Archive member exceeds recovery limit')
    copied = 0
    digest = hashlib.sha256()
    while True:
        block = source.read(CHUNK)
        if not block:
            break
        copied += len(block)
        if copied > size or copied > maximum:
            raise ValueError('Archive member exceeded declared size')
        digest.update(block)
        target.write(block)
    if copied != size:
        raise ValueError('Archive member size mismatch')
    target.seek(0)
    return digest.hexdigest()


def recover(lock, destination, archives, *, names=None, nested_depth=5,
            nested_budget=DEFAULT_NESTED_BUDGET):
    if nested_depth < 0 or nested_budget < 0:
        raise ValueError('Negative nested archive limit')
    expected = expected_inputs(lock, names)
    if destination.is_symlink():
        raise ValueError(f'Refusing symlink destination: {destination}')
    destination.mkdir(parents=True, exist_ok=True)
    remaining = set(expected)
    for name, digest in expected.items():
        path = destination / name
        if path.is_symlink():
            raise ValueError(f'Refusing symlink: {path}')
        if path.exists():
            if not path.is_file() or file_sha(path) != digest:
                raise ValueError(f'Existing input differs from lock: {name}')
            remaining.remove(name)
    recovered = []
    origins = {}
    skipped = []
    expanded = 0

    def note(label, reason):
        # Keep the report bounded even for archives with many unusable entries.
        if len(skipped) < 100:
            skipped.append({'member': label, 'reason': reason})

    def direct(z, label):
        for info in z.infolist():
            if not remaining:
                return
            name = PurePosixPath(info.filename).name
            if name not in remaining or not ordinary_member(info):
                continue
            if info.file_size > MAX_INPUT_BYTES:
                note(f'{label}!{info.filename}', 'locked member exceeds size limit')
                continue
            # Scratch is private, and no destination is created before the
            # complete input has passed its expected SHA-256 and ZIP CRC.
            with tempfile.SpooledTemporaryFile(max_size=8*CHUNK) as temp:
                try:
                    with z.open(info) as src:
                        digest = read_bounded(src, temp, info.file_size, MAX_INPUT_BYTES)
                except (zipfile.BadZipFile, RuntimeError, ValueError) as exc:
                    note(f'{label}!{info.filename}', str(exc))
                    continue
                if digest != expected[name]:
                    continue
                with (destination / name).open('xb') as out:
                    shutil.copyfileobj(temp, out, CHUNK)
            recovered.append(name)
            origins[name] = f'{label}!{info.filename}'
            remaining.remove(name)

    def descend(z, label, depth):
        nonlocal expanded
        for info in z.infolist():
            if not remaining:
                return
            if not ordinary_member(info) or not info.filename.lower().endswith('.zip'):
                continue
            child = f'{label}!{info.filename}'
            if depth >= nested_depth:
                note(child, 'nested depth limit')
                continue
            if (info.file_size > MAX_NESTED_BYTES or
                    info.file_size > nested_budget - expanded):
                note(child, 'nested byte budget')
                continue
            # Charge the declared expansion even on a corrupt member. No
            # nested archive is unpacked into the destination filesystem.
            expanded += info.file_size
            with tempfile.TemporaryFile() as temp:
                try:
                    with z.open(info) as src:
                        read_bounded(src, temp, info.file_size, MAX_NESTED_BYTES)
                    with zipfile.ZipFile(temp) as inner:
                        direct(inner, child)
                        descend(inner, child, depth+1)
                except (zipfile.BadZipFile, RuntimeError) as exc:
                    note(child, str(exc))

    # Prefer direct members of all supplied archives before decompressing
    # any nested recovery packages. Avoid reopening once the set is complete.
    archives = list(archives)
    for archive in archives:
        if not remaining:
            break
        with zipfile.ZipFile(archive) as z:
            direct(z, str(archive))
    for archive in archives:
        if not remaining:
            break
        with zipfile.ZipFile(archive) as z:
            descend(z, str(archive), 0)
    return {'scope': 'all_locked_inputs' if names is None else 'selected_locked_inputs',
            'locked': len(expected), 'verified': len(expected)-len(remaining),
            'recovered': sorted(recovered), 'origins': origins,
            'missing': {n:expected[n] for n in sorted(remaining)},
            'nested_bytes_examined': expanded, 'nested_notes': skipped}


def export_capsule(lock, destination, output, *, names=None):
    """Export only verified requested inputs; no ROM, donor, or source history.

    The resulting ZIP is a transport capsule, not a complete game release.
    Verify again while copying and publish only after CRC/size checks.
    """
    expected = expected_inputs(lock, names)
    if output.exists() or output.is_symlink():
        raise FileExistsError(f'Refusing to replace capsule: {output}')
    if destination.is_symlink():
        raise ValueError(f'Refusing symlink destination: {destination}')
    with tempfile.TemporaryFile() as scratch:
        with zipfile.ZipFile(scratch, 'w', compression=zipfile.ZIP_DEFLATED,
                             compresslevel=6) as z:
            for name, digest in sorted(expected.items()):
                path = destination / name
                if path.is_symlink() or not path.is_file():
                    raise ValueError(f'Missing or non-regular capsule input: {name}')
                with tempfile.SpooledTemporaryFile(max_size=8*CHUNK) as temp:
                    with path.open('rb') as src:
                        observed = read_bounded(src, temp, path.stat().st_size, MAX_INPUT_BYTES)
                    if observed != digest:
                        raise ValueError(f'Capsule input differs from lock: {name}')
                    with z.open('PrivateBuildData/'+name, 'w') as dst:
                        shutil.copyfileobj(temp, dst, CHUNK)
            receipt = {'scope': 'all_locked_inputs' if names is None else 'selected_locked_inputs',
                       'purpose': 'transport only, not a complete game release',
                       'sha256': dict(sorted(expected.items()))}
            z.writestr('LOCKED-INPUTS.json', json.dumps(receipt, indent=2)+'\n')
        size = scratch.tell()
        if size > MAX_CAPSULE_BYTES:
            raise ValueError('Capsule exceeds 90 MiB; use --names to export smaller disjoint subsets')
        scratch.seek(0)
        with zipfile.ZipFile(scratch) as z:
            if z.testzip() is not None:
                raise ValueError('Capsule CRC verification failed')
            for name, digest in expected.items():
                with z.open('PrivateBuildData/'+name) as src:
                    if hashlib.file_digest(src, 'sha256').hexdigest() != digest:
                        raise ValueError(f'Capsule verification failed: {name}')
        scratch.seek(0)
        # No existing output is overwritten. Scratch is checked before the
        # public-facing name is created. Remove only our own failed copy.
        with output.open('xb') as out:
            try:
                shutil.copyfileobj(scratch, out, CHUNK)
            except BaseException:
                out.close()
                output.unlink()
                raise
    return {'path': str(output), 'bytes': size, 'sha256': file_sha(output),
            'inputs': len(expected)}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--lock', type=Path, default=ROOT/'release_lock.json')
    p.add_argument('--data', type=Path, default=ROOT/'PrivateBuildData')
    p.add_argument('--nested-depth', type=int, default=5)
    p.add_argument('--nested-budget-mib', type=int, default=4096)
    p.add_argument('--names', nargs='+', help='explicit locked subset; not release verification')
    p.add_argument('--capsule', type=Path, help='export verified requested files to a new ZIP')
    p.add_argument('archives', type=Path, nargs='*')
    args = p.parse_args()
    if not args.archives and args.capsule is None:
        p.error('supply recovery archives or --capsule')
    lock = json.loads(args.lock.read_text())
    result = recover(lock, args.data, args.archives, names=args.names,
                     nested_depth=args.nested_depth,
                     nested_budget=args.nested_budget_mib*1024*1024)
    if args.capsule is not None and not result['missing']:
        result['capsule'] = export_capsule(lock, args.data, args.capsule, names=args.names)
    print(json.dumps(result,indent=2))
    return 2 if result['missing'] else 0


if __name__ == '__main__':
    raise SystemExit(main())
