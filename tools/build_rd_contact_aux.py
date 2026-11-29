#!/usr/bin/env python3
"""Precompute integer collision half-spaces and AABBs without changing roads.

Every term is algebraically equivalent to the existing Q4 inside() test;
keep the same shared-edge tolerance. Bounded arithmetic is checked at import.
"""
import argparse,json
from pathlib import Path

def aux(t):
    p=t['p'];n=t['n'];k=max(range(3),key=lambda k:abs(n[k]));a,b=(k+1)%3,(k+2)%3;sign=1 if n[k]>=0 else -1
    co=[];cs=[]
    for j in range(3):
        u=p[(j+1)%3][a]-p[j][a];v=p[(j+1)%3][b]-p[j][b]
        A=-sign*v;B=sign*u;C=sign*16*(v*(p[j][a]-p[0][a])-u*(p[j][b]-p[0][b]))+2*(abs(u)+abs(v))
        assert -32768<=A<=32767 and -32768<=B<=32767
        # Exact bound for all current contact and spawn query coordinates.
        assert (abs(A)+abs(B))*262144+abs(C)<2**31
        co.extend([A,B]);cs.append(C)
    return [min(v[0] for v in p),max(v[0] for v in p),min(v[2] for v in p),max(v[2] for v in p)],co,cs,a,b

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('data',type=Path);a=p.parse_args();maps=json.loads((a.data/'racedrivin_manifest.json').read_text())['maps']
    with (a.data/'racedrivin_contact_aux.h').open('w') as f:
        f.write('/* Integer half-spaces and bounds derived from protected road triangles. */\n')
        for slot,m in enumerate(maps):
            f.write(f'static const RdContactAux rd_aux_{slot}[]={{\n')
            for t in m['triangles']:
                bounds,co,cs,x,y=aux(t);f.write('{{'+','.join(map(str,bounds))+'},{'+','.join(map(str,co))+'},{'+','.join(map(str,cs))+'},'+f'{x},{y}'+'},\n')
            f.write('};\n')
        f.write('static const RdContactAux *const rd_contact_aux[]={rd_aux_0,rd_aux_1,rd_aux_2};\n')
    print('Prepared',sum(len(m['triangles']) for m in maps),'unchanged source collision triangles')
