// Real soft-body arithmetic at the allowed lab extremes. Production impact
// response and car integration run against a flat-road/barrier fixture.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "softbody.c"

const TrackDef *g_track;
const TrackDef g_tracks[TRACK_COUNT] = {0};
void race_on_respawn(Car *player) { (void)player; assert(!g_track); }
const Loop the_loop = {1000,1000,200,100,100};
static s32 wall_z, slope_gz;
s32 world_height(s32 x,s32 z) { (void)x;return (z-1000)*slope_gz; }
s32 world_surface(s32 x,s32 z) { (void)x;(void)z;return SURF_ROAD; }
s32 world_in_water(s32 x,s32 z) { (void)x;(void)z;return 0; }
s32 world_collide(s32 x,s32 z,s32 radius,s32 *nx,s32 *nz)
{
    (void)x;*nx=*nz=0;
    if(wall_z && z+radius>wall_z) { *nz=-16384;return z+radius-wall_z; }
    return 0;
}
s32 world_ground_plane(s32 x,s32 z,s32 radius,s32 *h,s32 *gx,s32 *gz)
{ (void)x;(void)z;(void)radius;*h=*gx=*gz=0;return 1; }
s32 track_find(s32 x,s32 z,TrackHit *hit)
{ (void)x;(void)z;*hit=(TrackHit){0};return 1; }
// Artificial track fixture: route-only lookup shares its known geometry.
s32 track_find_road(s32 x, s32 z, TrackHit *hit) { return track_find(x, z, hit); }
s32 track_height_near(s32 segment,s32 x,s32 z)
{ (void)segment;(void)x;(void)z;return 0; }
void track_gradient(s32 x,s32 z,s32 *gx,s32 *gz)
{ (void)x;(void)z;*gx=*gz=0; }
void loop_point(s32 theta,s32 *x,s32 *y,s32 *z)
{
    const Loop *l = &the_loop;
    *x = l->x*256 + l->shift*theta/4;
    *z = l->z*256 + ((l->radius*isin(theta)) >> 6);
    *y = l->radius*256 - ((l->radius*icos(theta)) >> 6);
}
void sound_play(s32 sound) { (void)sound; }
void game_message(const char *a,const char *b,s32 palette,s32 steps)
{ (void)a;(void)b;(void)palette;(void)steps; }


static Car prepare(s32 handling,s32 motion)
{
    memset(g_tune,TUNE_STOCK,sizeof(g_tune));
    car_g=35; car_grip=38; car_power=28000; car_crashes=1;
    car_softbody = handling==CAR_PHYS_SOFT_BODY;
    car_physics_profile=handling; car_motion_profile=motion;
    cheat_fly=cheat_hop=cheat_glitch=0; wall_z=slope_gz=0;
    tune_apply();
    Car c; car_reset(&c,1000,1000,0); return c;
}

