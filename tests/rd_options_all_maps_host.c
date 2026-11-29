/* Exercise the actual map loader, option application, save/load and car_step.
 * Linux fixture maps the GBA palette/SRAM ranges and replaces audio only. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "menu.h"
#include "softbody.h"
#include "track.h"
#include "rd_surface.h"
#include "world.h"
#include "game.h"
#include "tune.h"
#include "vrd32x_study.h"
#include "vrd32x_vehicle.h"
// Inspect the actual solver rest geometry rather than only option bytes.
#include "softbody.c"
const Loop the_loop={0};
Records g_rec;
s32 g_units_kmh;
static s32 ghost_count;
static u8 ghost[12];
void *game_ghost_data(s32 **count,s32 *max_bytes){*count=&ghost_count;*max_bytes=sizeof(ghost);return ghost;}
void sound_mode(s32 x){(void)x;}
void sound_play(s32 x){(void)x;}
void game_message(const char *a,const char *b,s32 p,s32 t){(void)a;(void)b;(void)p;(void)t;}
void race_on_respawn(Car *c){(void)c;}
s32 world_height(s32 x,s32 z){return g_track?track_height(x,z):0;}
s32 world_surface(s32 x,s32 z){return g_track?track_surface(x,z):SURF_ROAD;}
s32 world_in_water(s32 x,s32 z){(void)x;(void)z;return 0;}
s32 world_collide(s32 x,s32 z,s32 r,s32 *nx,s32 *nz){if(g_track)return track_collide(x,z,r,nx,nz);*nx=*nz=0;return 0;}
s32 world_ground_plane(s32 x,s32 z,s32 r,s32 *h,s32 *gx,s32 *gz){if(g_track)return track_ground_plane(x,z,r,h,gx,gz);*h=*gx=*gz=0;return 1;}
void loop_point(s32 t,s32 *x,s32 *y,s32 *z){(void)t;*x=*y=*z=0;}
static void mapmem(unsigned long addr,size_t size){void *p=mmap((void*)addr,size,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);assert(p==(void*)addr);}
/* The explicit loop option must not change regular driving far from a
 * loop: the official grids are outside the source loop approach zones. */
