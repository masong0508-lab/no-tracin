/* Compare every placed near/far face with the old runtime classification. */
#include <assert.h>
#include <stdio.h>
#include "../src/rd_surface.c"
static u8 expected(s32 slot,s32 i,s32 distant,s32 j){
    const RdSceneInstance *o=rd_scenes[slot]+i;
    const RdModelFace*f=(distant?o->far_f:o->f)+j;
    const Sh2Vertex*v=distant?o->far_v:o->v;
    u8 header=0;
    if(rd_scene_flags[slot][i]&(2|16|32)){
        s32 y0=v[f->ix[0]].y,y1=y0,x0=v[f->ix[0]].x,x1=x0,z0=v[f->ix[0]].z,z1=z0;
        for(s32 k=1;k<f->n;k++){const Sh2Vertex*q=v+f->ix[k];y0=rd_min(y0,q->y);y1=rd_max(y1,q->y);x0=rd_min(x0,q->x);x1=rd_max(x1,q->x);z0=rd_min(z0,q->z);z1=rd_max(z1,q->z);}
        if(y1-y0<=8&&rd_max(x1-x0,z1-z0)>=100)header=4;
    }
    for(s32 k=rd_cover_off[slot][i];k<rd_cover_off[slot][i+1];k++)if(rd_cover_ref[slot][k].face==j)header|=1;
    return header;
}
int main(void){
#ifndef RD_RENDER_METADATA_AVAILABLE
    puts("FAIL: original renderer recalculates face classification and scans coverage every frame");return 1;
#else
    unsigned total=0,depth=0,cover=0;
    for(s32 slot=0;slot<3;slot++)for(s32 i=0;i<rd_scene_counts[slot];i++)for(s32 d=0;d<2;d++){
        const RdSceneInstance*o=rd_scenes[slot]+i;
        const u8 *flags=rd_render_flags(slot,i,d);
        for(s32 j=0;j<(d?o->far_nf:o->nf);j++){
            assert(flags[j]==expected(slot,i,d,j));total++;depth+=!!(flags[j]&4);cover+=!!(flags[j]&1);
        }
    }
    printf("PASS: %u near/far face classifications, %u depth flags, %u coverage flags exactly match old renderer\n",total,depth,cover);return 0;
#endif
}
