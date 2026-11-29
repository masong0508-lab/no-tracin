#!/usr/bin/env python3
"""Read-only extraction of the US Genesis donor's verified drivetrain tables."""
import argparse, hashlib, struct
from pathlib import Path
SHA='bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'
TABLES=[('rd_native_gear_factor',0x43ec4,5),('rd_native_torque',0x43ece,378),('rd_native_downshift',0x441c2,3),('rd_native_upshift',0x441c8,3),('rd_native_cos',0x441de,1440)]
def extract(rom):
    if hashlib.sha256(rom).hexdigest()!=SHA:raise ValueError('unsupported Race Drivin donor revision')
    out=['/* Generated from owner-provided Race Drivin USA Genesis ROM. */','#ifndef RD_CLASSIC_DATA_H','#define RD_CLASSIC_DATA_H']
    for name,off,n in TABLES:
        values=struct.unpack_from(f'>{n}h',rom,off)
        out.append(f'const s16 {name}[{n}] = {{')
        out.extend('    '+','.join(map(str,values[i:i+16]))+',' for i in range(0,n,16))
        out.append('};')
    out.append('#endif')
    return '\n'.join(out)+'\n'
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();a.out.write_text(extract(a.rom.read_bytes()))
