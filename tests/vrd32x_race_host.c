#include <stdlib.h>
// Owner-private donor-backed route/race tests. Actual race.c, track.c,
// source BSP and gate modules; only hardware/audio/SRAM and player input shimmed.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "race.c"
#include "tune.h"
#include "vrd32x_race_fixture.h"
#ifdef HOST_RACE_RENDER
#include "vrd32x_sh2_scene.h"
#endif
const Loop the_loop={0};
static int saves, checkpoint_sfx;
s32 world_height(s32 x,s32 z){return track_height(x,z);}
s32 world_surface(s32 x,s32 z){return track_surface(x,z);}
s32 world_in_water(s32 x,s32 z){(void)x;(void)z;return 0;}
s32 world_collide(s32 x,s32 z,s32 radius,s32 *nx,s32 *nz){return track_collide(x,z,radius,nx,nz);}
s32 world_ground_plane(s32 x,s32 z,s32 r,s32 *h,s32 *gx,s32 *gz){return track_ground_plane(x,z,r,h,gx,gz);}
void loop_point(s32 a,s32 *x,s32 *y,s32 *z){(void)a;*x=*y=*z=0;assert(0);}
void game_message(const char *a,const char *b,s32 p,s32 s){(void)a;(void)b;(void)p;(void)s;}
void sound_play(s32 sound){if(sound==SFX_CHECKPOINT)checkpoint_sfx++;}
void save_blob(u32 magic,u32 at,const void *p,u32 size){(void)p;assert(size==40);
#ifdef WITH_VRD_RACE_GARAGE
    if(g_vrd_race_vehicle>0){u32 k=g_vrd_race_vehicle-1;assert(magic==ALT_RECORD_MAGIC(k)&&at==ALT_RECORD_AT(k));}
    else
#endif
    {assert(magic==SOURCE_RECORD_MAGIC && at==SOURCE_RECORD_AT);}saves++;}
