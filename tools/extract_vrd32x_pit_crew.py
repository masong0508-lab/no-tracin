#!/usr/bin/env python3
"""Owner-private extraction of the original 32X pit and identified mesh banks.

68K source references: $003C2A/$003C4E/$003C7E placement, $003CCE
four model lists, $009FBC/$00A034 phase calculation, $00AB88 120-step timer.
SH2 record model lists: PokaMilkTea/VirtuaRacingDeluxeEnhanced src/hle.c
99b5ff98473d958b4e6d3d987bce0ec16c57a869. Validate the exact donor first.
"""
import argparse, hashlib, json, struct, re
from pathlib import Path
from export_vrd32x_sh2_scene import (ROM_SHA256, COURSES, read, model_offset, decode_model, extract_course)
from build_vrd32x_sh2_scene import course_palette
from decode_vrd_32x_surface import RoadSurface

BASE=0x3c2a
OFFSETS=0x3c4e
LISTS=0x15b7e
BANKS=(('Formula',0x280000,0x283d96),('Stock',0x283d96,0x286ee2),('Prototype',0x286ee2,0x289cc8),('Vehicle selection',0x289cc8,0x28c43c),('Effect mesh bank',0x28c43c,0x294e12),('Trackside and pit bank',0x294e12,0x2c0450))

def phase(tick):
    return min(27,((tick&65535)*0x3bbb)>>16)

def identity(rom):
    if len(rom)!=3145728 or hashlib.sha256(rom).hexdigest()!=ROM_SHA256:raise ValueError('wrong original US 32X donor')

def hashed_model(rom,p):
    m=decode_model(rom,p)
    m['raw_sha256']=hashlib.sha256(rom[m['rom_offset']:m['end_offset']]).hexdigest()
    return m

def extract_crew(rom):
    identity(rom)
    pointers=read(rom,LISTS,'4I')
    if pointers!=(0x220160fe,0x22015d5e,0x22015f2e,0x22015b8e):raise ValueError('unexpected crew pointers')
    lists=[[read(rom,model_offset(rom,p)+16*i,'4I') for i in range(29)] for p in pointers]
    models={p:hashed_model(rom,p) for p in sorted({p for a in lists for b in a for p in b if p})}
    bases=[read(rom,BASE+6*i,'3h') for i in range(6)]
    offsets=[read(rom,OFFSETS+16*i,'8h') for i in range(3)]
    supports=[]
    for i,(x,y,z) in enumerate(bases[:5]):
        surface=RoadSurface(rom,i,verify_identity=False)
        hit=surface.sample_world(x,z)
        samples=[surface.sample_world(x+dx,z+dz) for dx in (-64,0,64) for dz in (-64,0,64)]
        supports.append(bool(hit and hit.attrib&2 and all(s and s.attrib&2 and abs(s.height-hit.height)<=64 for s in samples)))
    return dict(donor_sha256=ROM_SHA256,source_list_pointers=pointers,lists=lists,models=models,bases=bases,offsets=offsets,base_supported=supports,phase_per_source_tick=[phase(t) for t in range(120)],original_logic_steps=120,stored_phases=29,played_phases=28,position_rule='X=baseX+dx, Y=baseY, Z=baseZ-dz; X/Z native /2, Y native /32; local model vertices /128 GBA units',source_routines=[{'offset':a,'length':n,'sha256':hashlib.sha256(rom[a:a+n]).hexdigest()} for a,n in [(0x3c7e,0x46),(0x3cce,0x1e),(0xa034,0x1a),(0xab88,0x30)]])

