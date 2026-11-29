#!/usr/bin/env python3
"""Calibrate a supported GBA starting lane from the exact Genesis approach.
The donor loader spawn, gate trigger, and road mesh remain untouched. The
source loader's X/Z is beyond the edge of the recovered collision ribbon;
project laterally onto the appropriate low-level main-road approach. The
rendered guide marks the recovered gate cross-section, not an original decal.
"""
import argparse, hashlib, json, math
from pathlib import Path
from import_racedrivin_roads import extract
from extract_rd_start import extract as start_extract
from build_rd_map_preview import rasterize
SHA='bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'

def cross_section(route,i,target):
    a,b=route[i],route[(i+1)%len(route)]
    c=lambda p:[(p[j]+p[j+3])/2 for j in range(3)]
    ca,cb=c(a),c(b);dx,dz=cb[0]-ca[0],cb[2]-ca[2]
    t=((target[0]-ca[0])*dx+(target[2]-ca[2])*dz)/(dx*dx+dz*dz)
    assert 0<=t<=1,(i,t)
    l=[a[j]+t*(b[j]-a[j]) for j in range(3)];r=[a[j+3]+t*(b[j+3]-a[j+3]) for j in range(3)]
    mid=[(u+v)/2 for u,v in zip(l,r)]
    return mid,l,r,round(math.atan2(dx,dz)*65536/math.tau)&65535,t

def build(rom,data):
    assert hashlib.sha256(rom).hexdigest()==SHA
    maps=extract(rom);starts=start_extract(rom,data);report=[]
    for slot,(m,s) in enumerate(zip(maps,starts)):
        route=m['source_sections'][0];si=(150,319,49)[slot];gi=(0,0,50)[slot]
        mid,l,r,h,t=cross_section(route,si,s['source_start']);g,gl,gr,gh,gt=cross_section(route,gi,s['source_gate'])
        origin=m['transform_origin'];cv=lambda v:[round((v[i]-origin[i])/2) for i in range(3)]
        # The chosen low road approaches are the closest longitudinal sections
        # to the loader, not the nearby elevated crossing at Speed/Stunt.
        assert abs(mid[1]-s['source_start'][1])<=32 and abs(g[1]-s['source_gate'][1])<=32
        width=math.hypot(l[0]-r[0],l[2]-r[2]);offset=math.hypot(mid[0]-s['source_start'][0],mid[2]-s['source_start'][2])
        assert offset>width/2, (slot,offset,width)
        assert abs(((h-gh+32768)&65535)-32768)<1024
        aligned=cv(mid);gate=cv(g);left=cv(gl);right=cv(gr)
        left[1]+=1;right[1]+=1
        oldbits,_=rasterize(m,s);bits,marks=rasterize(m,s,aligned);assert bits==oldbits
        report.append(dict(name=m['name'],native_start=s['source_start'],native_gate=s['source_gate'],source_start_segment=si,source_gate_segment=gi,source_start_fraction=t,source_gate_fraction=gt,source_start_lateral_offset=offset,source_road_half_width=width/2,aligned=aligned,heading=h,gate_center=gate,gate_line=[left,right],marker=marks[0]))
    return report

def write(rows,out):
    def array(name,typ,vals):return 'static const '+typ+' '+name+'[3]['+str(len(vals[0]))+']={\n'+',\n'.join('{'+','.join(map(str,v))+'}' for v in vals)+'\n};\n'
    s='/* Owner-private source approach alignment; original loader and gate remain preserved separately. */\n'
    s+=array('rd_aligned_start','s16',[r['aligned'] for r in rows]);s+='static const u16 rd_aligned_heading[3]={'+','.join(str(r['heading']) for r in rows)+'};\n'
    s+=array('rd_gate_line','s16',[sum(r['gate_line'],[]) for r in rows]);s+=array('rd_aligned_marker','u8',[r['marker'] for r in rows]);out.write_text(s)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',required=True,type=Path);p.add_argument('--data',required=True,type=Path);p.add_argument('--evidence',required=True,type=Path);a=p.parse_args();rows=build(a.rom.read_bytes(),a.data);write(rows,a.data/'racedrivin_start_alignment.h');a.evidence.write_text(json.dumps(rows,indent=2)+'\n');print(json.dumps(rows,indent=2))
