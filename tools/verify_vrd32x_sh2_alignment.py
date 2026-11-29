#!/usr/bin/env python3
"""Owner-only source data cross-check: display surfaces versus all BSP route nodes."""
import argparse, json, hashlib
from pathlib import Path
import numpy as np
from export_vrd32x_sh2_scene import extract_course, ROM_SHA256, COURSES
from vrd32x_native_routes import ordered_source_points
from decode_vrd_32x_surface import RoadSurface
from build_vrd32x_sh2_scene import course_palette

def verify(rom):
    assert hashlib.sha256(rom).hexdigest()==ROM_SHA256
    report=[]
    for slot,name in enumerate(COURSES):
        s=extract_course(rom,slot);surf=RoadSurface(rom,slot,verify_identity=False);alt=RoadSurface(rom,slot,True,verify_identity=False) if slot==3 else None
        pts,_=ordered_source_points(rom,slot,verified=False);tris=[];faces=vertices=0
        for c in s['cells']:
            m=s['meshes'][c['model_offset']];v=np.array(m['vertices'],float);faces+=len(m['faces']);vertices+=len(v)
            for f in m['faces']:
                p=v[f['vertices']];tris.append(p[:3]);
                if len(p)==4:tris.append(p[[0,2,3]])
        t=np.array(tris);xz=t[:,:,[0,2]];a=xz[:,0];b=xz[:,1]-a;c=xz[:,2]-a;det=b[:,0]*c[:,1]-b[:,1]*c[:,0];valid=abs(det)>0.1;det[~valid]=1
        errors=[]
        for x,z in pts:
            hit=(alt.sample_world(x,z) if alt else None) or surf.sample_world(x,z)
            p=np.array([x*2,z*2])-a;u=(p[:,0]*c[:,1]-p[:,1]*c[:,0])/det;v=(b[:,0]*p[:,1]-b[:,1]*p[:,0])/det;good=valid&(u>=-0.001)&(v>=-0.001)&(u+v<=1.001)
            ys=t[:,0,1]+u*(t[:,1,1]-t[:,0,1])+v*(t[:,2,1]-t[:,0,1]);inds=np.flatnonzero(good)
            assert hit and len(inds), (name,x,z)
            err=float(np.min(abs(ys[inds]*8-hit.height)));assert err<=64,(name,x,z,err);errors.append(err)
        palette_off,_=course_palette(rom,slot)
        report.append(dict(course=name,mesh_cells=len(s['cells']),static_vertices=vertices,static_faces=faces,route_nodes=len(pts),matched_nodes=len(errors),max_raw_height_error=max(errors),max_gba_height_error=max(errors)/32,median_raw_height_error=float(np.median(errors)),palette_offset=hex(palette_off)))
    return report
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);a=p.parse_args();print(json.dumps(verify(a.rom.read_bytes()),indent=2))
