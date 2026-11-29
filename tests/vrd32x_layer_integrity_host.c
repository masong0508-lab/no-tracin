/* Check the production road-height sampler against the two actual decks.
 * Owner-private tables required. No donor bytes added to source. */
#include <stdio.h>
#include <assert.h>
#include "../src/vrd32x_study.c"
static s32 absheight(s32 v){return v<0?-v:v;}
static s32 deck(u32 a,u32 b,u32 c,u32 d,int upper,int fx,int fz){
    if(upper){a>>=16;b>>=16;c>>=16;d>>=16;}
    else {a&=65535;b&=65535;c&=65535;d&=65535;}
    if(a==65535)return -1;
    if(b==65535||c==65535||d==65535)return a*256;
    return (s32)(a*(16-fx)*(16-fz)+b*fx*(16-fz)+c*(16-fx)*fz+d*fx*fz);
}
int main(void){
    /* Known full-deck overlap from the verified input; old interpolation
     * synthesized a third surface at 111 units between 73 and 149.5. */
    s32 fixed=vrd32x_road_height_near(3,7960,6632,28481);
    if(fixed!=38272){fprintf(stderr,"FAIL mixed bridge deck: got %d, expected 38272 (lower 18688)\n",fixed);return 1;}
    unsigned checks=0,paired=0;
    for(int tile=0;tile<4096;tile++){
        u32 off=halo_index_3[tile];if(!off)continue;
        for(int row=0;row<16;row++)for(int col=0;col<16;col++){
            const u32 *p=halo_height_3+off+row*17+col;
            if((p[0]&65535)==65535||(p[0]>>16)==65535)continue;
            paired++;
            for(int fz=0;fz<16;fz+=3)for(int fx=0;fx<16;fx+=3){
                u32 b=fx?p[1]:p[0],c=fz?p[17]:p[0],d=fx&&fz?p[18]:fx?b:c;
                s32 lo=deck(p[0],b,c,d,0,fx,fz),hi=deck(p[0],b,c,d,1,fx,fz);
                s32 x=(tile&63)*256+col*16+fx,z=(tile>>6)*256+row*16+fz;
                s32 refs[]={lo,hi,(lo+hi)/2,(lo+hi)/2-128,(lo+hi)/2+128};
                for(unsigned i=0;i<sizeof(refs)/sizeof(*refs);i++){
                    s32 ref=refs[i],expected=absheight(hi-ref)<absheight(lo-ref)?hi:lo;
                    s32 got=vrd32x_road_height_near(3,x,z,ref);
                    if(got!=expected){fprintf(stderr,"FAIL at %d,%d reference %d: got %d, wanted %d (normal=%d alternate=%d)\n",x,z,ref,got,expected,lo,hi);return 1;}checks++;
                }
            }
        }
    }
    assert(paired>300&&checks>50000);
    printf("PASS %u paired-deck patches, %u single-deck height checks\n",paired,checks);
    return 0;
}
