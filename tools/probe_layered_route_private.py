from pathlib import Path
from PIL import Image, ImageDraw
import numpy as np,networkx as nx, math, sys,re
from skimage.morphology import skeletonize
sys.path.insert(0,str(Path(__file__).parent))
from decode_vrd_32x_surface import RoadSurface
from export_vrd_32x_surface_mesh import grid_samples
rom=Path('/mnt/data/Virtua Racing Deluxe (USA).32x').read_bytes();road=RoadSurface(rom,3,verify_identity=False);alt=RoadSurface(rom,3,True,verify_identity=False)
_,samples=grid_samples(alt,16);alt_mask=np.array([h is not None for h in samples]).reshape(1024,1024)
s=Path('/mnt/data/no-tracin-work/build/vr-deluxe-hifi/vrd32x_study_data.h').read_text()
def arr(name):
 m=re.search(r'static const u16 '+name+r'\[\d+\] = \{(.*?)\};',s,re.S)
 return np.fromstring(m.group(1).strip().rstrip(','),sep=',',dtype=np.uint16)
lookup=arr('vrd_study_tile_3');d=arr('vrd_study_height_3').reshape(-1,16,16)
base=np.zeros((1024,1024),bool)
for i,k in enumerate(lookup):
 if k:y,x=divmod(i,64);base[y*16:y*16+16,x*16:x*16+16]=d[k-1]!=65535
G=nx.Graph()
for layer,mask in ((0,base),(1,alt_mask)):
 sk=skeletonize(mask);nodes=set(map(tuple,np.argwhere(sk)));G.add_nodes_from((layer,y,x) for y,x in nodes)
 for y,x in nodes:
  for dy,dx in ((1,0),(0,1),(1,1),(1,-1)):
   if (y+dy,x+dx) in nodes:G.add_edge((layer,y,x),(layer,y+dy,x+dx),weight=math.hypot(dy,dx))
 print('layer',layer,'ends',[node for node in G if node[0]==layer and G.degree(node)==1])
# nearest links at high-road end groups, matching original height near both
alts=[(406,388),(427,532)]
normalEnds=[n for n in G if n[0]==0 and G.degree(n)==1]
for y,x in alts:
 altNode=(1,y,x)
 near=sorted((math.hypot(y-v[1],x-v[2]),v) for v in normalEnds)
 print('connecting',altNode,near[:3])
 n=near[0][1];G.add_edge(altNode,n,weight=near[0][0]);normalEnds.remove(n)
cycles=nx.cycle_basis(G);lengths=sorted([(sum(math.dist(p[i][-2:],p[i-1][-2:]) for i in range(len(p))),p) for p in cycles],key=lambda x:x[0],reverse=True)
print('layered graph cycles',len(cycles),'top',[(int(L),len(p),set(v[0] for v in p)) for L,p in lengths[:6]])
img=Image.new('RGB',(1024,1024),(16,21,31));px=img.load()
for y in range(1024):
 for x in range(1024):
  if base[y,x]:px[x,1023-y]=(75,80,90)
  if alt_mask[y,x]:px[x,1023-y]=(175,80,50)
D=ImageDraw.Draw(img)
for i,(length,p) in enumerate(lengths[:1]):
 pts=[(x,1023-y) for layer,y,x in p]
 D.line(pts+[pts[0]],fill=(40,240,200),width=2)
 d0=p[0];D.ellipse((d0[2]-7,1023-d0[1]-7,d0[2]+7,1023-d0[1]+7),fill=(240,215,15))
out=Path('/mnt/data/no-tracin-work/build/layered-highland-main-cycle.png');img.save(out);print(out)
