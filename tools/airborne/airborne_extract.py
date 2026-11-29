#!/usr/bin/env python3
"""Read-only extraction of Atari Airborne 2.0/2.7 source polygons and object meshes.

Bank/byte lane mapping: MAME harddriv.cpp, ROM_START(hdrivair/hdrivair0),
dsk2_dsp32_map. DSP32C float: MAME dsp32ops.hxx dsp_to_double.
Road world coordinates use inferred column basis (cross-face seams validate it);
road flags, bank -> named track, object placement and original physics remain open.
No donor bytes embedded; all derived data stays local to the owner's output.
"""
from __future__ import annotations
import argparse, collections, hashlib, json, math, pathlib, re, struct, zipfile

HERE = pathlib.Path(__file__).resolve().parent
MANIFEST = json.loads((HERE/'airborne_chips.json').read_text())
BASE = 0x400000
ROAD_PTRS = (0x400080, 0x4c8500, 0x4e4000, 0x575000, 0x590000, 0x5e0000)
ROAD_COUNTS = {'2.0': (203,935,4813,624,385,809), '2.7': (1326,935,4813,624,385,809)}
OBJECT_COUNTS = {'2.0': (309,432), '2.7': (400,591)}

def require(condition, message):
    if not condition: raise ValueError(message)

def lanes(chips):
    require(bool(chips) and all(len(c)==len(chips[0]) for c in chips), 'unequal ROM lanes')
    out = bytearray(len(chips)*len(chips[0]))
    for i, data in enumerate(chips): out[i::len(chips)] = data
    return bytes(out)

def load(path):
    with zipfile.ZipFile(path) as z:
        entries = [i for i in z.infolist() if not i.is_dir()]
        require(len(entries)<=80 and sum(i.file_size for i in entries)<=32*1024*1024, 'unexpected archive size')
        names = [pathlib.PurePosixPath(i.filename).name for i in entries]
        require(len(names)==len(set(names)), 'duplicate chip name')
        candidates = [v for v, spec in MANIFEST.items() if set(spec)<=set(names)]
        require(len(candidates)==1, 'unsupported or mixed prototype archive')
        rev = candidates[0]; by_name = dict(zip(names,entries)); chips={}
        for name,(size,sha) in MANIFEST[rev].items():
            i=by_name[name]; require(i.file_size==size, f'{name}: wrong size')
            data=z.read(i); require(hashlib.sha1(data).hexdigest()==sha, f'{name}: bad SHA1')
            chips[name]=data
    return rev,chips

def dsp_float(w):
    """DSP32C native binary float: eight-bit exponent, signed mantissa encoding."""
    if not w: return 0.0
    mant=(w>>8)&0xffffff
    magnitude=1+(0x1000000-mant if w&0x80000000 else mant)/0x800000
    return math.ldexp(-magnitude if w&0x80000000 else magnitude,(w&255)-128)

def regions(rev,chips):
    v=rev=='2.7'
    road=lanes([chips[f'roads.{i}' if v else f'roads{i}.bin'] for i in range(4)])
    obj=b''.join(lanes([chips[f'objects.{i}{s}' if v else f'obj{i}{s}.bin'] for s in 'hl']) for i in range(3))
    program=bytearray(0x200000)
    pairs=(('stest.0h','stest.0l'),('drive.hi','drive.lo'),('wave1.hi','wave1.lo'),('ms2pics.hi','ms2pics.lo'),('ms2univ.hi','ms2univ.lo'),('ms2cproc.0h','ms2cproc.0l')) if v else (('stesthi.bin','stestlo.bin'),('drivehi.bin','drivelo.bin'),('wavehi.bin','wavelo.bin'),('ms2pics.hi','ms2pics.lo'),('univhi.bin','univlo.bin'),('coprochi.bin','coproclo.bin'))
    for a, pair in zip((0,0x40000,0xc0000,0x140000,0x180000,0x1c0000),pairs):
        program[a:a+0x40000]=lanes([chips[n] for n in pair])
    return road,obj,bytes(program)

