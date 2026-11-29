/* Native 32X vehicle transforms: the camera translation and model offset
 * must be rounded together, not independently. Test the real render cache
 * against an independent fixed-point/double reference at source scale. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "render.c"
#include "vrd32x_vehicle.c"

static void check_pose(int kind,int rival,int depth,int frac,int angle,double *sum,unsigned *count){
    g_vrd_race_vehicle=kind;vrd32x_set_native_scale(1);
    cam_x=8192;cam_y=100;cam_z=8192;
    cy_cos=icos(angle);cy_sin=isin(angle);cp_cos=icos(27);cp_sin=isin(27);
    s32 m[9]={16384,0,0,0,16384,0,0,0,16384};
    s32 x=8192+43,y=123,z=8192+172;
    face_count=MAX_FACES; // isolate the production vertex preparation
    const VrdVehicleModel *model=&native_models[kind][rival<0?0:1+3*(rival&3)+(depth<0?0:depth>900?2:1)];
    if(frac)vrd32x_vehicle_draw_animated_q8(0,x*256+frac,y*256+frac,z*256+frac,m,rival,depth,0,0);
    else vrd32x_vehicle_draw_animated(0,x,y,z,m,rival,depth,0,0);
    for(int i=0;i<model->nv;i++){
        const Sh2Vertex *v=&model->v[i];
        double dx=x-cam_x+frac/256.0+v->x/128.0,dy=y-cam_y+frac/256.0+v->y/128.0,dz=z-cam_z+frac/256.0+v->z/128.0;
        double c=cy_cos/16384.0,s=cy_sin/16384.0,p=cp_cos/16384.0,q=cp_sin/16384.0;
        double z1=dx*s+dz*c;
        double expected[3]={dx*c-dz*s,dy*p+z1*q,z1*p-dy*q};
        for(int k=0;k<3;k++){
            double e=(&r_source_cache[i].x)[k]-expected[k];
            *sum+=e*e;(*count)++;
        }
    }
}
int main(void){
    double sum=0;unsigned count=0;
    for(int kind=0;kind<3;kind++)for(int angle=11;angle<1024;angle+=137){
        check_pose(kind,-1,0,0,angle,&sum,&count);
        for(int r=0;r<4;r++)for(int l=0;l<3;l++)check_pose(kind,r,l==0?-1:l==1?100:901,0,angle,&sum,&count);
    }
    double rms=sqrt(sum/count);printf("%u native pose components, RMS %.6f world units\n",count,rms);fflush(stdout);
    assert(rms<0.34);
    sum=0;count=0;
    for(int kind=0;kind<3;kind++)for(int angle=11;angle<1024;angle+=137)for(int frac=-192;frac<=192;frac+=64){
        check_pose(kind,-1,0,frac,angle,&sum,&count);
        for(int r=0;r<4;r++)for(int l=0;l<3;l++)check_pose(kind,r,l==0?-1:l==1?100:901,frac,angle,&sum,&count);
    }
    rms=sqrt(sum/count);printf("%u fractional native pose components, RMS %.6f world units\n",count,rms);assert(rms<0.34);
}
