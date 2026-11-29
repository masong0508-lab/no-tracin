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

// Exercise all six faces from outside and from an already-embedded node.
// The double-precision transform is independent of the production Q14 basis.
static int face_pair(const RdTrafficState *s,const RdTrafficModel *m,int axis,int sign){
    const int radius=4*256;
    double q[3],p[3],unit[3]={0};
    for(int k=0;k<3;k++)q[k]=p[k]=(m->bounds[k]+m->bounds[k+3])*64.0;
    int boundary=m->bounds[axis+(sign>0?3:0)]*128+sign*radius;
    p[axis]=boundary+sign*256;q[axis]=boundary-sign*256;unit[axis]=sign*16384;
    s32 from[3],to[3],expected[3],entry[3],settled[3],entry_pen=0,settled_pen=0;
    world(s,p,from);world(s,q,to);world(s,unit,expected);
    if(!rd_traffic_contact(0,to,from,radius,entry,&entry_pen) ||
       !rd_traffic_contact(0,to,to,radius,settled,&settled_pen))return 1;
    for(int k=0;k<3;k++)
        if(entry[k]!=settled[k]||abs32(entry[k]-(expected[k]-(&s->x)[k]))>12)return 1;
    return entry_pen!=settled_pen||abs32(entry_pen-256)>32;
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
        for(int axis=0;axis<3;axis++)for(int sign=-1;sign<=1;sign+=2){
            fail+=face_pair(s,m,axis,sign);checks++;
        }
    }
    // At equal distances from the negative X and positive Y faces, preserve
    // the original lateral tie ordering. Moving one Q8 unit up selects Y.
    s->yaw=s->pitch=s->bank=s->sn=0;s->cs=16384;
    s32 radius=4*256,n[3],pen=0;
    s32 p[]={s->x+m->bounds[0]*128-radius+256,s->y+m->bounds[4]*128+radius-256,s->z};
    fail+=!rd_traffic_contact(0,p,p,radius,n,&pen)||n[0]!=-16384||pen!=256;checks++;
    p[1]++;pen=0;
    fail+=!rd_traffic_contact(0,p,p,radius,n,&pen)||n[1]!=16384||pen!=255;checks++;
    printf("%d/%d oriented traffic checks; %d mismatches\n",checks-fail,checks,fail);return fail!=0;
}
