/* Actual source scene rays, not a synthetic substitute for donor geometry. */
#include <assert.h>
#include <stdio.h>
#include "rd_surface.c"
static s32 brute(s32 slot,Vec3 a,Vec3 b){
    Vec3 d=rd_cam_sub(b,a);s32 best=1024,scale=1024;
    s32 reach=rd_max(abs32(d.x),rd_max(abs32(d.y),abs32(d.z)));
    if(!reach)return 1024;
    if(reach>1024){scale=1024*1024/reach;d.x=d.x*scale/1024;d.y=d.y*scale/1024;d.z=d.z*scale/1024;reach=1024;}
    for(s32 i=0;i<rd_scene_counts[slot];i++){
        const RdSceneInstance *o=rd_scenes[slot]+i;
        if((rd_scene_flags[slot][i]&8)||(o->model>=26&&o->model<=29)||(o->model>=48&&o->model<=50))continue;
        for(s32 j=0;j<o->nf;j++){
            const RdModelFace *f=o->f+j;Vec3 v[4];for(s32 k=0;k<f->n;k++){const Sh2Vertex *p=o->v+f->ix[k];v[k]=(Vec3){p->x,p->y,p->z};}
            best=rd_cam_triangle(a,d,v[0],v[1],v[2],best);if(f->n==4)best=rd_cam_triangle(a,d,v[0],v[2],v[3],best);
        }
    }
    return (best<1024?rd_max(0,best-(12*1024+reach-1)/reach):best)*scale/1024;
}
int main(void){
    rd_scene_enabled=1;
    /* The uncorrected reverse-chase eye in Super Stunt sees the green
       facade of model 99 at x=9340 instead of the source road. */
    Vec3 a={9258,12,11334},b={9384,56,11337},c=b;c.y+=64;
    s32 f=rd_camera_fraction(1,&a,&b),r=rd_camera_fraction(1,&a,&c);
    printf("Super Stunt obstructed eye: %d/1024; raised eye: %d/1024\n",f,r);assert(f<1024);assert(r==1024);
    Vec3 free={9200,100,11334};assert(rd_camera_fraction(1,&a,&free)==1024);
    rd_scene_enabled=0;assert(rd_camera_fraction(1,&a,&b)==1024);rd_scene_enabled=1;
    s32 checked=0,blocked=0;
    /* Compare conservative broad phase against every placed near face on
       representative actual road positions, four camera directions. */
    for(s32 slot=0;slot<3;slot++){
        // Check exact correspondence to every runtime near-model vertex.
        u8 seen[256]={0};const RdCamNode *tree=rd_camera_nodes[slot];
        for(s32 n=0;n<rd_camera_node_counts[slot];n++){
            const RdCamNode *node=tree+n;assert(node->escape>n && node->escape<=rd_camera_node_counts[slot]);
            if(node->instance==255){assert(node->escape>n+1);continue;}
            s32 i=node->instance;assert(i<rd_scene_counts[slot] && !seen[i]);seen[i]=1;
            assert(node->escape==n+1);
            const RdSceneInstance *o=rd_scenes[slot]+i;
            for(s32 k=0;k<o->nv;k++){const Sh2Vertex *v=o->v+k;
                assert(v->x>=node->b[0] && v->x<=node->b[3]);
                assert(v->y>=node->b[1] && v->y<=node->b[4]);
                assert(v->z>=node->b[2] && v->z<=node->b[5]);
            }
        }
        for(s32 i=0;i<rd_scene_counts[slot];i++){
            s32 model=rd_scenes[slot][i].model;
            assert(seen[i]==!((model>=26&&model<=29)||(model>=48&&model<=50)));
        }
        const RdMap *m=rd_maps+slot;
        for(s32 i=0;i<m->count;i+=4){const RdTri*t=m->t+i;
            Vec3 start={(t->p[0]+t->p[3]+t->p[6])/3,(t->p[1]+t->p[4]+t->p[7])/3+12,(t->p[2]+t->p[5]+t->p[8])/3};
            // Original cardinal tests, plus diagonal, steep, and bounded
            // long rays, including negative Y and outside-map coordinates.
            const s32 delta[][3]={{126,53,0},{-126,53,0},{0,53,126},{0,53,-126},
                {200,-80,200},{-200,150,200},{200,240,-200},{-200,50,-200},
                {900,180,350},{-1300,110,-700},{500,-220,-1100},{0,400,0}};
            for(s32 k=0;k<(s32)(sizeof(delta)/sizeof(delta[0]));k++){
                Vec3 eye={start.x+delta[k][0],start.y+delta[k][1],start.z+delta[k][2]};
                s32 actual=rd_camera_fraction(slot,&start,&eye),expected=brute(slot,start,eye);
                assert(actual==expected);checked++;blocked+=actual<1024;
            }
        }
    }
    printf("PASS %d source-scene rays match exhaustive face intersection; %d blocked\n",checked,blocked);return 0;
}
