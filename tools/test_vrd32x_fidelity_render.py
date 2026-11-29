#!/usr/bin/env python3
"""Private all-route visual stress with real source backgrounds and lighting."""
import argparse,json,tempfile
from pathlib import Path
import numpy as np
from test_sh2_host_compare import routes
from test_vrd32x_vehicle_render import compile_host,capture

def main():
 p=argparse.ArgumentParser();p.add_argument('--data',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();result=[]
 with tempfile.TemporaryDirectory() as td:
  lib=compile_host(Path('src'),a.data,Path(td)/'host',camera_guard=True,source_background=True)
  for slot,pts in enumerate(routes(a.data)):
   views=overflow=low=0;maxfaces=0
   for j,pt in enumerate(pts):
    for view in range(4):
     n,im=capture(lib,slot,pt,j*7,view)
     views+=1;overflow+=n>=640;maxfaces=max(maxfaces,n)
     colors=len(np.unique(im[:,:,0].astype(np.uint32)*65536+im[:,:,1].astype(np.uint32)*256+im[:,:,2]));low+=colors<4
   result.append(dict(slot=slot,views=views,overflow=overflow,low_color_views=low,max_faces=maxfaces));print(result[-1],flush=True)
 a.out.write_text(json.dumps(result,indent=2)+'\n');assert not any(r['overflow'] for r in result)
if __name__=='__main__':main()
