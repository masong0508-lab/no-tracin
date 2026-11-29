#!/usr/bin/env python3
"""Owner-only Formula race body and original race wheel assemblies / opponent LODs.

The original near/middle/far rival pointers at $158E4 are SDRAM addresses.
For the Formula data block the contiguous cartridge models at $280000 are
relocated to $0603C000 (the SH-2 table at $2469x). We validate all twelve
model boundaries against the actual pointer table, not a guessed mesh scan.
No cartridge bytes or generated headers belong in public GitHub.
"""
import argparse, hashlib, json, re, struct
from pathlib import Path
from export_vrd32x_sh2_scene import ROM_SHA256, decode_model
from build_vrd32x_sh2_scene import course_palette

MENU_POINTER=0x222BDAE6
RIVAL_TABLE=0x158E4
RIVAL_ROM_BASE=0x280000
RIVAL_RAM_BASE=0x0603C000
# Model coordinates are resized to the established 40x90 GBA car footprint.
# This is a presentation scale adaptation, not the original 32X physics scale.
SCALE=48
VEHICLE_FRAC_BITS=4
RIVAL_Z_CENTER=1237


def race_calibration(kind, vertices):
    """Use one fixed-point model scale for all original car banks.

    Keep the established longitudinal center adapters. They align the port's
    collision origin and are not claims about the original vehicle origin.
    """
    if kind not in range(3):
        raise ValueError('invalid original race class')
    center = RIVAL_Z_CENTER if kind == 0 else -round(
        (min(p[2] for p in vertices) + max(p[2] for p in vertices)) / 2)
    return SCALE, center

def assemble(rom,body,parts):
    """Join source models in raw model coordinates. Local record translations
    are 1/256 SH2 units; model coordinates 1/1024, hence multiply by 4.
    Mesh normals remain in the same local frame at the neutral wheel pose."""
    model=decode_model(rom,0x22000000+body)
    vertices=list(model['vertices']);faces=[dict(f,part=0) for f in model['faces']];components=[];vertex_parts=[0]*len(vertices)
    for off,offset in parts:
        part=decode_model(rom,0x22000000+off);base=len(vertices)
        vertices.extend(tuple(v[i]+offset[i]*4 for i in range(3)) for v in part['vertices'])
        vertex_parts.extend([len(components)+1]*len(part['vertices']))
        faces.extend(dict(f,vertices=[base+i for i in f['vertices']],part=len(components)+1) for f in part['faces'])
        components.append(dict(offset=hex(off),attachment=list(offset),faces=len(part['faces'])))
    return dict(model,vertices=vertices,faces=faces,components=components,vertex_parts=vertex_parts)

def make_models(rom):
    def relocated(p):return RIVAL_ROM_BASE+p-RIVAL_RAM_BASE
    # $C95C loads the original Formula model/attachment table. $C986
    # copies positions into the child records. Validate source pointers.
    table=struct.unpack_from('>I',rom,0x156c8)[0]-0x880000
    body,left,right,rear=map(relocated,struct.unpack_from('>4I',rom,table))
    assert (body,left,right,rear)==(0x280000,0x281450,0x28155a,0x281664)
    loc=struct.unpack_from('>I',rom,table+9*4)[0]-0x800000
    assert loc==0x130534
    a=[struct.unpack_from('>3h',rom,loc+6*i) for i in range(3)]
    assert a==[(-188,66,41),(188,66,41),(0,78,-692)]
    player=assemble(rom,body,list(zip((left,right,rear),a)))
    assert len(player['faces'])==183
    result=[('player',player,True)]
    table,=struct.unpack_from('>I',rom,RIVAL_TABLE);table-=0x880000
    # CD4C / CC06 uses 15 entries and three models each. The two axle
    # centers use the original 12-byte Formula rival attachment record.
    rt=struct.unpack_from('>I',rom,0x158b4)[0]-0x880000
    _,fa,ra=map(relocated,struct.unpack_from('>3I',rom,rt))
    assert (fa,ra)==(0x28291a,0x282a58)
    rloc=struct.unpack_from('>I',rom,0x156d4+11*4)[0]-0x800000
    assert rloc==0x130558
    axles=[struct.unpack_from('>3h',rom,rloc+6*i) for i in range(2)]
    addresses=[];near=[]
    for i in range(4):
        row=struct.unpack_from('>4I',rom,table+16*i)
        assert row[0]==0
        for lod,addr in enumerate(row[1:]):
            off=relocated(addr);model=decode_model(rom,0x22000000+off)
            addresses.append((off,model['end_offset']))
            if lod:result.append((f'rival_{i}_{lod}',model,True))
            else:near.append((f'rival_{i}_0',assemble(rom,off,list(zip((fa,ra),axles))),True))
    assert addresses[0][0]==0x282b96
    assert all(a[1]==b[0] for a,b in zip(addresses,addresses[1:]))
    assert addresses[-1][1]==0x283d96
    return result+near

