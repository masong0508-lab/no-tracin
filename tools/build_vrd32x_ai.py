#!/usr/bin/env python3
"""Extract four source opponent paths/course from the $CD4C entity init.
Table $898A7C points to 15 AI path pointers per course, each record X,Z,
signed speed factor. Verify the two repeated lookahead records. Owner only.
"""
import argparse,hashlib,json,struct
from pathlib import Path
from vrd32x_native_routes import ordered_source_points,native_to_gba
from export_vrd32x_sh2_scene import ROM_SHA256

def generate(rom,out):
    if hashlib.sha256(rom).hexdigest()!=ROM_SHA256:raise ValueError('wrong US donor')
    lines=['// Private original opponent navigation data.'];report=[]
    # A83C copies 9 * 16 base speed words into FAD8 and 9 * 24
    # modifier factors into FBF8. A80A selects car kind / race mode;
    # A1A2 selects car kind / mode / course. CD4C selects each
    # entity's factor index; A470 applies signed MULS and ASR #8.
    witnesses = (
        (0xa83e, 14, '4c5ad7ae9bfbc1dca6b33aace9731924ddfd56c1349ca498c3b66b79540af128'),
        (0xa852, 14, 'e8f301707f1422765c6004d4c87155930f1478f35369b8dccc7f0ed44db42c5f'),
        (0xa1a2, 38, '0e2645e0675eb2ebc6a69ffc85734901645dcdc079ebe136c6db8373657d484d'),
        (0xa496, 20, '6d68bbeed954738af5f95a395f0f116504d8bb1fd2fa898c845f5ea89b992c26'),
    )
    for offset, length, expected_digest in witnesses:
        if hashlib.sha256(rom[offset:offset+length]).hexdigest() != expected_digest:
            raise ValueError(f'AI source signature mismatch at {offset:#x}')
    base_table=struct.unpack_from('>144H',rom,0x137e7e)
    factor_table=struct.unpack_from('>216h',rom,0x137f9e)
    entity_factors=struct.unpack_from('>15h',rom,0x13814e)
    # This GBA build has Formula cars and a single-player arcade mode.
    kind,mode=0,1
    base=base_table[(kind*3+mode)*16:(kind*3+mode+1)*16]
    assert base[-1]==0 and all(0x300<=v<=0x600 for v in base[:15])
    # The previous imported base words match the actual single-player row.
    assert base==struct.unpack_from('>16H',rom,0x138f2e)
    assert all(v in (0,16,32,48) for v in entity_factors)
    lines.append('static const u16 source_ai_base_speed[15]={'+','.join(map(str,base[:15]))+'};')
    lines.append('static const u8 source_ai_factor_index[15]={'+','.join(str(v//16) for v in entity_factors)+'};')
    factors=[factor_table[(kind*3+mode)*24+slot*4:(kind*3+mode)*24+slot*4+4] for slot in range(5)]
    lines.append('static const s16 source_ai_speed_factors[5][4]={'+','.join('{'+','.join(map(str,row))+'}' for row in factors)+'};')
    for slot in range(5):
        main,_=ordered_source_points(rom,slot,verified=False);n=len(main)
        table=struct.unpack_from('>I',rom,0x18a7c+slot*4)[0]-0x880000
        ptr=struct.unpack_from('>15I',rom,table)
        assert len(set(ptr))==4 and all(p==ptr[i%4] for i,p in enumerate(ptr))
        offsets=[];mins=[]
        for lane,p in enumerate(ptr[:4]):
            offset=p-0x800000;offsets.append(hex(offset));pts=[struct.unpack_from('>hhh',rom,offset+i*6) for i in range(n+2)]
            assert pts[-2:]==pts[:2] and all(-512<=v<=0 for _,_,v in pts)
            assert max((x-a)**2+(z-b)**2 for (x,z),(a,b,_) in zip(main,pts))<512**2
            mins.append(min(v for _,_,v in pts))
            lines.append(f'static const VrdAiPt ai_{slot}_{lane}[{n+2}]={{'+','.join('{'+','.join(map(str,(native_to_gba(x),native_to_gba(z),v)))+'}' for x,z,v in pts)+'};')
        report.append(dict(slot=slot,points=n,paths=4,original_entities=15,pointers=offsets,min_speed_modifiers=mins,original_speed_factors=factors[slot],entity_factor_indices=[v//16 for v in entity_factors]))
    lines.append('static const VrdAiPt *const ai_paths[5][4]={'+','.join('{'+','.join(f'ai_{i}_{j}' for j in range(4))+'}' for i in range(5))+'};')
    out.write_text('\n'.join(lines)+'\n');return report
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();print(json.dumps(generate(a.rom.read_bytes(),a.out),indent=2))
