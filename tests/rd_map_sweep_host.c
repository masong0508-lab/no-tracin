/* Regression for a real source-face sweep that ends beyond its indexed cell. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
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
    puts("PASS: bounded source sweeps and deep finite-face crossings");return 0;
}