def convert(model,rival,parts=False,scale=SCALE,z_center=RIVAL_Z_CENTER,*,fraction_bits=0):
    # SH-2 race body forward is +Z; the menu model faces -Z. Both use up +Y.
    # Verified by the narrow front wing/nose and the tall rear wing geometry.
    if fraction_bits not in (0, VEHICLE_FRAC_BITS):
        raise ValueError('unsupported vehicle vertex precision')
    mul=1<<fraction_bits
    verts=[tuple(round(q*mul/scale) for q in ((x,y,z+z_center) if rival else (-x,y,-z))) for x,y,z in model['vertices']]
    if any(not -32768<=q<=32767 for p in verts for q in p):raise ValueError('vehicle coordinates exceed signed short')
    faces=[]
    for f in model['faces']:
        normal=f['normal'] or (0,0,0)
        if not rival:normal=(-normal[0],normal[1],-normal[2])
        color=f['palette_index']
        assert 0<=color<96
        ids=list(reversed(f['vertices'])); n=len(ids);ids += [ids[-1]]*(4-n)
        faces.append((ids,n,color,f['header']&62,normal))
    # Identical rounded vertices transform once. Do not delete or merge
    # source polygons (even quantized degenerate faces are retained).
    unique=[]; lookup={}; remap=[]
    unique_parts=[];vparts=model.get('vertex_parts',[0]*len(verts))
    for j,vertex in enumerate(verts):
        key=(vertex,vparts[j] if parts else 0)
        if key not in lookup: lookup[key]=len(unique);unique.append(vertex);unique_parts.append(vparts[j])
        remap.append(lookup[key])
    result=unique,[([remap[i] for i in ids],n,c,h,norm) for ids,n,c,h,norm in faces]
    return (*result,unique_parts) if parts else result

