#!/usr/bin/env python3
"""Matched original-model, backdrop and camera rendering on identical poses."""
import argparse,json,tempfile
from pathlib import Path
import numpy as np
from test_vrd32x_vehicle_render import compile_host,capture,routes
p=argparse.ArgumentParser();p.add_argument('--old',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();out=[]
with tempfile.TemporaryDirectory() as td:
 d=Path(td);old=compile_host(Path('src'),a.data,d/'old',a.old,camera_guard=True,source_background=True);new=compile_host(Path('src'),a.data,d/'new',camera_guard=True,source_background=True)
 for slot,pts in enumerate(routes(a.data)):
  n=diff=over=0;maxfaces=0
  for j,pt in enumerate(pts):
   for view in range(4):
    c0,im0=capture(old,slot,pt,j*7,view);c1,im1=capture(new,slot,pt,j*7,view)
    n+=1;diff+=int(c0!=c1 or not np.array_equal(im0,im1));over+=c1>=640;maxfaces=max(maxfaces,c1)
  row=dict(slot=slot,views=n,different=diff,overflows=over,max_faces=maxfaces);out.append(row);print(row,flush=True)
a.out.write_text(json.dumps(out,indent=2)+'\n');assert not any(r['different'] or r['overflows'] for r in out)
