#!/usr/bin/env python3
"""Prepack exactly the same minimap pixels; leave source thumbnails unchanged."""
from pathlib import Path
import re,sys

def build(data):
    s=(data/'airborne_menu_maps.h').read_text();s=s[s.index('={')+2:s.rindex('};')];vals=list(map(int,re.findall(r'\d+',s)));assert len(vals)==6*3468
    p=(data/'airborne_play_data.h').read_text();scenes=re.search(r'air_scenes\[6\]=\{(.*?)\};',p,re.S).group(1)
    bounds=[list(map(int,m)) for m in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+),(-?\d+)\}\},',scenes)];assert len(bounds)==6
    out=['/* Exact packed minimap rows and existing integer marker transforms. */','static const u16 air_hud_maps[6][850] = {']
    for bank in range(6):
        v=vals[bank*3468:(bank+1)*3468];m=[(v[2*y*51+2*x]&255)|((v[2*y*51+2*x+1]&255)<<8) for y in range(34) for x in range(25)]
        out.append('{');out.extend(','.join(map(str,m[i:i+25]))+',' for i in range(0,len(m),25));out.append('},')
    out+=['};','static const s32 air_hud_transform[6][3] = {']
    for x0,x1,z0,z1 in bounds:out.append('{%d,%d,%d},'%(int((x0+x1)/2),int((z0+z1)/2),min(48*4096//max(1,x1-x0),31*4096//max(1,z1-z0))))
    out.append('};');(data/'airborne_hud_cache.h').write_text('\n'.join(out)+'\n');print('Prepacked',6*850,'exact HUD words; six marker transforms')
if __name__=='__main__':build(Path(sys.argv[1]))
