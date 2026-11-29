/* Regression for a real source-face sweep that ends beyond its indexed cell. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}

// Use an independent double-precision nearest-segment calculation and sample
// Q4 world points. Reverse winding without moving vertex zero, so both
// queries still visit the same physical edge with the opposite direction.
static int check_edge(int length,int offset_q4,int lateral_q4,int diagonal){
    const int x=500,z=400,y=100;
    int dx=diagonal?length*3/5:length,dz=diagonal?length*4/5:0;
    double ux=(double)dx/length,uz=(double)dz/length;
    s32 pos[]={x*256+(s32)lround(offset_q4*ux-lateral_q4*uz)*16,(y+2)*256,
               z*256+(s32)lround(offset_q4*uz+lateral_q4*ux)*16};
    double wx=pos[0]/256.0-x,wz=pos[2]/256.0-z;
    double closest=fmax(0,fmin(length,wx*ux+wz*uz));
    double delta[]={wx-closest*ux,2,wz-closest*uz};
    double distance=sqrt(delta[0]*delta[0]+4+delta[2]*delta[2]);
    int expected=distance<5.0; // radius four and the existing one-unit halo
    static u16 offsets[4097],ids[]={0};
    int cell=cell_of(pos[0]>>8,pos[2]>>8);
    for(int i=0;i<4097;i++)offsets[i]=i>cell;
    s32 normals[2][3]={{0}},pens[2]={0};
    int failures=0;
    for(int rev=0;rev<2;rev++){
        RdTri tri={{x,y,z, x+dx,y,z+dz, x-(int)lround(200*uz),y,z+(int)lround(200*ux)},{0,-16384,0},0,y,y};
        if(rev){
            for(int k=0;k<3;k++){s16 tmp=tri.p[k+3];tri.p[k+3]=tri.p[k+6];tri.p[k+6]=tmp;}
            tri.n[1]=16384;
        }
        // Road semantics retain speculative touches within one unit.
        static u8 cuts[512];
        RdMap map={&tri,offsets,ids,cuts,1,0,0,0,0,0,0,0,0,0};
        s32 side=0;
        int hit=rd_contact_map(&map,pos,pos,4*256,normals[rev],&pens[rev],&side);
        if(hit!=expected){failures++;continue;}
        if(hit){
            for(int k=0;k<3;k++)
                failures+=fabs(normals[rev][k]/16384.0-delta[k]/distance)>.035;
            failures+=fabs(pens[rev]/256.0-fmax(0,4-distance))>.10;
        }
    }
    for(int k=0;k<3;k++)failures+=normals[0][k]!=normals[1][k];
    failures+=pens[0]!=pens[1];
    return failures;
}

int main(void){
    static const RdTri tri={{100,100,20,100,100,220,210,100,20},{0,16384,0},0,100,100};
    /* Face xmax=210; importer pads 40, so only cell 0 contains it. */
    static u16 off[4097],ids[]={0};
    for(int i=1;i<4097;i++)off[i]=1;
    RdMap m={&tri,off,ids,0,1,0,0,0,0,0,0,0,0,0};
    s32 prev[]={150*256,120*256,22*256},pos[]={260*256,95*256,22*256},n[3],pen,drive;
    int hit=rd_contact_map(&m,pos,prev,7*256,n,&pen,&drive);
    printf("cross-cell source face: hit=%d pen=%d\n",hit,pen);fflush(stdout);
    assert(hit&&n[1]==16384&&pen==12*256);
    /* Reversing the same path does not turn the ramp into an invisible rail. */
    assert(!rd_contact_map(&m,prev,pos,7*256,n,&pen,&drive));
    /* A fast node can finish farther than the old 25-unit penetration
     * cutoff. Still catch a real crossing of a finite elevated face. */
    prev[0]=pos[0]=150*256;prev[1]=170*256;pos[1]=55*256;
    prev[2]=pos[2]=40*256;
    hit=rd_contact_map(&m,pos,prev,7*256,n,&pen,&drive);
    printf("deep source-face crossing: hit=%d pen=%d\n",hit,pen);fflush(stdout);
    assert(hit&&n[1]==16384&&pen==52*256&&drive);
    /* Same depth but the crossing is outside the finite triangle. */
    prev[0]=pos[0]=240*256;
    assert(!rd_contact_map(&m,pos,prev,7*256,n,&pen,&drive));
    /* A node moving on the other side does not get pulled through. */
    prev[0]=pos[0]=150*256;prev[1]=75*256;
    assert(!rd_contact_map(&m,pos,prev,7*256,n,&pen,&drive));
    int failures=0,checks=0;
    const int lengths[]={300,625,6000};
    for(int j=0;j<3;j++)for(int diag=0;diag<2;diag++){
        // Q4 positions select nonintegral projection fractions independently
        // of the native segment sampler. Length 6000 exercises wide geometry.
        for(int offset=85;offset<4000;offset+=43){checks++;failures+=check_edge(lengths[j],offset,-48,diag);}
        checks+=2;failures+=check_edge(lengths[j],-16,-48,diag);
        failures+=check_edge(lengths[j],83,-96,diag);
    }
    for(int diag=0;diag<2;diag++){checks++;failures+=check_edge(300,300*16+16,-48,diag);}
    printf("Finite edges: %d analytic samples in both windings, %d violations\n",checks,failures);
    if(failures)return 1;
    puts("PASS: bounded source sweeps and deep finite-face crossings");return 0;
}
