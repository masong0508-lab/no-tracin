/* Pixel-exact Remaster rendering: halfword VRAM writes must preserve the
 * neighbour outside each span. Legacy source modes retain paired edges. */
#include <stdint.h>
#include <stdio.h>
#include "render.c"
void hspan(volatile u16*p,s32 count,u32 pair){while(count-->0)*p++=(u16)pair;}
static u16 frame[SCREEN_W*SCREEN_H/2];
static int check(int l,int r,int top,int bottom,int mode,int dither){
    for(int i=0;i<SCREEN_W*SCREEN_H/2;i++)frame[i]=0x55aa;
    target=frame; r_style_set(mode,dither); half_lines=0;
    s16 x[4]={l,r,r,l}, y[4]={top,top,bottom,bottom};
    fill_poly(x,y,4,7);
    int bad=0;
    for(int iy=0;iy<SCREEN_H;iy++)for(int ix=0;ix<SCREEN_W;ix++){
        int inside=iy>=top&&iy<bottom&&ix>=(mode==3?l:l&~1)&&ix<=(mode==3?r:r|1);
        int want=inside?7:((ix&1)?0x55:0xaa);
        int got=(frame[iy*120+ix/2]>>((ix&1)*8))&255;
        if(got!=want)bad++;
    }
    return bad;
}
int main(void){r_init();int bad=0,legacy=0,count=0;
    for(int l=-4;l<244;l+=3)for(int w=1;w<=17;w+=4){
        bad+=check(l,l+w,-1,4,3,0);legacy+=check(l,l+w,-1,4,0,0);count++;
    }
    printf("%d rectangle cases: remaster incorrect pixels=%d, legacy incorrect pixels=%d\n",count,bad,legacy);
    return bad!=0||legacy!=0;
}
