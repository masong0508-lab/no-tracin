#!/usr/bin/env python3
"""Derive vertical group bounds from the already-verified private SH2 mesh.
No donor geometry or palette is changed. Animation unions cover every pose;
moving props use the existing rotation sphere around the source pivot.
"""
import argparse, ast, pathlib, re

def array(text,name):
    m=re.search(r'\b'+re.escape(name)+r'(?:\[\d*\])+\s*=\s*(\{[^;]+\});',text)
    if not m: raise ValueError(f'missing source table {name}')
    return ast.literal_eval(m[1].replace('{','[').replace('}',']'))

def generate(mesh,out):
    text=pathlib.Path(mesh).read_text(); lines=['/* Derived private vertical bounds, not original donor bytes. */']
    for slot in range(5):
        vertices=array(text,f'sh2_vertices_{slot}'); groups=array(text,f'sh2_groups_{slot}'); animations=array(text,f'sh2_anim_{slot}'); motions=array(text,f'sh2_motion_{slot}')
        values=[]
        for g in groups:
            _,_,start,count,_,_,radius,anim,motion=g
            if motion:
                pivot=motions[motion-1][1];center=(pivot+64)//128;half=radius+1
            else:
                indices=animations[anim-1] if 0<anim<255 else [None]
                ys=[]
                for idx in indices:
                    a,b=(start,count) if idx is None else groups[idx][2:4]
                    ys.extend(p[1] for p in vertices[a:a+b])
                if not ys:raise ValueError('empty group')
                lo,hi=min(ys),max(ys);center=(lo+hi)//2;half=max(center-lo,hi-center)+1
            if not -32768<=center<=32767 or not 0<=half<=65535:raise ValueError('vertical bound overflow')
            values.append((center,half))
        lines.append(f'static const Sh2Vertical sh2_vertical_{slot}[] = {{'+','.join(f'{{{y},{h}}}' for y,h in values)+'};')
    lines.append('static const Sh2Vertical *const sh2_vertical[5] = {'+','.join(f'sh2_vertical_{i}' for i in range(5))+'};')
    pathlib.Path(out).write_text('\n'.join(lines)+'\n')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('mesh');p.add_argument('out');a=p.parse_args();generate(a.mesh,a.out)
