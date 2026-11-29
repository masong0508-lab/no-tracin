#!/usr/bin/env python3
"""Fail closed for the full owner-private release; no smaller fallback.

The protected baseline includes every original Stunt Garage data header and
compiled asset symbol. A deliberate asset replacement requires review of the
lock and new matched runtime evidence, not removal of this check.
"""
import argparse, hashlib, json, os, re, subprocess, sys, zipfile
from pathlib import Path

def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def require(ok,message):
    if not ok:raise ValueError(message)

def verify_data(lock,data):
    for name,expected in lock['protected_data_sha256'].items():
        p=data/name
        require(p.is_file(),f'missing protected asset: {name}')
        require(sha(p)==expected,f'protected asset changed: {name}; review and revise the lock explicitly')
    print(f"PASS: {len(lock['protected_data_sha256'])} exact private build inputs")
    if os.environ.get("AIRBORNE_PREVIEW") == "1":
        optional=lock["optional_airborne_data_sha256"]
        for name,expected in optional.items():
            require((data/name).is_file() and sha(data/name)==expected, f"missing or modified Airborne input: {name}")
        print(f"PASS: {len(optional)} exact optional Airborne build inputs")

    if os.environ.get("SOURCE_MUSIC") == "1":
        optional=lock["optional_source_music_sha256"]
        for name,expected in optional.items():
            require((data/name).is_file() and sha(data/name)==expected, f"missing or modified source music: {name}")
        print(f"PASS: {len(optional)} exact optional music inputs")

def verify_build(lock,elf,rom,script):
    flags=script.read_text()
    for flag in lock['required_build_flags']:
        require(f'-D{flag}' in flags,f'required full-build flag missing: {flag}')
    require(rom.stat().st_size>=lock['minimum_rom_bytes'],'unexpected ROM shrink: review content and lock before release')
    data=rom.read_bytes()
    require(len(data)<=32*1024*1024,'GBA ROM exceeds 32 MiB')
    require(data[0xb2]==0x96 and ((sum(data[0xa0:0xbd])+data[0xbd]+0x19)&255)==0,'invalid GBA header complement')
    nm=subprocess.check_output(['nm','-S',str(elf)],text=True)
    sizes={r[3]:int(r[1],16) for l in nm.splitlines() if len(r:=l.split())==4}
    for name,size in lock['protected_symbol_sizes'].items():
        require(sizes.get(name)==size,f'missing/truncated protected ELF symbol: {name}')
    for name in lock['required_symbols']:
        require(name in sizes,f'missing gameplay feature symbol: {name}')
    if os.environ.get("AIRBORNE_PREVIEW") == "1":
        for name in ("air_banks","g_air_preview","air_preview_step","air_preview_draw","airborne_run","airborne_course_map"):
            require(name in sizes,f"missing optional Airborne feature: {name}")
    if os.environ.get("SOURCE_MUSIC") == "1":
        for name in ("music_play","music_stop","music_tick","menu_music"):
            require(name in sizes,f"missing soundtrack feature: {name}")
    addresses={r[-1]:int(r[0],16) for l in nm.splitlines() if len(r:=l.split()) in (3,4)}
    require(addresses['__bss_end']<=0x03007b00,'less than 1 KiB IWRAM stack safety reserve')
    require(addresses['__stack_bottom']==0x0203F000 and addresses['__stack_top']==0x02040000,'missing dedicated 4 KiB system stack')
    require(addresses['__ewram_end']<=addresses['__stack_bottom'],'EWRAM data overlaps system stack')
    print(f"PASS: {len(lock['protected_symbol_sizes'])} protected linked assets/state sizes; {len(lock['required_symbols'])} feature symbols; {len(data):,} bytes; SHA256 {sha(rom)}")

def verify_archive(archive):
    with zipfile.ZipFile(archive) as z:
        require(z.testzip() is None,'ZIP CRC verification failed')
        manifest=json.loads(z.read('RELEASE-MANIFEST.json'))
        listed=set(manifest['sha256']);actual=set(n for n in z.namelist() if not n.endswith('/') and n!='RELEASE-MANIFEST.json')
        require(actual==listed,'archive entries differ from release manifest')
        for name,h in manifest['sha256'].items():
            require(hashlib.sha256(z.read(name)).hexdigest()==h,f'archive member mismatch: {name}')
        require(manifest['rom'] in listed,'archive has no named ROM')
        print(f"PASS: {len(listed)} archive members match SHA-256 and CRC")

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--lock',type=Path,default=Path('release_lock.json'));p.add_argument('--data',type=Path);p.add_argument('--elf',type=Path);p.add_argument('--rom',type=Path);p.add_argument('--archive',type=Path);p.add_argument('--script',type=Path,default=Path('tools/build_sh2_gba_llvm.sh'));a=p.parse_args()
    if a.archive:verify_archive(a.archive);return
    lock=json.loads(a.lock.read_text())
    if a.data:verify_data(lock,a.data)
    if a.elf and a.rom:verify_build(lock,a.elf,a.rom,a.script)
    if not (a.data or a.elf):p.error('specify --data or --elf and --rom or --archive')

if __name__=='__main__':
    try:main()
    except (ValueError,KeyError,OSError,subprocess.CalledProcessError) as e:sys.exit(f'RELEASE BLOCKED: {e}')
