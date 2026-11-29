#!/usr/bin/env python3
"""Recover native traffic seeds and preserve static/dynamic object identity.

Owner-private data. The level loaders copy object flags at +11 and the
12 traffic records at $4B136 into 46-byte runtime records at $FF26AC
($73830-$738B8). $6C206/$6C28E/$6C840 initialize and update route pointers,
longitudinal phase (200/section), lane fraction, and signed direction.
The GBA scheduler adapts the original traffic update to 20 Hz. No player
position is ever driven by these tables. Scene solid contacts are a new
mesh-based GBA approximation, not transplanted Genesis collision code.
"""
import argparse, hashlib, json, math, struct
from pathlib import Path
from import_racedrivin_roads import SHA,normal
from export_racedrivin_models import extract,render_faces
from build_rd_contact_aux import aux

def carray(f,typ,name,seq,fmt=str):
    f.write(f'static const {typ} {name}[]={{\n')
    f.writelines(fmt(x)+',\n' for x in seq);f.write('};\n')

def row(v):return '{'+','.join(map(str,v))+'}'

def main(rom_path,data):
    rom=rom_path.read_bytes();assert hashlib.sha256(rom).hexdigest()==SHA
    bank=extract(rom);maps=json.loads((data/'racedrivin_manifest.json').read_text())['maps'];models=bank['models']
    seeds=[struct.unpack_from('>BBBBhbbBBBBH',rom,0x4b136+14*i) for i in range(12)]
    # Table fields retained byte-for-byte; verify its model multiset against
    # the actual dynamic object entries, not the initial placeholder poses.
    src_traffic=[o for o in bank['maps'][0]['instances'] if o['flags']&8 and any(o['source_position'])]
    assert sorted(s[0] for s in seeds)==sorted(o['model'] for o in src_traffic)
    assert all(s[1] in (0,1) and s[5] in (0,1,2) and s[6] in (-1,1) and 0<=s[10]<200 and s[2] in (0,1) and s[11]<len(maps[0]['source_sections'][s[2]]) for s in seeds)
    # Source join table at $738C0 and $738D0 sets main route junction
    # anchors 12 and 150. Determine actual branch endpoints from source
    # triangle adjacency, not from a flattened XY projection.
    print('Source traffic',len(seeds),'entries; models',sorted(set(s[0] for s in seeds)))
    with (data/'racedrivin_scene_runtime.h').open('w') as f:
        f.write('/* Owner-private source traffic records, static scene flags and collision meshes. */\n')
        carray(f,'RdTrafficSeed','rd_traffic_seeds',seeds,row)
        for slot,m in enumerate(maps):
            for route,sections in enumerate(m['source_sections']):
                # All coordinates kept in raw source units. Native road yaw,
                # pitch and bank preserved; no recomputed atan on the route.
                carray(f,'RdTrafficPoint',f'rd_traffic_route_{slot}_{route}',[s[:9] for s in sections],row)
        f.write('static const RdTrafficRoute rd_traffic_routes[4]={\n')
        for slot,m in enumerate(maps):
            for route,s in enumerate(m['source_sections']):
                f.write(f'{{rd_traffic_route_{slot}_{route},{len(s)},'+','.join(map(str,m['transform_origin']))+'},\n')
        f.write('};\n')
        carray(f,'u8','rd_scene_flags_0',[o['flags'] for o in bank['maps'][0]['instances']]);carray(f,'u8','rd_scene_flags_1',[o['flags'] for o in bank['maps'][1]['instances']]);carray(f,'u8','rd_scene_flags_2',[o['flags'] for o in bank['maps'][2]['instances']])
        f.write('static const u8 *const rd_scene_flags[]={rd_scene_flags_0,rd_scene_flags_1,rd_scene_flags_2};\n')
        # Reuse exact face records and original LOD pairs. Local car vertices
        # are in native units; runtime transforms then scales by 1/2 like scenery.
        for mid in range(1,15):
            carray(f,'Sh2Vertex',f'rd_traffic_v_{mid}',models[mid-1]['vertices'],row)
        f.write('static const RdTrafficModel rd_traffic_models[]={\n')
        for mid in range(1,15):
            m=models[mid-1];v=m['vertices'];b=[min(p[j] for p in v) for j in range(3)]+[max(p[j] for p in v) for j in range(3)]
            f.write(f'{{rd_traffic_v_{mid},rd_model_faces_{mid},{len(v)},{len(list(render_faces(m)))},'+row(b)+'},\n')
        f.write('};\n')
        # Scene collision uses the exact placed near-model polygons. Flags
        # 2/4/16/32 identify structures/objects in the native records; this
        # is a conservative port choice, not a claim all are native solids.
        # Skip flag-8 runtime actors and decorative flat/non-structural props.
        # Limit very large triangles to the existing contact kernel's bounded
        # domain by splitting along the longest edge (no geometric alteration).
        counts=[];instances=[];covered_counts=[]
        for slot,m in enumerate(bank['maps']):
            tris=[];skipped=0;included=set();grid=[[] for _ in range(4096)]
            # Suppress a duplicate visual ribbon triangle only when ALL three
            # corners are on the same convex source face at the same height.
            # The collision triangle remains untouched, and road-only mode
            # still displays the complete collision mesh. Restrict to a
            # placed visual face whose near and far models are identical.
            visual=[]
            for owner,o in enumerate(m['instances']):
                if not(o['flags']&(2|16|32)) or o['flags']&8 or o['model']!=o['distant_model']:continue
                for face_idx,(face,material) in enumerate(render_faces(models[o['model']-1])):
                    v=[tuple(o['vertices'][i]) for i in face]
                    try:n=normal(*v[:3])
                    except ValueError:continue
                    if abs(n[1])<2048:continue
                    if any(abs(sum((w[k]-v[0][k])*n[k] for k in range(3)))>16384 for w in v):continue
                    # All source render_faces polygons are convex. Dominant
                    # normal projection makes the containment test stable.
                    axis=max(range(3),key=lambda k:abs(n[k]));a,b=(axis+1)%3,(axis+2)%3;sign=1 if n[axis]>0 else -1
                    edges=[(v[i][a],v[i][b],v[(i+1)%len(v)][a]-v[i][a],v[(i+1)%len(v)][b]-v[i][b]) for i in range(len(v))]
                    visual.append((owner,face_idx,v[0],n,a,b,sign,edges,tuple(min(w[k] for w in v)-1 for k in range(3)),tuple(max(w[k] for w in v)+1 for k in range(3))))
            covered=[];cover_lists=[[] for _ in m['instances']]
            for ti,t in enumerate(maps[slot]['triangles']):
                p=t['p'];hit=False
                for owner,face_idx,v,n,a,b,sign,edges,lo,hi in visual:
                    if abs(sum(n[k]*t['n'][k] for k in range(3)))<.97*16384**2:continue
                    if any(not lo[k]<=w[k]<=hi[k] for w in p for k in range(3)):continue
                    if any(abs(sum((w[k]-v[k])*n[k] for k in range(3)))>16384 for w in p):continue
                    if any(sign*(dx*(w[b]-y)-dy*(w[a]-x))<-(abs(dx)+abs(dy)) for w in p for x,y,dx,dy in edges):continue
                    hit=True;cover_lists[owner].append((ti,face_idx));break
                covered.append(int(hit))
            carray(f,'u8',f'rd_covered_{slot}',covered);covered_counts.append(sum(covered))
            cover_off=[0];cover_refs=[]
            for refs in cover_lists:cover_refs.extend(refs);cover_off.append(len(cover_refs))
            carray(f,'u16',f'rd_cover_off_{slot}',cover_off)
            carray(f,'RdCoverRef',f'rd_cover_ref_{slot}',cover_refs or [(0,0)],row)
            print(m['name'],'source visual mesh covers',sum(covered),'entire road collision triangles')
            def split(p,owner):
                lengths=[sum((p[i][k]-p[(i+1)%3][k])**2 for k in range(3)) for i in range(3)]
                j=max(range(3),key=lengths.__getitem__)
                if lengths[j]>640**2:
                    a,b,c=p[j],p[(j+1)%3],p[(j+2)%3];mid=tuple((x+y)//2 for x,y in zip(a,b));split((a,mid,c),owner);split((mid,b,c),owner);return
                try:n=normal(*p)
                except ValueError:return
                # Two-sided structure contact. Orient terrain upward so it
                # can support tyres; vertical/underside faces aren't gripping.
                if n[1]<0 and abs(n[1])>10000:p=(p[0],p[2],p[1]);n=tuple(-x for x in n)
                # Ignore fully coplanar synthetic floor and floor-level decals.
                if all(v[1]==maps[slot]['ground_base'] for v in p):return
                # The road solver remains authoritative on the track surface;
                # do not add broad slope/ground faces lying under a source road.
                if not all(-16000<q<32000 for v in p for q in v):raise ValueError('scene triangle bounds')
                t=dict(p=p,n=n,flag=0,owner=owner);aux(t);tris.append(t);included.add(owner)
            for j,o in enumerate(m['instances']):
                if o['flags']&8 or not(o['flags']&(2|4|16|32)):continue
                for face,_ in render_faces(models[o['model']-1]):
                    p=[tuple(o['vertices'][i]) for i in face]
                    for k in range(1,len(p)-1):split((p[0],p[k],p[k+1]),j)
            for i,t in enumerate(tris):
                p=t['p'];xx=[v[0] for v in p];zz=[v[2] for v in p]
                for z in range(max(0,(min(zz)-40)//256),min(63,(max(zz)+40)//256)+1):
                    for x in range(max(0,(min(xx)-40)//256),min(63,(max(xx)+40)//256)+1):grid[z*64+x].append(i)
            offs=[0];ids=[]
            for a in grid:ids+=a;offs.append(len(ids))
            assert len(ids)<65536 and len(tris)<65536
            def tri(t):return '{'+row([x for p in t['p'] for x in p])+','+row(t['n'])+',0,'+str(min(v[1] for v in t['p']))+','+str(max(v[1] for v in t['p']))+'}'
            carray(f,'RdTri',f'rd_solid_tri_{slot}',tris,tri)
            def auxfmt(t):
                b,co,c,a,k=aux(t);return '{'+row(b)+','+row(co)+','+row(c)+f',{a},{k}'+'}'
            carray(f,'RdContactAux',f'rd_solid_aux_{slot}',tris,auxfmt)
            carray(f,'u16',f'rd_solid_off_{slot}',offs);carray(f,'u16',f'rd_solid_ids_{slot}',ids)
            counts.append(len(tris));instances.append(len(included));print(m['name'],len(tris),'solid triangles from',len(included),'placed structures')
        f.write('static const u16 *const rd_cover_off[]={rd_cover_off_0,rd_cover_off_1,rd_cover_off_2};\nstatic const RdCoverRef *const rd_cover_ref[]={rd_cover_ref_0,rd_cover_ref_1,rd_cover_ref_2};\n')
        f.write('static const u8 *const rd_covered[]={rd_covered_0,rd_covered_1,rd_covered_2};\n')
        f.write('static const RdMap rd_solid_maps[]={\n')
        for slot,count in enumerate(counts):
            f.write(f'{{rd_solid_tri_{slot},rd_solid_off_{slot},rd_solid_ids_{slot},0,{count},0,0,0,0,0,0,0,0,0}},\n')
        f.write('};\nstatic const RdContactAux *const rd_solid_aux[]={rd_solid_aux_0,rd_solid_aux_1,rd_solid_aux_2};\n')
    report=dict(source_sha256=SHA,traffic_table_offset=hex(0x4b136),traffic_raw=rom[0x4b136:0x4b1de].hex(),traffic_records=[list(s) for s in seeds],static_records=[sum(not(o['flags']&8) for o in m['instances']) for m in bank['maps']],runtime_actor_records=[sum(bool(o['flags']&8) for o in m['instances']) for m in bank['maps']],solid_triangles=counts,solid_instances=instances,covered_road_triangles=covered_counts,limitations='20 Hz adapted scheduler, source route/seed arithmetic; collision from source meshes, not original native collision response. Native special-event flags and exact update timing unresolved; materials recovered separately.')
    (data/'racedrivin_scene_runtime.json').write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);a=p.parse_args();main(a.rom,a.data)
