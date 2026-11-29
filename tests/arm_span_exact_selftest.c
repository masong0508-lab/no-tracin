/* Runs the linked ARM pixel-pair walkers against an independent reference.
 * Full, compact half-line, and alternating fine-dot phase. */
#include <stdint.h>
typedef uint32_t u32;typedef int32_t s32;typedef uint16_t u16;typedef int16_t s16;
extern void hspan_rows(volatile u16*,const s16*,s32,s32,s32,u32);
extern void hspan_rows_half(volatile u16*,const s16*,s32,s32,s32,u32);
extern void hspan_rows_fine(volatile u16*,const s16*,s32,s32,s32,u32);
extern void hspan_rows_pixel(volatile u16*,const s16*,s32,s32,s32,u32,s32);
volatile u32 span_test[4];
static u32 rng=0x981248ab;static u32 rnd(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
#define WORDS (8*120+4)
static u16 expected[WORDS];static s16 left[16];
int main(void){
 span_test[0]=1; *(volatile u16*)0x04000000=0x0404;
 volatile u16 *v=(volatile u16*)0x06000000;
 for(u32 i=0;i<10240;i++){
  int mode=i/2048,stride=mode==1?2:1,start=1+(i&1),rows=1+(rnd()&7);
  s32 x=((s32)(rnd()%1024)-392)*4096+(rnd()&4095),slope=((s32)(rnd()%257)-128)*1024;
  if((i&15)==0)x=((s32)(rnd()%64001)-32000)*4096;
  u32 a=rnd()&255,b=(mode==2||mode==4)?(rnd()&255):a,pair=(a|(b<<8))*0x10001u;
  for(int j=0;j<WORDS;j++)v[j]=expected[j]=0x55aa;
  for(int j=0;j<16;j++)left[j]=(s32)(rnd()%1024)-392;
  if((i&15)==1){for(int j=0;j<16;j++)left[j]=(s16)((s32)(rnd()%64001)-32000);}
  if((i&7)==0){for(int j=0;j<rows;j++)left[j*stride]=(s16)(((x+slope*j)>>12)+(s32)(i%11)-5);}
  u32 phase=pair;
  for(int j=0;j<rows;j++){
   s32 l=left[j*stride],r=(x+slope*j)>>12;if(l>r){s32 t=l;l=r;r=t;}
   if(l<0)l=0;if(r>=240)r=239;
   if(mode<3){l>>=1;r=(r>>1)+1;for(int k=l;k<r;k++)expected[start+j*120+k]=(u16)phase;}
   else for(int k=l;k<=r;k++){u16 *w=expected+start+j*120+(k>>1);u16 mask=255u<<((k&1)*8);*w=(*w&~mask)|(phase&mask);}
   if(mode==2||mode==4)phase=(phase>>8)|(phase<<24);
  }
  if(mode==1)hspan_rows_half(v+start,left,x,slope,rows,pair);
  else if(mode==2)hspan_rows_fine(v+start,left,x,slope,rows,pair);
  else if(mode>=3)hspan_rows_pixel(v+start,left,x,slope,rows,pair,mode==4);
  else hspan_rows(v+start,left,x,slope,rows,pair);
  for(int j=0;j<WORDS;j++)if(v[j]!=expected[j]){span_test[2]=i;span_test[3]=j;span_test[0]=0xe003;for(;;);}
  span_test[1]++;
 }
 span_test[0]=0x600d;for(;;);
}
