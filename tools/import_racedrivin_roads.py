#!/usr/bin/env python3
"""Exact US Genesis Race Drivin' road-edge extraction. Owner-private outputs only.

68k level dispatch 0x73974; 20-byte section copies at 0x73710, 0x73756,
0x772a2 and 0x774f2. Preserve original words; flags and object models are not
interpreted. The runtime converts raw edges into independent 3D triangles,
not a centreline-following vehicle. The Speed/Stunt branch seams are inferred
from matching neighbouring end cross-sections, not decoded race rules.
"""
import argparse, hashlib, json, math, struct
from pathlib import Path
SHA='bd86c32fba134c64c9698d939b9d679ad93b77a2864019b63effad1be96002e5'
MAPS=[('Speed & Stunt',[(0x49aaa,151),(0x4a676,122)],[(0x494b4,11),(0x4954e,98)],(25153,20,25069)),('Super Stunt',[(0x569d8,320)],[(0x56498,18),(0x56594,78)],(34474,20,36767)),('Autocross',[(0x58518,52)],[(0x582f6,3),(0x58320,36)],(31362,10,35760))]
def read_sections(rom,off,n):
    if off<0 or off+n*20>len(rom): raise ValueError('invalid section array')
    return [struct.unpack_from('>HhHHhHhhhH',rom,off+i*20) for i in range(n)]
def center(s):return tuple((s[k]+s[k+3])/2 for k in range(3))
def normal(a,b,c):
    u=[b[i]-a[i] for i in range(3)];v=[c[i]-a[i] for i in range(3)]
    p=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]);l=math.sqrt(sum(x*x for x in p))
    if not l:raise ValueError('degenerate triangle')
    return tuple(round(x*16384/l) for x in p)
