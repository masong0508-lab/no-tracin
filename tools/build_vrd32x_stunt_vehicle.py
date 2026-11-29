#!/usr/bin/env python3
"""Private owner ROM import of the Stock and Prototype race assemblies.

The original SH2 transfer table at $246B0 gives the source start/end for
all three car packs. The player body, front wheels, rear axle and local
attachments come from the original 68000 vehicle table at $156C8.
The same geometry format and vertex winding as the Formula importer apply.
"""
import argparse, hashlib, json, struct
from pathlib import Path
from build_vrd32x_vehicle import assemble, convert, make_models, race_calibration, VEHICLE_FRAC_BITS
from export_vrd32x_sh2_scene import ROM_SHA256, decode_model
from build_vrd32x_sh2_scene import course_palette

def generate(rom, out):
    assert hashlib.sha256(rom).hexdigest()==ROM_SHA256, 'incorrect donor'
    spans=[tuple((v & 0x00ffffff) for v in struct.unpack_from('>2I',rom,0x246b0+i*8)) for i in range(3)]
    assert spans==[(0x280000,0x283d96),(0x283d96,0x286ee2),(0x286ee2,0x289cc8)]
    lines=['// PRIVATE source-derived car assemblies; do not publish.']
    report=[]; rows=[]
    for k,(base,end) in enumerate(spans):
        name=('formula','stock','prototype')[k]
        table=struct.unpack_from('>I',rom,0x156c8+4*k)[0]-0x880000
        ptrs=struct.unpack_from('>5I',rom,table)
        offsets=[base+p-0x0603c000 for p in ptrs[:4]]
        assert all(base<=x<end for x in offsets)
        body=decode_model(rom,0x22000000+offsets[0]);assert body['end_offset']==base+ptrs[4]-0x0603c000
        loc=struct.unpack_from('>I',rom,table+9*4)[0]-0x800000
        attachments=[struct.unpack_from('>3h',rom,loc+6*i) for i in range(3)]
        model=assemble(rom,offsets[0],list(zip(offsets[1:],attachments)))
        assert all(decode_model(rom,0x22000000+x)['end_offset']<=end for x in offsets)
        scale,center=race_calibration(k,model['vertices'])
        vs,fs,parts=convert(model,True,parts=True,scale=scale,z_center=center,fraction_bits=VEHICLE_FRAC_BITS)
        whole,_=convert(model,True,scale=scale,z_center=center)
        assert len(vs)<=280 and len(fs)<=255
        pivots=[(0,0,0)]+[tuple(round(v*(1<<VEHICLE_FRAC_BITS)/scale) for v in (a*4,b*4,c*4+center)) for a,b,c in attachments]
        used=sorted({f[2]+shade for f in fs for shade in (range(-4,4) if f[3]&32 else [0])})
        assert 0<=min(used) and max(used)<96 and len(used)<=48
        overlay=struct.unpack_from('>I',rom,0x3ae38+4*k)[0]-0x880000
        _,pal=course_palette(rom,0);pal[32:96]=[v&0x7fff for v in struct.unpack_from('>64H',rom,overlay)]
        lines.append(f'static const u16 stunt_rgb_{name}[96]={{'+','.join(str(v&0x7fff) for v in pal[:96])+'};')
        lines.append(f'static const u8 stunt_used_{name}[]={{'+','.join(map(str,used))+'};')
        if k:
            lines.append(f'static const Sh2Vertex stunt_v_{name}[]={{'+','.join('{%d,%d,%d}'%v for v in vs)+'};')
            lines.append(f'static const VrdVehicleFace stunt_f_{name}[]={{'+','.join('{{'+','.join(map(str,ids))+'},'+f'{n},{c},{h},'+'{%d,%d,%d}'%norm+'}' for ids,n,c,h,norm in fs)+'};')
            lines.append(f'static const u8 stunt_parts_{name}[]={{'+','.join(map(str,parts))+'};')
            lines.append(f'static const u8 stunt_face_parts_{name}[]={{'+','.join(str(f['part']) for f in model['faces'])+'};')
            lines.append(f'static const Sh2Vertex stunt_pivots_{name}[]={{'+','.join('{%d,%d,%d}'%p for p in pivots)+'};')
            row=f'{{{{stunt_v_{name},stunt_f_{name},{len(vs)},{len(fs)}}},stunt_parts_{name},stunt_face_parts_{name},stunt_pivots_{name},stunt_rgb_{name},stunt_used_{name},{len(used)}}}'
        else:
            row=f'{{{{car_v_player,car_f_player,{len(vs)},{len(fs)}}},car_player_parts,car_player_face_parts,car_player_pivots,stunt_rgb_formula,stunt_used_formula,{len(used)}}}'
        rows.append(row)
        report.append(dict(name=name,source_pack=[hex(base),hex(end)],model_offsets=list(map(hex,offsets)),attachment_offset=hex(loc),attachments=attachments,source_vertices=len(model['vertices']),vertices=len(vs),faces=len(fs),scale=scale,z_center=center,source_palette_overlay=hex(overlay),palette_indices=len(used),vertex_fraction_bits=VEHICLE_FRAC_BITS,bounds=[[min(v[i] for v in whole),max(v[i] for v in whole)] for i in range(3)]))
    lines.append('static const StuntVehicle stunt_models[]={'+','.join(rows)+'};')
    out.write_text('\n'.join(lines)+'\n');return report

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    r=generate(a.rom.read_bytes(),a.out);a.report.write_text(json.dumps(r,indent=2)+'\n');print(json.dumps(r,indent=2))
