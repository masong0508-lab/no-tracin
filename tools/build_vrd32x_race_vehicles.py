#!/usr/bin/env python3
"""Private ROM-derived Stock/Prototype rival LODs and per-class race colors.

Player models use the already verified Stunt Garage assembly and scale; retain
all twelve source body pointers and both source axle models for each class.
No private output or donor is tracked in public source control.
"""
import argparse, hashlib, json, math, re, struct
from pathlib import Path
from build_vrd32x_vehicle import assemble, convert, race_calibration, VEHICLE_FRAC_BITS
from build_vrd32x_sh2_scene import course_palette
from build_vrd32x_barriers import hull
from export_vrd32x_sh2_scene import ROM_SHA256, decode_model


def generate(rom, scene, background, out):
    if hashlib.sha256(rom).hexdigest()!=ROM_SHA256:
        raise ValueError('expected exact US 32X donor')
    def longs(at,n):return struct.unpack_from('>'+str(n)+'I',rom,at)
    def ptr(at):return longs(at,1)[0]-0x880000
    lines=['// PRIVATE generated race class assets; do not publish.']
    report=[];model_rows=[];maps=[];extras=[];counts=[];coeff=[];hulls=[];outlines=[];heights=[]
    for k in range(3):
        name=('formula','stock','prototype')[k]
        lo,hi=[v-0x22000000 for v in longs(0x246b0+k*8,2)]
        def off(p):
            v=lo+p-0x0603c000
            if not lo<=v<hi:raise ValueError('invalid bank-local pointer')
            return v
        player=longs(ptr(0x156c8+4*k),17)
        attach=[struct.unpack_from('>3h',rom,player[9]-0x800000+6*i) for i in range(3)]
        components=[off(p) for p in player[1:4]]
        pmesh=assemble(rom,off(player[0]),list(zip(components,attach)))
        scale,center=race_calibration(k,pmesh['vertices'])
        pv,pf=convert(pmesh,True,scale=scale,z_center=center)
        radius=[max(math.hypot(y,z) for x,y,z in decode_model(rom,0x22000000+p)['vertices'])/scale for p in components]
        # phase Q6 per step = forward(Q8)*coefficient/256. Separate axles.
        coefficients=[round(1024*64/(math.tau*r)) for r in ((radius[0]+radius[1])/2,radius[2])]
        coeff.append(coefficients)
        # Outer actual silhouette support points; Formula keeps its verified footprint.
        outline=hull([(x,z) for x,y,z in pv]);outlines.append(outline)
        heights.append(max(y for x,y,z in pv))
        # Existing wall_possible mask uses max Manhattan radius of the Formula
        # silhouette + 1. Every rotated alternate vertex must remain inside.
        if k==0:
            baseline_margin=max(abs(x)+abs(z) for x,z in outline)+1
            hulls.append([-38,22,50,14])
        else:
            if max(math.hypot(x,z) for x,z in outline)+2>baseline_margin:
                raise ValueError('new silhouette exceeds baseline broadphase margin')
            # Use points that actually exist on the outline, not fictitious
            # corners of the enclosing bounding box.
            width=max(abs(x) for x,z in outline)
            candidates=[(x,z) for x,z in outline if x>=width*.6]
            rear=min(candidates,key=lambda v:v[1]);front=max(candidates,key=lambda v:v[1])
            hulls.append([rear[1],rear[0],front[1],front[0]])
        if len(outline)>18:raise ValueError('hull exceeds narrowphase clip bound')
        ax=longs(ptr(0x158b4+4*k),3)
        axle_models=[off(p) for p in ax[1:]]
        apos=[struct.unpack_from('>3h',rom,player[11]-0x800000+6*i) for i in range(2)]
        table=ptr(0x158e4+4*k);rivals=[];rows=[];source_offsets=[];max_vertices=0
        indices={f[2]+shade for f in pf for shade in (range(-4,4) if f[3]&32 else [0])}
        for c in range(4):
            zero,*pointers=longs(table+c*16,4)
            if zero:raise ValueError('invalid rival table')
            for lod,p in enumerate(pointers):
                offset=off(p);m=decode_model(rom,0x22000000+offset)
                if not lo< m['end_offset']<=hi:raise ValueError('model crosses bank')
                source_offsets.append((offset,m['end_offset']))
                if lod==0:m=assemble(rom,offset,list(zip(axle_models,apos)))
                vs,fs=convert(m,True,scale=scale,z_center=center,fraction_bits=VEHICLE_FRAC_BITS)
                if len(vs)>280 or len(fs)>255:raise ValueError('source mesh exceeds runtime limit')
                max_vertices=max(max_vertices,len(vs));rivals.append(len(fs))
                indices.update(f[2]+shade for f in fs for shade in (range(-4,4) if f[3]&32 else [0]))
                if k:
                    n=f'{name}_{c}_{lod}'
                    lines.append(f'static const Sh2Vertex rv_{n}[]={{'+','.join('{%d,%d,%d}'%v for v in vs)+'};')
                    lines.append(f'static const VrdVehicleFace rf_{n}[]={{'+','.join('{{'+','.join(map(str,ids))+'},'+f'{count},{col},{hdr},'+'{%d,%d,%d}'%norm+'}' for ids,count,col,hdr,norm in fs)+'};')
                    rows.append(f'{{rv_{n},rf_{n},{len(vs)},{len(fs)}}}')
        if source_offsets[0][0]!=off(ax[0]) or source_offsets[-1][1]!=hi or any(a[1]!=b[0] for a,b in zip(source_offsets,source_offsets[1:])):
            raise ValueError('opponent body table does not cover contiguous bank tail')
        if k:
            lines.append(f'static const VrdVehicleModel race_{name}[]={{'+','.join(rows)+'};')
            model_rows.append('race_'+name)
        if min(indices)<0 or max(indices)>=96:raise ValueError('unexpected source palette index')
        overlay=ptr(0x3ae38+4*k);ov=[v&0x7fff for v in struct.unpack_from('>64H',rom,overlay)]
        palette_counts=[]
        if k:
            for slot in range(5):
                _,pal=course_palette(rom,slot);pal[32:96]=ov
                old=list(map(int,re.search(r'sh2_colors_'+str(slot)+r'\[\] = \{([^}]+)',scene).group(1).split(',')))
                bg=re.search(r'bg_pal_'+str(slot)+r'\[\]\[2\]=\{(.*?)\};',background).group(1)
                reserved={int(i) for i in re.findall(r'\{(\d+),',bg)}|{240}
                free=iter(i for i in range(104+len(old),256) if i not in reserved)
                lookup={v:104+i for i,v in enumerate(old)};extra=[];mapping=[0]*96
                for i in sorted(indices):
                    rgb=pal[i]&0x7fff
                    if rgb not in lookup:
                        dst=next(free,None)
                        if dst is None:raise ValueError(f'{name}/{slot}: insufficient palette capacity')
                        lookup[rgb]=dst;extra.append((dst,rgb))
                    mapping[i]=lookup[rgb]
                if any(dst in reserved for dst,_ in extra):raise ValueError('palette collision')
                maps.append('{'+','.join(map(str,mapping))+'}');counts.append(len(extra));palette_counts.append(len(extra))
                label=f'race_extra_{name}_{slot}';extras.append(label)
                lines.append(f'static const VrdVehicleColor {label}[]={{'+','.join('{%d,%d}'%v for v in extra)+'};')
        report.append(dict(name=name,scale=scale,center=center,vertex_fraction_bits=VEHICLE_FRAC_BITS,player_faces=len(pf),rival_faces=rivals,max_rival_vertices=max_vertices,source_offsets=source_offsets,front_rear_radius=radius,phase_coefficients=coefficients,footprint=hulls[-1],outline=outline,body_height=heights[-1],extra_palette_entries=palette_counts))
    lines.append('static const VrdVehicleModel *const race_alt_models[2]={'+','.join(model_rows)+'};')
    lines.append('static const u8 race_alt_palette[10][96]={'+','.join(maps)+'};')
    lines.append('static const VrdVehicleColor *const race_alt_extra[10]={'+','.join(extras)+'};')
    lines.append('static const u8 race_alt_extra_count[10]={'+','.join(map(str,counts))+'};')
    lines.append('static const u16 race_wheel_coeff[3][2]={'+','.join('{%d,%d}'%tuple(v) for v in coeff)+'};')
    lines.append('static const s8 race_footprint[3][4]={'+','.join('{%d,%d,%d,%d}'%tuple(v) for v in hulls)+'};')
    for k,outline in enumerate(outlines):
        lines.append(f'static const s16 race_hull_{k}[][2]={{'+','.join('{%d,%d}'%p for p in outline)+'};')
    lines.append('static const s16 (*const race_hulls[3])[2]={race_hull_0,race_hull_1,race_hull_2};')
    lines.append('static const u8 race_hull_count[3]={'+','.join(str(len(h)) for h in outlines)+'};')
    lines.append('static const u8 race_hull_height[3]={'+','.join(map(str,heights))+'};')
    out.write_text('\n'.join(lines)+'\n');return report

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',required=True,type=Path);p.add_argument('--data',required=True,type=Path);p.add_argument('--report',required=True,type=Path);a=p.parse_args()
    result=generate(a.rom.read_bytes(),(a.data/'vrd32x_sh2_scene_data.h').read_text(),(a.data/'vrd32x_background_data.h').read_text(),a.data/'vrd32x_race_vehicle_data.h');a.report.write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
