/* Real source geometry + independent synthetic fixtures. No emulator writes. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
static s32 dp(const s32 *a,const s16 *b){return (a[0]*b[0]+a[1]*b[1]+a[2]*b[2])>>14;}
static void sample(const RdTri *t,s32 *p,s32 d){for(s32 k=0;k<3;k++)p[k]=(t->p[k]+t->p[3+k]+t->p[6+k])*256/3+(t->n[k]*d>>6);}
// Independently classify every edge by incidence. A single use denotes
// the outside of the ribbon; cross-sections and diagonals are shared.
static int check_ribbon_topology(const RdMap *m){
    for(int i=0;i<m->count;i++)for(int e=0;e<3;e++){
        const s16 *a=m->t[i].p+3*e,*b=m->t[i].p+3*((e+1)%3);
        int shared=0;
        for(int j=0;j<m->count && !shared;j++)if(j!=i){
            int has_a=0,has_b=0;
            for(int k=0;k<3;k++){
                const s16 *p=m->t[j].p+3*k;
                has_a|=a[0]==p[0] && a[1]==p[1] && a[2]==p[2];
                has_b|=b[0]==p[0] && b[1]==p[1] && b[2]==p[2];
            }
            shared=has_a && has_b;
        }
        assert((!shared)==(e==(i&1)));
    }
    return 3*m->count;
}
// Select long, elevated, axis-aligned outer edges directly from the imported
// geometry. A probe beyond an open edge has an analytically zero normal
// component along it. Shared cross-sections and internal diagonals do not
// qualify for this check.
static int other_footprint(const RdMap *m,int id,const s32 *pos){
    for(int j=0;j<m->count;j++)if(j!=id){
        const RdTri *t=m->t+j;
        if(pos[1]+4*256<t->ymin*256 || pos[1]-4*256>t->ymax*256)continue;
        int x=pos[0]>>8,z=pos[2]>>8;
        if(bounds_overlap(t,x,z,x,z))return 1;
    }
    return 0;
}
static int indexed_edge_checks(int slot){
    const RdMap *m=rd_maps+slot;int count=0;
    for(int i=0;i<m->count;i++)for(int j=0;j<3;j++){
        const RdTri *t=m->t+i;const s16 *a=t->p+3*j,*b=t->p+3*((j+1)%3),*c=t->p+3*((j+2)%3);
        if(a[1]!=b[1] || a[1]<=m->floor+10)continue;
        int axis=a[0]==b[0]?2:0,lateral=2-axis;
        if(a[lateral]!=b[lateral] || abs32(a[axis]-b[axis])<=128 ||
           c[lateral]==a[lateral])continue;
        int outward=c[lateral]>a[lateral]?-1:1;
        s32 pos[]={a[0]*256,(a[1]+2)*256,a[2]*256};
        pos[lateral]+=3*outward*256;
        // Intentionally use a position between old interpolation samples.
        pos[axis]+=(b[axis]-a[axis])*119+128;
        if(other_footprint(m,i,pos))continue;
        s32 n[3],pen,side;
        assert(rd_contact(slot,pos,pos,4*256,n,&pen,&side));
        assert(abs32(n[axis])<600 && n[1]>8500 && n[lateral]*outward>12600);
        assert(abs32(pen-101)<26); // (4-sqrt(3^2+2^2))*256
        count++;
    }
    return count;
}
int main(void){
    // Place a downward, ceiling-height driving surface with a 3D grid.
    static const RdTri tri={{20,100,20,100,100,20,20,100,100},{0,-16384,0},0,100,100};
    static u16 off[4097],ids[1]={0};static u8 cuts[512];for(int i=1;i<4097;i++)off[i]=1;
    RdMap fixture={&tri,off,ids,cuts,1,0,0,0,0,0,0,0,0,0};
    s32 p[3],prev[3],n[3],pen,side;
    sample(&tri,p,5);sample(&tri,prev,12);
    assert(rd_contact_map(&fixture,p,prev,7*256,n,&pen,&side)&&n[1]==-16384&&pen==2*256&&side);
    sample(&tri,p,-5);sample(&tri,prev,-12);
    assert(rd_contact_map(&fixture,p,prev,7*256,n,&pen,&side)&&n[1]==16384&&pen==2*256&&!side);
    sample(&tri,p,-8);sample(&tri,prev,12);
    assert(rd_contact_map(&fixture,p,prev,7*256,n,&pen,&side)&&n[1]==-16384&&pen==15*256&&side);
    // Free departure beyond real edge and recontact from the driving side.
    p[0]=prev[0]=150*256;p[1]=prev[1]=95*256;p[2]=prev[2]=40*256;
    assert(!rd_contact_map(&fixture,p,prev,7*256,n,&pen,&side));
    p[0]=prev[0]=22*256;p[1]=95*256;prev[1]=80*256;p[2]=prev[2]=40*256;
    assert(rd_contact_map(&fixture,p,prev,7*256,n,&pen,&side)&&side&&n[1]==-16384);
    // Two layered vertical surfaces: a fast sphere crosses the first
    // before reaching the second. Final-centre nearest-face selection
    // incorrectly returned the farther wall. Test both submission orders.
    static const RdTri walls[2]={
        {{25,20,20,25,100,20,25,20,100},{16384,0,0},0,20,100},
        {{10,20,20,10,100,20,10,20,100},{16384,0,0},0,20,100}};
    static u16 pair[2]={0,1};fixture.t=walls;fixture.ids=pair;fixture.count=2;
    for(int i=1;i<4097;i++)off[i]=2;
    p[0]=6*256;prev[0]=40*256;p[1]=prev[1]=40*256;p[2]=prev[2]=40*256;
    for(int order=0;order<2;order++){
        pair[0]=order;pair[1]=1-order;
        assert(rd_contact_map(&fixture,p,prev,7*256,n,&pen,&side));
        assert(side&&n[0]==16384&&pen==26*256);
    }
    // A node already beneath the synthetic ground must not be teleported
    // upward when a coarse valley cutout ends. Falling through the floor
    // from above still resolves normally.
    fixture.count=0;fixture.floor=46;for(int i=1;i<4097;i++)off[i]=0;
    p[0]=prev[0]=40*256;p[2]=prev[2]=40*256;p[1]=prev[1]=0;
    assert(!rd_contact_map(&fixture,p,prev,7*256,n,&pen,&side));
    p[1]=50*256;prev[1]=60*256;
    assert(rd_contact_map(&fixture,p,prev,7*256,n,&pen,&side)&&side&&n[1]==16384&&pen==3*256);
    fixture.floor=0;fixture.count=1;fixture.ids=ids;
    int inverted=0,matched=0;
    // Real imported inverted faces. Verify each using its isolated original
    // triangle with the same collision routine, then full spatial index.
    for(int slot=0;slot<3;slot++){
        const RdMap *m=&rd_maps[slot];s32 x,y,z,h;rd_spawn(slot,&x,&y,&z,&h);
        assert(x>0&&x<16384&&z>0&&z<16384);
        for(int j=0;j<m->count;j++){
            const RdTri *t=m->t+j;if(t->n[1]>=0)continue;
            inverted++;fixture.t=t;sample(t,p,5);sample(t,prev,12);s32 cell=cell_of(p[0]>>8,p[2]>>8);for(int i=0;i<4097;i++)off[i]=i>cell;
            assert(rd_contact_map(&fixture,p,prev,7*256,n,&pen,&side)&&side&&dp(n,t->n)>14000);
            if(rd_contact(slot,p,prev,7*256,n,&pen,&side)&&side&&dp(n,t->n)>14000)matched++;
        }
    }
    int edges=0,topology=0;
    for(int slot=0;slot<3;slot++){
        topology+=check_ribbon_topology(rd_maps+slot);
        edges+=indexed_edge_checks(slot);
    }
    printf("PASS: %d triangle edges classified by independent adjacency\n",topology);
    assert(edges>0);printf("PASS: %d imported edge normals and penetrations\n",edges);
    assert(inverted==69);assert(matched==69);
    printf("PASS: 9 isolated 3D contact checks; %d/%d source inverted faces; %d/%d indexed scene contacts\n",inverted,inverted,matched,inverted);return 0;
}