def complete_catalogue(rom):
    identity(rom);crew=extract_crew(rom);models=dict(crew['models']);courses=[];banks=[]
    for slot in range(5):
        s=extract_course(rom,slot);off,palette=course_palette(rom,slot)
        for k,m in s.pop('meshes').items():
            p=0x22000000+k;m['raw_sha256']=hashlib.sha256(rom[k:m['end_offset']]).hexdigest();models[p]=m
        s['palette_offset']=off;s['raw_palette_words']=read(rom,off,'256H')
        grid_offsets=sorted({c['model_offset'] for c in s['cells']});end=grid_offsets[0]
        for off in grid_offsets:
            if off!=end:raise ValueError('source grid does not cover contiguous model bank')
            end=models[0x22000000+off]['end_offset']
        if rom[end:end+32]!=b'\xff'*32:raise ValueError('source grid bank lacks expected padding')
        s['verified_contiguous_mesh_bank']={'start':grid_offsets[0],'end':end,'count':len(grid_offsets),'following_32_bytes':'ff'*32}
        courses.append(s)
    for name,start,end in BANKS:
        p=start;refs=[]
        while p<end:
            ptr=0x22000000+p;m=hashed_model(rom,ptr);models[ptr]=m;refs.append(ptr);p=m['end_offset']
        if p!=end:raise ValueError(f'{name} mesh bank boundary mismatch')
        banks.append(dict(name=name,start=start,end=end,count=len(refs),model_pointers=refs))
    effects=[]
    for start,end in [(0x159b0,0x159d0),(0x159d0,0x159fc),(0x159fc,0x15a24),(0x15a24,0x15a44),(0x15a44,0x15a64)]:
        p=read(rom,start,f'{(end-start)//4}I');resolved=[0x2228c43c+(v-0x06033000) for v in p]
        if not all(v in models for v in resolved):raise ValueError('unresolved copied effect model')
        effects.append(dict(offset=start,source_sdram_pointers=p,rom_model_pointers=resolved))
    classes=[]
    for k in range(3):
        ptr=lambda a:read(rom,a,'I')[0]-0x880000
        player=read(rom,ptr(0x156c8+4*k),'17I');attach=read(rom,player[9]-0x800000,'9h');axle=read(rom,ptr(0x158b4+4*k),'3I');rivals=read(rom,ptr(0x158e4+4*k),'16I');apos=read(rom,player[11]-0x800000,'6h')
        classes.append(dict(kind=k,player_record=player,player_attachment_words=attach,axle_model_pointers=axle,rival_lod_table=rivals,rival_attachment_words=apos,bank_rom_offset=BANKS[k][1]))
    return dict(donor_sha256=ROM_SHA256,models=models,courses=courses,banks=banks,effect_tables=effects,vehicle_classes=classes,unresolved={'complete_cinematic_camera':'Not yet recovered','unidentified_ROM_regions':'Catalogue is limited to decoded grid/roadside references and six verified contiguous banks; not a claim about every 2D or 3D asset in the ROM','runtime_animation':'Pit mesh lists and selection math recovered; other dynamic choreography and exact native tick rate not recovered'})

