#include <stdint.h>
typedef uint32_t u32;
volatile u32 sqrt_test[4];
#ifdef OLD_SQRT
// Identical to the previous linked C implementation, not the correctness oracle.
__attribute__((noinline,section(".iwram"))) int candidate(u32 v){
    u32 r=0,bit=v<(1u<<16)?(1u<<14):(1u<<30);
    if(v<(bit>>8))bit>>=8;if(v<(bit>>4))bit>>=4;
    if(v<(bit>>2))bit>>=2;if(v<bit)bit>>=2;
    while(bit){if(v>=r+bit){v-=r+bit;r=(r>>1)+bit;}else r>>=1;bit>>=2;}
    return r;
}
#else
extern int isqrt(u32);
#define candidate isqrt
#endif
static void check(u32 n){
    u32 root=candidate(n);
    if(root>65535u||root*root>n||(root<65535u&&(root+1)*(root+1)<=n)){
        sqrt_test[2]=n;sqrt_test[3]=root;sqrt_test[0]=0xe001;for(;;){}
    }
    sqrt_test[1]++;
}
int main(void){
    u32 rng=0xb6c20198u;sqrt_test[0]=1;
    for(u32 r=0;r<65536;r++){
        u32 sq=r*r;
        check(sq);check(sq?sq-1:0);check(sq+1);
        rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;check(rng);
    }
    sqrt_test[0]=0x600d;for(;;){}
}
