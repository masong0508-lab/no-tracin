#!/usr/bin/env python3
"""Verify original archive payloads after unpacking the Codex workspace.
Snapshot checks are for the unmodified recovery only. Donor checks stay valid
through development. Build-time input locking is handled by verify_release.py.
"""
import argparse, hashlib, json
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
def check(path, expected, size=None):
    if not path.is_file() or (size is not None and path.stat().st_size != size):
        raise SystemExit(f"RECOVERY BLOCKED: missing/wrong size {path.relative_to(ROOT)}")
    with path.open('rb') as f:
        h = hashlib.file_digest(f, 'sha256').hexdigest()
    if h != expected:
        raise SystemExit(f"RECOVERY BLOCKED: checksum mismatch {path.relative_to(ROOT)}")
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--snapshot',action='store_true')
    p.add_argument('--donors',action='store_true')
    a=p.parse_args()
    if not (a.snapshot or a.donors): p.error('choose --snapshot or --donors')
    master=json.loads((ROOT/'Recovery/MASTER-CHECKPOINT.json').read_text())['files']
    selected={n:v for n,v in master.items() if n.startswith('Donors/') or n.startswith(('Airborne/','Audio/'))}
    for n,v in selected.items():
        path=ROOT/n if n.startswith('Donors/') else ROOT/'Recovery/MasterAssets'/n
        check(path,v['sha256'],v['bytes'])
    print(f'PASS: {len(selected)} original donor and auxiliary recovery files')
    if a.snapshot:
        entries=json.loads((ROOT/'Recovery/RELEASE-MANIFEST.json').read_text())['sha256']
        for n,h in entries.items():
            path=ROOT/(n.removeprefix('Source/') if n.startswith('Source/') else 'Recovery/RECOVERED_RELEASE.md' if n=='README.md' else n)
            check(path,h)
        print(f'PASS: {len(entries)} original recovered release payloads (source, data, ROMs, evidence)')
if __name__=='__main__': main()