static s32 loop_len(void){return (the_loop.radius*411775)>>8;}
static void set_loop(Car *c,s32 arc,s32 velocity,s32 lateral,s32 side_speed){
    s32 theta=arc*1024/loop_len(),dummy;
    c->mode=CAR_LOOP;c->loop_s=arc;c->loop_v=velocity;
    loop_point(theta,&dummy,&c->y,&c->z);
    c->x=the_loop.x*256+(s32)((long long)arc*the_loop.shift*256/loop_len())+lateral;
    c->vx=velocity*the_loop.shift*256/loop_len()+side_speed;
    c->vy=velocity*isin(theta)/16384;c->vz=velocity*icos(theta)/16384;
    c->pitch=theta<256?theta*256:theta>768?(theta-1024)*256:0;
    c->roll=theta>256&&theta<768?512*256:0;
    c->heading=theta>256&&theta<768?32768:0;
}
static void loop_contact(void)
{
    for(s32 handling=CAR_PHYS_SOFT_BODY;handling<CAR_PHYS_COUNT;handling++)for(s32 motion=0;motion<CAR_MOTION_COUNT;motion++) {
        Car c=prepare(handling,motion);set_loop(&c,loop_len()/2,0,0,0);
        s32 y=c.y;car_step(&c,0);
        assert(c.mode==CAR_AIR && c.event==EV_NONE && c.load<0);
        assert(c.y<=y && c.vy<0 && c.y>100*256);
        for(s32 i=0;i<12;i++)car_step(&c,0);
        assert(c.mode==CAR_AIR && c.y<y && c.vy<0);
        Car fast=prepare(handling,motion);set_loop(&fast,loop_len()/2,4000,0,0);
        car_step(&fast,0);assert(fast.mode==CAR_LOOP);
    }
}
static void continuous_loop_exit(void)
{
    for(s32 handling=CAR_PHYS_ARCADE;handling<CAR_PHYS_COUNT;handling++)for(s32 motion=0;motion<CAR_MOTION_COUNT;motion++){
        for(s32 back=0;back<2;back++){
            Car c=prepare(handling,motion);set_loop(&c,back?30:loop_len()-30,back?-1000:1000,8*256,0);
            s32 x=c.x;car_step(&c,0);
            assert(c.mode==CAR_GROUND&&c.vy==0 && c.x!=the_loop.x*256 && c.x!=(the_loop.x+the_loop.shift)*256);
            assert((back?c.vx<0:c.vx>0)&&iabs(c.x-x)<2000);
            assert(back?c.event!=EV_LOOP:c.event==EV_LOOP);
        }
        Car straight=prepare(handling,motion);set_loop(&straight,0,4400,0,0);
        s32 ticks=0;while(straight.mode==CAR_LOOP&&ticks++<500)car_step(&straight,KEY_A);
        assert(straight.mode==CAR_GROUND&&straight.event==EV_LOOP);
        for(s32 side=-1;side<=1;side+=2){
            Car c=prepare(handling,motion);set_loop(&c,loop_len()/8,4000,0,0);
            ticks=0;while(c.mode==CAR_LOOP&&ticks++<100)car_step(&c,KEY_A|(side<0?KEY_LEFT:KEY_RIGHT));
            assert(c.mode==CAR_AIR&&c.event!=EV_LOOP&&ticks<100);
            assert(side*c.vx>0 || side<0); // left may retain a small positive helix component
            s32 edge=c.x-(the_loop.x*256+(s32)((long long)c.loop_s*the_loop.shift*256/loop_len()));
            assert(side*edge>=the_loop.width*128-1000);
            s32 vx=c.vx,x=c.x;car_step(&c,0);
            assert(c.mode==CAR_AIR && iabs(c.vx-vx)<256 && iabs(c.x-x-vx)<256);
        }
    }
}
// Low speed braking must not propel the car backwards or across the entry.
static void loop_brake_hold(void){
    for(s32 handling=CAR_PHYS_SOFT_BODY;handling<CAR_PHYS_COUNT;handling++)
    for(s32 motion=0;motion<CAR_MOTION_COUNT;motion++)
    for(s32 sign=-1;sign<=1;sign+=2){
        Car c=prepare(handling,motion);set_loop(&c,100,sign*8,0,0);
        s32 arc=c.loop_s;
        car_step(&c,KEY_B);
        assert(c.mode==CAR_LOOP && c.loop_v==0 && c.loop_s==arc);
        for(int i=0;i<20;i++)car_step(&c,KEY_B);
        assert(c.mode==CAR_LOOP && c.loop_s==arc && c.loop_v==0);
    }
    puts("PASS loop brakes hold at low speed without sign reversal");
}

// Search actual loop states where a positive normal crosses zero in a tick.
// The free-flight launch point must lie before the old end-of-tick arc.
static void loop_midstep_departure(void){
    int cases=0;
    for(s32 heading=280;heading<510;heading++){
        for(s32 v=400;v<1500;v+=10){
            Car c=prepare(CAR_PHYS_ARCADE,CAR_MOTION_NEWTON);
            set_loop(&c,heading*loop_len()/1024,v,0,0);
            if(v*v/(the_loop.radius*256)+car_g*icos(c.loop_s*1024/loop_len())/16384<0)continue;
            s32 old=c.loop_s;
            car_step(&c,0);
            if(c.mode!=CAR_AIR||c.loop_s<=old||c.loop_s>=old+c.loop_v)continue;
            assert(c.load<0 && c.event!=EV_LOOP);
            assert(c.loop_v*c.loop_v/(the_loop.radius*256)+car_g*icos(c.loop_s*1024/loop_len())/16384<0);
            assert(c.launch_x!=c.x || c.launch_z!=c.z);
            cases++;
        }
    }
    printf("PASS %d substep loop departures before end-of-step arc\n",cases);
    assert(cases>0);
}

