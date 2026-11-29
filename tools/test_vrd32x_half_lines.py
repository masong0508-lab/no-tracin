#!/usr/bin/env python3
"""Identical geometry/poses: Turbo's retained rows equal Full raster rows."""
import argparse,json,tempfile,ctypes
from pathlib import Path
import numpy as np
from test_vrd32x_vehicle_render import compile_host,capture,routes
p=argparse.ArgumentParser();p.add_argument('--data',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args();report=[]
with tempfile.TemporaryDirectory() as t:
    lib=compile_host(Path('src'),a.data,Path(t)/'host',camera_guard=True,source_background=True)
    lib.r_set_half_lines.argtypes=[ctypes.c_int];lib.r_set_half_lines.restype=None
    for slot,pts in enumerate(routes(a.data)):
        bad=0;n=0
        for j,pt in enumerate(pts):
            for v in range(4):
                lib.r_set_half_lines(0);c0,full=capture(lib,slot,pt,j*7,v)
                lib.r_set_half_lines(1);c1,half=capture(lib,slot,pt,j*7,v)
                bad+=int(c0!=c1 or not np.array_equal(full[::2],half[::2]) or not np.array_equal(half[::2],half[1::2]));n+=1
        row=dict(slot=slot,views=n,failed=bad);report.append(row);print(row,flush=True)
a.out.write_text(json.dumps(report,indent=2)+'\n');assert not any(x['failed'] for x in report)
