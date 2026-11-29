#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "map_preview.h"
/* Independent reference uses the old per-pixel Mode 4 writes. Compare the
 * whole frame incl. pixels outside the map and buffer guards. */
static u16 actual[19202], expected[19202];
static void reference(volatile u16 *page,const u8 *bits,s32 x0,s32 y0,u8 color){
 for(s32 y=0;y<68;y++)for(s32 x=0;x<102;x++){
  s32 i=y*102+x,px=x+x0,py=y+y0;
  if(!(bits[i>>3]&(1u<<(i&7)))||(u32)px>=240||(u32)py>=160)continue;
  volatile u16 *p=page+py*120+px/2;
  *p=px&1?(*p&255)|((u16)color<<8):(*p&0xff00)|color;
 }
}
static unsigned checks;static u32 rnd=0x8e293812;
static u32 random32(void){rnd^=rnd<<13;rnd^=rnd>>17;rnd^=rnd<<5;return rnd;}
static void exercise(const u8 *bits,int x,int y,int color){
 for(int i=0;i<19202;i++)expected[i]=actual[i]=(u16)random32();
 reference(expected+1,bits,x,y,color);
 map_preview_102x68(actual+1,bits,x,y,(u8)color);
 assert(!memcmp(actual,expected,sizeof actual));checks++;
}
int main(void){
 u8 bits[867];
 static const int xy[][2]={{10,64},{10,70},{0,0},{138,92},{9,64},{-5,2},{-102,0},{200,80},{-1,-1},{0,150},{240,0},{0,160}};
 for(int pat=0;pat<48;pat++){
  for(unsigned i=0;i<sizeof bits;i++)bits[i]=pat==0?0:pat==1?255:pat==2?0x55:pat==3?0xaa:pat==4?0x33:pat==5?0xcc:(u8)random32();
  for(unsigned j=0;j<sizeof xy/sizeof xy[0];j++)exercise(bits,xy[j][0],xy[j][1],(int)(random32()&255));
 }
 printf("PASS %u packed thumbnail pixel/guard comparisons\n",checks);
 return 0;
}
