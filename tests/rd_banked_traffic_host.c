/* A visible traffic car on a grade or bank must collide in its own frame. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 isin(s32 a){return (s32)round(sin((a&1023)*6.283185307179586/1024)*16384);}
s32 icos(s32 a){return isin(a+256);}
static void world(const RdTrafficState*s,const double *l,s32*p){
    double yaw=s->yaw*6.283185307179586/1024, pitch=s->pitch*6.283185307179586/1024, bank=s->bank*6.283185307179586/1024;
    double sn=sin(yaw),cs=cos(yaw),ps=sin(pitch),pc=cos(pitch),bs=sin(bank),bc=cos(bank);
    double R[]={cs*bc-sn*ps*bs,pc*bs,-sn*bc-cs*ps*bs},U[]={-sn*ps*bc-cs*bs,pc*bc,-cs*ps*bc+sn*bs},F[]={sn*pc,ps,cs*pc};
    for(int k=0;k<3;k++)p[k]=(&s->x)[k]+(s32)round(R[k]*l[0]+U[k]*l[1]+F[k]*l[2]);
}
int main(void){
    rd_scene_enabled=1;rd_practice=0;rd_traffic_begin(0,1);rd_traffic_active_count=1;
    RdTrafficState*s=rd_traffic_state;s->model=1;s->x=s->z=1000*256;s->y=200*256;
    int fail=0,checks=0;const RdTrafficModel*m=rd_traffic_models;
    for(int yaw=0;yaw<1024;yaw+=128)for(int pitch=-128;pitch<=128;pitch+=64)for(int bank=-96;bank<=96;bank+=48){
        s->yaw=yaw;s->pitch=pitch;s->bank=bank;s->sn=isin(yaw);s->cs=icos(yaw);
        double center[]={0,(m->bounds[1]+m->bounds[4])*64.0,0};
        for(int axis=0;axis<3;axis+=2){
            double a[3]={center[0],center[1],center[2]},b[3]={center[0],center[1],center[2]};
            a[axis]=(m->bounds[axis]*128)-15*256;b[axis]=(m->bounds[axis+3]*128)+15*256;
            s32 p[3],q[3],n[3]={0},pen=0;world(s,a,p);world(s,b,q);
            double d[3]={0};d[axis]=-16384;s32 expected[3];world(s,d,expected);
            int hit=rd_traffic_contact(0,q,p,4*256,n,&pen);checks++;
            int bad=!hit||pen<=0;for(int k=0;k<3;k++)bad|=abs32(n[k]-(expected[k]-(&s->x)[k]))>12;
            fail+=bad;
            // A parallel sweep above the actual roof must not collide.
            a[1]=b[1]=m->bounds[4]*128+8*256;world(s,a,p);world(s,b,q);pen=0;checks++;
            fail+=rd_traffic_contact(0,q,p,4*256,n,&pen)!=0;
        }
    }
    printf("%d/%d oriented sweep checks; %d mismatches\n",checks-fail,checks,fail);return fail!=0;
}
