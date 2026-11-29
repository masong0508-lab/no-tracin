#!/usr/bin/env python3
"""Private native-world-scale models (Q7), independently of the stunt chassis.

Source SH-2 rendering shifts track vertex words by 11, local model words by 6,
world position X/Z by 12 and Y/child positions by 8 (all to Q16).
The port uses 8 units per SH-2 unit: a local word is exactly 1/128 port units.
Keep the source origin, attachment translation and all face metadata.
"""
import argparse, hashlib, json, math, struct
from pathlib import Path
from build_vrd32x_vehicle import assemble
from build_vrd32x_barriers import hull
from export_vrd32x_sh2_scene import ROM_SHA256, decode_model

NATIVE_DIVISOR=128
NATIVE_FRAC_BITS=7

def source_models(rom,kind):
    def longs(at,n):return struct.unpack_from('>'+str(n)+'I',rom,at)
    def ptr(at):return longs(at,1)[0]-0x880000
    lo,hi=[v-0x22000000 for v in longs(0x246b0+kind*8,2)]
    def off(p):
        a=lo+p-0x0603c000
        if not lo<=a<hi:raise ValueError('invalid bank-local model')
        return a
    player=longs(ptr(0x156c8+4*kind),17)
    attach=[struct.unpack_from('>3h',rom,player[9]-0x800000+6*i) for i in range(3)]
    components=[off(p) for p in player[1:4]]
    models=[assemble(rom,off(player[0]),list(zip(components,attach)))]
    axle_models=[off(p) for p in longs(ptr(0x158b4+4*kind),3)[1:]]
    apos=[struct.unpack_from('>3h',rom,player[11]-0x800000+6*i) for i in range(2)]
    table=ptr(0x158e4+4*kind)
    for color in range(4):
        zero,*pointers=longs(table+color*16,4)
        if zero:raise ValueError('unexpected LOD row')
        for lod,p in enumerate(pointers):
            m=decode_model(rom,0x22000000+off(p))
            if m['end_offset']>hi:raise ValueError('model crosses bank')
            models.append(assemble(rom,off(p),list(zip(axle_models,apos))) if lod==0 else m)
    radii=[max(math.hypot(y,z) for x,y,z in decode_model(rom,0x22000000+p)['vertices'])/NATIVE_DIVISOR for p in components]
    return models,attach,radii

def exact_mesh(model,player=False):
    # Q7 integer equals the exact original local coordinate. No recentering,
    # division or premature rounding. Deduplicate only identical vertices.
    points=[]; parts=[]; lookup={}; remap=[]
    for v,part in zip(model['vertices'],model.get('vertex_parts',[0]*len(model['vertices']))):
        key=(tuple(v),part if player else 0)
        if key not in lookup:
            lookup[key]=len(points);points.append(tuple(v));parts.append(part)
        remap.append(lookup[key])
    faces=[]
    for f in model['faces']:
        ix=[remap[i] for i in reversed(f['vertices'])];n=len(ix)
        faces.append((ix+[ix[-1]]*(4-n),n,f['palette_index'],f['header']&62,f['normal'] or (0,0,0)))
    if len(points)>300 or len(faces)>255 or any(not -32768<=c<=32767 for p in points for c in p):raise ValueError('model capacity exceeded')
    return points,faces,parts

