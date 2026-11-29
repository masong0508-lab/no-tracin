#!/usr/bin/env python3
"""Preserve native half-world model placement and calibrate visible rim travel.

Uses the authenticated cartridge's Q14 trig table and the existing extracted
model bank; does not change the road or scenery collision triangles. The
renderer keeps the unrounded half-coordinate through the camera transform.
The player body/physics chassis remains deliberately adapted (5/4), so the
wheel coefficients measure that actual visible radius, not an asserted
native player/world scale.
"""
import argparse, hashlib, json, math, struct
from pathlib import Path
try:
    from tools.export_racedrivin_models import SHA,TRIG
    from tools.build_rd_player_skin import build_skin,REST
except ModuleNotFoundError:
    from export_racedrivin_models import SHA,TRIG
    from build_rd_player_skin import build_skin,REST


def placement_residuals(rom,bank):
    if hashlib.sha256(rom).hexdigest()!=SHA or bank['rom_sha256']!=SHA:
        raise ValueError('expected authenticated Race Drivin donor and model bank')
    trig=struct.unpack_from('>1440h',rom,TRIG)
    result=[]
    for course in bank['maps']:
        ox,oy,oz=course['transform_origin'];rows=[]
        for instance in course['instances']:
            x,y,z=instance['source_position'];yaw=instance['yaw']
            cs,sn=trig[yaw%1440],trig[(yaw-360)%1440]
            pair=[]
            for mid,vertices in ((instance['model'],instance['vertices']), (instance['distant_model'],instance['far_vertices'])):
                raw=bank['models'][mid-1]['vertices']
                if len(raw)!=len(vertices):raise ValueError('placement vertex count changed')
                masks=[]
                for (vx,vy,vz),rounded in zip(raw,vertices):
                    exact=(x+((vx*cs-vz*sn)>>14)-ox,y+vy-oy,z+((vx*sn+vz*cs)>>14)-oz)
                    residual=[2*r-q for r,q in zip(rounded,exact)]
                    if any(bit not in (0,1) for bit in residual):raise ValueError('rounded mesh differs from source')
                    masks.append(sum(bit<<k for k,bit in enumerate(residual)))
                pair.append(masks)
            rows.append(pair)
        result.append(rows)
    return result


def wheel_phase_coeffs(bank):
    result=[]
    for mid in bank['player_model_ids']:
        skin=build_skin(bank['models'][mid-1]);row=[]
        for w in range(4):
            pivot=REST[18+w][1]*256+skin['pivots'][w][1]
            tread=min(v['coords'][1] for v in skin['vertices'] if v['wheel']==w)
            radius=(pivot-tread)/256
            if radius<=0:raise ValueError('invalid wheel radius')
            # 4096 phase units per turn; velocity Q8, coefficient Q12.
            row.append(round(4096*4096/(256*2*math.pi*radius)))
        result.append(row)
    return result


def emit_array(f,typ,name,values):
    f.write(f'static const {typ} {name}[]={{\n')
    for i in range(0,len(values),32):f.write(','.join(map(str,values[i:i+32]))+',\n')
    f.write('};\n')


def generate(rom,bank,out):
    rows=placement_residuals(rom,bank);coeffs=wheel_phase_coeffs(bank)
    with out.open('w') as f:
        f.write('/* Owner-private half-unit residuals and adapted rim travel coefficients. */\n')
        for slot,instances in enumerate(rows):
            offsets=[];values=[]
            for near,far in instances:
                offsets.append(len(values));values+=near
                if far==near:offsets.append(offsets[-1])
                else:offsets.append(len(values));values+=far
            if len(values)>=65536:raise ValueError('source model residual index overflow')
            emit_array(f,'u16',f'rd_scale_offsets_{slot}',offsets)
            emit_array(f,'u8',f'rd_scale_values_{slot}',values)
        for kind,typ in [('offsets','u16'),('values','u8')]:
            f.write(f'static const {typ} *const rd_scale_{kind}[]={{'+','.join(f'rd_scale_{kind}_{i}' for i in range(3))+'};\n')
        f.write('static const u16 rd_scale_wheel_phase[3][4]={'+','.join('{'+','.join(map(str,r))+'}' for r in coeffs)+'};\n')
    print('source model residuals:',sum(len(m) for course in rows for pair in course for m in pair),'near/far vertices; rim coefficients:',coeffs)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True)
    a=p.parse_args();generate(a.rom.read_bytes(),json.loads((a.data/'racedrivin_models.json').read_text()),a.data/'racedrivin_scale_precision.h')
