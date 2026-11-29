#!/usr/bin/env python3
"""Read the original US 32X display models from an owner-supplied cartridge.
Format reference: PokaMilkTea/VirtuaRacingDeluxeEnhanced src/hle.c,
99b5ff98473d958b4e6d3d987bce0ec16c57a869. Independent parser; no donor bytes.
"""
import struct, hashlib, json, argparse
from pathlib import Path
ROM_SHA256='cc2917895842ba42ce871a07a327c5467a5b5df8b7999ccc4b7b5bea9d4caf6b'
COURSES=('Big Forest','Bay Bridge','Acropolis','Highland','Sand Park')
GRIDS=(0x15C000,0x15D000,0x15E000,0x15F000,0x161000)
EMPTY=0x2207FFFE
M68K_BASE=0x880000
PROP_TABLE=0x15A64

def read(rom,offset,fmt):
    if offset<0 or offset+struct.calcsize('>'+fmt)>len(rom): raise ValueError(f'truncated source read at {offset:#x}')
    return struct.unpack_from('>'+fmt,rom,offset)

unpack = read  # Public exporter name; recovered model tools also import read.

def model_offset(rom,pointer):
    offset=(pointer&~0x20000000)-0x02000000
    if offset<0 or offset>=len(rom) or offset&1: raise ValueError(f'bad model pointer {pointer:#x}')
    return offset

def m68k_offset(rom, address):
    offset = address - M68K_BASE
    if offset < 0 or offset >= len(rom) or offset & 1:
        raise ValueError(f'invalid 68000 cartridge pointer {address:#x}')
    return offset

def decode_model(rom,pointer):
    off=model_offset(rom,pointer)
    n,second=read(rom,off,'HH')
    if not 1<=n<=1024: raise ValueError(f'bad vertex count {n} at {off:x}')
    vertices=[read(rom,off+4+6*i,'hhh') for i in range(n)]
    pos=off+4+6*n; slots=[None]*4; faces=[]
    def word():
        nonlocal pos
        v,=read(rom,pos,'H');pos+=2;return v
    def index():
        raw=word();v=raw//16%1024
        if v>=n: raise ValueError(f'model vertex index {raw:#x} outside {n}')
        return v
    for _ in range(16384):
        header=word(); kind=header>>8&14
        if kind==12: return dict(rom_offset=off,second_word=second,vertices=vertices,faces=faces,end_offset=pos)
        color=word()
        if kind==0: slots[0],slots[1]=index(),index()
        elif kind==2: slots[1]=slots[3]
        elif kind==4: slots[0],slots[1]=slots[3],slots[2]
        else: slots[0]=slots[2]
        slots[2]=index();slots[3]=slots[2] if color&1 else index()
        ids=slots[:3 if header&1 else 4]
        if None in ids: raise ValueError('uninitialized strip')
        normal=None
        if header&32: normal=read(rom,pos,'hhh');pos+=6
        faces.append(dict(vertices=ids,header=header,colour=color,palette_index=color>>8,normal=normal))
    raise ValueError('unterminated model')

def grid_models(rom,slot):
    if slot not in range(len(GRIDS)): raise ValueError('invalid course index')
    cells=[]
    for i in range(1024):
        p,=read(rom,GRIDS[slot]+4*i,'I')
        if p!=EMPTY: cells.append(dict(row=i//32,column=i%32,pointer=p,model_offset=model_offset(rom,p)))
    if not cells: raise ValueError('no actual source track models in course grid')
    return cells

def roadside_records(rom,slot):
    if slot not in range(len(COURSES)): raise ValueError('invalid course index')
    result=[]
    def add(off,role,frames=False,pointer=None,axis='y',paired=False):
        x,y,z,angle,scale=read(rom,off,'hhhhh')
        if pointer is None: pointer,=read(rom,off+10,'I')
        models=read(rom,m68k_offset(rom,pointer),'6I') if frames else (pointer,)
        for p in models:
            if p: model_offset(rom,p)
        if not any(models): raise ValueError(f'empty roadside model list at {off:#x}')
        result.append(dict(role=role,rom_offset=off,position=(x,y,z),angle=angle,angle_axis=axis,scale=scale,paired=paired,model_pointers=models))
    base,=read(rom,PROP_TABLE+slot*4,'I');base=m68k_offset(rom,base)
    for i in range(3): add(base+14*i,'start_gate' if i==0 else f'checkpoint_{i}',True)
    if slot==0:
        for off,role in [(0x3924,'ferris_wheel'),(0x3940,'pirate_ship')]:
            add(off,role,paired=True);add(off+14,role+'_moving_part',paired=True)
    elif slot==1:
        add(0x3A76,'bay_static_prop',pointer=0x222A218E)
        add(0x3A80,'bay_turning_prop',paired=True);add(0x3A8E,'bay_turning_prop_part',paired=True)
        for i in range(4): add(0x3A4E+i*10,f'bay_shared_prop_{i}',pointer=0x22295A24)
    elif slot==3: add(0x3A9C,'highland_turning_prop',axis='y')
    return result

def extract_course(rom,slot):
    cells=grid_models(rom,slot);props=roadside_records(rom,slot);meshes={}
    for p in [c['pointer'] for c in cells]+[p for r in props for p in r['model_pointers'] if p]:
        off=model_offset(rom,p)
        if off not in meshes: meshes[off]=decode_model(rom,p)
    return dict(course=COURSES[slot],source_grid_offset=GRIDS[slot],cells=cells,roadside=props,meshes=meshes,
                track_vertex_fixed_shift=11,prop_vertex_fixed_shift=6,
                coordinate_convention='raw signed SH-2 xyz; track model coordinates /32 in SH-2 world units',
                source_palette_indices=True,palette_rgb_recovered=False,
                animated_prop_transforms_applied=False,original_race_rules_verified=False)

def write_obj(scene,target):
    with target.open('w') as out:
        out.write('# Static original 32X display geometry; original SH-2 units\n');base=1
        for off in dict.fromkeys(c['model_offset'] for c in scene['cells']):
            mesh=scene['meshes'][off];out.write(f'o source_{off:06x}\n')
            for x,y,z in mesh['vertices']: out.write(f'v {x/32:.5f} {y/32:.5f} {z/32:.5f}\n')
            for f in mesh['faces']:
                out.write(f'usemtl palette_{f["palette_index"]:02x}\n');out.write('f '+' '.join(str(base+i) for i in f['vertices'])+'\n')
            base+=len(mesh['vertices'])

def main():
    p=argparse.ArgumentParser();p.add_argument('--rom',type=Path,required=True);p.add_argument('--out-dir',type=Path,default=Path('build/vrd32x-sh2-scene'));a=p.parse_args();rom=a.rom.read_bytes()
    if hashlib.sha256(rom).hexdigest()!=ROM_SHA256: p.error('wrong US donor')
    a.out_dir.mkdir(exist_ok=True,parents=True)
    for i,name in enumerate(COURSES):
        s=extract_course(rom,i);stem=a.out_dir/name.lower().replace(' ','-');stem.with_suffix('.json').write_text(json.dumps(s,separators=(',',':')));write_obj(s,stem.with_suffix('.obj'))
        meshes=[s['meshes'][k] for k in dict.fromkeys(c['model_offset'] for c in s['cells'])];print(name,len(s['cells']),len(meshes),sum(len(m['vertices']) for m in meshes),sum(len(m['faces']) for m in meshes),len(s['roadside']))
if __name__=='__main__':main()
