#!/usr/bin/env python3
"""Authenticated US Genesis Race Drivin' model-bank and placement extraction.

0x70b5a resolves id through word offsets at 0x4b1de (x2); 0x70bcc
copies the counts/id and locates the face stream. 0x6d2d0 consumes
byte indices; 0x6d300 advances count+3. 0x73618/0x7369a (and the
other level loaders) copy the 14-byte placement record. 0x6cfda,
0x731f6/0x7321c and 0x7330e use the original Q14 yaw lookup table
(1440 units/revolution). The normal/auxiliary triples, line commands,
materials and raw flags are retained, not interpreted as new physics.
Outputs are owner-private; never redistribute the original donor ROM.
"""
import argparse,hashlib,json,math,struct
from pathlib import Path
from import_racedrivin_roads import SHA,MAPS,extract as extract_roads
from rd_polygon_topology import tessellate
BANK=0x4b1de
PLAYER_TABLE=0x4556c
TRIG=0x441de

def decode_model(rom,kind,start,end):
    if not 0<=start<end<=len(rom) or end-start<12:raise ValueError('model range')
    nv,na,nf,mid,flags,metadata=struct.unpack_from('>6H',rom,start)
    if mid!=kind or not 1<=nv<=255 or nv+na>256:raise ValueError('model counts/id')
    q=start+12+6*(nv+na)
    if q>end:raise ValueError('vertex range')
    allv=list(struct.iter_unpack('>hhh',rom[start+12:q]));faces=[]
    for _ in range(nf):
        if q+3>end:raise ValueError('face range')
        n,k=rom[q:q+2]
        if not 2<=n<=9 or q+n+3>end:raise ValueError('face length')
        ix=list(rom[q+2:q+2+n])
        if max(ix)>=nv or k>=nv+na:raise ValueError('index range')
        faces.append(dict(indices=ix,auxiliary_index=k,material=rom[q+n+2]));q+=n+3
    if end-q not in (0,1):raise ValueError('unexpected bytes at model end')
    return dict(id=kind,offset=start,end=end,flags=flags,metadata=metadata,vertices=allv[:nv],auxiliary=allv[nv:],faces=faces,padding=rom[q:end].hex())