def extract(rom):
    if len(rom)!=524288 or hashlib.sha256(rom).hexdigest()!=SHA:raise ValueError('expected exact USA Genesis Race Drivin cartridge')
    out=[]
    for mi,(name,arrays,objects,spawn) in enumerate(MAPS):
        routes=[read_sections(rom,*v) for v in arrays];allpts=[p for r in routes for s in r for p in (s[:3],s[3:6])]
        mins=[min(p[i] for p in allpts) for i in range(3)];maxs=[max(p[i] for p in allpts) for i in range(3)]
        # Keep all axes the same scale, preserve signed elevation. The flat
        # neutral landscape is an explicitly synthetic fallback at y=0.
        origin=(mins[0]-1024,min(0,mins[1]),mins[2]-1024)
        def cv(p):return tuple((p[i]-origin[i]+1)//2 for i in range(3))
        tris=[];seams=[]
        def join(a,b,route,index,extra=False):
            a0,a1,b0,b1=map(cv,(a[:3],a[3:6],b[:3],b[3:6]))
            for p in ((a0,b0,b1),(a0,b1,a1)):
                try:n=normal(*p)
                except ValueError:
                    if extra:continue
                    raise
                tris.append(dict(p=p,n=n,route=route,section=index,flag=a[-1],inferred_join=extra))
        for ri,route in enumerate(routes):
            for i in range(len(route)-1):join(route[i],route[i+1],ri,i)
            if ri==0:join(route[-1],route[0],ri,len(route)-1)
            else:
                main=routes[0]
                start=min(range(len(main)),key=lambda i:math.dist(center(main[i]),center(route[0])))
                end=min(range(len(main)),key=lambda i:math.dist(center(main[i]),center(route[-1])))
                seams.append([start,end]);join(main[start],route[0],ri,-1,True);join(route[-1],main[end],ri,len(route)-1,True)
        # Compute heading from closest actual segment, not a guessed axis.
        route=routes[0];idx=min(range(len(route)),key=lambda i:math.dist(center(route[i]),spawn));a=center(route[idx]);b=center(route[(idx+1)%len(route)])
        heading=round(math.atan2(b[0]-a[0],b[2]-a[2])*65536/math.tau)&65535
        if mi<2:
            rr,ii=(1,33) if mi==0 else (0,163);a=center(routes[rr][ii]);b=center(routes[rr][ii+1]);practice=cv(tuple(round(x) for x in a));practice_h=round(math.atan2(b[0]-a[0],b[2]-a[2])*65536/math.tau)&65535
        else:practice=cv(spawn);practice_h=heading
        grid=[[] for _ in range(64*64)];cuts=[0]*512;floor=-origin[1]//2
        for i,t in enumerate(tris):
            p=t['p'];xx=[v[0] for v in p];zz=[v[2] for v in p]
            assert min(xx)>=0 and max(xx)<16384 and min(zz)>=0 and max(zz)<16384
            for z in range(max(0,(min(zz)-40)//256),min(63,(max(zz)+40)//256)+1):
                for x in range(max(0,(min(xx)-40)//256),min(63,(max(xx)+40)//256)+1):
                    cell=z*64+x;grid[cell].append(i)
                    if min(v[1] for v in p)<floor:cuts[cell//8]|=1<<(cell%8)
        offsets=[0];ids=[]
        for g in grid:ids+=g;offsets.append(len(ids))
        assert len(ids)<65536
        out.append(dict(name=name,arrays=arrays,source_sections=routes,source_object_records=[dict(offset=off+i*14,raw=rom[off+i*14:off+(i+1)*14].hex()) for off,n in objects for i in range(n)],raw_min=mins,raw_max=maxs,transform_origin=origin,scale='1/2',source_spawn_candidate=spawn,spawn=cv(spawn),heading=heading,branch_seams=seams,triangles=tris,grid_offsets=offsets,grid_ids=ids,ground_base=floor,ground_cut_bits=cuts,practice_spawn=practice,practice_heading=practice_h))
    return out

def write(rom,out):
    maps=extract(rom);out.mkdir(parents=True,exist_ok=True)
    with (out/'racedrivin_roads.h').open('w') as f:
        f.write('/* Generated by import_racedrivin_roads.py; private owner data. */\n')
        for i,m in enumerate(maps):
            f.write(f'static const RdTri rd_tri_{i}[]={{\n')
            for t in m['triangles']:
                p=t['p'];v=','.join(str(x) for a in p for x in a);n=','.join(map(str,t['n']))
                f.write('{ {'+v+'}, {'+n+'}, '+str(t['flag'])+','+str(min(a[1] for a in p))+','+str(max(a[1] for a in p))+' },\n')
            f.write('};\n')
            for key in ('grid_offsets','grid_ids','ground_cut_bits'):
                f.write(f'static const {"u8" if key=="ground_cut_bits" else "u16"} rd_{key}_{i}[]={{\n')
                arr=m[key];f.writelines(','.join(map(str,arr[k:k+32]))+',\n' for k in range(0,len(arr),32));f.write('};\n')
        f.write('static const RdMap rd_maps[]={\n')
        for i,m in enumerate(maps):
            x,y,z=m['spawn'];px,py,pz=m['practice_spawn'];f.write(f'{{rd_tri_{i},rd_grid_offsets_{i},rd_grid_ids_{i},rd_ground_cut_bits_{i},{len(m["triangles"])},{x},{y},{z},{m["heading"]},{m["ground_base"]},{px},{py},{pz},{m["practice_heading"]}}},\n')
        f.write('};\n')
    for i,m in enumerate(maps):
        # OBJ uses exact source coordinates (unscaled) independently of GBA quantization.
        path=out/f'racedrivin_road_{i}.obj'
        with path.open('w') as f:
            f.write('# Original ROM road-edge records; source road ribbon study, not complete scenery.\n');idx=1
            for ri,r in enumerate(m['source_sections']):
                f.write(f'g route_{ri}\n');base=idx
                for s in r:
                    for p in (s[:3],s[3:6]):f.write('v %d %d %d\n'%p);idx+=1
                for k in range(len(r)-1):
                    a=base+2*k;f.write(f'f {a} {a+2} {a+3}\nf {a} {a+3} {a+1}\n')
                if ri==0:
                    a=base+2*(len(r)-1);f.write(f'f {a} {base} {base+1}\nf {a} {base+1} {a+1}\n')
    (out/'racedrivin_manifest.json').write_text(json.dumps(dict(rom_sha256=SHA,maps=maps),separators=(',',':'))+'\n')
    for m in maps:print(m['name'],sum(len(r) for r in m['source_sections']),'sections',len(m['triangles']),'triangles',sum(t['n'][1]<0 for t in m['triangles']),'downward normals',m['spawn'],m['heading'])
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',required=True,type=Path);p.add_argument('--out-dir',required=True,type=Path);a=p.parse_args();write(a.rom.read_bytes(),a.out_dir)