def generate_header(rom,data,manifest,bg):
    # All low slots used by imported backgrounds and custom car/UI excluded.
    used=set()
    for i in range(5):
        s=re.search(fr'bg_pal_{i}\[\]\[2\]=\{{(.*?)\}};',bg).group(1)
        used.update(int(x) for x in re.findall(r'\{(\d+),',s))
    dst=[p for p in range(76,104) if p not in used and p not in range(96,100)]
    colors=sorted({f['palette_index'] for m in data['models'].values() for f in m['faces']})
    if len(colors)>len(dst):raise ValueError('not enough safe palette slots')
    color_map=dict(zip(colors,dst));ptrs=sorted(data['models']);model_id={p:i+1 for i,p in enumerate(ptrs)};model_id[0]=0
    vs=[];fs=[];ms=[(0,0,0,0)]
    for p in ptrs:
        m=data['models'][p];ms.append((len(vs),len(fs),len(m['vertices']),len(m['faces'])))
        vs.extend(m['vertices'])
        for f in m['faces']:
            if f['normal'] is not None:raise ValueError('unexpected dynamic normal in pit mesh')
            ids=list(reversed(f['vertices']));n=len(ids);ids.extend([0]*(4-n));fs.append((ids,n,color_map[f['palette_index']],f['header']))
    lines=['// Owner-private source pit mesh data. All original stored poses retained.']
    lines+=['static const Sh2Vertex pit_vertices[]={' + ',\n'.join('{%d,%d,%d}'%v for v in vs)+'};',
            'static const PitFace pit_faces[]={' + ',\n'.join('{{'+','.join(map(str,ids))+'},'+f'{n},{c},{h}'+'}' for ids,n,c,h in fs)+'};',
            'static const PitMesh pit_meshes[]={' + ',\n'.join('{%d,%d,%d,%d}'%m for m in ms)+'};',
            'static const u8 pit_lists[4][29][4]={' + ',\n'.join('{'+','.join('{'+','.join(str(model_id[p]) for p in row)+'}' for row in a)+'}' for a in data['lists'])+'};',
            'static const s16 pit_offsets[3][8]={' + ','.join('{'+','.join(map(str,a))+'}' for a in data['offsets'])+'};',
            'static const u16 pit_palettes[5][21]={' + ',\n'.join('{'+','.join(str(course_palette(rom,i)[1][c]) for c in colors)+'}' for i in range(5))+'};',
            'static const u8 pit_palette_slots[21]={'+','.join(str(color_map[c]) for c in colors)+'};']
    poses=[]
    for i,(x,y,z) in enumerate(data['bases'][:5]):
        low=manifest['slots'][i]['min_raw_plane_height'];poses.append((8192+x//2,8192+z//2,12*256+(y-low)*8,0,int(data['base_supported'][i])))
    lines+=['static const s32 pit_exact_poses[5][5]={' + ','.join('{'+','.join(map(str,a))+'}' for a in poses)+'};']
    return '\n'.join(lines)+'\n'

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--data',type=Path);a=p.parse_args();rom=a.rom.read_bytes();crew=extract_crew(rom);cat=complete_catalogue(rom);a.output.mkdir(parents=True,exist_ok=True)
    for name,value in [('pit_crew.json',crew),('model_catalogue.json',cat)]: (a.output/name).write_text(json.dumps(value,separators=(',',':'))+'\n')
    if a.data:
        header=generate_header(rom,crew,json.loads((a.data/'study-manifest.json').read_text()),(a.data/'vrd32x_background_data.h').read_text());(a.data/'vrd32x_pit_crew_data.h').write_text(header)
    # Preserve original byte blocks too, independent of parsed interpretation.
    with (a.output/'model_records.bin').open('wb') as out:
        index=[]
        for ptr,m in sorted(cat['models'].items()):
            raw=rom[m['rom_offset']:m['end_offset']];index.append(dict(pointer=ptr,archive_offset=out.tell(),rom_offset=m['rom_offset'],length=len(raw),sha256=m['raw_sha256']));out.write(raw)
    (a.output/'model_records_index.json').write_text(json.dumps(index,separators=(',',':'))+'\n')
    # Original tables, retained byte-for-byte; model_records.bin retains the
    # complete original encoded geometry rather than only converted vertices.
    ranges=[('crew_bases',BASE,36),('crew_class_offsets',OFFSETS,48),('crew_list_pointers',LISTS,16)]
    ranges.extend((f'crew_actor_{i}_all_29_rows',model_offset(rom,p),29*16) for i,p in enumerate(crew['source_list_pointers']))
    ranges.extend((f'course_{i}_palette',c['palette_offset'],512) for i,c in enumerate(cat['courses']))
    ranges.extend((f'course_{i}_grid',c['source_grid_offset'],4096) for i,c in enumerate(cat['courses']))
    ranges.extend((f'effect_table_{i}',e['offset'],len(e['source_sdram_pointers'])*4) for i,e in enumerate(cat['effect_tables']))
    ranges.extend((f'crew_routine_{i}',v['offset'],v['length']) for i,v in enumerate(crew['source_routines']))
    with (a.output/'original_tables.bin').open('wb') as out:
        table_index=[]
        for name,start,length in ranges:
            block=rom[start:start+length];table_index.append(dict(name=name,rom_offset=start,archive_offset=out.tell(),length=length,sha256=hashlib.sha256(block).hexdigest()));out.write(block)
    (a.output/'original_tables_index.json').write_text(json.dumps(table_index,indent=2)+'\n')
    print('PIT',len(crew['models']),sum(len(m['vertices']) for m in crew['models'].values()),sum(len(m['faces']) for m in crew['models'].values()),'supports',crew['base_supported'])
    print('CATALOGUE',len(cat['models']),sum(len(m['vertices']) for m in cat['models'].values()),sum(len(m['faces']) for m in cat['models'].values()),'bank counts',[b['count'] for b in cat['banks']])
if __name__=='__main__':main()
