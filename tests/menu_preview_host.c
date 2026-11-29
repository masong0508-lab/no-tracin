/* Run the production menu backdrop on host-mapped GBA framebuffer pages.
 * Hardware drawing functions are instrumented, not timing or GBA emulation. */
#include <assert.h>
#include <stdio.h>
#include <sys/mman.h>
#define main no_tracin_unused_main
#include "main.c"
#undef main
const TrackDef g_tracks[TRACK_COUNT] = {[0 ... TRACK_COUNT-1]={.lap=1000}};
const TrackDef *g_track;
s32 rd_current_slot=-1;
s32 r_half_pending;
static int world_calls, begin_calls, flush_calls, half_mode, span_calls, track_queries;
void r_set_half_lines(s32 enable){half_mode=enable;}
void r_set_far(s32 a,s32 b,s32 c,s32 d){(void)a;(void)b;(void)c;(void)d;}
void r_begin(volatile u16 *page,const Camera *cam){(void)page;(void)cam;begin_calls++;}
void r_flush(void){flush_calls++;r_half_pending=half_mode;}
void world_draw(s32 x,s32 z){(void)x;(void)z;world_calls++;}
void track_point(s32 d,s32 lat,s32*x,s32*z,s32*y,s32*h,s32*hint){(void)d;(void)lat;(void)hint;*x=*z=*y=*h=0;track_queries++;}
void rd_spawn(s32 slot,s32*x,s32*y,s32*z,s32*h){(void)slot;*x=*z=*y=*h=0;track_queries++;}
s32 vrd32x_study_slot(void){return g_track&&g_track>=g_tracks+TRACK_VRD_FIRST&&g_track<g_tracks+TRACK_RD_FIRST?(s32)(g_track-g_tracks)-TRACK_VRD_FIRST:-1;}
void vrd32x_sh2_set_tick(u32 t){(void)t;}
s32 isin(s32 x){(void)x;return 0;}
s32 icos(s32 x){(void)x;return 16384;}
s32 iatan2(s32 y,s32 x){(void)y;(void)x;return 0;}
s32 isqrt(u32 x){(void)x;return 1;}
void hspan(volatile u16 *p,s32 count,u32 value){assert(count>=0);span_calls++;while(count--)*p++=(u16)value;}
static void mapmem(unsigned long addr,size_t size){void *p=mmap((void*)addr,size,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);assert(p==(void*)addr);}
int main(void){
 mapmem(0x04000000,4096);mapmem(0x06000000,0x20000);
 for(int i=TRACKS_PER_SET;i<TRACK_COUNT;i++){
  g_track=&g_tracks[i];rd_current_slot=i>=TRACK_RD_FIRST?i-TRACK_RD_FIRST:-1;
  for(int p=0;p<2;p++){
   REG_DISPCNT=p?PAGE_BIT:0;r_half_pending=1;half_mode=1;
   volatile u16 *front=p?VRAM_PAGE1:VRAM_PAGE0,*back=back_page();
   front[0]=0x1357;front[19199]=0x1357;back[19200]=0x2468;
   // A full clear is confined to exactly the back page; previous frame
   // stays visible while the menu is built. Test both flip directions.
   scene_frame(123);
   assert(half_mode==0 && r_half_pending==0);
   assert(world_calls==0 && begin_calls==0 && flush_calls==0 && track_queries==0);
   assert(back[0]==(C_INK*0x0101) && back[19199]==(C_PANEL*0x0101));
   assert(back[19200]==0x2468 && front[0]==0x1357 && front[19199]==0x1357);
  }
 }
 assert(span_calls==2*(TRACK_COUNT-TRACKS_PER_SET));
 g_track=&g_tracks[0];rd_current_slot=-1;scene_frame(5);
 assert(world_calls==1 && begin_calls==1 && flush_calls==1 && track_queries==2);
 printf("PASS %d imported-course back-page draws, zero 3D calls; custom flyover preserved\n",span_calls);
 return 0;
}
