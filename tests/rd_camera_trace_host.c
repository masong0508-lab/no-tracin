/* Real camera transform, eye position, and banked sky/ground raster. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "render.c"
#include "cockpit_camera.h"
static const s16 test_cow_placements[][4]={{0,100,20,300},{1,-40,80,-100}};
#define RD_COW_PLACEMENTS test_cow_placements
#include "rd_cow_trigger.h"
#include "sim_clock.h"
void hspan(volatile u16 *p,s32 count,u32 value){assert(count>=0);while(count--)*p++=(u16)value;}
static void setcam(const Camera *cam){cam_x=cam->x;cam_y=cam->y;cam_z=cam->z;cy_cos=icos(cam->yaw);cy_sin=isin(cam->yaw);cp_cos=icos(cam->pitch);cp_sin=isin(cam->pitch);r_camera_roll=cam->roll&1023;bank_sin=isin(r_camera_roll);bank_cos=icos(r_camera_roll);}
int main(void){
    int count=0;
    for(int h=0;h<1024;h+=137)for(int p=-512;p<=512;p+=64)for(int r=-512;r<=512;r+=64){
        Car c={0}; c.x=8000*256;c.y=146*256;c.z=6000*256;c.heading=h*64;c.pitch=p*256;c.roll=r*256;
        Camera cam;cockpit_pose(&cam,&c,7,2,0,0);setcam(&cam);s32 m[9];car_pose_axes(&c,m);
        for(int j=0;j<3;j++){Vec3 v;r_xform_dir(m[3*j],m[3*j+1],m[3*j+2],&v);assert(abs(v.x-(j==0?16384:0))<=8);assert(abs(v.y-(j==1?16384:0))<=8);assert(abs(v.z-(j==2?16384:0))<=8);}
        for(int k=0;k<3;k++){int origin=k==0?8000:k==1?146:6000;int eye=k==0?cam.x:k==1?cam.y:cam.z;assert(abs((eye-origin)*16384-7*m[3+k]-2*m[6+k])<4*16384);}
        count++;
    }
    static u16 page[19202];target=page+1;page[0]=0x1234;page[19201]=0x4321;half_lines=0;
    Camera cam={0,0,0,0,0,256};setcam(&cam);draw_banked_backdrop();assert(page[1]==(u16)raster_pair(SKY_BASE+6));assert(page[120]==(u16)raster_pair(COLOR(ground_mat,0)));
    cam.roll=512;setcam(&cam);draw_banked_backdrop();assert(page[1]==(u16)raster_pair(COLOR(ground_mat,0)));assert(page[19200]==(u16)raster_pair(SKY_BASE+6));assert(page[0]==0x1234&&page[19201]==0x4321);
    assert(rd_cow_near(0,13,20,299,105));assert(!rd_cow_near(0,13,174,299,105));assert(!rd_cow_near(2,100,20,300,105));
    assert(rd_cow_mask(1,-40,80,-100,105)==2);
    for(int legacy=0;legacy<2;legacy++)for(int rd=0;rd<2;rd++){
        u32 period=sim_render_period(legacy,rd),steps=0,draws=0,last=0xffff0000u,now=last;
        for(int j=0;j<600;j++){now+=SIM_STEP_CYCLES;steps++;if(sim_render_due(now,last,period)){draws++;last=now;}}
        assert(steps==600);assert(draws==(!legacy?600:rd?50:120));
    }
    printf("PASS %d cockpit inverse poses, upside-down/sideways backdrop, cow proximity and 4 independent render schedules\n",count);
}
