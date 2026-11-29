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
// Classify each screen ray independently. Compact and legacy display modes
// sample a pixel pair at its left ray; full Remaster samples every pixel.
static int check_banked_horizon(int roll,int pitch,int mode,int compact,int dither){
    static u16 guarded[SCREEN_W*SCREEN_H/2+2];
    for(unsigned i=0;i<sizeof guarded/sizeof *guarded;i++)guarded[i]=0x55aa;
    target=guarded+1;
    half_lines=compact;
    r_style_set(mode,dither);
    cp_cos=icos(pitch);cp_sin=isin(pitch);
    bank_cos=icos(roll);bank_sin=isin(roll);
    draw_banked_backdrop();

    int right=-(cp_cos*bank_sin>>14),up=cp_cos*bank_cos>>14;
    int rows=compact?SCREEN_H/2:SCREEN_H;
    int bad=guarded[0]!=0x55aa;
    for(int row=0;row<rows;row++)for(int x=0;x<SCREEN_W;x++){
        int ray_x=mode==3 && !compact?x:x&~1;
        int y=compact?row*2:row;
        int sky=(ray_x-SCREEN_W/2)*right+(SCREEN_H/2-y)*up>=FOCAL*cp_sin;
        int ground=COLOR(M_ASPHALT,0)+(dither==2 && (x&1));
        int expected=sky?SKY_BASE+6:ground;
        int pixel=target[row*(SCREEN_W/2)+x/2]>>((x&1)*8)&255;
        bad+=pixel!=expected;
    }
    for(unsigned i=1+rows*(SCREEN_W/2);i<sizeof guarded/sizeof *guarded;i++)
        bad+=guarded[i]!=0x55aa;
    return bad;
}
int main(void){r_init();int bad=0,legacy=0,count=0;
    for(int l=-4;l<244;l+=3)for(int w=1;w<=17;w+=4){
        bad+=check(l,l+w,-1,4,3,0);legacy+=check(l,l+w,-1,4,0,0);count++;
    }
    printf("%d rectangle cases: remaster incorrect pixels=%d, legacy incorrect pixels=%d\n",count,bad,legacy);
    const int rolls[]={1,23,64,128,250,256,304,384,511,567,650,768,834,945,1023};
    const int pitches[]={0,31,131,256,416,512,521,735,893,1013};
    int remaster=0,paired=0;
    for(unsigned i=0;i<sizeof rolls/sizeof *rolls;i++)for(unsigned j=0;j<sizeof pitches/sizeof *pitches;j++){
        int dither=(i+2*j)%3;
        remaster+=check_banked_horizon(rolls[i],pitches[j],3,0,dither);
        paired+=check_banked_horizon(rolls[i],pitches[j],3,1,dither);
        int mode=(i+j)%3;
        paired+=check_banked_horizon(rolls[i],pitches[j],mode,mode<2 && (j&1),dither);
    }
    printf("Banked horizon incorrect pixels or guards: Remaster=%d, paired modes=%d\n",remaster,paired);
    return bad!=0||legacy!=0||remaster!=0||paired!=0;
}
