#!/usr/bin/env python3
"""Correct private Highland reference heights, preserving all X/Z and race data.

The native layer solver uses original collision planes. The only changed
source node height for this baseline is 120: the lower underpass deck.
Other changes in selected layer have identical native height at the vertices.
Regenerate the immutable route cache from the amended track header.
"""
import argparse, hashlib, json, re
from pathlib import Path
from decode_vrd_32x_surface import RoadSurface
from vrd32x_native_routes import ordered_source_points
from vrd32x_route_layers import source_route_layers
from build_vrd32x_route_cache import generate

def fix(rom, data):
    points,_=ordered_source_points(rom,3)
    normal,alt=RoadSurface(rom,3),RoadSurface(rom,3,True)
    layers=source_route_layers(points,normal,alt)
    manifest=json.loads((data/'study-manifest.json').read_text())
    minimum=manifest['slots'][3]['min_raw_plane_height']
    track=data/'vrd32x_study_tracks.h'; cache=data/'vrd32x_route_cache_data.h'
    text=track.read_text(); match=re.search(r'(static const TrackPt vrd_study_3_pts\[203\] = \{)(.*?)(\n\};)',text,re.S)
    assert match
    rows=list(re.finditer(r'\{([^{}]+)\}',match[2]));assert len(rows)==len(points)==203
    new=match[2];changes=[]
    for i,r in reversed(list(enumerate(rows))):
        values=[int(x) for x in r[1].split(',')];x,z=points[i]
        assert values[:2]==[(x+16384)//2,(z+16384)//2],(i,values[:2],x,z)
        chosen=(alt if layers[i] else normal).sample_world(x,z)
        assert chosen is not None
        y=max(8,min(800,int((chosen.height-minimum)/32)+12))
        if values[2]!=y:
            changes.append(dict(node=i,old=values[2],new=y,layer=layers[i]));values[2]=y
            new=new[:r.start()]+'{ '+', '.join(map(str,values))+' }'+new[r.end():]
    assert changes==[dict(node=120,old=148,new=73,layer=0)] or not changes,changes
    if changes:
        track.write_text(text[:match.start(2)]+new+text[match.end(2):]);generate(track.read_text(),(data/'vrd32x_ai_data.h').read_text(),cache)
    return changes
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--rom',type=Path,required=True);p.add_argument('--data',type=Path,required=True);a=p.parse_args();print(json.dumps(fix(a.rom.read_bytes(),a.data)))
