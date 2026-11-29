#!/usr/bin/env python3
"""Rasterizer comparison before/after source-camera protection, same input pose."""
import argparse,json,tempfile
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
from test_sh2_host_compare import routes
from test_vrd32x_vehicle_render import compile_host,capture

def colors(im):return len(np.unique(im[:,:,0].astype(np.uint32)*65536+im[:,:,1].astype(np.uint32)*256+im[:,:,2]))
def main():
    p=argparse.ArgumentParser();p.add_argument('--data',type=Path,required=True);p.add_argument('--src',type=Path,default=Path('src'));p.add_argument('--out',type=Path,required=True);a=p.parse_args();a.out.mkdir(exist_ok=True,parents=True)
    report=[];examples=[]
    with tempfile.TemporaryDirectory() as td:
        d=Path(td);old=compile_host(a.src,a.data,d/'before');new=compile_host(a.src,a.data,d/'after',camera_guard=True)
        for slot,pts in enumerate(routes(a.data)):
            row=dict(slot=slot,views=0,changed=0,low_before=0,low_after=0,overflow=0);best=None;low=[]
            for j,pt in enumerate(pts):
                for view in range(4):
                    n0,im0=capture(old,slot,pt,j*7,view);n1,im1=capture(new,slot,pt,j*7,view);c0,c1=colors(im0),colors(im1)
                    row['views']+=1;row['low_before']+=c0<4;row['low_after']+=c1<4;row['overflow']+=n1>=640
                    if c1<4:low.append([j,view,c0,c1])
                    if not np.array_equal(im0,im1):
                        row['changed']+=1;score=(c0<4,c1-c0)
                        if best is None or score>best[0]:best=(score,j,view,im0,im1)
                    if slot==1 and j==43 and view==3:row['previous_bay_case']={'before':c0,'after':c1}
            row['low_color_cases']=low;report.append(row);print(row,flush=True)
            if best:examples.append((slot,*best[1:]))
    (a.out/'camera-render-comparison.json').write_text(json.dumps(report,indent=2)+'\n')
    if examples:
        im=Image.new('RGB',(960,len(examples)*350),'#171a20');draw=ImageDraw.Draw(im)
        names=['Big Forest','Bay Bridge','Acropolis','Highland','Sand Park']
        for i,(slot,node,view,old,new) in enumerate(examples):
            off=i*350;draw.text((8,off+5),f'{names[slot]} / route node {node} — before / geometry-guarded view',fill='white');im.paste(Image.fromarray(old).resize((480,320),Image.Resampling.NEAREST),(0,off+25));im.paste(Image.fromarray(new).resize((480,320),Image.Resampling.NEAREST),(480,off+25))
        im.save(a.out/'Original_Camera_Comparison.png')
    assert not any(r['overflow'] for r in report),report
if __name__=='__main__':main()