static void pose(Car *c,s32 d,s32 lat,s32 *hint){
    s32 x,z,y,h;race_point(d,lat,&x,&z,&y,&h,hint);
    c->vx=x*256-c->x;c->vz=z*256-c->z;c->x=x*256;c->z=z*256;c->y=y;c->heading=h;c->mode=CAR_GROUND;
}
static int cross(const VrdRaceGate *g,int from,int to,int lat,int altitude){
    int x=g->x2*128,z=g->z2*128,y=(g->y+altitude)*256;
    int dx=g->nx,dz=g->nz;int n=0,d=0;
    int a=vrd32x_gate_cross(g,x+(dx*from+dz*lat)/64,y,z+(dz*from-dx*lat)/64,x+(dx*to+dz*lat)/64,y,z+(dz*to-dx*lat)/64,&n,&d);
    if(a)assert(n>0 && n<=d);return a;
}
static void run(int slot){
    int course=TRACK_VRD_FIRST+slot;track_load(course);Car c;
    race_begin(course,RACE_ARCADE,&c);int lap=g_track->lap;
    s32 gd,gl;grid_slot(15,&gd,&gl);
    assert(source_origin==vrd32x_race_gate(slot,0)->d && g_race.progress==gd);
    assert(source_absolute_grid);
    if(source_absolute_grid){const VrdGridPose *p=&source_grid_absolute[slot][0];assert(c.x==p->x*256 && c.z==p->z*256 && c.heading==p->heading);for(int i=0;i<15;i++){p=&source_grid_absolute[slot][i+1];assert(rivals[i].x==p->x && rivals[i].z==p->z && rivals[i].heading==p->heading);}}
    printf("ABSOLUTE GRID slot %d: %d, x %d z %d route %d\n",slot,source_absolute_grid,c.x>>8,c.z>>8,gd);
    assert(track_surface(c.x>>8,c.z>>8)==SURF_ROAD);
    assert(rival_count()==15 && g_race.position==16);
    for(int i=0;i<15;i++){
        assert(track_surface(rivals[i].x,rivals[i].z)==SURF_ROAD);
        int pdx=rivals[i].x-(c.x>>8),pdz=rivals[i].z-(c.z>>8);
        assert(pdx*pdx+pdz*pdz>=54*54);
        for(int j=0;j<i;j++){
            int dx=rivals[i].x-rivals[j].x,dz=rivals[i].z-rivals[j].z;
            assert(dx*dx+dz*dz>=54*54);
        }
    }
    for(int i=0;i<3;i++){
        const VrdRaceGate *g=vrd32x_race_gate(slot,i);
        assert(cross(g,-6,6,0,0));assert(!cross(g,6,-6,0,0));
        assert(!cross(g,-6,6,g->half_span+8,0));assert(!cross(g,-6,6,0,60));
        assert(!cross(g,-100,100,0,0));
    }
    // A standing countdown never earns checkpoints or lap time.
    for(int i=0;i<180;i++)race_step(&c,0);
    assert(g_race.lap==0 && !source_lap_live && !g_race.total_steps);
    if(source_grid_pending){race_step(&c,1);assert(source_lap_live && source_next_gate==1 && !source_grid_pending && g_race.lap==0 && !source_paid_mask);race_begin(course,RACE_ARCADE,&c);}
    else if(source_absolute_grid){
        // Sand Park starts BEFORE the source gantry: green alone must not
        // credit a lap start, and its first actual crossing remains required.
        assert(slot==4 && gd<0 && !source_partial_lap);
        race_step(&c,1);
        assert(!source_lap_live && !source_paid_mask && !g_race.lap);
        race_begin(course,RACE_ARCADE,&c);
    }
    // Deliberately reproduce a wrong order / skipped checkpoint (physical
    // pose at CP2 but no CP1) and a teleport; neither awards race credit.
    const VrdRaceGate *cp2=vrd32x_race_gate(slot,2);
    s32 hint=0;
    pose(&c,cp2->relative_d-6,0,&hint);race_step(&c,1);
    pose(&c,cp2->relative_d+6,0,&hint);race_step(&c,1);
    assert(!source_lap_live && !source_paid_mask && !g_race.lap);
    // Unsupported off-map recovery: no clock refund, checkpoint, or progress.
    race_begin(course,RACE_ARCADE,&c);int sx=c.safe_x,sz=c.safe_z,sy=c.safe_y;
    int old_clock=g_race.time_left,old_progress=safe_progress,old_sfx=checkpoint_sfx;
    c.x=-256;c.z=-256;c.vx=c.vz=0;
    for(int i=0;i<120;i++)race_step(&c,1);
    assert(c.x==sx*256 && c.z==sz*256 && c.y==sy);
    assert(g_race.progress==old_progress && g_race.time_left==old_clock-120 && g_race.total_steps==120);
    assert(source_stranded_steps==0 && source_paid_mask==0 && checkpoint_sfx==old_sfx);
    // A genuine fall below an elevated safe road should not take two
    // seconds of invisible water/void driving. No gate/clock credits.
    race_begin(course,RACE_ARCADE,&c);
    sx=c.safe_x;sz=c.safe_z;sy=c.safe_y;
    old_clock=g_race.time_left;old_progress=safe_progress;old_sfx=checkpoint_sfx;
    c.x=c.z=-256;c.y=sy-(80<<8);c.mode=CAR_AIR;c.vx=c.vz=0;
    for(int i=0;i<11;i++)race_step(&c,1);
    assert(c.x==-256 && c.z==-256);
    race_step(&c,1);
    assert(c.x==sx*256 && c.z==sz*256 && c.y==sy);
    assert(g_race.time_left==old_clock-12 && g_race.progress==old_progress && checkpoint_sfx==old_sfx);
    // Same fall safety in Free Drive, without lap credits.
    race_begin(course,RACE_FREE,&c);sx=c.safe_x;sz=c.safe_z;sy=c.safe_y;
    c.x=c.z=-256;c.y=sy-(80<<8);c.mode=CAR_AIR;
    for(int i=0;i<12;i++)race_step(&c,1);
    assert(c.x==sx*256 && c.z==sz*256 && c.y==sy && g_race.lap==0);
    // A legal physical CP crossing with a small projection discontinuity
    // must still count, and correct integrated progress. A larger jump or
    // the wrong projected road layer must not count. This is a host-only
    // setup, not a guest-memory write in the emulator race test.
    race_begin(course,RACE_ARCADE,&c);hint=0;
    const VrdRaceGate *cp1=vrd32x_race_gate(slot,1);
    for(int d=gd;d<cp1->relative_d-120;d+=10){pose(&c,d,0,&hint);race_step(&c,1);}
    assert(source_lap_live && source_next_gate==1);
    assert(g_race.cp_given==0);
    int old_paid=source_paid_mask;
    g_race.progress-=320;
    for(int d=cp1->relative_d-120;d<cp1->relative_d+120 && source_next_gate==1;d+=5){pose(&c,d,0,&hint);race_step(&c,1);}
    assert(source_next_gate==2 && source_paid_mask==(old_paid|2));
    assert(g_race.cp_given==1);
    assert(iabs(g_race.progress-g_race.last_d)<20);
    printf("GATE DRIFT slot %d: physical CP1 accepted, corrected 320-unit projection drift\n",slot);
    // Miss CP2 while crashed, return through the start line, then pass CP1 again.
    int retry_d=g_race.last_d;
    while(source_next_gate==2 && retry_d<lap+120 && g_race.state==RS_RACING){
        retry_d+=10;
        pose(&c,retry_d,0,&hint);
        if(iabs(retry_d-cp2->relative_d)<120)c.mode=CAR_CRASH;
        race_step(&c,1);
    }
    assert(source_next_gate==1 && g_race.lap==0 && source_paid_mask==(old_paid|2));
    old_clock=g_race.time_left;old_sfx=checkpoint_sfx;
    int retry_steps=0;
    while(source_next_gate==1 && retry_d<lap+cp1->relative_d+120 && g_race.state==RS_RACING){
        retry_d+=10;retry_steps++;
        pose(&c,retry_d,0,&hint);
        race_step(&c,1);
    }
    assert(source_next_gate==2 && g_race.cp_given==1 && checkpoint_sfx==old_sfx);
    assert(g_race.time_left==old_clock-retry_steps);
    // Actual off-road supported display-mesh samples exist and their
    // production height lookup never substitutes them for a BSP road.
    int grass=0,road=0;
    for(int z=0;z<16384;z+=32)for(int x=0;x<16384;x+=32){
        int h=vrd32x_visual_ground(slot,x,z);
        if(h<0)continue;
        if(track_surface(x,z)==SURF_GRASS){assert(track_height(x,z)==h);grass++;}
        else road++;
    }
    assert(grass>1000 && road>1000);
    printf("RECOVERY slot %d: exact safe pose, 120 clock ticks, no awards; %d offroad mesh supports, %d overlapping road samples\n",slot,grass,road);
    race_begin(course,RACE_ARCADE,&c);hint=g_race.hint;saves=checkpoint_sfx=0;
    int d=g_race.progress, lastlap=0, lastgate=source_next_gate, off=0, rival_off=0, maxerr=0;
    int maxsteps=(3*lap+1500)/10+500;
    for(int step=0;step<maxsteps && g_race.state==RS_RACING;step++){
        d+=10;pose(&c,d,0,&hint);
        if(track_surface(c.x>>8,c.z>>8)!=SURF_ROAD)off++;
        race_step(&c,1);
        for(int i=0;i<rival_count();i++){
            Rival *r=&rivals[i];if(track_surface(r->x,r->z)!=SURF_ROAD)rival_off++;
            const TrackPt *p=&g_track->pts[r->hint],*q=&g_track->pts[(r->hint+1)%g_track->count];
            int dd=source_distance(p->dist);(void)dd;
            int lo=p->y<q->y?p->y:q->y,hi=p->y>q->y?p->y:q->y;
            int e=r->y/256<lo?lo-r->y/256:r->y/256>hi?r->y/256-hi:0;
            if(e>maxerr)maxerr=e;
        }
        if(lastlap!=g_race.lap || lastgate!=source_next_gate){
            printf("slot %d step %d d %d progress %d gate %d lap %d clock %d\n",slot,step,d,g_race.progress,source_next_gate,g_race.lap,g_race.time_left);fflush(stdout);
            lastlap=g_race.lap;lastgate=source_next_gate;
        }
    }
    printf("END slot %d state %d lap %d progress %d d %d cps %d saves %d off %d rival_off %d max_rival_height_err %d\n",slot,g_race.state,g_race.lap,g_race.progress,d,checkpoint_sfx,saves,off,rival_off,maxerr);fflush(stdout);
    assert(g_race.state==RS_GOAL && g_race.lap==3 && checkpoint_sfx==6 && saves>=1);
    assert(g_race.cp_given==6);
    assert(race_best_lap(course)>0 && race_best_time(course)>0);
    assert(g_race.position>=1 && g_race.position<=16);
    assert(off==0);assert(rival_off==0);assert(maxerr<=30);
    // Free Drive still has no credits/opponents, even when a source record exists.
    race_begin(course,RACE_FREE,&c);for(int i=0;i<200;i++)race_step(&c,1);
    assert(g_race.lap==0 && g_race.cp_given==0 && g_race.mode==RACE_FREE && !g_race.slipstream);
}
/* Real donor-backed single-deck airborne witness from the Highland
 * softbody controller run. Do not fake a second deck or ground contact. */