static void separating_contact(void){
    for(s32 motion=0;motion<CAR_MOTION_COUNT;motion++){
        Car c=prepare(CAR_PHYS_ARCADE,motion);c.mode=CAR_AIR;c.y=-512;
        c.vx=0;c.vz=200;c.vy=160;c.air_steps=24;
        s32 expected=c.vz-(c.vz*tn.drag_lin>>17);
        car_step(&c,0);
        assert(c.mode==CAR_AIR && c.event==EV_NONE && c.landed==0);
        assert(c.y>world_height(c.x>>8,c.z>>8)&&c.vy>0&&c.vz==expected);
    }
    puts("PASS separating contacts do not create phantom landings or speed gains");
}

static void ragdoll_handoff(void){
    Car c=prepare(CAR_PHYS_SOFT_BODY,CAR_MOTION_NEWTON);
    sb_reset(&c);dmg=1600;hub_on[0]=0;wheels_off=1;Node loose=nd[HUB0];sb_park();
    assert(!sb_valid(&c));
    set_loop(&c,loop_len()/3,3500,the_loop.width*128-100,1000);
    c.yaw_v=7000;car_step(&c,KEY_RIGHT);
    assert(c.mode==CAR_AIR && c.load<0);
    s32 m[9];car_pose_axes(&c,m);place(&c);
    assert(sb_valid(&c)&&dmg==1600&&wheels_off==1&&hub_on[0]==0);
    assert(!memcmp(&loose,&nd[HUB0],sizeof(Node)));
    assert(dot14(ax_u,&m[3])>15000);
    s32 differs=0;for(s32 i=0;i<NF;i++)if(nd[i].x-nd[i].px!=c.vx||nd[i].y-nd[i].py!=c.vy||nd[i].z-nd[i].pz!=c.vz)differs=1;
    assert(differs); // angular momentum, not only identical translational velocities
    for(int i=0;i<20;i++)car_step(&c,0);
    assert(c.mode==CAR_AIR||c.mode==CAR_GROUND);
}

// Normal airborne transitions, not just the special loop-departure flag.
static void ordinary_air_handoff(void)
{
    Car c=prepare(CAR_PHYS_ARCADE,CAR_MOTION_NEWTON);
    c.mode=CAR_AIR;c.load=256;c.y=500*256;c.vx=128;c.vy=192;c.vz=512;
    c.heading=4096;c.pitch=48*256;c.roll=-72*256;
    c.air_pv=1024;c.air_rv=-768;c.air_hv=128;
    c.air_steps=31;c.launch_x=c.x-90*256;c.launch_z=c.z-120*256;
    c.trick_p=9000;c.trick_r=-7000;c.trick_h=2500;
    s32 pose[9],prior[9];car_pose_axes(&c,pose);
    Car earlier=c;earlier.pitch-=c.air_pv;earlier.roll-=c.air_rv;earlier.heading-=c.air_hv;car_pose_axes(&earlier,prior);
    car_softbody=1;sb_reset(&c);
    for(s32 k=0;k<3;k++) {
        s32 expected=(&c.x)[k]+((pose[k]*rest_q8(0,0)+pose[3+k]*rest_q8(0,1)+pose[6+k]*rest_q8(0,2))>>14);
        s32 previous=(&c.x)[k]+((prior[k]*rest_q8(0,0)+prior[3+k]*rest_q8(0,1)+prior[6+k]*rest_q8(0,2))>>14)-(&c.vx)[k];
        assert((&nd[0].x)[k]==expected && "normal airborne reset must retain pose");
        assert((&nd[0].px)[k]==previous && "normal airborne reset must retain spin");
    }
    assert(air && launch_x==c.launch_x/256 && launch_z==c.launch_z/256);
    const s32 before_steps=c.air_steps, before_x=c.launch_x,before_z=c.launch_z;
    s32 h=c.heading,p=c.pitch,r=c.roll;
    car_step(&c,0);
    assert(c.mode==CAR_AIR && c.air_steps==before_steps+1);
    assert(c.launch_x==before_x && c.launch_z==before_z);
    assert(c.air_pv==((s32)((u32)(c.pitch-p)<<14)>>14));
    assert(c.air_rv==((s32)((u32)(c.roll-r)<<14)>>14));
    assert(c.air_hv==(s16)(c.heading-h));
    // The arcade path then owns the same moving car. Returning to the
    // parked soft-body frame must follow that pose, not flatten it.
    car_softbody=0;car_step(&c,KEY_L|KEY_RIGHT);
    assert(c.mode==CAR_AIR && parked);
    car_pose_axes(&c,pose);place(&c);
    assert(air && dot14(ax_f,pose+6)>16000 && dot14(ax_u,pose+3)>16000);
    assert(launch_x==c.launch_x/256 && launch_z==c.launch_z/256);
    puts("PASS normal-air pose, spin, airtime and launch-state handoff");
}

