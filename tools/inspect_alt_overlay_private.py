from pathlib import Path
from PIL import Image,ImageDraw
import re, numpy as np, networkx as nx, math, sys, collections
from skimage.morphology import skeletonize
sys.path.insert(0,str(Path(__file__).parent))
from decode_vrd_32x_surface import RoadSurface
from export_vrd_32x_surface_mesh import grid_samples
rom=Path('/mnt/data/Virtua Racing Deluxe (USA).32x').read_bytes()
normal=RoadSurface(rom,3,verify_identity=False)
alt=RoadSurface(rom,3,True,verify_identity=False)
side,ah=grid_samples(alt,16)
a=np.array([h is not None for h in ah]).reshape(side,side)
# copy header 16 native mask
s=Path('/mnt/data/no-tracin-work/build/vr-deluxe-hifi/vrd32x_study_data.h').read_text()
def arr(name):
 m=re.search(r'static const u16 '+name+r'\[\d+\] = \{(.*?)\};',s,re.S)
 return np.fromstring(m.group(1).strip().rstrip(','),sep=',',dtype=np.uint16)
look=arr('vrd_study_tile_3');data=arr('vrd_study_height_3').reshape(-1,16,16)
b=np.zeros((side,side),bool)
for i,k in enumerate(look):
 if k:y,x=divmod(i,64);b[y*16:y*16+16,x*16:x*16+16]=data[k-1]!=65535
print('normal pixels',b.sum(),'alt pixels',a.sum(),'overlap',int((a&b).sum()),'union',int((a|b).sum()))
for label,mask in [('normal',b),('union',b|a)]:
 sk=skeletonize(mask);nodes=set(map(tuple,np.argwhere(sk)));g=nx.Graph();g.add_nodes_from(nodes)
 for y,x in nodes:
  for dy,dx in ((1,0),(0,1),(1,1),(1,-1)):
   if (y+dy,x+dx) in nodes:g.add_edge((y,x),(y+dy,x+dx),weight=math.hypot(dy,dx))
 cycles=nx.cycle_basis(g)
 sizes=sorted((sum(math.hypot(p[i][0]-p[i-1][0],p[i][1]-p[i-1][1]) for i in range(len(p))) for p in cycles),reverse=True)
 degs=collections.Counter(d for n,d in g.degree());print(label,'nodes',len(nodes),'components',nx.number_connected_components(g),'endpoints',degs[1],'cycles',len(cycles),'cycle lengths',sizes[:12])
img=Image.new('RGB',(1024,1024),(18,22,36));pixels=img.load()
for y in range(1024):
 for x in range(1024):
  if b[y,x]:pixels[x,1023-y]=(115,125,130)
  if a[y,x]:pixels[x,1023-y]=(255,65,55) if not b[y,x] else (240,180,70)
p=Path('/mnt/data/no-tracin-work/build/native-alternate-overlay.png');img.save(p);print(p)
