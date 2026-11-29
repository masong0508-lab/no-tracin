#!/usr/bin/env python3
"""Generate ROM-only display geometry and exact RGB555 course colors privately.
The original SH2 vertices use 1/32 fixed-world units and the 68000 X/Z
positions use 1/16. Y is in 1/256; collision alignment is tested separately.
Original gantries retain all six source poses; four rotating props retain local
mesh vertices, source angular counters, pivots and original trig tables.
"""
import argparse, hashlib, math, struct, json
from pathlib import Path
from export_vrd32x_sh2_scene import extract_course, ROM_SHA256, COURSES

PALETTE_TABLE=0x3a220
COLOR_START=104
COLOR_COUNT=130

def course_palette(rom,slot):
    ptr,=struct.unpack_from('>I',rom,PALETTE_TABLE+slot*4)
    off=ptr-0x880000
    if not 0<=off<=len(rom)-512: raise ValueError('bad source palette pointer')
    # Race init actually loads this table via $4AC4/$4E1A/$5186/$5430.
    words=struct.unpack_from('>256H',rom,off)
    return off,[v&0x7fff for v in words]

def rotation_y(x,y,z,angle):
    t=angle*math.tau/8192;c=math.cos(t);s=math.sin(t)
    return x*c-z*s,y,x*s+z*c

def build_scene(rom,slot,minimum,animated=False):
    scene=extract_course(rom,slot);off,pal=course_palette(rom,slot)
    groups=[]; animations=[]; motions={}
    def add_group(mesh,transform,role):
        vs=[tuple(round(i) for i in transform(*v)) for v in mesh['vertices']]
        faces=[]
        for face in mesh['faces']:
            p=[vs[i] for i in face['vertices']]
            # Reversing original clockwise-down winding makes GBA's world-up
            # backface cull agree with original positive screen cross product.
            p=list(reversed(p));n=len(p)
            faces.append(dict(points=p,header=face['header'],material=face['palette_index'],colour=pal[face['palette_index']]))
        if faces:groups.append((role,faces))
    for cell in scene['cells']:
        add_group(scene['meshes'][cell['model_offset']],lambda x,y,z:(8192+x/4,12+(y*8-minimum)/32,8192+z/4),'tile')
    parent=None
    for prop in scene['roadside']:
        ptr=next((p for p in prop['model_pointers'] if p),0)
        if not ptr:continue
        mesh=scene['meshes'][(ptr&~0x20000000)-0x02000000]
        px,py,pz=prop['position']; angle=prop['angle'];scale=prop['scale']
        if prop['paired'] and parent is not None:
            pp,pa=parent;parent=None
            dx,dy,dz=rotation_y(px/32,py/32,pz/32,pa)
            def transform(x,y,z):
                x,y,z=rotation_y(x/128,y/128,z/128,pa)
                return pp[0]+dx+x,pp[1]+dy+y,pp[2]+dz+z
        else:
            pp=(8192+px/2,12+(py-minimum)/32,8192+pz/2)
            pa=angle if prop['angle_axis']=='y' else 0
            if prop['paired']:parent=(pp,pa);scale=256
            def transform(x,y,z):
                x,y,z=rotation_y(x*scale/32768,y/128,z/128,pa)
                return pp[0]+x,pp[1]+y,pp[2]+z
        role=prop['role']
        motion_kind={'ferris_wheel_moving_part':1,'pirate_ship_moving_part':2,
                     'bay_turning_prop_part':3,'highland_turning_prop':4}.get(role)
        if animated and motion_kind:
            # Keep the actual unrounded local vertices. At runtime they rotate
            # about the original parent/child pivot, not a mesh bounding box.
            if motion_kind==4:
                pivot=pp;pa=0
                if scale!=256: raise ValueError('unexpected Highland prop scale')
            else:
                pivot=(pp[0]+dx,pp[1]+dy,pp[2]+dz)
            i=len(groups)
            add_group(mesh,lambda x,y,z:(x,y,z),role)
            motions[i]=(motion_kind,tuple(round(v*128) for v in pivot),pa)
        else:
            add_group(mesh,transform,role)
        if animated and len(prop['model_pointers'])==6:
            base=len(groups)-1; variants=[base]
            for other in prop['model_pointers'][1:]:
                if not other: variants.append(base); continue
                add_group(scene['meshes'][(other&~0x20000000)-0x02000000],transform,prop['role'])
                variants.append(len(groups)-1)
            animations.append(variants)
    colors=sorted({f['colour'] for _,faces in groups for f in faces})
    if len(colors)>COLOR_COUNT:raise ValueError(f'{len(colors)} colors exceed source palette budget')
    cmap={color:COLOR_START+i for i,color in enumerate(colors)}
    return dict(course=COURSES[slot],palette_offset=off,palette=colors,groups=groups,colormap=cmap,animations=animations,motions=motions)

MAX_GROUP_VERTICES=300


def indexed_group(faces):
    # Preserve the old face submission order and rounded coordinates exactly.
    vertices=[]; lookup={}; indexed=[]
    for f in faces:
        ids=[]
        for p in f['points']:
            if p not in lookup: lookup[p]=len(vertices);vertices.append(p)
            ids.append(lookup[p])
        indexed.append((ids,f))
    if len(vertices)>MAX_GROUP_VERTICES: raise ValueError('source group exceeds vertex cache')
    return vertices,indexed


