from PIL import Image, ImageDraw
import sys, numpy as np
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from decode_vrd_32x_surface import RoadSurface
from collections import Counter
rom=Path('/mnt/data/Virtua Racing Deluxe (USA).32x').read_bytes()
canvas=Image.new('RGB',(512*3,512*2),(30,30,40))
colors={0:(130,130,130),1:(50,95,200),2:(245,175,80),3:(40,160,75),4:(225,80,60),8:(50,210,210),13:(160,95,200)}
for slot in range(5):
 s=RoadSurface(rom,slot,verify_identity=False)
 side=512
 a=np.full((side,side),255,dtype='uint8'); attrCnt=Counter()
 for tile,ref in enumerate(s.grid):
  if ref==s.background:continue
  row,col=divmod(tile,64)
  for dz in range(8):
   for dx in range(8):
    h=s.sample_local(row,col,dx*64+32,dz*64+32)
    if h:
     typ=h.attrib&15
     a[row*8+dz,col*8+dx]=typ
     attrCnt[typ]+=1
 img=Image.new('RGB',(512,512),(15,20,36))
 px=img.load()
 for y in range(512):
  for x in range(512):
   if a[y,x]!=255:px[x,511-y]=colors.get(int(a[y,x]),(220,200,140))
 cx=(slot%3)*512;cy=(slot//3)*512
 canvas.paste(img,(cx,cy))
 print(slot,attrCnt.most_common())
out=Path('/mnt/data/no-tracin-work/build/native-material-review.png'); canvas.save(out);print(out)