def unpack(data,fmt,offset):
    require(0<=offset<=len(data)-struct.calcsize(fmt), f'out-of-bounds read at {offset:#x}')
    return struct.unpack_from(fmt,data,offset)

def road_banks(data, rev):
    def words(p,n):
        require(p%4==0,'unaligned DSP pointer')
        return unpack(data,f'<{n}I',p-BASE)
    require(words(BASE,6)==ROAD_PTRS,'unexpected road directory')
    result=[]
    for i,start in enumerate(ROAD_PTRS):
        h=words(start,12); count=h[2]; first=h[4]; payload=h[5]
        require(h[0]==start and h[1]==0x72868 and count==ROAD_COUNTS[rev][i], 'bad road header')
        require(first==start+48 and first+60*count< payload and h[10:]==(0,0), 'bad road span')
        cursor=first+60*count; faces=[]; edges=collections.Counter(); wrong=collections.Counter()
        for j in range(count):
            ptr=first+j*60; r=words(ptr,15); n=r[0]
            require(3<=n<=11 and r[-1]==cursor,'invalid polygon boundary')
            local_words=words(cursor,2*(n-1));cursor+=8*(n-1)
            m=tuple(map(dsp_float,r[2:11])); origin=tuple(map(dsp_float,r[11:14]))
            xy=[(0.,0.)]+list(zip(*[iter(map(dsp_float,local_words))]*2))
            # Hypothesis selected by much stronger cross-face edge agreement.
            vertices=[tuple(origin[k]+x*m[3*k]+y*m[3*k+1] for k in range(3)) for x,y in xy]
            control=[tuple(origin[k]+x*m[k]+y*m[3+k] for k in range(3)) for x,y in xy]
            for vertices_, tally in ((vertices,edges),(control,wrong)):
                quant=[tuple(round(x) for x in p) for p in vertices_]
                tally.update(tuple(sorted((a,b))) for a,b in zip(quant,quant[1:]+quant[:1]))
            require(all(math.isfinite(x) for p in vertices for x in p), 'nonfinite road position')
            faces.append(dict(address=ptr,raw_words=r,local_words=local_words,vertices=vertices,flags=r[1]))
        require(cursor==payload,'polygon payload does not meet next section')
        result.append(dict(bank=i,address=start,header=h,faces=faces,shared_edge_occurrences=sum(c for c in edges.values() if c>1),control_edge_occurrences=sum(c for c in wrong.values() if c>1)))
    return result

def object_meshes(data,rev):
    word=lambda p:unpack(data,'>H',p)[0]
    # The 16-bit polygon pointers store word addresses modulo a 128KiB window.
    def forward(p,w): return p+((2*w-p)%0x20000)
    table_end=unpack(data,'>I',10)[0]
    require(table_end%18==0 and table_end<len(data),'invalid object directory length')
    entries=[]; sentinel=False
    for p in range(0,table_end,18):
        row=unpack(data,'>H4I',p)
        if row[3]==0xffffffff:
            require(row[4]==0xffffffff,'invalid directory terminator');sentinel=True;break
        require(all(table_end<=q<len(data) and q%2==0 for q in row[3:]), 'invalid object pointer')
        entries.append(row)
    require(sentinel and len(entries)==OBJECT_COUNTS[rev][0],'unexpected directory count')
    pointers=sorted({q for row in entries for q in row[3:]}); meshes=[]
    require(len(pointers)==OBJECT_COUNTS[rev][1],'unexpected mesh count')
    for s in pointers:
        n,v,norm=unpack(data,'>3H',s)
        require(n==v+norm and 0<v<=n<2048,'bad object vector counts')
        vectors=[unpack(data,'>3h',s+6+6*i) for i in range(n)]
        p=s+6+6*n; require(forward(p,word(p))==p+2,'invalid polygon root')
        j=p+2; face_start=forward(j,word(j)); require(j<face_start<len(data),'bad face directory')
        faces=[]; end=False
        while j<face_start:
            raw,mat=unpack(data,'>2H',j);q=forward(j,raw);j+=4
            if not raw:
                require(mat==0 and j==face_start,'bad face-directory sentinel');end=True;break
            require(face_start<=q<len(data),'bad polygon pointer')
            normal=word(q);require(normal==0 or v<normal<=n,'bad normal index')
            indices=[]
            for k in range(1,101):
                idx=word(q+2*k)
                if idx==65535:break
                require(1<=idx<=v,'bad vertex index');indices.append(idx)
            else: raise ValueError('unterminated polygon')
            require(len(indices)>=3,'degenerate polygon index list')
            faces.append(dict(address=q,material=mat,normal=normal,indices=indices))
        require(end,'missing face-directory terminator')
        meshes.append(dict(address=s,vertices=vectors[:v],normals=vectors[v:],faces=faces))
    return entries,meshes