def generate(rom,scene_header,out):
    if hashlib.sha256(rom).hexdigest()!=ROM_SHA256:raise ValueError('wrong US donor')
    models=make_models(rom);converted=[(name,*convert(m,rival,fraction_bits=VEHICLE_FRAC_BITS)) for name,m,rival in models]
    pv,pf,pp=convert(models[0][1],True,parts=True,fraction_bits=VEHICLE_FRAC_BITS);converted[0]=('player',pv,pf)
    indices=sorted({f[2]+shade for _,_,faces in converted for f in faces for shade in (range(-4,4) if f[3]&32 else [0])})
    assert min(indices)>=0 and max(indices)<96
    lines=['// PRIVATE original source vehicle display data. Do not commit generated data.',f'#define VRD_VEHICLE_FRAC_BITS {VEHICLE_FRAC_BITS}']
    report={'models':[],'palettes':[],'scale_divisor':SCALE,'rival_z_center':RIVAL_Z_CENTER,'vertex_fraction_bits':VEHICLE_FRAC_BITS}
    for (name,m,_),(n,vs,faces) in zip(models,converted):
        assert name==n and len(vs)<=300
        lines.append(f'static const Sh2Vertex car_v_{name}[] = {{'+','.join('{'+','.join(map(str,v))+'}' for v in vs)+'};')
        lines.append(f'static const VrdVehicleFace car_f_{name}[] = {{'+','.join('{{'+','.join(map(str,i))+'},'+f'{k},{c},{h},'+'{'+','.join(map(str,norm))+'}}' for i,k,c,h,norm in faces)+'};')
        report['models'].append(dict(name=name,offset=hex(m['rom_offset']),vertices=len(vs),source_vertices=len(m["vertices"]),faces=len(faces),components=m.get("components",[]),bounds=[[min(v[k] for v in vs),max(v[k] for v in vs)] for k in range(3)]))
    lines.append('static const u8 car_player_parts[]={'+','.join(map(str,pp))+'};')
    lines.append('static const u8 car_player_face_parts[]={'+','.join(str(f['part']) for f in models[0][1]['faces'])+'};')
    pivots=[(0,0,0)]+[tuple(round(q*(1<<VEHICLE_FRAC_BITS)/SCALE) for q in (a*4,b*4,c*4+RIVAL_Z_CENTER)) for a,b,c in [v['attachment'] for v in models[0][1]['components']]]
    lines.append('static const Sh2Vertex car_player_pivots[]={'+','.join('{%d,%d,%d}'%p for p in pivots)+'};')
    lines.append('static const VrdVehicleModel car_models[] = {'+','.join(f'{{car_v_{name},car_f_{name},{len(vs)},{len(fs)}}}' for name,vs,fs in converted)+'};')
    # $4AC4 loads full course palette, $4AD6 applies 64-entry Formula overlay
    # via $2862 (CRAM +$40, 128 bytes). Keep map palette slots bit-identical.
    overlay,=struct.unpack_from('>I',rom,0x3ae38);overlay-=0x880000
    ov=[v&0x7fff for v in struct.unpack_from('>64H',rom,overlay)]
    maps=[];extra_rows=[]
    for slot in range(5):
        _,pal=course_palette(rom,slot);pal[32:96]=ov
        old=list(map(int,re.search(r'sh2_colors_'+str(slot)+r'\[\] = \{([^}]+)',scene_header).group(1).split(',')))
        # Map retains slots 104..104+len(old)-1. Original source backdrop uses
        # one sky slot 240; remaining unused fog/sky slots are available.
        free=iter(list(range(104+len(old),234))+[i for i in range(234,256) if i!=240]);lookup={v:104+i for i,v in enumerate(old)};extra=[];mapping=[0]*96
        for i in indices:
            value=pal[i]
            if value not in lookup:
                try:dst=next(free)
                except StopIteration:raise ValueError('original car palette exceeds free source slots')
                lookup[value]=dst;extra.append((dst,value))
            mapping[i]=lookup[value]
        assert all(i>=104 and i!=240 for i,_ in extra)
        maps.append(mapping);extra_rows.append(extra)
        report['palettes'].append(dict(slot=slot,map_colors=len(old),extra_colors=len(extra),overlay_offset=hex(overlay)))
        lines.append(f'static const VrdVehicleColor car_extra_{slot}[] = {{'+','.join('{'+','.join(map(str,v))+'}' for v in extra)+'};')
    lines.append('static const u8 car_palette[5][96] = {'+','.join('{'+','.join(map(str,row))+'}' for row in maps)+'};')
    lines.append('static const VrdVehicleColor *const car_extra[5] = {'+','.join(f'car_extra_{i}' for i in range(5))+'};')
    lines.append('static const u8 car_extra_count[5] = {'+','.join(str(len(v)) for v in extra_rows)+'};')
    out.write_text('\n'.join(lines)+'\n');return report

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--scene-header',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--report',type=Path);a=p.parse_args()
    report=generate(a.rom.read_bytes(),a.scene_header.read_text(),a.out)
    if a.report:a.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