def conservative_outline(points):
    # Integer collision clipping coordinates; outward round every source
    # projected point, then take the convex hull. No source vertex omitted.
    p=[]
    for x,y,z in points:
        for a in {x//128,-(-x//128)}:
            for b in {z//128,-(-z//128)}:p.append((a,b))
    result=hull(p)
    if not 3<=len(result)<=18:raise ValueError('native hull exceeds clip capacity')
    return result

def generate(rom,out):
    if hashlib.sha256(rom).hexdigest()!=ROM_SHA256:raise ValueError('wrong original donor')
    lines=['// Owner-private native SH-2 vehicle coordinates, Q7 = exact source words.'];report=[];model_rows=[];hulls=[];counts=[];heights=[];footprints=[];coeff=[]
    for kind in range(3):
        models,attach,radii=source_models(rom,kind);rows=[];bounds=[]
        for i,m in enumerate(models):
            v,f,parts=exact_mesh(m,i==0);tag=f'native_{kind}_{i}'
            lines.append(f'static const Sh2Vertex nv_{tag}[]={{'+','.join('{%d,%d,%d}'%p for p in v)+'};')
            lines.append(f'static const VrdVehicleFace nf_{tag}[]={{'+','.join('{{'+','.join(map(str,ix))+'},'+f'{n},{c},{h},'+'{%d,%d,%d}'%tuple(norm)+'}' for ix,n,c,h,norm in f)+'};')
            rows.append(f'{{nv_{tag},nf_{tag},{len(v)},{len(f)}}}')
            if i==0:
                lines.append(f'static const u8 nparts_{kind}[]={{'+','.join(map(str,parts))+'};')
                lines.append(f'static const u8 nfaceparts_{kind}[]={{'+','.join(str(q['part']) for q in m['faces'])+'};')
                pivots=[(0,0,0)]+[tuple(4*q for q in p) for p in attach]
                lines.append(f'static const Sh2Vertex npivots_{kind}[]={{'+','.join('{%d,%d,%d}'%p for p in pivots)+'};')
                outline=conservative_outline(v);counts.append(len(outline));heights.append(math.ceil(max(p[1] for p in v)/128))
                lines.append(f'static const s16 nhull_{kind}[][2]={{'+','.join('{%d,%d}'%p for p in outline)+'};');hulls.append(outline)
                # True front and rear wheel center coordinates, rounded to the
                # nearest whole world unit. Test at the outer wheel centers.
                front=attach[1];rear=attach[2]
                rear_width=max(abs(p[0]) for p in v if p[2]<rear[2]*4)/128
                footprints.append([round(rear[2]/32),round(rear_width),round(front[2]/32),round(abs(front[0])/32)])
            bounds.append([[min(p[j] for p in v)/128,max(p[j] for p in v)/128] for j in range(3)])
        model_rows.append('{'+','.join(rows)+'}');coeff.append([round(1024*64/(math.tau*r)) for r in ((radii[0]+radii[1])/2,radii[2])])
        report.append(dict(kind=kind,models=len(models),faces=[len(m['faces']) for m in models],bounds=bounds,source_anchor=True,scale_divisor=128,vertex_fraction_bits=7,hull=outline,wheel_centres=footprints[-1],wheel_phase_coeff=coeff[-1],height=heights[-1]))
    lines.append('static const VrdVehicleModel native_models[3][13]={'+','.join(model_rows)+'};')
    for name,typ,tag in [('parts','u8','nparts'),('faceparts','u8','nfaceparts'),('pivots','Sh2Vertex','npivots')]:lines.append(f'static const {typ} *const native_{name}[3]={{'+','.join(f'{tag}_{i}' for i in range(3))+'};')
    lines += ['static const s16 (*const native_hulls[3])[2]={nhull_0,nhull_1,nhull_2};','static const u8 native_hull_counts[3]={'+','.join(map(str,counts))+'};','static const u8 native_hull_heights[3]={'+','.join(map(str,heights))+'};','static const s8 native_footprints[3][4]={'+','.join('{%d,%d,%d,%d}'%tuple(v) for v in footprints)+'};','static const u16 native_coeff[3][2]={'+','.join('{%d,%d}'%tuple(v) for v in coeff)+'};']
    out.write_text('\n'.join(lines)+'\n');return report

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',required=True,type=Path);p.add_argument('--out',required=True,type=Path);p.add_argument('--report',required=True,type=Path);a=p.parse_args();r=generate(a.rom.read_bytes(),a.out);a.report.write_text(json.dumps(r,indent=2)+'\n');print([(x['kind'],x['bounds'][0],x['hull'],x['wheel_phase_coeff']) for x in r])
