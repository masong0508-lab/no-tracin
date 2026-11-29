#!/usr/bin/env python3
"""Build lossless fine-cell candidate lists from existing protected geometry.
No geometry is changed. Each 64-unit subcell contains, in original order,
all coarse-cell faces that could overlap a query box within its 24-unit halo.
Larger sweeps fall back to the original coarse grid at runtime.
"""
import argparse,re
from pathlib import Path

def array(src,name):
    m=re.search(r'\b'+re.escape(name)+r'\[\]\s*=\s*\{(.*?)\};',src,re.S)
    if not m:raise ValueError(name)
    return list(map(int,re.findall(r'-?\d+',m.group(1))))

def write(f,typ,name,values):
    f.write(f'static const {typ} {name}[]={{\n')
    for i in range(0,len(values),24):f.write(','.join(map(str,values[i:i+24]))+',\n')
    f.write('};\n')

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--data',type=Path,required=True);a=p.parse_args()
    sources=[(a.data/'racedrivin_roads.h').read_text(),(a.data/'racedrivin_scene_runtime.h').read_text()]
    dest=a.data/'racedrivin_fine_grid.h'
    with dest.open('w') as f:
        f.write('/* Lossless fine-cell candidates, derived from existing road/solid bounds. */\n')
        for solid in range(2):
            s=sources[solid]
            for slot in range(3):
                prefix=f'rd_fine_{solid}_{slot}'
                v=array(s,f'rd_solid_tri_{slot}' if solid else f'rd_tri_{slot}')
                assert len(v)%15==0
                tris=[v[i:i+15] for i in range(0,len(v),15)]
                off=array(s,f'rd_solid_off_{slot}' if solid else f'rd_grid_offsets_{slot}')
                ids=array(s,f'rd_solid_ids_{slot}' if solid else f'rd_grid_ids_{slot}')
                assert len(off)==4097 and off[-1]==len(ids)
                cuts=[] if solid else array(s,f'rd_ground_cut_bits_{slot}')
                flat=(46,0,0)[slot]
                bounds=[(min(t[0:9:3]),max(t[0:9:3]),min(t[2:9:3]),max(t[2:9:3])) for t in tris]
                cells=[65535]*4096;sub=[];refs=[];starts=[0];seen={():0};starts.append(0)
                def intern(seq):
                    seq=tuple(seq)
                    if seq not in seen:
                        seen[seq]=len(starts)-1;refs.extend(seq);starts.append(len(refs))
                    return seen[seq]
                eligible=0;old_total=new_total=0
                for cell in range(4096):
                    full=ids[off[cell]:off[cell+1]]
                    if not full:continue
                    floor=0 if solid or (cuts[cell>>3]&(1<<(cell&7))) else flat
                    usable=[i for i in full if solid or not(tris[i][13]==tris[i][14]==floor and tris[i][10]==16384)]
                    cx=(cell&63)*256;cz=(cell>>6)*256;seq=[]
                    for dz in range(4):
                        for dx in range(4):
                            x=cx+64*dx;z=cz+64*dz
                            seq.append([i for i in usable if bounds[i][1]>=x-24 and bounds[i][0]<=x+63+24 and bounds[i][3]>=z-24 and bounds[i][2]<=z+63+24])
                    before=len(full)*16;after=sum(map(len,seq))
                    # Avoid extra lookup for tiny lists with negligible savings.
                    if before-after<16:continue
                    assert len(sub)<65535-16
                    cells[cell]=len(sub);sub.extend(intern(x) for x in seq);eligible+=1;old_total+=before;new_total+=after
                assert len(refs)<65536 and len(starts)<65536
                write(f,'u16',prefix+'_cell',cells);write(f,'u16',prefix+'_sub',sub or [0]);write(f,'u16',prefix+'_off',starts);write(f,'u16',prefix+'_ids',refs or [0]);
                print(prefix,'cells',eligible,'candidate visits',old_total,'->',new_total,'refs',len(refs))
        for solid in range(2):
            f.write(f'static const RdFineGrid rd_fine_{solid}[3]={{\n')
            for slot in range(3):
                pre=f'rd_fine_{solid}_{slot}';f.write('{'+','.join(pre+'_'+n for n in ('cell','sub','off','ids'))+'},\n')
            f.write('};\n')
if __name__=='__main__':main()
