/* Owner-private regression of the *production* gameplay camera, not a
 * separately implemented screenshot camera. Original mesh headers required. */
#include <stdio.h>
#include <assert.h>
#define main notracin_game_main
#include "main.c"
#undef main
u8 g_opt[OPT_COUNT];
const Loop the_loop={0};
s32 world_height(s32 x,s32 z){return track_height(x,z);}
s32 world_collide(s32 x,s32 z,s32 r,s32 *nx,s32 *nz){return track_collide(x,z,r,nx,nz);}
s32 car_speed(const Car *c){return isqrt((u32)(c->vx*c->vx)+(u32)(c->vz*c->vz));}
static void check(s32 slot,Car *c,CamState *state,s32 view,s32 *fallback,s32 *shortest,s32 *off){
    Camera cam;camera_step(state,c,view);camera_frame(&cam,state,c,view);
    if(view==VIEW_COCKPIT || state->camera_blocked){*fallback+=state->camera_blocked;return;}
    Vec3 a={c->x>>8,(c->y>>8)+30,c->z>>8},e={cam.x,cam.y,cam.z};
    s32 dx=a.x-e.x,dy=a.y-e.y,dz=a.z-e.z;
    s32 distance=isqrt(dx*dx+dy*dy+dz*dz);
    if(distance<*shortest)*shortest=distance;
    assert(distance>=(view==VIEW_OVERHEAD?180:124));
    // Project the player body center through the same integer view axes.
    dy-=15;
    s32 sy=isin(cam.yaw),cy=icos(cam.yaw),sp=isin(cam.pitch),cp=icos(cam.pitch);
    s32 u=(dx*cy-dz*sy)>>14,d=(dx*sy+dz*cy)>>14;
    s32 v=(dy*cp+d*sp)>>14,w=(d*cp-dy*sp)>>14;
    assert(w>70);
    s32 px=120+u*FOCAL/w,py=80-v*FOCAL/w;
    if(px<24 || px>216 || py<10 || py>150){(*off)++;printf("OFF slot %d view %d car %d %d %d heading %d px %d py %d depth %d\n",slot,view,a.x,a.y,a.z,c->heading,px,py,w);}
    // A pulled-in position must still have an unobstructed line after
    // integer rounding. The camera intersection uses a 20-unit margin.
    assert(vrd32x_sh2_camera_fraction(slot,&a,&e)==1024);
}
int main(void){
    r_init();g_opt[OPT_SHAKE]=1;
    int total=0,fb=0,off=0,shortest=9999;
    for(int slot=0;slot<5;slot++){
        track_load(TRACK_VRD_FIRST+slot);int count=0,falls=0,bad=0,min=9999;
        for(int k=0;k<g_track->count;k++){
            const TrackPt *p=&g_track->pts[k];
            for(int offhead=-1;offhead<=1;offhead++)for(int view=0;view<3;view++){
                Car c={0};CamState cs={0};
                c.x=p->x*256;c.z=p->z*256;
                c.y=vrd32x_study_height_near(slot,p->x,p->z,p->y*256);
                c.heading=p->heading+offhead*4096;
                c.vx=(1800*isin(c.heading>>6))>>14;c.vz=(1800*icos(c.heading>>6))>>14;
                check(slot,&c,&cs,view,&falls,&min,&bad);count++;
            }
        }
        printf("CAMERA slot %d views %d cockpit_fallbacks %d shortest %d offscreen %d\n",slot,count,falls,min,bad);fflush(stdout);
        total+=count;fb+=falls;off+=bad;if(min<shortest)shortest=min;
    }
    printf("CAMERA TOTAL %d fallbacks %d shortest %d offscreen %d\n",total,fb,shortest,off);assert(!off);return 0;
}