def extract(rom):
    if len(rom)!=524288 or hashlib.sha256(rom).hexdigest()!=SHA:raise ValueError('expected exact USA Genesis Race Drivin cartridge')
    ptr=struct.unpack_from('>121H',rom,BANK)
    if ptr[0]!=0 or BANK+2*ptr[-1]!=0x56444 or any(a>=b for a,b in zip(ptr[1:],ptr[2:])):raise ValueError('model offset table')
    models=[decode_model(rom,k,BANK+2*ptr[k],BANK+2*ptr[k+1]) for k in range(1,120)]
    players=list(rom[PLAYER_TABLE:PLAYER_TABLE+3]);assert players==[68,69,70] and rom[PLAYER_TABLE+3]==255
    trig=struct.unpack_from('>1440h',rom,TRIG);assert (trig[0],trig[360],trig[720],trig[1080])==(16384,0,-16384,0)
    maps=[]
    for m in extract_roads(rom):
        instances=[];ox,oy,oz=m['transform_origin']
        for r in m['source_object_records']:
            raw=bytes.fromhex(r['raw']);near,far,yaw,x,y,z,mid,flags,radius=struct.unpack('>BBhHhHBBH',raw)
            if not 1<=mid<=119:raise ValueError('invalid placement model id')
            cs=trig[yaw%1440];sn=trig[(yaw-360)%1440]
            # Source rotation before translation, identical Q14 lookup and
            # source-to-port half-scale used by the road extraction.
            def placed(k):return [((x+((vx*cs-vz*sn)>>14)-ox+1)//2,(y+vy-oy+1)//2,(z+((vx*sn+vz*cs)>>14)-oz+1)//2) for vx,vy,vz in models[k-1]['vertices']]
            vertices=placed(mid)
            distant=far if 1<=far<=119 and far!=mid else mid
            far_vertices=placed(distant) if distant!=mid else vertices
            if any(not -32768<=v<=32767 for p in vertices+far_vertices for v in p):raise ValueError('port coordinate range')
            origin=((x-ox+1)//2,(y-oy+1)//2,(z-oz+1)//2)
            rbound=max(radius//2+2,math.ceil(max(math.dist(p,origin) for p in vertices+far_vertices))+2)
            instances.append(dict(offset=r['offset'],raw=r['raw'],near_model=near,far_model=far,model=mid,flags=flags,yaw=yaw,source_position=[x,y,z],source_radius=radius,origin=origin,radius=rbound,vertices=vertices,distant_model=distant,far_vertices=far_vertices))
        maps.append(dict(name=m['name'],transform_origin=m['transform_origin'],instances=instances))
    return dict(rom_sha256=SHA,bank_offset=BANK,bank_end=0x56444,player_model_ids=players,models=models,maps=maps,limitations='Raw model materials/auxiliary data preserved; no claim of exact palette, dynamic transforms, visibility switching or original scenery collision.')

def write_obj(path,models,instances=None):
    with path.open('w') as f:
        f.write('# Source model bank; raw material numbers; no fabricated original MTL.\n')
        base=1
        for n,(mid,verts) in enumerate((m['id'],m['vertices']) for m in models) if instances is None else enumerate((i['model'],i['vertices']) for i in instances):
            f.write(f'o model_{mid:03d}_instance_{n:03d}\n');m= models[mid-1]
            for p in verts:f.write('v %d %d %d\n'%p)
            for face in m['faces']:
                f.write('usemtl source_%02d\n'%face['material']);ix=face['indices'];f.write(('l' if len(ix)==2 else 'f')+' '+' '.join(str(base+i) for i in ix)+'\n')
            base+=len(verts)

def render_faces(model):
    for f in model['faces']:
        ix=f['indices'];n=len(ix)
        if n==2:continue # Raw line commands are exported, not polygon-filled.
        for poly in tessellate(model['vertices'],ix):yield poly,f['material']

def write(rom,out):
    data=extract(rom);out.mkdir(parents=True,exist_ok=True);models=data['models']
    (out/'racedrivin_models.json').write_text(json.dumps(data,separators=(',',':'))+'\n')
    write_obj(out/'racedrivin_model_bank.obj',models)
    for mid in data['player_model_ids']:
        # Single-model OBJ keeps native coordinates, all face and line records.
        m=models[mid-1]
        with (out/f'racedrivin_player_{mid}.obj').open('w') as f:
            f.write(f'# Original Race Drivin player model {mid} in native units\no model_{mid}\n')
            for p in m['vertices']:f.write('v %d %d %d\n'%p)
            for face in m['faces']:
                ix=face['indices'];f.write('usemtl source_%02d\n'%face['material']);f.write(('l' if len(ix)==2 else 'f')+' '+' '.join(str(1+i) for i in ix)+'\n')
    for i,m in enumerate(data['maps']):write_obj(out/f'racedrivin_scene_{i}.obj',models,m['instances'])
    with (out/'racedrivin_models.h').open('w') as f:
        f.write('/* Exact owner-private model bank; initial static placements. */\n')
        for m in models:
            mid=m['id'];f.write(f'static const RdModelFace rd_model_faces_{mid}[]={{\n')
            for ix,mat in render_faces(m):f.write('{{'+','.join(map(str,ix+[0]*(4-len(ix))))+'},'+f'{len(ix)},{mat}'+'},\n')
            f.write('};\n')
        for i,m in enumerate(data['maps']):
            for j,ins in enumerate(m['instances']):
                f.write(f'static const Sh2Vertex rd_scene_v_{i}_{j}[]={{\n');f.writelines('{%d,%d,%d},\n'%p for p in ins['vertices']);f.write('};\n')
                if ins['distant_model']!=ins['model']:
                    f.write(f'static const Sh2Vertex rd_far_v_{i}_{j}[]={{\n');f.writelines('{%d,%d,%d},\n'%p for p in ins['far_vertices']);f.write('};\n')
            f.write(f'static const RdSceneInstance rd_scene_{i}[]={{\n')
            for j,ins in enumerate(m['instances']):
                mid=ins['model'];x,y,z=ins['origin'];nv=len(ins['vertices']);nf=len(list(render_faces(models[mid-1])))
                far=ins['distant_model'];fv=f'rd_far_v_{i}_{j}' if far!=mid else f'rd_scene_v_{i}_{j}';fn=len(ins['far_vertices']);ff=len(list(render_faces(models[far-1])))
                f.write(f'{{rd_scene_v_{i}_{j},rd_model_faces_{mid},{fv},rd_model_faces_{far},{nv},{nf},{fn},{ff},{x},{y},{z},{ins["radius"]},{max(900,(ins["source_radius"]+1)//2)},{mid}}},\n')
            f.write('};\n')
        f.write('static const RdSceneInstance *const rd_scenes[]={rd_scene_0,rd_scene_1,rd_scene_2};\n')
        f.write('static const u16 rd_scene_counts[]={'+','.join(str(len(m['instances'])) for m in data['maps'])+'};\n')
    print('models',len(models),'faces',sum(len(m['faces']) for m in models),'vertices',sum(len(m['vertices']) for m in models),'auxiliary',sum(len(m['auxiliary']) for m in models),'player IDs',data['player_model_ids'])
    print('initial placements',[(m['name'],len(m['instances'])) for m in data['maps']])
    for m in models:
        if m['id'] in data['player_model_ids']:print('player model',m['id'],len(m['vertices']),len(m['faces']))
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=Path,required=True);p.add_argument('--out-dir',type=Path,required=True);a=p.parse_args();write(a.rom.read_bytes(),a.out_dir)
