#!/usr/bin/env python3
"""Full race garage source banks; animated player and rival rendering on host.
Not an emulator or actual GBA performance measurement."""
import argparse,json,tempfile
from pathlib import Path
import numpy as np
from test_sh2_host_compare import routes
from test_vrd32x_vehicle_render import compile_host,capture

def main():
    p=argparse.ArgumentParser();p.add_argument('--data',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--native-scale',action='store_true');p.add_argument('--fractional-poses',action='store_true');a=p.parse_args()
    rows=[]
    with tempfile.TemporaryDirectory() as td:
        lib=compile_host(Path('src'),a.data,Path(td)/'host',camera_guard=True,source_background=True,race_garage=True,native_scale=a.native_scale,fractional_poses=a.fractional_poses)
        for kind in range(3):
            lib.select_class(kind)
            for slot,pts in enumerate(routes(a.data)):
                views=overflows=low=max_faces=0
                for j in range(0,len(pts),8):
                    for view in range(4):
                        n,im=capture(lib,slot,pts[j],j*7+3,view)
                        views+=1;overflows+=n>=640;max_faces=max(max_faces,n)
                        low+=len(np.unique(im[:,:,0].astype(np.uint32)*65536+im[:,:,1].astype(np.uint32)*256+im[:,:,2]))<4
                row=dict(kind=kind,slot=slot,views=views,overflow=overflows,low_color=low,max_faces=max_faces)
                rows.append(row);print(row,flush=True)
        assert all(not r['overflow'] and not r['low_color'] for r in rows),rows
    a.out.write_text(json.dumps(rows,indent=2)+'\n')
if __name__=='__main__':main()
