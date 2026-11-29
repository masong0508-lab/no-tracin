/* Exercise actual guided-vs-raw boundary behavior on the recovered maps. */
#include <assert.h>
#include <stdio.h>
#include "airborne_play.c"
u8 g_opt[OPT_COUNT];
int main(void){
 r_init();unsigned stopped=0;
 for(int bank=0;bank<6;bank++){
  g_opt[OPT_AIR_ASSIST]=0;air_preview_reset(bank);AirDrive before={0};
  for(unsigned i=0;i<2200;i++){
   before=g_air_preview;air_preview_step(KEY_A,0);
   assert(g_air_preview.ground && !g_air_preview.launches && !g_air_preview.recoveries);
   if(air_edge_warning){assert(g_air_preview.ground && g_air_preview.speed<=before.speed/2+11);stopped++;break;}
  }
  assert(air_edge_warning);
  AirDrive edge=g_air_preview;
  // The guided car may retain a fraction of forward motion; brake to zero
  // before checking stationary assisted steering and reverse escape.
  for(int i=0;i<40 && g_air_preview.speed>0;i++)air_preview_step(KEY_B,0);
  assert(g_air_preview.ground && !g_air_preview.recoveries);
  AirDrive stopped_pose=g_air_preview;
  assert(!stopped_pose.speed);air_preview_step(KEY_RIGHT,0);
  assert(g_air_preview.heading==((stopped_pose.heading+4)&1023));
  assert(g_air_preview.x==stopped_pose.x && g_air_preview.z==stopped_pose.z);
  g_air_preview=stopped_pose;g_opt[OPT_AIR_ASSIST]=1;air_preview_step(KEY_RIGHT,0);assert(g_air_preview.heading==stopped_pose.heading);
  g_air_preview=stopped_pose;g_opt[OPT_AIR_ASSIST]=0;
  for(int i=0;i<12;i++)air_preview_step(KEY_B,0);
  assert(g_air_preview.ground && !g_air_preview.recoveries && (g_air_preview.x!=edge.x || g_air_preview.z!=edge.z));
  // Exactly the same unsupported forward step in RAW must still launch.
  g_air_preview=before;g_opt[OPT_AIR_ASSIST]=1;air_preview_step(KEY_A,0);assert(g_air_preview.launches>before.launches);
 }
 printf("PASS %u native-bank guided edge stops, reverse escape and same-step RAW launch behavior\n",stopped);return 0;
}
