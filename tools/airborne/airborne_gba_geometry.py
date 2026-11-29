#!/usr/bin/env python3
"""Build private ROM-resident Airborne geometry arrays for an ARMv4T query module.

Uses all original road records; Q8 vertices, outward AABB rounding, Q16 slopes.
This is a stand-alone integration candidate, not a patched No Tracin game.
"""
from __future__ import annotations
import argparse, math, pathlib
from airborne_extract import load, regions, road_banks, require
from airborne_collision import Bank

Q=256

def generate(path,out):
    rev,chips=load(path);road,_,_=regions(rev,chips);banks=road_banks(road,rev)
    with out.open('w') as f:
        f.write('#include "airborne_geometry.h"\n/* PRIVATE donor-derived arrays: do not publish. */\n')
        for bank in banks:
            b=Bank(road,bank);ix=b.index;i=bank['bank'];faces=bank['faces'];f.write(f'static const AirVertex v{i}[]={{\n');first=0
            for face in faces:
                for v in face['vertices']:f.write('{'+','.join(str(round(x*Q)) for x in v)+'},\n')
            f.write(f'}};\nstatic const AirFace f{i}[]={{\n')
            for face,p,box in zip(faces,b.planes,ix['boxes']):
                v=face['vertices'];xx,yy=(round(x*Q)/Q for x in v[0][:2]);sx=sy=az=0
                if p:
                    a,n=p;rx,ry=-n[0]/n[2],-n[1]/n[2];sx=round(rx*65536);sy=round(ry*65536);az=round((a[2]+rx*(xx-a[0])+ry*(yy-a[1]))*Q)
                bb=[math.floor(x*Q)-16 if k<2 else math.ceil(x*Q)+16 for k,x in enumerate(box)]
                # Prove all in-box fixed-point products stay within signed 64-bit.
                bound=abs(sx)*max(abs(bb[k]-round(xx*Q)) for k in (0,2))+abs(sy)*max(abs(bb[k]-round(yy*Q)) for k in (1,3))
                require(bound<2**63 and -2**31<=az<2**31,'fixed geometry overflow')
                f.write(f'{{{first},{face["flags"]},{{{",".join(map(str,bb))}}},{az},{sx}LL,{sy}LL,{len(v)},{int(p is not None)}}},\n');first+=len(v)
            f.write('};\n')
            for name,typ,vals in [('id','uint16_t',[j for group in ix['bins'] for j in group]),('off','uint16_t',ix['offsets']),('cut','int32_t',[round(x*Q) for x in ix['cuts']])]:
                require(typ!='uint16_t' or max(vals)<65536,'index overflow');f.write(f'static const {typ} {name}{i}[]={{\n')
                for j in range(0,len(vals),32):f.write(','.join(map(str,vals[j:j+32]))+',\n')
                f.write('};\n')
        f.write('const AirBank air_banks[6]={\n')
        for bank in banks:
            i=bank['bank'];f.write(f'{{v{i},f{i},id{i},off{i},cut{i},{len(bank["faces"])},{bank["header"][3]}}},\n')
        f.write('};\n')
    return rev
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('rom_zip',type=pathlib.Path);p.add_argument('output',type=pathlib.Path);a=p.parse_args();print('generated',generate(a.rom_zip,a.output))
