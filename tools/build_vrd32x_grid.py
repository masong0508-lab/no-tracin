#!/usr/bin/env python3
"""Recover Formula grid relative geometry from the owner-cartridge table.

CDD2 / CE3C select and copy 16 x/y/z/heading records. Bank 0 contains
longitudinal staging rows; the phase +0x18 differs for Big Forest. This
export uses bank 0's relative row arrangement and stationary absolute
coordinates, with floor heights resolved from the source BSP.
"""
import argparse,struct,hashlib,json
from pathlib import Path
from export_vrd32x_sh2_scene import ROM_SHA256
from vrd32x_native_routes import native_to_gba
from decode_vrd_32x_surface import RoadSurface

def generate(rom):
    if hashlib.sha256(rom).hexdigest()!=ROM_SHA256:raise ValueError('wrong source')
    table=struct.unpack_from('>I',rom,0x1382ba)[0]-0x800000
    assert table==0x1382c6
    rows=[]
    for slot in range(5):
        off=struct.unpack_from('>I',rom,table+slot*4)[0]-0x800000
        pts=[struct.unpack_from('>hhhH',rom,off+i*8) for i in range(16)]
        pts=pts[1:]+pts[:1]
        assert len({p[0] for p in pts})==2 and all(p[3]==0 for p in pts)
        x0,x1=sorted(set(p[0] for p in pts));center=(native_to_gba(x0)+native_to_gba(x1))//2
        z0=native_to_gba(pts[0][2])
        rows.append([(z0-native_to_gba(z),native_to_gba(x)-center) for x,y,z,h in pts])
    assert all(len(r)==16 and all(r[i][0]<=r[i+1][0] for i in range(15)) for r in rows)
    return rows
def absolute(rom, manifest):
    table=struct.unpack_from('>I',rom,0x1382ba)[0]-0x800000
    # Use stationary bank 0, with rows of identical heading on each course.
    # The alternate +0x18 Big Forest table contains dispersed moving poses,
    # not the staggered starting grid.
    # Preserve the actual X,Z,yaw, and reconstruct floor from the source BSP,
    # not the sometimes unrelated initial Y stored for rival entries.
    result=[];report=[]
    for slot in range(5):
        base=struct.unpack_from('>I',rom,table+4*slot)[0]-0x800000
        normal=RoadSurface(rom,slot);alt=RoadSurface(rom,slot,True) if slot==3 else None
        low=manifest['slots'][slot]['min_raw_plane_height'];rows=[];evidence=[]
        for entity in range(16):
            x,y,z,h=struct.unpack_from('>hhhH',rom,base+8*entity)
            hits=[v for v in [normal.sample_world(x,z),alt.sample_world(x,z) if alt else None] if v is not None]
            if not hits:gy=-1;raw=None
            else:
                raw=min(hits,key=lambda v:abs(v.height-y)).height
                gy=max(8,min(800,int((raw-low)/32)+12))
            rows.append((native_to_gba(x),native_to_gba(z),gy,h))
            evidence.append(dict(entity=entity,native=[x,y,z,h],floor_raw=raw,gba=list(rows[-1])))
        result.append(rows);report.append(dict(slot=slot,source_offset=hex(base),poses=evidence))
    return result,report

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--manifest',type=Path,required=True);p.add_argument('--report',type=Path);a=p.parse_args();rom=a.rom.read_bytes();r=generate(rom);poses,report=absolute(rom,json.loads(a.manifest.read_text()))
    a.out.write_text('// Owner-private source Formula stationary grid; source absolute poses.\nstatic const s16 source_grid[5][16][2]={\n'+''.join('    {'+','.join('{%d,%d}'%v for v in row)+'},\n' for row in r)+'};\nstatic const VrdGridPose source_grid_absolute[5][16]={\n'+''.join('    {'+','.join('{%d,%d,%d,%d}'%v for v in row)+'},\n' for row in poses)+'};\n')
    if a.report:a.report.write_text(json.dumps(report,indent=2)+'\n')