def report_for(path, out):
    rev,chips=load(path);road,obj,program=regions(rev,chips);banks=road_banks(road,rev);directory,meshes=object_meshes(obj,rev)
    out.mkdir(parents=True,exist_ok=True)
    report=dict(revision=rev,chips_verified=len(chips),region_sha256={name:hashlib.sha256(b).hexdigest() for name,b in zip(('road','object','program'),(road,obj,program))},road_banks=[],object_directory_entries=len(directory),unique_object_meshes=len(meshes),object_vertices=sum(len(m['vertices']) for m in meshes),object_normals=sum(len(m['normals']) for m in meshes),object_faces=sum(len(m['faces']) for m in meshes),bank_track_mapping_verified=False,original_physics_ported=False)
    for bank in banks:
        vertices=[p for face in bank['faces'] for p in face['vertices']]; i=bank['bank']
        report['road_banks'].append(dict(bank=i,address=bank['address'],faces=len(bank['faces']),vertex_occurrences=len(vertices),flags=dict(collections.Counter(f['flags'] for f in bank['faces'])),shared_edge_occurrences=bank['shared_edge_occurrences'],control_edge_occurrences=bank['control_edge_occurrences'],bounds=[[min(v[k] for v in vertices) for k in range(3)],[max(v[k] for v in vertices) for k in range(3)]]))
        with (out/f'road_bank_{i}.obj').open('w') as f:
            f.write('# Source-local coordinates; inferred basis; not a final rendered race map\n');index=1
            for face in bank['faces']:
                f.write(f"g record_{face['address']:06x}\nusemtl raw_{face['flags']:08x}\n")
                for x,y,z in face['vertices']:f.write(f'v {x:.9f} {y:.9f} {z:.9f}\n')
                n=len(face['vertices']);f.write('f '+' '.join(str(k) for k in range(index,index+n))+'\n');index+=n
    # Keep raw topology, signed vectors, material words and bank-qualified IDs.
    # Separate object meshes, not fake world placements.
    with (out/'objects.obj').open('w') as f:
        f.write('# Object-local meshes, not positioned scene; original axis order\n');index=1
        for m in meshes:
            f.write(f"o mesh_{m['address']:06x}\n")
            for x,y,z in m['vertices']: f.write(f'v {x} {y} {z}\n')
            for face in m['faces']:
                f.write(f"usemtl raw_{face['material']:04x}\nf "+' '.join(str(index+k-1) for k in face['indices'])+'\n')
            index+=len(m['vertices'])
    for name,data in [('road_records',banks),('object_records',dict(directory=directory,meshes=meshes))]:
        (out/(name+'.json')).write_text(json.dumps(data,separators=(',',':'))+'\n')
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    return report

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('rom_zip',type=pathlib.Path);p.add_argument('output',type=pathlib.Path);a=p.parse_args();print(json.dumps(report_for(a.rom_zip,a.output),indent=2))

if __name__=='__main__':main()
