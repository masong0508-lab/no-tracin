#!/usr/bin/env python3
"""Extract actual source gate planes and align them to original ordered routes.
No synthetic checkpoint coordinates; adapted No Tracin' race rules are separate.
"""
import argparse, hashlib, json, math, re
from pathlib import Path
from export_vrd32x_sh2_scene import ROM_SHA256, COURSES, roadside_records, decode_model
from vrd32x_native_routes import ordered_source_points, native_to_gba


def route_rows(header, slot):
    block=re.search(r'vrd_study_'+str(slot)+r'_pts\[\d+\] = \{(.*?)\n\};',header,re.S)
    if not block: raise ValueError('missing source route')
    return [[int(x) for x in row.split(',')] for row in re.findall(r'\{([^}]+)\}',block.group(1))]


def extract(rom, header):
    if hashlib.sha256(rom).hexdigest()!=ROM_SHA256: raise ValueError('wrong original donor')
    result=[]
    for slot in range(5):
        pts=route_rows(header,slot); native,_=ordered_source_points(rom,slot,verified=False)
        if [tuple(r[:2]) for r in pts] != [(native_to_gba(x),native_to_gba(z)) for x,z in native]:
            raise ValueError('route does not match cartridge')
        lap=pts[-1][6]+pts[-1][5]; gates=[]
        for rec in roadside_records(rom,slot)[:3]:
            px,py,pz=rec['position']; x,z=8192+px/2,8192+pz/2
            angle=rec['angle']*math.tau/8192
            nx,nz=-math.sin(angle),math.cos(angle)
            def candidate(i):
                a,b=pts[i],pts[(i+1)%len(pts)]
                sa=(a[0]-x)*nx+(a[1]-z)*nz;sb=(b[0]-x)*nx+(b[1]-z)*nz
                if sa*sb>0 or abs(sb-sa)<1e-9:return None
                f=-sa/(sb-sa)
                if not 0<=f<=1:return None
                cx=a[0]+f*(b[0]-a[0]);cz=a[1]+f*(b[1]-a[1]);cy=a[2]+f*(b[2]-a[2])
                dot=(a[3]*nx+a[4]*nz)/16384
                if dot<0.75:return None
                lat=(cx-x)*nz-(cz-z)*nx
                return abs(lat),i,f,cx,cz,cy,dot
            hits=[h for i in range(len(pts)) if (h:=candidate(i)) is not None]
            if not hits:raise ValueError('gate not crossed by original main route')
            lat,i,f,cx,cz,cy,dot=min(hits)
            a=pts[i];d=round(a[6]+f*a[5])%lap
            # Source gate models are centered at the original roadside record,
            # stretched by the original x scale. Use intersection of all six
            # model extents, with an eight-unit post margin.
            extents=[]
            for ptr in rec['model_pointers']:
                if ptr:
                    vs=decode_model(rom,ptr)['vertices']
                    xs=[v[0]*rec['scale']/32768 for v in vs]
                    extents.append(min(-min(xs),max(xs)))
            span=math.floor(min(extents))-8
            if span<60 or lat+20>=span:raise ValueError('gate does not span original road route')
            gates.append(dict(role=rec['role'],source_offset=rec['rom_offset'],native_xyz=rec['position'],angle=rec['angle'],scale=rec['scale'],x2=round(x*2),z2=round(z*2),nx=round(nx*16384),nz=round(nz*16384),y=round(cy),half_span=span,d=d,segment=i,route_fraction=f,route_lateral_offset=lat,direction_dot=dot))
        origin=gates[0]['d']
        for g in gates:g['relative_d']=(g['d']-origin)%lap
        if not (0<gates[1]['relative_d']<gates[2]['relative_d']<lap):raise ValueError('source gate order mismatch')
        if lap-origin>256:raise ValueError('source start gate does not match route seam')
        result.append(dict(course=COURSES[slot],lap=lap,origin=origin,gates=gates))
    return result


def write_header(result, path):
    lines=['// Owner-private original 32X gate geometry, generated from cartridge.','static const VrdRaceGate native_race_gates[5][3] = {']
    for row in result:
        lines.append('    { '+', '.join('{'+','.join(str(g[k]) for k in ('x2','z2','nx','nz','y','half_span','d','relative_d'))+'}' for g in row['gates'])+' },')
    lines.append('};')
    path.write_text('\n'.join(lines)+'\n')

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--routes',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    result=extract(a.rom.read_bytes(),a.routes.read_text());write_header(result,a.out);a.report.write_text(json.dumps(result,indent=2)+'\n');print('15 source gates aligned to 5 original ordered roads')
