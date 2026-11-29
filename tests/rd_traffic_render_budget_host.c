/* Exercise the real source traffic renderer with a deliberately tight face
 * budget and a vertical camera. Hardware drawing is replaced with a queue
 * that charges one entry for every submitted polygon or line. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "rd_surface.c"
s32 cam_x,cam_y,cam_z,cy_cos=16384,cy_sin,cp_cos=16384,cp_sin,r_far=1500,r_camera_roll;
u8 r_graphics_style=3,r_dither_mode;
Vec3 r_source_cache[R_SOURCE_MAX_VERTICES];
SourceProjected r_source_projected[R_SOURCE_MAX_VERTICES];
static int remaining,models,draw_z[12],draw_calls[12],draw_lines[12];
s32 isin(s32 a){return (s32)round(sin((a&1023)*6.283185307179586/1024)*16384);}
s32 icos(s32 a){return isin(a+256);}
s32 r_faces_free(void){return remaining;}
s32 r_depth(s32 x,s32 z,s32 *side){*side=x-cam_x;return z-cam_z;}
static void xf(s32 x,s32 y,s32 z,Vec3 *o){
  x-=cam_x;y-=cam_y;z-=cam_z;o->x=x;o->y=(y*cp_cos+z*cp_sin)>>14;o->z=(z*cp_cos-y*cp_sin)>>14;
}
void r_xform(s32 x,s32 y,s32 z,Vec3 *o){draw_z[models++]=z;xf(x,y,z,o);}
void r_xform_q4(s32 x,s32 y,s32 z,Vec3 *o){draw_z[models++]=z>>4;xf(x>>4,y>>4,z>>4,o);o->x*=16;o->y*=16;o->z*=16;}
void r_xform_dir(s32 x,s32 y,s32 z,Vec3 *o){o->x=x;o->y=(y*cp_cos+z*cp_sin)>>14;o->z=(z*cp_cos-y*cp_sin)>>14;}
void r_source_begin_prepared(const Vec3 *v){(void)v;}
u8 *r_source_indexed_face(const u16 *ids,s32 n,u8 color,u32 header){static u8 dummy;(void)ids;(void)n;(void)color;(void)header;draw_calls[models-1]++;if(remaining<=0)return 0;remaining--;return &dummy;}
s32 r_source_line_cam(const Vec3 *a,const Vec3 *b,u8 c){(void)a;(void)b;(void)c;draw_lines[models-1]++;if(remaining<=0)return 0;remaining--;return 1;}
static void reset(int budget){remaining=budget;models=0;for(int i=0;i<12;i++)draw_calls[i]=draw_lines[i]=draw_z[i]=0;cam_x=cam_y=cam_z=0;cp_cos=16384;cp_sin=0;rd_traffic_slot=0;rd_scene_enabled=1;}
static void actor(int i,int model,int z){RdTrafficState*s=rd_traffic_state+i;*s=(RdTrafficState){0};s->model=model;s->z=z*256;s->cs=16384;}
int main(void){
 int errors=0;
 reset(640);rd_traffic_active_count=3;actor(0,1,500);actor(1,1,100);actor(2,1,200);rd_traffic_draw(0);
 if(models!=3||draw_z[0]!=100||draw_z[1]!=200||draw_z[2]!=500){fprintf(stderr,"traffic order: %d actors: %d %d %d; expected nearest first\n",models,draw_z[0],draw_z[1],draw_z[2]);errors++;}
 reset(200);rd_traffic_active_count=1;actor(0,9,100);rd_traffic_draw(0);
 if(remaining<160||models!=1||draw_calls[0]!=rd_traffic_models[9].nf){fprintf(stderr,"truck budget: remaining=%d models=%d faces=%d; expected complete proxy and 160 reserved\n",remaining,models,draw_calls[0]);errors++;}
 reset(640);cam_y=800;cp_cos=0;cp_sin=16384;rd_traffic_active_count=1;actor(0,1,100);rd_traffic_draw(0);
 if(models!=1||draw_calls[0]!=rd_traffic_models[1].nf){fprintf(stderr,"vertical camera: models=%d faces=%d; expected distant proxy\n",models,draw_calls[0]);errors++;}
 reset(100);RdReplayActor replay[RD_REPLAY_ACTORS]={{.z=800,.model=1},{.z=200,.model=1}};rd_replay_draw(replay);
 if(models!=2||draw_z[0]!=100||draw_z[1]!=400||draw_calls[0]!=rd_traffic_models[0].nf){fprintf(stderr,"replay after world: models=%d order=%d,%d faces=%d; expected nearest visible full-detail traffic with 100 free slots\n",models,draw_z[0],draw_z[1],draw_calls[0]);errors++;}
 if(errors)return 1;
 puts("PASS traffic: nearest-first order, complete low-detail truck under pressure, 160 road slots reserved, correct vertical-camera LOD, replay traffic retained after world draw");return 0;
}
