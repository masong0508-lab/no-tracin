#!/usr/bin/env python3
"""Independent equivalence tests for source-derived Airborne presentation."""
from pathlib import Path
import re,sys,random,collections
from build_airborne_acceleration import rows

def nums(s):return list(map(int,re.findall(r'-?\d+',s)))
def body(s,name):return re.search(r'\b'+name+r'\[.*?\]\s*=\s*\{(.*?)\};',s,re.S).group(1)
def test(data):
    maps=nums(body((data/'airborne_menu_maps.h').read_text(),'airborne_menu_maps'));cache=(data/'airborne_hud_cache.h').read_text();packed=nums(body(cache,'air_hud_maps'));trans=nums(body(cache,'air_hud_transform'));assert len(maps)==20808 and len(packed)==5100
    geo=(data/'airborne_play_data.h').read_text();edge=(data/'airborne_edge_data.h').read_text();bounds=[list(map(int,x)) for x in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+),(-?\d+)\}\},',body(geo,'air_scenes'))];rng=random.Random(20261128);n=0;markers=0;faces=0;edges=0
    for b in range(6):
        for y in range(34):
            for x in range(25):
                a=maps[b*3468+2*y*51+2*x];c=maps[b*3468+2*y*51+2*x+1];assert packed[b*850+y*25+x]==((a&255)|((c&255)<<8));n+=1
        x0,x1,z0,z1=bounds[b];mx=int((x0+x1)/2);mz=int((z0+z1)/2);scale=min(48*4096//(x1-x0),31*4096//(z1-z0));assert [mx,mz,scale]==trans[b*3:b*3+3]
        for _ in range(10000):
            x=rng.randint(x0,x1);z=rng.randint(z0,z1);a,c,s=trans[b*3:b*3+3];assert (25+int((x-mx)*scale/4096),16-int((z-mz)*scale/4096))==(25+int((x-a)*s/4096),16-int((z-c)*s/4096));markers+=1
        p=rows(geo,f'air_p{b}');v=rows(geo,f'air_v{b}');colors=nums(body(edge,f'air_terrain{b}'));masks=nums(body(edge,f'air_edges{b}'));refs=collections.defaultdict(list)
        assert len(colors)==len(masks)==len(p)
        for k,(f,nv,col) in enumerate(p):
            assert colors[k]//4==col//4 and abs(colors[k]-col)<=1;faces+=1
            for i in range(nv):refs[tuple(sorted((tuple(v[f+i]),tuple(v[f+(i+1)%nv]))))].append((k,i,col//4))
        for k,(f,nv,col) in enumerate(p):
            assert masks[k] < (1<<nv)
            for i in range(nv):
                if not masks[k]&(1<<i):continue
                pair=tuple(sorted((tuple(v[f+i]),tuple(v[f+(i+1)%nv]))));r=refs[pair];assert pair[0]!=pair[1] and col//4==1 and (len(r)==1 or len(r)==2 and any(t[2]!=1 for t in r));edges+=1
    print(f'PASS {n} exact HUD words; {markers} marker transforms; {faces} material-preserving face shades; {edges} source-boundary edges')
if __name__=='__main__':test(Path(sys.argv[1]))