def generate(rom,manifest,out):
    report=[]
    lines=['// PRIVATE generated original 32X display mesh. Do not commit.']
    # Exact SH-2 13-bit angle lookup ($025B84); the 68000 pirate swing uses
    # the banked quarter sine table ($930000 -> ROM $130000) at $008F52.
    sine=struct.unpack_from('>4096h',rom,0x25b84)
    quarter=struct.unpack_from('>257h',rom,0x130000)
    if (sine[0],sine[1024],sine[2048],sine[3072])!=(0,16384,0,-16384) or (quarter[0],quarter[256])!=(0,256):
        raise ValueError('unexpected source trig tables')
    swing=[(quarter[i%256],quarter[256-i%256],-quarter[i%256],-quarter[256-i%256])[i//256] for i in range(1024)]
    lines.append('static const s16 sh2_sine[4096] = {'+','.join(map(str,sine))+'};')
    lines.append('static const s16 sh2_swing[1024] = {'+','.join(map(str,swing))+'};')
    for slot,entry in enumerate(manifest['slots']):
        s=build_scene(rom,slot,entry['min_raw_plane_height'],animated=True);colors=s['palette'];cmap=s['colormap']
        lines.append(f'static const u16 sh2_colors_{slot}[] = {{'+','.join(map(str,colors))+'};')
        groups=[];vertices=[];faces_out=[];frames=s['animations']; alt={v for row in frames for v in row[1:] if v!=row[0]}; starts={row[0]:i+1 for i,row in enumerate(frames)}
        maxv=0; static_faces=0; static_corners=0; static_unique=0; motion_rows=[]
        for i,(role,faces) in enumerate(s['groups']):
            vs,fs=indexed_group(faces);maxv=max(maxv,len(vs))
            allp=vs
            # All six source animation poses are covered by the base group bound.
            if i in starts:
                allp=[p for k in frames[starts[i]-1] for f in s['groups'][k][1] for p in f['points']]
            mx=(min(p[0] for p in allp)+max(p[0] for p in allp))//2;mz=(min(p[2] for p in allp)+max(p[2] for p in allp))//2
            rad=math.ceil(max(math.hypot(p[0]-mx,p[2]-mz) for p in allp))+1
            if len(vertices)+len(vs)>65535 or len(faces_out)+len(fs)>65535: raise ValueError('source index range overflow')
            motion_id=0
            if i in s['motions']:
                kind,pivot,angle=s['motions'][i]
                motion_rows.append((*pivot,sine[((angle+2048)&8190)//2],sine[(angle&8190)//2],kind))
                motion_id=len(motion_rows)
                mx=round(pivot[0]/128);mz=round(pivot[2]/128)
                # A sphere about the real pivot covers all rotation phases,
                # regardless of parent yaw. Include rounding slack.
                rad=math.ceil(max(math.sqrt(sum(c*c for c in p))/128 for p in vs))+3
            groups.append((len(faces_out),len(fs),len(vertices),len(vs),mx,mz,rad,255 if i in alt else starts.get(i,0),motion_id))
            vertices.extend(vs)
            if i not in alt:
                static_faces+=len(fs);static_corners+=sum(len(ids) for ids,_ in fs);static_unique+=len(vs)
            for ids,f in fs:
                n=len(ids);ids=ids+[ids[-1]]*(4-n)
                faces_out.append('{{'+','.join(map(str,ids))+'},'+f'{n},{cmap[f["colour"]]},{f["header"]&30}'+'},')
        if any(not -32768<=c<=32767 for v in vertices for c in v):raise ValueError('vertex out of range')
        lines.append(f'static const Sh2Vertex sh2_vertices_{slot}[] = {{'+','.join('{'+','.join(map(str,v))+'}' for v in vertices)+'};')
        lines.append(f'static const Sh2Face sh2_faces_{slot}[] = {{');lines.extend(faces_out);lines.append('};')
        lines.append(f'static const Sh2Group sh2_groups_{slot}[] = {{'+','.join('{'+','.join(map(str,g))+'}' for g in groups)+'};')
        lines.append(f'static const Sh2Motion sh2_motion_{slot}[] = {{'+(','.join('{'+','.join(map(str,m))+'}' for m in motion_rows) or '{0,0,0,0,0,0}')+'};')
        lines.append(f'static const u16 sh2_anim_{slot}[3][6] = {{'+','.join('{'+','.join(map(str,row))+'}' for row in frames)+'};')
        report.append(dict(course=s['course'],source_palette_offset=hex(s['palette_offset']),colors=len(colors),faces=static_faces,stored_faces=len(faces_out),static_groups=len(groups)-len(alt),stored_groups=len(groups),animated_gates=len(frames),moving_props=len(motion_rows),max_group_vertices=maxv,static_polygon_corners=static_corners,static_unique_vertices=static_unique))
    for name,typ in [('faces','Sh2Face'),('groups','Sh2Group'),('vertices','Sh2Vertex'),('colors','u16'),('motion','Sh2Motion')]:
        lines.append(f'static const {typ} *const sh2_{name}[5] = {{'+','.join(f'sh2_{name}_{i}' for i in range(5))+'};')
    lines.append('static const u16 (*const sh2_anim[5])[6] = {'+','.join(f'sh2_anim_{i}' for i in range(5))+'};')
    lines.append('static const u16 sh2_group_counts[5] = {'+','.join(str(x['stored_groups']) for x in report)+'};')
    lines.append('static const u8 sh2_color_counts[5] = {'+','.join(str(x['colors']) for x in report)+'};')
    out.write_text('\n'.join(lines)+'\n');return report

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--manifest',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();rom=a.rom.read_bytes()
    if hashlib.sha256(rom).hexdigest()!=ROM_SHA256:p.error('wrong US donor')
    report=generate(rom,json.loads(a.manifest.read_text()),a.out);print(json.dumps(report,indent=2))
