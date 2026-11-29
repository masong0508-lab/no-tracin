#include <stdio.h>
#include <math.h>
#include <assert.h>
#include "render_host.c"
void hspan(volatile u16*p,s32 n,u32 pair){while(n-->0)*p++=(u16)pair;}
#include "rd_surface.c"
static u16 pixels[19200];
static int at(int x,int y){return (pixels[y*120+x/2]>>((x&1)*8))&255;}
static int road(int c){return c==114||c==115||c==124;}
static int green(int c){if(c>=104&&c<176){u16 v=rd_material_blend[c-104];return ((v>>5)&31)>(v&31)+3&&((v>>5)&31)>((v>>10)&31)+3;}return c==105;}
int main(void){r_init();rd_palette_active=1;r_graphics_style=3;r_dither_mode=1;
 for(int slot=0;slot<3;slot++){rd_current_slot=slot;rd_practice=0;rd_scene_enabled=1;rd_traffic_begin(slot,1);const RdMap*m=rd_maps+slot;int total=0,holes=0,covered=0;int bad[256]={0};
 for(int i=0;i<m->count;i++){const RdTri*t=m->t+i;if(t->n[1]<10000)continue;
  double x=0,y=0,z=0;for(int k=0;k<3;k++){x+=t->p[3*k]/3.;y+=t->p[3*k+1]/3.;z+=t->p[3*k+2]/3.;}
  double dx=t->p[3]-t->p[0],dz=t->p[5]-t->p[2];if(i&1){dx=t->p[3]-t->p[6];dz=t->p[5]-t->p[8];}double d=hypot(dx,dz);if(d<1)continue;
  for(int dir=-1;dir<=1;dir+=2){double h=atan2(dx*dir,dz*dir);Camera cam={(s32)round(x-sin(h)*126),(s32)round(y+56),(s32)round(z-cos(h)*126),(s32)round(h*1024/(2*M_PI)),(s32)round(atan2(49,126)*1024/(2*M_PI)),0};
  for(int mode=0;mode<2;mode++){r_far=mode?400:1500;rd_scene_enabled=0;r_begin(pixels,&cam);rd_draw(slot,(s32)x,(s32)z);r_flush();if(!road(at(120,86)))continue;
  rd_scene_enabled=1;r_begin(pixels,&cam);rd_draw(slot,(s32)x,(s32)z);rd_traffic_draw_after_world(slot);r_flush();int c=at(120,86);total++;if(rd_cover_drawn[i])covered++;if(green(c)){holes++;bad[c]++;if(holes<=8)printf("green at slot %d tri %d dir %d range %d color %d cover %d\n",slot,i,dir,r_far,c,rd_cover_drawn[i]);}
  }}
 }printf("slot %d: %d green over road out of %d samples (covers %d) colors:",slot,holes,total,covered);for(int i=0;i<256;i++)if(bad[i])printf(" %d:%d",i,bad[i]);puts("");assert(total==(slot==0?2116:slot==1?2196:416));assert(holes<= (slot==1?2:0));}
 return 0;}
