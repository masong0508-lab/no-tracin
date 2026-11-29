// Owner-private donor-backed route/race tests. Actual race.c, track.c,
// source BSP and gate modules; only hardware/audio/SRAM and player input shimmed.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "race.c"
#include "tune.h"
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
void save_blob(u32 magic,u32 at,const void *p,u32 size){(void)p;assert(magic==SOURCE_RECORD_MAGIC && at==SOURCE_RECORD_AT && size==40);saves++;}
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
    assert(source_origin==vrd32x_race_gate(slot,0)->d && g_race.progress==-(90+15*64));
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
    assert(race_best_lap(course)>0 && race_best_time(course)>0);
    assert(g_race.position>=1 && g_race.position<=16);
    assert(off==0);assert(rival_off==0);assert(maxerr<=30);
    // Free Drive still has no credits/opponents, even when a source record exists.
    race_begin(course,RACE_FREE,&c);for(int i=0;i<200;i++)race_step(&c,1);
    assert(g_race.lap==0 && g_race.mode==RACE_FREE && !g_race.slipstream);
}
static void run_physics(int slot){
    int course=TRACK_VRD_FIRST+slot;track_load(course);Car c;
    race_begin(course,RACE_ARCADE,&c);s32 hint=g_race.hint,miss=0,crashes=0,air=0,maxd=g_race.progress;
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
        if(slot==2 && car_softbody && d>=25000 && d<=26200 && !(step%12)){
            printf("APPROACH step %d d %d lat %d speed %d yawerr %d blocked %d hit %d heading %d\n",step,d,hit.lat,speed,err,c.road_blocked,c.hit,c.heading);
            for(int i=0;i<rival_count();i++){int dx=rivals[i].x-x,dz=rivals[i].z-z;if(dx*dx+dz*dz<150*150)printf("   rival %d gap %d lane %d dist %d v %d\n",i,traffic_gap((rivals[i].s>>8)-d),rivals[i].lat,isqrt(dx*dx+dz*dz),rivals[i].v);}
        }
        int prev=c.mode;
        int xx=c.x,yy=c.y,zz=c.z; int before_gate=source_next_gate;
        car_step(&c,keys);
        if(slot==2 && car_softbody){
            for(int gg=0;gg<3;gg++){
                const VrdRaceGate *gate=vrd32x_race_gate(slot,gg);
                int ax=(xx-gate->x2*128)/16,az=(zz-gate->z2*128)/16,bx=(c.x-gate->x2*128)/16,bz=(c.z-gate->z2*128)/16;
                if(iabs(ax)<8192 && iabs(az)<8192 && iabs(bx)<8192 && iabs(bz)<8192){
                    int a=(ax*gate->nx+az*gate->nz)>>14,b=(bx*gate->nx+bz*gate->nz)>>14;
                    if(a<0&&b>=0){int l=(ax*gate->nz-az*gate->nx)>>14;printf("CROSS step %d gate %d expect %d p %d d %d physical %d lat %d span %d y %d expectedY %d\n",step,gg,before_gate,g_race.progress,d,vrd32x_gate_cross(gate,xx,yy,zz,c.x,c.y,c.z,0,0),l/16,gate->half_span,c.y/256,gate->y);}
                }
            }
        }
        race_step(&c,1);
        if(c.mode==CAR_AIR)air++;if(c.mode==CAR_CRASH && prev!=CAR_CRASH)crashes++;
        if(g_race.progress>maxd)maxd=g_race.progress;
        if(step%1800==1799){printf("physics slot %d step %d progress %d gate %d speed %d miss %d air %d crashes %d\n",slot,step,g_race.progress,source_next_gate,car_speed(&c),miss,air,crashes);fflush(stdout);}
    }
    printf("PHYSICS slot %d profile %d state %d lap %d progress %d max %d gate %d misses %d airborne %d crashes %d steps %d cps %d remaining %d\n",slot,car_softbody,g_race.state,g_race.lap,g_race.progress,maxd,source_next_gate,miss,air,crashes,steps,checkpoint_sfx,g_race.time_left);fflush(stdout);
    if(!car_softbody){assert(g_race.state==RS_GOAL && g_race.lap==3 && checkpoint_sfx==6);assert(miss==0 && crashes==0);}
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
int main(int argc,char **argv){
    (void)argc;(void)argv;r_init();r_set_far(1200,1800,550,850);memset(g_tune,TUNE_STOCK,sizeof(g_tune));tune_apply();car_softbody=0;
#ifdef HOST_RACE_RENDER
    if(argc==3 && !strcmp(argv[1],"preview")){preview(argv[2]);return 0;}
#endif
    if(argc>1){car_softbody=!strcmp(argv[1],"softbody")||!strcmp(argv[1],"edge-softbody");car_physics_profile=car_softbody?CAR_PHYS_SOFT_BODY:CAR_PHYS_ARCADE;for(int slot=2;slot<3;slot++){if(!strncmp(argv[1],"edge-",5))run_edges(slot);else run_physics(slot);}return 0;}
    for(int slot=0;slot<5;slot++)run(slot);puts("PASS: all five source gate races");return 0;
}
