/* Exercise the production candidate filter and compare full contact outputs. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
#ifndef RD_CONTACT_FINE_AVAILABLE
/* Before the filter exists, use the parent's actual candidate selection. */
typedef int RdFineGrid;
static const RdFineGrid rd_fine_0[3]={0},rd_fine_1[3]={0};
static void rd_contact_candidates(const RdMap*m,const RdFineGrid*f,s32 cell,s32 x,s32 z,s32 x0,s32 z0,s32 x1,s32 z1,const u16**ids,s32*count){(void)f;(void)x;(void)z;(void)x0;(void)z0;(void)x1;(void)z1;*ids=m->ids+m->offset[cell];*count=m->offset[cell+1]-m->offset[cell];}
static s32 rd_contact_indexed(const RdMap*m,const RdContactAux*a,const RdFineGrid*f,const s32*p,const s32*pr,s32 r,s32*n,s32*pen,s32*dr){(void)f;return rd_contact_core(m,a,p,pr,r,n,pen,dr);}
#endif
static u32 rng=0x375ab9ef;
static s32 rnd(s32 n){rng=rng*1664525u+1013904223u;return (rng>>8)%(u32)n;}
int main(void){
    unsigned long old=0,new=0,queries=0,fallback=0;
    for(int solid=0;solid<2;solid++)for(int slot=0;slot<3;slot++){
        const RdMap*m=solid?rd_solid_maps+slot:rd_maps+slot;
        const RdFineGrid*f=solid?rd_fine_1+slot:rd_fine_0+slot;
        const RdContactAux*a=solid?rd_solid_aux[slot]:rd_contact_aux[slot];
        for(int c=0;c<4096;c++){
            if(m->offset[c]==m->offset[c+1])continue;
            for(int j=0;j<16;j++){
                s32 x=(c&63)*256+(j&3)*64+32,z=(c>>6)*256+(j>>2)*64+32;
                const u16*ids;s32 count;
                rd_contact_candidates(m,f,c,x,z,x-10,z-10,x+10,z+10,&ids,&count);
                old+=m->offset[c+1]-m->offset[c];new+=count;
                assert(count<=m->offset[c+1]-m->offset[c]);
                // Verify actual membership for every retained/intersecting face.
                int k=0;for(int h=m->offset[c];h<m->offset[c+1];h++){
                    s32 id=m->ids[h];const RdTri*t=m->t+id;
                    if(k<count&&ids[k]==id){k++;continue;}
                    s32 floor=(cut(m,c)?0:m->floor)*256;
                    assert((m->cuts&&t->ymin==t->ymax&&t->ymin*256==floor&&t->n[1]==16384)||!bounds_overlap_precomputed(a+id,x-10,z-10,x+10,z+10));
                }assert(k==count);
                rd_contact_candidates(m,f,c,x,z,x-100,z-100,x+100,z+100,&ids,&count);
                assert(count==m->offset[c+1]-m->offset[c]);fallback++;
            }
        }
        for(int i=0;i<m->count;i++)for(int j=0;j<48;j++){
            const RdTri*t=m->t+i;s32 p[3],pr[3];
            for(int k=0;k<3;k++){p[k]=(t->p[k]+t->p[3+k]+t->p[6+k])*256/3+(rnd(12001)-6000);pr[k]=p[k]+rnd(j%4?5001:50001)-(j%4?2500:25000);}
            s32 n0[3]={0},n1[3]={0},d0,d1,s0,s1,r=(4+rnd(7))*256;
            s32 h0=rd_contact_core(m,a,p,pr,r,n0,&d0,&s0),h1=rd_contact_indexed(m,a,f,p,pr,r,n1,&d1,&s1);
            assert(h0==h1&&d0==d1&&s0==s1);if(h0)for(int k=0;k<3;k++)assert(n0[k]==n1[k]);queries++;
        }
    }
    printf("%lu -> %lu candidate visits; %lu equivalent contact queries; %lu long-sweep fallback checks\n",old,new,queries,fallback);
    return new*2>=old;
}
