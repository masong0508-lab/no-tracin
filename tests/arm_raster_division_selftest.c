/* ARM7TDMI regression executed inside the real mGBA core. No guest writes
 * from the host: the ROM initializes its own vectors and reports results. */
#include <stdint.h>
typedef uint32_t u32;
typedef int32_t s32;
typedef uint16_t u16;
typedef int16_t s16;
extern void hspan_rows(volatile u16 *,const s16 *,s32,s32,s32,u32);
extern void hspan_rows_half(volatile u16 *,const s16 *,s32,s32,s32,u32);
volatile u32 arm_test[6]; /* status, unsigned, signed, raster, case, offset */
static u32 rng=0x5ad93401;
static u32 random_word(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
/* Independent restoring division, using the carry bit of a widened remainder. */
static u32 ref(u32 n,u32 d,u32 *rem){
 u32 q=0,r=0;
 for(int i=31;i>=0;i--){u32 carry=r>>31;r=(r<<1)|((n>>i)&1u);if(carry||r>=d){r-=d;q|=1u<<i;}}
 *rem=r;return q;
}
static __attribute__((noinline)) int div_unsigned(volatile u32 n,volatile u32 d){
 u32 r,q=ref(n,d,&r);return n/d==q && n%d==r;
}
static __attribute__((noinline)) int div_signed(volatile s32 n,volatile s32 d){
 u32 a=(u32)n,b=(u32)d,r; if(n<0)a=0u-a;if(d<0)b=0u-b;
 u32 q=ref(a,b,&r);if((n<0)!=(d<0))q=0u-q;if(n<0)r=0u-r;
 return (u32)(n/d)==q && (u32)(n%d)==r;
}
#define WORDS (16*120+4)
static u16 reference[WORDS];
static s16 left[16];
int main(void){
 arm_test[0]=1;
 for(u32 i=0;i<30000;i++){
  u32 n=random_word(),d=random_word();if(i%3==0)d&=65535;if(i%5==0)d&=255;if(i%13==0)d=1u<<(i%32);if(!d)d=1;
  if(!div_unsigned(n,d)){arm_test[4]=i;arm_test[0]=0xe001;for(;;);}
  arm_test[1]++;
  if(d==0xffffffffu&&n==0x80000000u)n++;
  if(!div_signed((s32)n,(s32)d)){arm_test[4]=i;arm_test[0]=0xe002;for(;;);}
  arm_test[2]++;
 }
 /* Mode 4 VRAM uses aligned halfword or word writes. Test both halfword
  * phases, clipped negative/positive endpoints, fractional slopes and all
  * row counts, with sentinel words before and after the visible target. */
 *(volatile u16*)0x04000000=0x0404;
 volatile u16 *v=(volatile u16*)0x06000000;
 for(u32 i=0;i<4096;i++){
  int stride=i<2048?1:2;
  int start=1+(i&1),rows=1+(random_word()&7);s32 x=(s32)(random_word()%512)-136;
  x=x*4096+(random_word()&4095);s32 slope=((s32)(random_word()%129)-64)*1024;
  u32 color=random_word()&255,pair=color*0x01010101u;
  for(int j=0;j<WORDS;j++)v[j]=reference[j]=0x55aa;
  for(int j=0;j<16;j++)left[j]=(s32)(random_word()%512)-136;
  for(int j=0;j<rows;j++){
   s32 a=left[j*stride],b=(x+slope*j)>>12;if(a>b){s32 t=a;a=b;b=t;}
   if(a<0)a=0;if(b>=240)b=239;a>>=1;b=(b>>1)+1;
   for(int k=a;k<b;k++)reference[start+j*120+k]=(u16)pair;
  }
  if(stride==2)hspan_rows_half(v+start,left,x,slope,rows,pair);
  else hspan_rows(v+start,left,x,slope,rows,pair);
  for(int j=0;j<WORDS;j++)if(v[j]!=reference[j]){arm_test[4]=i;arm_test[5]=j;arm_test[0]=0xe003;for(;;);}
  arm_test[3]++;
 }
 arm_test[0]=0x600d;for(;;);
}
