from pathlib import Path
import sys,re,numpy as np
from PIL import Image,ImageDraw
sys.path.insert(0,str(Path(__file__).parent))
from decode_vrd_32x_surface import RoadSurface
from export_vrd_32x_surface_mesh import grid_samples
from import_vrd_32x_explorer import skeleton_route
rom=Path('/mnt/data/Virtua Racing Deluxe (USA).32x').read_bytes();alt=RoadSurface(rom,3,True,verify_identity=False)
_,a=grid_samples(alt,16);am=np.array([h is not None for h in a]).reshape(1024,1024)
s=Path('/mnt/data/no-tracin-work/build/vr-deluxe-hifi/vrd32x_study_data.h').read_text()
def arr(name):
 m=re.search(r'static const u16 '+name+r'\[\d+\] = \{(.*?)\};',s,re.S)
 return np.fromstring(m.group(1).strip().rstrip(','),sep=',',dtype=np.uint16)
look=arr('vrd_study_tile_3');data=arr('vrd_study_height_3').reshape(-1,16,16)
mask=np.zeros((1024,1024),bool)
for i,k in enumerate(look):
 if k:y,x=divmod(i,64);mask[y*16:y*16+16,x*16:x*16+16]=data[k-1]!=65535
for label,m in [('native',mask),('with-bridge',mask|am)]:
 route=skeleton_route(m);print(label,'len',len(route),'start',route[0],'minmax',(min(x for y,x in route),max(x for y,x in route),min(y for y,x in route),max(y for y,x in route)))
 img=Image.new('RGB',(1024,1024),(18,21,37));p=img.load()
 for y in range(1024):
  for x in range(1024):
   if mask[y,x]:p[x,1023-y]=(92,102,118)
   if am[y,x]:p[x,1023-y]=(255,89,79)
 draw=ImageDraw.Draw(img)
 pts=[(x,1023-y) for y,x in route]
 draw.line(pts+[pts[0]],width=2,fill=(80,255,180))
 draw.ellipse([pts[0][0]-6,pts[0][1]-6,pts[0][0]+6,pts[0][1]+6],fill=(255,240,10))
 output=Path(f'/mnt/data/no-tracin-work/build/mode3-route-{label}.png');img.save(output);print(output)
