#!/usr/bin/env python3
"""Recover five safe source branch staging positions; not Sega's original cinematic.

Each selected point is an actual additional source road-coordinate record,
near the main starting area, on attribute-bit-1 road (0x0102). Validate
9 original BSP probes around it. Heading +Z follows the adjacent grid
straight. These are source-supported pit-lane staging candidates, not a
claim of recovered original pit-stop camera or animation logic.
"""
import argparse,hashlib,json,struct
from pathlib import Path
from decode_vrd_32x_surface import RoadSurface
from vrd32x_native_routes import ordered_source_points, native_to_gba
from inspect_vrd_32x_tables import ROM_SHA256
BRANCH_INDEX=(2,46,6,4,36)

def extract(rom,manifest):
    if hashlib.sha256(rom).hexdigest()!=ROM_SHA256:raise ValueError('wrong 32X cartridge revision')
    out=[]
    for slot,index in enumerate(BRANCH_INDEX):
        nodes,_=ordered_source_points(rom,slot,verified=False)
        table=struct.unpack_from('>I',rom,0x18a04+20*slot)[0]-0x800000
        offset=table+4*(len(nodes)+index)
        x,z=struct.unpack_from('>hh',rom,offset)
        road=RoadSurface(rom,slot,verify_identity=False)
        hit=road.sample_world(x,z)
        samples=[road.sample_world(x+dx,z+dz) for dx in (-64,0,64) for dz in (-64,0,64)]
        if not hit or hit.attrib!=0x102 or not all(s and s.attrib&2 and abs(s.height-hit.height)<=64 for s in samples):
            raise ValueError(f'unsupported pit footprint on course {slot}')
        low=manifest['slots'][slot]['min_raw_plane_height']
        y=max(8*256,min(800*256,12*256+(hit.height-low)*8))
        out.append(dict(slot=slot,source_offset=hex(offset),native=[x,z,hit.height],source_attribute=hit.attrib,footprint_samples=len(samples),gba=[native_to_gba(x),native_to_gba(z),y,0],original_pit_phase_verified=False))
    return out

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=Path,required=True);p.add_argument('--manifest',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--report',type=Path);a=p.parse_args()
    poses=extract(a.rom.read_bytes(),json.loads(a.manifest.read_text()))
    a.out.write_text('// Owner-private source side-lane poses: x,z,height Q8, heading.\nstatic const s32 source_pit_poses[5][4]={\n'+''.join('    {'+','.join(map(str,p['gba']))+'},\n' for p in poses)+'};\n')
    if a.report:a.report.write_text(json.dumps(poses,indent=2)+'\n')
if __name__=='__main__':main()