static Car drive_grid(int slot,int aid){
 track_load(TRACK_RD_FIRST+slot);rd_practice=0;rd_vehicle_kind=0;
 g_opt[OPT_PHYSICS]=CAR_PHYS_SOFT_BODY;g_opt[OPT_MOTION]=CAR_MOTION_ORIGINAL;
 g_opt[OPT_LOOP_AID]=aid?0:1;options_apply();
 s32 x,y,z,h;rd_spawn(slot,&x,&y,&z,&h);Car c;car_reset(&c,x,z,h);c.y=c.safe_y=y;
 for(int i=0;i<60;i++)car_step(&c,0);
 for(int i=0;i<40;i++)car_step(&c,KEY_A);
 return c;
}
static void check_aid_outside_loop(void){
 for(int slot=0;slot<3;slot++){
  Car off=drive_grid(slot,0),on=drive_grid(slot,1);
  assert(memcmp(&off,&on,sizeof(Car))==0 && "loop option must not modify ordinary start-grid driving");
 }
 puts("PASS no loop thrust on all three official start grids");
}
static void check_native_rig_scale(void){
 for(int slot=0;slot<5;slot++)for(int kind=0;kind<3;kind++){
  track_load(TRACK_VRD_FIRST+slot);g_vrd_race_vehicle=kind;
  s32 x,z,y,h,hint=0,bounds[2][3],hubs[4][4];
  track_point(0,0,&x,&z,&y,&h,&hint);Car c;car_reset(&c,x,z,h);c.y=c.safe_y=y;
  g_opt[OPT_PHYSICS]=CAR_PHYS_SOFT_BODY;g_opt[OPT_MOTION]=CAR_MOTION_ORIGINAL;options_apply();
  sb_reset(&c);assert(sb_valid(&c) && vrd_rig_kind==kind);
  vrd32x_native_rig(kind,bounds,hubs);
  for(int w=0;w<4;w++){
   for(int a=0;a<3;a++)assert(rest_q8(HUB0+w,a)==hubs[w][a]);
   assert(wheel_radius_q8(w)==hubs[w][3]);
  }
  for(int i=0;i<NB;i++)for(int a=0;a<3;a++)assert(rest_q8(i,a)>=bounds[0][a] && rest_q8(i,a)<=bounds[1][a]);
  for(int i=0;i<nbeams;i++){
   Beam *b=bm+i;s32 d[3];for(int a=0;a<3;a++)d[a]=(rest_q8(b->a,a)-rest_q8(b->b,a))/4;
   assert(b->r0==isqrt((u32)(d[0]*d[0]+d[1]*d[1]+d[2]*d[2])));
  }
  for(int m=0;m<CAR_MOTION_COUNT;m++)for(int p=0;p<CAR_PHYS_COUNT;p++){
   g_opt[OPT_PHYSICS]=p;g_opt[OPT_MOTION]=m;options_apply();assert(vrd32x_native_scale());
   car_step(&c,0);assert(c.mode==CAR_GROUND || c.mode==CAR_AIR);
   if(car_softbody){assert(sb_valid(&c) && vrd_rig_kind==kind);for(int w=0;w<4;w++)assert(wheel_radius_q8(w)==hubs[w][3]);}
  }
  printf("PASS native rig map %d class %d: physical wheel centres/radii, body bounds, beam lengths and 12 live options\n",slot,kind);
 }
}
int main(void){
 mapmem(0x04000000,4096);mapmem(0x05000000,4096);mapmem(0x0e000000,32768);r_init();memset(g_tune,10,sizeof(g_tune));
 check_aid_outside_loop();
 check_native_rig_scale();
 int total=0;for(int i=-1;i<TRACK_COUNT;i++){
  track_load(i);Car c={0};s32 x=4000,z=4000,y=0,h=0,hint=-1;
  if(rd_slot()>=0){rd_practice=1;rd_vehicle_kind=0;rd_spawn(rd_slot(),&x,&y,&z,&h);}else if(g_track)track_point(0,0,&x,&z,&y,&h,&hint);
  car_reset(&c,x,z,h);c.y=c.safe_y=y;
  for(int p=0;p<CAR_PHYS_COUNT;p++)for(int m=0;m<CAR_MOTION_COUNT;m++){
   Car before=c;g_opt[OPT_PHYSICS]=p;g_opt[OPT_MOTION]=m;g_opt[OPT_LOOP_AID]=1;options_apply();
   assert(memcmp(&c,&before,sizeof(c))==0);assert(car_physics_profile==p && car_motion_profile==m);
   assert(car_softbody==(p==CAR_PHYS_SOFT_BODY || rd_slot()>=0 || m==CAR_MOTION_RD_CLASSIC));assert(!rd_loop_aid);
   if(vrd32x_study_slot()>=0)assert(vrd32x_native_scale() && "physics selection must never resize native 32X models");
   // Keep driving the same car after each menu switch (no reset or re-spawn).
   car_step(&c,KEY_A);assert(c.mode==CAR_GROUND || c.mode==CAR_AIR);total++;
  }
  printf("PASS map %d: 12 live option combinations\n",i);
 }
 g_opt[OPT_MOTION]=CAR_MOTION_NEWTON;g_opt[OPT_PHYSICS]=CAR_PHYS_RACE_STYLE;g_opt[OPT_LOOP_AID]=1;save_system();memset(g_opt,0,sizeof(g_opt));save_init();options_apply();assert(car_motion_profile==CAR_MOTION_NEWTON && car_physics_profile==CAR_PHYS_RACE_STYLE&&!rd_loop_aid);
 g_opt[OPT_LOOP_AID]=0;options_apply();assert(rd_loop_aid);save_system();memset(g_opt,255,sizeof(g_opt));save_init();options_apply();assert(rd_loop_aid);
 printf("PASS %d live options combinations; checksummed SRAM round-trip\n",total);return 0;
}
