#!/usr/bin/env python3
"""Private starting pose table extraction. Does not claim original race-phase semantics."""
import argparse, hashlib, json, struct
from pathlib import Path
from export_vrd32x_sh2_scene import ROM_SHA256
from vrd32x_native_routes import native_to_gba

def inspect(rom, manifest):
    if hashlib.sha256(rom).hexdigest()!=ROM_SHA256:raise ValueError('wrong US source')
    # $CDD2 calls the double-indexed table; $CE3C copies X/Y/Z/yaw, eight
    # bytes per entity. C8CC selects car kind, C8A0 course byte offset.
    formula,=struct.unpack_from('>I',rom,0x1382ba)
    assert formula==0x9382c6
    bank=formula-0x800000;out=[]
    for base in (0,0x18):
        for slot,s in enumerate(manifest['slots']):
            ptr,=struct.unpack_from('>I',rom,bank+base+4*slot)
            off=ptr-0x800000;assert 0x138300<=off<0x1386ee
            rows=[]
            for i in range(16):
                x,y,z,a=struct.unpack_from('>hhhH',rom,off+8*i)
                # Keep original coordinates verbatim. Calibrated conversion
                # of raw spawn height is a candidate, not yet validated.
                rows.append(dict(entity=i,native_x=x,native_y=y,native_z=z,heading_word=a,
                                 gba_x=native_to_gba(x),gba_z=native_to_gba(z),
                                 candidate_gba_y=12+int((y-s['min_raw_plane_height'])/32)))
            out.append(dict(base_selector=base,slot=slot,source_offset=hex(off),poses=rows))
    return dict(table='0x1382BA',formula_pointer=hex(formula),copy_routine='68k $CE3C',loader='68k $CDD2',
                phase_verified=False,integrated=False,candidates=out)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--manifest',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args()
    a.out.write_text(json.dumps(inspect(a.rom.read_bytes(),json.loads(a.manifest.read_text())),indent=2)+'\n')
