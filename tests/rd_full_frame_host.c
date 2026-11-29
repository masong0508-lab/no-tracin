/* Production load + physics + scene + player frame integration. Hardware DMA
 * transfers are replaced by ordinary memory operations by the test runner. */
#include <assert.h>
#include <stdio.h>
#include <sys/mman.h>
#define main game_unused_main
#include "main.c"
#undef main
void hspan(volatile u16 *p,s32 count,u32 value){assert(count>=0);while(count--)*p++=(u16)value;}
static void mapmem(unsigned long addr,size_t size){void *p=mmap((void*)addr,size,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);assert(p==(void*)addr);}
static u16 pixels[19202];
int main(void){
 mapmem(0x04000000,4096);mapmem(0x05000000,4096);mapmem(0x06000000,0x20000);mapmem(0x07000000,4096);mapmem(0x0e000000,32768);
 r_init();world_init();hud_init();sound_init();save_init();race_records_load();
 int count=0;unsigned long total=0;
 for(int slot=0;slot<3;slot++)for(int mode=0;mode<2;mode++)for(int carid=0;carid<4;carid++)for(int motion=0;motion<CAR_MOTION_COUNT;motion++){
  track_load(TRACK_RD_FIRST+slot);rd_practice=0;rd_scene_enabled=1;rd_vehicle_kind=carid;
  g_opt[OPT_PHYSICS]=CAR_PHYS_SOFT_BODY;g_opt[OPT_MOTION]=motion;g_opt[OPT_RENDER_RANGE]=0;
  options_apply();rd_render_range();game_reset();fx_reset();race_begin(TRACK_RD_FIRST+slot,mode==0?RACE_ARCADE:RACE_FREE,&g_car);edit_reset_props();
  CamState cs={0};Camera cam;Car *c=&g_car;
  for(int step=0;step<240;step++){
   car_step(c,step<180?0:KEY_A);props_step(c);fx_step(c);sound_step(c);game_step(c);race_step(c,step>=180);camera_step(&cs,c,VIEW_CHASE);
   if(step%20==0 || step==239){
    pixels[0]=0xabcd;pixels[19201]=0x4321;
    camera_frame(&cam,&cs,c,VIEW_CHASE);r_begin(pixels+1,&cam);
    car_draw(c,0);race_draw_rivals();world_draw(c->x>>8,c->z>>8);fx_draw_ground();r_flush();
    assert(pixels[0]==0xabcd && pixels[19201]==0x4321);
    assert(r_faces_free()>=0);hud_begin();race_hud(c,step);draw_hud(c,&cam,VIEW_CHASE,0,0);fx_draw_sprites();hud_end();
    total++;
   }
  }
  assert(g_race.track==TRACK_RD_FIRST+slot && g_race.total_steps==60);
  printf("PASS RD map=%d mode=%d car=%d motion=%d steps=240 frames=13\n",slot,mode,carid,motion);count++;
 }
 printf("PASS %d Race Drivin' load/drive/render combinations; %lu frame draws\n",count,total);
}