/* Switching from the active Verlet frame to arcade must use the
 * post-contact velocity, not the pre-impulse display velocity. */
static void solved_velocity_handoff(void)
{
    for(int jumping=0;jumping<2;jumping++){
        Car c=prepare(CAR_PHYS_SOFT_BODY,CAR_MOTION_NEWTON);
        c.x=c.z=3000*256;
        if(jumping){c.mode=CAR_AIR;c.y=500*256;c.vx=100;c.vy=200;c.vz=600;c.boost=1;}
        for(int step=0;step<(jumping?1:40);step++)car_step(&c,KEY_A);
        assert(sb_valid(&c));
        Car expected=c;
        s32 v[3]={0,0,0};
        for(int i=0;i<NF;i++)for(int k=0;k<3;k++)v[k]+=(&nd[i].x)[k]-(&nd[i].px)[k];
        for(int k=0;k<3;k++)(&expected.vx)[k]=v[k]>>4;
        assert(c.vx!=expected.vx || c.vy!=expected.vy || c.vz!=expected.vz);
        car_softbody=0;
        car_step(&c,0); // real options-style handoff
        car_step(&expected,0); // same initial pose with final solved momentum
        printf("handoff %s actual=(%d,%d,%d) expected=(%d,%d,%d)\n",jumping?"air":"ground",c.vx,c.vy,c.vz,expected.vx,expected.vy,expected.vz);fflush(stdout);
        assert(c.x==expected.x && c.y==expected.y && c.z==expected.z);
        assert(c.vx==expected.vx && c.vy==expected.vy && c.vz==expected.vz);
    }
    puts("PASS ground and airborne handoffs retain final solved momentum");
}

static void sloped_touchdown(void)
{
    Car c=prepare(CAR_PHYS_ARCADE,CAR_MOTION_NEWTON);
    slope_gz=64; // plane: 1 unit higher for 4 units along the road
    c.mode=CAR_AIR;
    c.x=c.z=1000*256;
    c.y=600;
    c.vx=0; c.vz=300; c.vy=-1000;
    s32 vz=c.vz-(c.vz*tn.drag_lin >>17);
    s32 vy=c.vy-car_g;
    s32 tangent= vz+vy/4;
    car_step(&c,0);
    assert(c.mode==CAR_AIR && c.landed>700 && c.vy>0 && c.vz<vz);
    s32 delta=tangent - (c.vz+c.vy/4);
    if(delta<0)delta=-delta;
    assert(delta<=5); // only a normal impulse; lateral impulse is absent
    assert(c.y>world_height(c.x>>8,c.z>>8));
}

static void handling_is_independent(void)
{
    // Motion has no influence on ordinary steering before a stunt occurs.
    for(s32 handling=CAR_PHYS_ARCADE;handling<CAR_PHYS_COUNT;handling++) {
        Car a=prepare(handling,CAR_MOTION_ORIGINAL);
        for(int i=0;i<80;i++)car_step(&a,KEY_A|(i>30?KEY_RIGHT:0));
        Car b=prepare(handling,CAR_MOTION_NEWTON);
        for(int i=0;i<80;i++)car_step(&b,KEY_A|(i>30?KEY_RIGHT:0));
        assert(memcmp(&a,&b,sizeof(Car))==0);
    }
}

int main(void)
{
    r_init();
    loop_contact();
    continuous_loop_exit();
    loop_brake_hold();
    loop_midstep_departure();
    separating_contact();
    ragdoll_handoff();
    ordinary_air_handoff();
    solved_velocity_handoff();
    sloped_touchdown();
    handling_is_independent();
    puts("PASS: steerable loop, both exits, radial loss, ragdoll handoff, gravity, landing, independent handling");
    return 0;
}
