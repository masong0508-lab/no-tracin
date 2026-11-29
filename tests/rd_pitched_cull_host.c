/* Audit actual source road triangles and original scenery polygons in camera space. */
#include <assert.h>
#include <stdio.h>
#include "rd_surface.c"
#include "vrd32x_group_cull.h"
#include "sintab.h"
#include <math.h>
s32 isin(s32 a){return (s32)round(sin((a&1023)*6.283185307179586/1024)*16384);}
s32 icos(s32 a){return isin(a+256);}
s32 cam_x,cam_y,cam_z,cy_cos,cy_sin,cp_cos,cp_sin,r_far;
static unsigned rng=0xa419c0f3u;
static int rnd(int a,int b){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return a+(int)(rng%(unsigned)(b-a+1));}
static int face(const s16 p[][3],int n,int cx,int cy,int cz,int cc,int cs,int pc,int ps,int far){
    unsigned mask=31;int minz=2147483647;
    for(int k=0;k<n;k++){
        int dx=p[k][0]-cx,dy=p[k][1]-cy,dz=p[k][2]-cz,z1=(dx*cs+dz*cc)>>14;
        int x=(dx*cc-dz*cs)>>14,y=(dy*pc+z1*ps)>>14,z=(z1*pc-dy*ps)>>14;
        unsigned out=(z<24?1:0)|(x*5 < -z*4?2:0)|(x*5 > z*4?4:0)|(y*15 < -z*8?8:0)|(y*15 > z*8?16:0);
        mask&=out;if(z<minz)minz=z;
    }return !mask && minz<=far;
}
int main(void){
    unsigned road_tests=0,scene_tests=0,old_road=0,new_road=0,old_scene=0,new_scene=0,old_keep=0,new_keep=0;
    for(int slot=0;slot<3;slot++)for(int k=0;k<400;k++){
        const RdTri*t0=rd_maps[slot].t+rnd(0,rd_maps[slot].count-1);
        int cx=t0->p[0]+rnd(-600,600),cy=t0->p[1]+rnd(20,450),cz=t0->p[2]+rnd(-600,600);
        int yaw=rnd(0,1023),pitch=rnd(-200,220),cc=icos(yaw),cs=isin(yaw),pc=icos(pitch),ps=isin(pitch),far=rnd(400,2400);
        cam_x=cx;cam_y=cy;cam_z=cz;cy_cos=cc;cy_sin=cs;cp_cos=pc;cp_sin=ps;r_far=far;
        for(int i=0;i<rd_maps[slot].count;i++){
            const RdTri*t=rd_maps[slot].t+i;const RdBounds*b=rd_bounds[slot]+i;
            int old=vrd32x_group_visible(b->x-cx,b->z-cz,b->radius,far,cc,cs);
#ifdef WITH_RD_PITCH_CULL
            int now=rd_road_visible(b,t);
#else
            int now=old;
#endif
            road_tests++;old_keep+=old;new_keep+=now;if(old&&now)continue;
            int vis=face((const s16(*)[3])t->p,3,cx,cy,cz,cc,cs,pc,ps,far);old_road+=!old&&vis;new_road+=!now&&vis;
        }
        for(int i=0;i<rd_scene_counts[slot];i++){
            const RdSceneInstance*o=rd_scenes[slot]+i;if(rd_scene_flags[slot][i]&8)continue;
            int old=vrd32x_group_visible(o->x-cx,o->z-cz,o->radius,far,cc,cs);
#ifdef WITH_RD_PITCH_CULL
            int now=rd_scene_visible(slot,i);
#else
            int now=old;
#endif
            scene_tests++;old_keep+=old;new_keep+=now;if(old&&now)continue;
            int vis=0;for(int lod=0;lod<2&&!vis;lod++){
                const Sh2Vertex*v=lod?o->far_v:o->v;const RdModelFace*f=lod?o->far_f:o->f;int nf=lod?o->far_nf:o->nf;
                for(int j=0;j<nf&&!vis;j++){
                    s16 p[4][3];for(int l=0;l<f[j].n;l++){const Sh2Vertex*q=v+f[j].ix[l];p[l][0]=q->x;p[l][1]=q->y;p[l][2]=q->z;}
                    vis=face(p,f[j].n,cx,cy,cz,cc,cs,pc,ps,far);
                }
            }old_scene+=!old&&vis;new_scene+=!now&&vis;
        }
    }
    printf("%u road and %u scene checks: old misses %u roads/%u scenery, new misses %u/%u; candidates %u -> %u\n",road_tests,scene_tests,old_road,old_scene,new_road,new_scene,old_keep,new_keep);fflush(stdout);
    return !(old_road>0 && old_scene>0 && new_road==0 && new_scene==0);
}
