#!/usr/bin/env python3
"""Private coarse support surface from authentic static SH2 display triangles.

Only fills non-BSP-road height queries. This is a GBA collision adaptation,
not a reconstruction of the 68000's off-road collision rules. Use the lowest
upward-facing, sufficiently gentle surface at each sample, so elevated
structures do not replace lower ground. Never extend across unfilled samples.
"""
import argparse, hashlib, json
from pathlib import Path
import numpy as np
from export_vrd32x_sh2_scene import extract_course, ROM_SHA256

PITCH=32
N=512
TILE=8
VOID=-32768
GROUND_FRAC_BITS=4

def quantize_ground(grid):
    valid=np.isfinite(grid)
    quantized=np.maximum(0,np.rint(grid[valid]*(1<<GROUND_FRAC_BITS)))
    if np.any(quantized>32767):raise ValueError("source ground height out of signed short range")
    h=np.full(grid.shape,VOID,dtype=np.int16)
    h[valid]=quantized.astype(np.int16)
    return h

def rasterize(rom,slot,minimum):
    scene=extract_course(rom,slot)
    grid=np.full((N,N),np.inf)
    used=0
    for cell in scene['cells']:
        mesh=scene['meshes'][cell['model_offset']]
        verts=np.asarray(mesh['vertices'],dtype=np.float64)/4
        verts[:,0]+=8192;verts[:,2]+=8192;verts[:,1]+=12-minimum/32
        for face in mesh['faces']:
            p=verts[face['vertices']]
            for i in range(1,len(p)-1):
                a,b,c=p[0],p[i],p[i+1]
                normal=np.cross(b-a,c-a)
                # Native mesh winding is down-facing for walkable surfaces.
                if normal[1]>=-1e-6 or -2*normal[1]<max(abs(normal[0]),abs(normal[2])):continue
                tri=np.array([a,b,c]);lo=np.maximum(0,np.ceil(tri[:,[0,2]].min(axis=0)/PITCH).astype(int));hi=np.minimum(N-1,np.floor(tri[:,[0,2]].max(axis=0)/PITCH).astype(int))
                if np.any(lo>hi):continue
                xx,zz=np.meshgrid(np.arange(lo[0],hi[0]+1)*PITCH,np.arange(lo[1],hi[1]+1)*PITCH)
                dx=xx-a[0];dz=zz-a[2];v=b-a;w=c-a
                det=v[0]*w[2]-v[2]*w[0]
                u=(dx*w[2]-dz*w[0])/det;t=(v[0]*dz-v[2]*dx)/det
                mask=(u>=-1e-8)&(t>=-1e-8)&(u+t<=1+1e-8)
                if not mask.any():continue
                yy=a[1]+u*v[1]+t*w[1]
                dst=grid[lo[1]:hi[1]+1,lo[0]:hi[0]+1]
                np.minimum(dst,np.where(mask,yy,np.inf),out=dst);used+=1
    valid=np.isfinite(grid)
    assert valid.sum()>10000
    h=quantize_ground(grid)
    exact=np.maximum(0,grid[valid]);err0=np.rint(exact)-exact;err1=h[valid]/(1<<GROUND_FRAC_BITS)-exact
    lookup=[]; heights=[]
    for z in range(0,N,TILE):
        for x in range(0,N,TILE):
            tile=h[z:z+TILE,x:x+TILE]
            if (tile==VOID).all():lookup.append(0)
            else:lookup.append(len(heights)//(TILE*TILE)+1);heights.extend(tile.ravel().tolist())
    assert max(lookup)<65536
    return lookup,heights,dict(slot=slot,triangles=used,supported_samples=int(valid.sum()),tiles=max(lookup),min_height=float(h[valid].min()/(1<<GROUND_FRAC_BITS)),max_height=float(h[valid].max()/(1<<GROUND_FRAC_BITS)),fraction_bits=GROUND_FRAC_BITS,whole_unit_rms_error=float(np.sqrt(np.mean(err0*err0))),fractional_rms_error=float(np.sqrt(np.mean(err1*err1))))

def main():
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--manifest',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    rom=a.rom.read_bytes();assert hashlib.sha256(rom).hexdigest()==ROM_SHA256
    manifest=json.loads(a.manifest.read_text());lines=['// PRIVATE original display-mesh support samples; never commit.',f'#define VRD_GROUND_FRAC_BITS {GROUND_FRAC_BITS}'];reports=[]
    for slot,entry in enumerate(manifest['slots']):
        l,h,r=rasterize(rom,slot,entry['min_raw_plane_height']);reports.append(r)
        for name,typ,arr in [('lookup','u16',l),('height','s16',h)]:
            lines.append(f'static const {typ} ground_{name}_{slot}[] = {{')
            lines.extend(','.join(map(str,arr[i:i+32]))+',' for i in range(0,len(arr),32));lines.append('};')
    for name,typ in [('lookup','u16'),('height','s16')]:lines.append(f'static const {typ} *const ground_{name}s[] = {{'+','.join(f'ground_{name}_{s}' for s in range(5))+'};')
    a.out.write_text('\n'.join(lines)+'\n');a.report.write_text(json.dumps(reports,indent=2)+'\n');print(json.dumps(reports,indent=2))
if __name__=='__main__':main()