static void check_air_projection(void){
    track_load(TRACK_VRD_FIRST+3);
    TrackHit hit,ground;
    int x=highland_single_deck.x,z=highland_single_deck.z;
    int h=vrd32x_road_height_near(3,x,z,0);
    assert(h==vrd32x_road_height_near(3,x,z,800*256));
    assert(h==highland_single_deck.ground_y_q8 && track_find_source_road(x,z,h/256,&ground));
    assert(track_find_source_road(x,z,highland_single_deck.airborne_y_q8/256,&hit));
    assert(hit.seg==ground.seg && hit.along==ground.along);
    assert(!track_find_source_road(x,z,h/256+180,&hit));
    assert(!track_find_source_road(x,z,h/256-100,&hit));
    /* At the two-level overlap, do not use the airborne fallback to
       guess which physical deck the car is approaching. */
    x=highland_overpass.x;z=highland_overpass.z;
    int lo=vrd32x_road_height_near(3,x,z,0),hi=vrd32x_road_height_near(3,x,z,800*256);
    assert(lo==highland_overpass.lower_y_q8 && hi==highland_overpass.upper_y_q8);
    assert(!track_find_source_road(x,z,hi/256+90,&hit));
    puts("PASS donor Highland airborne projection: single road only; two decks and remote heights rejected");
}
static void run_physics(int slot){
    int course=TRACK_VRD_FIRST+slot;track_load(course);Car c;
    race_begin(course,RACE_ARCADE,&c);printf("GRID MODE slot %d absolute %d x %d z %d progress %d\n",slot,source_absolute_grid,c.x>>8,c.z>>8,g_race.progress);s32 hint=g_race.hint,miss=0,crashes=0,air=0,maxd=g_race.progress;
    int steps=0;checkpoint_sfx=0;
    for(int step=0;step<40000 && g_race.state==RS_RACING;step++){
        steps++;
        TrackHit hit; s32 x=c.x>>8,z=c.z>>8, speed=car_speed(&c);
        s32 ok=track_find_source_road(x,z,c.y>>8,&hit);
        s32 d=ok?source_distance(g_track->pts[hit.seg].dist+hit.along):g_race.last_d;
        if(!ok || track_surface(x,z)!=SURF_ROAD)miss++;
        s32 ax,ay,az,h; race_point(d+100+speed/20,0,&ax,&az,&ay,&h,&hint);
        s32 err=(s16)(iatan2(ax-x,az-z)*64-c.heading);
        s32 steer=err-c.yaw_v*5;
        s32 limit=2000;if(iabs(err)>4000)limit=1300;
        if(ok && line_speed[hit.seg]<limit)limit=line_speed[hit.seg];
        u16 keys=speed<limit?KEY_A:speed>limit+150?KEY_B:0;
        if(steer>250)keys|=KEY_RIGHT;if(steer<-250)keys|=KEY_LEFT;
        int prev=c.mode;car_step(&c,keys);race_step(&c,1);
        if(c.mode==CAR_AIR)air++;if(c.mode==CAR_CRASH && prev!=CAR_CRASH)crashes++;
        if(g_race.progress>maxd)maxd=g_race.progress;
        if(step%1800==1799){printf("physics slot %d step %d progress %d gate %d speed %d miss %d air %d crashes %d\n",slot,step,g_race.progress,source_next_gate,car_speed(&c),miss,air,crashes);fflush(stdout);}
    }
    printf("PHYSICS slot %d profile %d state %d lap %d progress %d max %d gate %d misses %d airborne %d crashes %d steps %d cps %d remaining %d\n",slot,car_softbody,g_race.state,g_race.lap,g_race.progress,maxd,source_next_gate,miss,air,crashes,steps,checkpoint_sfx,g_race.time_left);fflush(stdout);
    assert(g_race.state==RS_GOAL && g_race.lap==3 && checkpoint_sfx==6);assert(miss==0 && crashes==0);
}
// Reproduce the user's straight-throttle screenshots, then force a
// full-speed steering mistake. No off-road roof is accepted as a road.
static void run_edges(int slot){
    int course=TRACK_VRD_FIRST+slot;track_load(course);Car c;
    race_begin(course,RACE_ARCADE,&c);
    int contacts=0,missing=0,bad_height=0,crashes=0,max_ground_error=0;
    for(int i=0;i<1800;i++){
        u16 keys=KEY_A;
        if(i>=650 && i<850)keys|=KEY_LEFT;
        if(i>=1150 && i<1350)keys|=KEY_RIGHT;
        car_step(&c,keys);race_step(&c,1);
        if(c.mode==CAR_CRASH){crashes++;continue;}
        s32 h=vrd32x_road_height_near(slot,c.x>>8,c.z>>8,c.y);
        if(h<0)missing++;
        else if(c.mode==CAR_GROUND){
            int err=iabs(c.y-h)/256;if(err>max_ground_error)max_ground_error=err;
            if(err>16)bad_height++;
        }
        contacts+=c.road_blocked!=0;
    }
    printf("EDGE slot %d profile %d contacts %d unsupported %d bad_ground_height %d max_ground_error %d crash_steps %d\n",slot,car_softbody,contacts,missing,bad_height,max_ground_error,crashes);fflush(stdout);
    assert(contacts>0 && missing==0 && bad_height==0);
}
#ifdef HOST_RACE_RENDER
u16 host_palette[256];
void hspan(volatile u16 *p,s32 count,u32 value){while(count-->0)*p++=(u16)value;}
static u32 rgbbuf[240*160/4];
static void preview(const char *dir){
    static const s32 farmax[]={1900,1600,1650,1800,2400};
    for(int slot=0;slot<5;slot++){
        int course=TRACK_VRD_FIRST+slot;track_load(course);Car c;
        race_begin(course,RACE_ARCADE,&c);r_init_palette(THEME_DAY,RGB15(31,5,3));
        r_set_far(1200,farmax[slot],FOG1_TRACK,FOG2_TRACK);r_far=farmax[slot];
        for(int view=0;view<3;view++){
            int x=c.x>>8,y=c.y>>8,z=c.z>>8,h=c.heading>>6;
            int back=168+view*64,up=74+view*32;
            Camera cam={x-isin(h)*back/16384,y+up,z-icos(h)*back/16384,h,iatan2(up-30,back)};
            r_begin((u16*)rgbbuf,&cam);race_draw_rivals();vrd32x_sh2_draw(slot,x,z);car_draw(&c,0);
            int faces=640-r_faces_free();assert(faces>40 && faces<640);r_flush();
            char name[1024];snprintf(name,sizeof name,"%s/grid-%d-%d.ppm",dir,slot,view);
            FILE *f=fopen(name,"wb");assert(f);fprintf(f,"P6\n240 160\n255\n");
            const u8 *buf=(const u8*)rgbbuf;
            for(int i=0;i<240*160;i++){u16 v=host_palette[buf[i]];fputc((v&31)*255/31,f);fputc(((v>>5)&31)*255/31,f);fputc(((v>>10)&31)*255/31,f);}
            fclose(f);printf("GRID slot %d view %d faces %d\n",slot,view,faces);
        }
    }
}
#endif
#ifdef WITH_VRD_SH2_ROUTE_CACHE
// Check each cached distance against independent uncached fixed-point arithmetic.
static void check_route_cache(void){
    unsigned checks=0;const int offsets[]={-128,-31,0,31,128};
    for(int slot=0;slot<5;slot++){
        int course=TRACK_VRD_FIRST+slot;track_load(course);Car car;race_begin(course,RACE_ARCADE,&car);
        const TrackDef *t=g_track;
        for(int i=0;i<t->count;i++){
            const TrackPt *p=&t->pts[i],*q=&t->pts[(i+1)%t->count],*b=&t->pts[(i+t->count-1)%t->count];
            int rx=p->uz+b->uz,rz=-p->ux-b->ux,l=isqrt(rx*rx+rz*rz);
            if(!l){rx=p->uz;rz=-p->ux;l=16384;}rx=(s16)(rx*16384/l);rz=(s16)(rz*16384/l);
            int nx=q->uz+p->uz,nz=-q->ux-p->ux; l=isqrt(nx*nx+nz*nz);
            if(!l){nx=q->uz;nz=-q->ux;l=16384;}nx=(s16)(nx*16384/l);nz=(s16)(nz*16384/l);
            for(int a=0;a<p->len;a++){
                int d=p->dist+a,frac=a*(65535/p->len),ex=p->x+((p->ux*a)>>14),ez=p->z+((p->uz*a)>>14);
                int ey=p->y*256+(((q->y-p->y)*frac)>>8),ref=p->y*256+(q->y-p->y)*a*256/p->len;
                int erx=rx+(((nx-rx)*frac)>>16),erz=rz+(((nz-rz)*frac)>>16);
                int eh=(u16)(p->heading+(((s16)(q->heading-p->heading)*(frac>>4))>>12));
                const VrdFastPose *row=vrd_fast_pose(slot,d);
                assert(row->x==ex && row->z==ez && row->y==ey && row->rx==erx && row->rz==erz && row->ref==ref && row->heading==eh && row->seg==i);checks++;
                for(int j=0;j<5;j++){
                    int x,z,y,h,hint=-1,lat=offsets[j];track_point_geometry(d,lat,&x,&z,&y,&h,&hint);
                    assert(x==ex+((erx*lat)>>14) && z==ez+((erz*lat)>>14) && y==ey && h==eh && hint==i);checks++;
                }
                for(int lane=0;lane<4;lane++){
                    const VrdAiPt *v=&ai_paths[slot][lane][i];
                    int x=v->x+(v[1].x-v->x)*a/p->len,z=v->z+(v[1].z-v->z)*a/p->len;
                    int lat=((x-p->x)*p->uz-(z-p->z)*p->ux)>>14,lim=source_lane_limit_calc(i);
                    if(lat>lim)lat=lim;if(lat<-lim)lat=-lim;
                    assert(row->lane[lane]==lat);checks++;
                }
            }
        }
        printf("ROUTE CACHE slot %d: %d distances checked, cumulative %u assertions\n",slot,t->lap,checks);fflush(stdout);
    }
}
#endif
int main(int argc,char **argv){
    (void)argc;(void)argv;r_init();r_set_far(1200,1800,550,850);memset(g_tune,TUNE_STOCK,sizeof(g_tune));tune_apply();car_softbody=0;
#ifdef WITH_VRD_RACE_GARAGE
    const char *selected=getenv("VRD_HOST_CLASS");if(selected){g_vrd_race_vehicle=atoi(selected);assert(g_vrd_race_vehicle<3);}
#endif
#ifdef HOST_RACE_RENDER
    if(argc==3 && !strcmp(argv[1],"preview")){preview(argv[2]);return 0;}
#endif
#ifdef WITH_VRD_SH2_ROUTE_CACHE
    if(argc==2 && !strcmp(argv[1],"route-cache")){check_route_cache();return 0;}
#endif
    if(argc==2 && !strcmp(argv[1],"air-projection")){check_air_projection();return 0;}
    if(argc>1){car_softbody=!strcmp(argv[1],"softbody")||!strcmp(argv[1],"edge-softbody");car_physics_profile=car_softbody?CAR_PHYS_SOFT_BODY:CAR_PHYS_ARCADE;int first=argc==3?atoi(argv[2]):0,last=argc==3?first+1:5;assert(first>=0 && last<=5);for(int slot=first;slot<last;slot++){if(!strncmp(argv[1],"edge-",5))run_edges(slot);else run_physics(slot);}return 0;}
    for(int slot=0;slot<5;slot++)run(slot);puts("PASS: all five source gate races");return 0;
}
