/* Narrow ARMv4T functional ROM probe: no BIOS, IRQ, sound synthesis or cycle-
 * accurate PPU. Drives real linked ARM/Thumb instructions, immediate DMA,
 * memory bounds, simulated timers/VCOUNT and joypad. Not an emulator FPS test.
 * No guest memory pokes besides hardware key input and initial blank SRAM. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
typedef uint32_t U; typedef int32_t S;
static U r[16], pc, ins, mode=0x1f, irq_sp, sys_sp, keys, flags, thumb;
static uint64_t ticks, ops, dma_words;
static U stack_lo, stack_hi, min_sp, bss_end, ewram_end, frames_addr, race_addr, car_addr, track_addr, tracks_addr;
static U lowest_frame_sp, stage, target_frame;
static U game_step_hook,game_step_calls;
static U present_addr,world_addr,rd_map_addr,vrd_map_addr,opt_addr,motion_addr,range_addr;
static U crew_addr,crew_return,crew_phase_mask,crew_calls,crew_faces_addr,crew_face_calls,crew_last_phase,crew_pending,crew_pixel_mask,crew_max_pixels,crew_palette_addr,crew_class;
static U capture_mask;
static U rd_reset_addr,rd_reset_return,rd_reset_car,rd_reset_calls;
/* Exact source poses are private input, not embedded in the public probe. */
#if defined(__has_include)
#if __has_include("../PrivateBuildData/racedrivin_playable_start.h")
typedef int32_t s32;
typedef uint8_t u8;
#include "../PrivateBuildData/racedrivin_playable_start.h"
#define NT_PRIVATE_RD_STARTS 1
#endif
#endif
static U source_clock_addr,source_clock_storage,source_clock_return,source_clock_expected,source_clock_calls;
static uint64_t crew_first_tick,crew_final_tick;
static U world_return,world_completed;static uint64_t world_start,world_ops;
static uint64_t last_frame_completed,active_sum,active_max;
static U raster_addr,raster_return,raster_faces,raster_heads,raster_count,raster_target,raster_half,raster_style,raster_dither;
static U raster_pre,raster_count_at_entry,raster_input,raster_range,raster_mode,raster_page;
static uint64_t raster_start;static int raster_enabled;
static U active_frames,world_calls,map_calls,map_return,map_completed;
static uint64_t map_begin,map_ops,map_max;
static U envaddr(const char *name){const char *s=getenv(name);return s?(U)strtoul(s,0,0):0;}
static unsigned char ew[0x40000],iw[0x8000],io[0x400],pal[0x400],vr[0x18000],oam[0x400],sram[0x10000],*rom;
static size_t rom_size;
static int started, have_stack, dma_busy;
#define N 0x80000000u
#define Z 0x40000000u
#define C 0x20000000u
#define V 0x10000000u
static void die(const char *why,U a){fprintf(stderr,"FAIL %s address=%08x pc=%08x ins=%08x thumb=%u SP=%08x ops=%" PRIu64 " stage=%u target_frame=%u\n",why,a,pc,ins,thumb,r[13],ops,stage,target_frame);exit(2);}
static const U *rd_expected_start(U slot){
#ifdef NT_PRIVATE_RD_STARTS
    if(slot>=3)die("invalid RD start fixture slot",slot);
    return (const U *)rd_playable_start_q8[slot];
#else
    die("private Race Drivin start fixture required",slot);
    return NULL;
#endif
}
static U le(const unsigned char *p,int n){U v=0;for(int i=0;i<n;i++)v|=(U)p[i]<<(i*8);return v;}
static void put(unsigned char *p,U v,int n){for(int i=0;i<n;i++)p[i]=v>>(i*8);}
static unsigned char *ptr(U a,int n,int w){U off=a&0xffffff;unsigned char *p=0;size_t len=0;switch(a>>24){case 2:p=ew;len=sizeof ew;break;case 3:p=iw;len=sizeof iw;break;case 4:p=io;len=sizeof io;break;case 5:p=pal;len=sizeof pal;break;case 6:p=vr;len=sizeof vr;break;case 7:p=oam;len=sizeof oam;break;case 8:case 9:case 10:case 11:case 12:case 13:if(w)die("ROM write",a);p=rom;len=rom_size;off=a&0x1ffffff;break;case 14:p=sram;len=sizeof sram;break;default:die(w?"unmapped write":"unmapped read",a);}if((uint64_t)off+n>len)die(w?"region write overflow":"region read overflow",a);
if(w && started && (a>>24)==2 && a+n>ewram_end && !(stack_lo>=0x02000000 && stack_lo<0x03000000 && a>=stack_lo && a+n<=stack_hi))die("write past allocated EWRAM",a);
if(w && started && (a>>24)==3 && a+n>bss_end && !(stack_lo>=0x03000000 && a>=stack_lo && a+n<=stack_hi))die("write past allocated IWRAM",a);
return p+off;}
static U rr(U x,unsigned n){n&=31;return n?(x>>n)|(x<<(32-n)):x;}
static U readmem(U a,int n){if(a>=0x04000000 && a<0x04000400){put(io+6,(U)((ticks/1232)%228),2);put(io+0x100,(U)ticks,2);put(io+0x104,(U)(ticks>>16),2);put(io+0x108,(U)ticks,2);put(io+0x10c,(U)(ticks>>16),2);put(io+0x130,(~keys)&0x3ff,2);}if(n==4){return rr(le(ptr(a&~3u,4,0),4),(a&3)*8);}if(n==2){U v=le(ptr(a&~1u,2,0),2);return a&1?rr(v,8):v;}return le(ptr(a,1,0),1);}
static void crew_frame(void);
static void write_mem(U a,U v,int n){if(n==4)a&=~3u;if(n==2)a&=~1u;
if(n==1 && (a>>24)==6){a&=~1u;v=(v&255)*257;n=2;} /* VRAM byte writes replicate */
if(n==1 && (a>>24)==5){a&=~1u;v=(v&255)*257;n=2;}
if(n==1 && (a>>24)==7)return; /* OAM ignores byte writes */
put(ptr(a,n,1),v,n);
if(a==frames_addr && n==4){last_frame_completed=ops;if(crew_pending && crew_palette_addr)crew_frame();}
if(!dma_busy && a<=0x040000df && a+n>0x040000de && (le(io+0xde,2)&0x8000)){
 U ctl=le(io+0xdc,4),src=le(io+0xd4,4),dst=le(io+0xd8,4),count=ctl&0xffff;int width=(ctl&(1u<<26))?4:2;U sm=(ctl>>23)&3,dm=(ctl>>21)&3;
 if((ctl>>28)&3 || sm==3 || dm==3)die("unsupported DMA mode",ctl);
 if(!count)count=65536;
 src&=~(U)(width-1);dst&=~(U)(width-1);dma_busy=1;
 for(U i=0;i<count;i++){write_mem(dst,readmem(src,width),width);if(sm==0)src+=width;else if(sm==1)src-=width;if(dm==0)dst+=width;else if(dm==1)dst-=width;}
 dma_words+=count;ticks+=(uint64_t)count*2;put(io+0xde,ctl>>16&0x7fff,2);dma_busy=0;
}}
static U get(unsigned i){return i==15?pc+(thumb?4:8):r[i];}
static void jump(U a,int exchange){if(exchange)thumb=a&1;pc=a&~(thumb?1u:3u);}
static void setreg(unsigned i,U val){if(i==15)jump(val,0);else r[i]=val;}
static void nz(U v){flags=(flags&(C|V))|(v&N)|(v?0:Z);}
static void carry(int b){flags=(flags&~C)|(b?C:0);}
static U add(U a,U b,int ci,int s){uint64_t w=(uint64_t)a+b+ci;U out=w;if(s){flags=(out&N)|(out?0:Z)|(w>>32?C:0)|((~(a^b)&(a^out)&N)?V:0);}return out;}
static U sub(U a,U b,int borrow,int s){uint64_t y=(uint64_t)b+borrow;U out=a-y;if(s){flags=(out&N)|(out?0:Z)|((uint64_t)a>=y?C:0)|(((a^b)&(a^out)&N)?V:0);}return out;}
static U shift(U x,int kind,unsigned amt,int byreg,int *co){*co=!!(flags&C);if(byreg&&!amt)return x;switch(kind){case 0:if(!amt)return x;if(amt<32){*co=(x>>(32-amt))&1;return x<<amt;}*co=amt==32?x&1:0;return 0;case 1:if(!amt)amt=32;if(amt<32){*co=(x>>(amt-1))&1;return x>>amt;}*co=amt==32?x>>31:0;return 0;case 2:if(!amt)amt=32;if(amt>=32){*co=x>>31;return (x&N)?~0u:0;}*co=(x>>(amt-1))&1;return (U)((S)x>>amt);default:if(!amt){int c=*co;*co=x&1;return (x>>1)|((U)c<<31);}*co=(rr(x,amt)>>31);return rr(x,amt);}}
static int cond(unsigned c){int n=!!(flags&N),z=!!(flags&Z),k=!!(flags&C),v=!!(flags&V);switch(c){case 0:return z;case 1:return !z;case 2:return k;case 3:return !k;case 4:return n;case 5:return !n;case 6:return v;case 7:return !v;case 8:return k&&!z;case 9:return !k||z;case 10:return n==v;case 11:return n!=v;case 12:return !z&&n==v;case 13:return z||n!=v;case 14:return 1;default:return 0;}}
static void cpsr(U v,U mask){if(mask&0xff){U m=v&31;if(m!=mode){if(mode==0x12)irq_sp=r[13];else sys_sp=r[13];mode=m;r[13]=mode==0x12?irq_sp:sys_sp;}}if(mask&0xff000000)flags=v&(N|Z|C|V);}
static void arm(void){U x=ins, next=pc+4;unsigned rn=(x>>16)&15,rd=(x>>12)&15,rm=x&15;int s=!!(x&(1u<<20));if(!cond(x>>28)){pc=next;return;}
 if((x&0x0ffffff0)==0x012fff10){jump(get(rm),1);return;}
 if((x&0x0fbf0fff)==0x010f0000){setreg(rd,flags|0xc0|mode|(thumb?32:0));pc=next;return;}
 if((x&0x0db0f000)==0x0120f000){U mask=0;for(int i=0;i<4;i++)if(x&(1u<<(16+i)))mask|=255u<<(i*8);U val=x&(1u<<25)?rr(x&255,((x>>8)&15)*2):get(rm);cpsr(val,mask);pc=next;return;}
 if((x&0x0f8000f0)==0x00800090){U lo=rd,hi=rn;uint64_t v=(x&(1u<<22))?(uint64_t)((int64_t)(S)get(rm)*(int64_t)(S)get((x>>8)&15)):(uint64_t)get(rm)*get((x>>8)&15);if(x&(1u<<21))v+=((uint64_t)get(hi)<<32)|get(lo);r[lo]=v;r[hi]=v>>32;if(s)flags=(flags&(C|V))|(r[hi]&N)|(v?0:Z);pc=next;return;}
 if((x&0x0fc000f0)==0x00000090){U v=get(rm)*get((x>>8)&15);if(x&(1u<<21))v+=get(rd);r[rn]=v;if(s)nz(v);pc=next;return;}
 if((x&0x0e000090)==0x00000090 && ((x>>5)&3)){int p=!!(x&(1u<<24)),up=!!(x&(1u<<23)),imm=!!(x&(1u<<22)),wb=!!(x&(1u<<21)),load=s,kind=(x>>5)&3;U off=imm?((x>>4)&0xf0)|(x&15):get(rm),base=get(rn),delta=up?off:-off,a=p?base+delta:base;if(load){U v=kind==1?readmem(a,2):kind==2?(U)(S)(int8_t)readmem(a,1):a&1?(U)(S)(int8_t)readmem(a,1):(U)(S)(int16_t)readmem(a,2);setreg(rd,v);}else{if(kind!=1)die("unsupported halfword store",x);write_mem(a,get(rd),2);}if(!p||wb)r[rn]=base+delta;if(!(load&&rd==15))pc=next;return;}
 if((x&0x0e000000)==0x0a000000){S off=(S)(x<<8)>>6;if(x&(1u<<24))r[14]=next;pc=pc+8+off;return;}
 if((x&0x0e000000)==0x08000000){int p=!!(x&(1u<<24)),up=!!(x&(1u<<23)),wb=!!(x&(1u<<21)),load=s;U list=x&65535,base=get(rn),n=__builtin_popcount(list);if(!n || (x&(1u<<22)))die("unsupported block mode",x);U a=up?base+(p?4:0):base-4*n+(p?0:4);for(unsigned i=0;i<16;i++)if(list&(1u<<i)){if(load)setreg(i,readmem(a,4));else write_mem(a,i==15?pc+12:get(i),4);a+=4;}if(wb)r[rn]=up?base+4*n:base-4*n;if(!(load&&(list&0x8000)))pc=next;return;}
 if((x&0x0c000000)==0x04000000){int p=!!(x&(1u<<24)),up=!!(x&(1u<<23)),byte=!!(x&(1u<<22)),wb=!!(x&(1u<<21)),load=s,co;U off=x&(1u<<25)?shift(get(rm),(x>>5)&3,(x>>7)&31,0,&co):x&4095;U base=get(rn),delta=up?off:-off,a=p?base+delta:base;if(load)setreg(rd,readmem(a,byte?1:4));else write_mem(a,rd==15?pc+12:get(rd),byte?1:4);if(!p||wb)r[rn]=base+delta;if(!(load&&rd==15))pc=next;return;}
 if((x&0x0c000000)==0){unsigned op=(x>>21)&15;int co=!!(flags&C);U b;if(x&(1u<<25)){unsigned n=((x>>8)&15)*2;b=rr(x&255,n);if(n)co=b>>31;}else{int reg=!!(x&16);U a=get(rm);if(reg && rm==15)a+=4;b=shift(a,(x>>5)&3,reg?get((x>>8)&15)&255:(x>>7)&31,reg,&co);}U a=get(rn),v=0;int logical=0,write=1;switch(op){case 0:v=a&b;logical=1;break;case 1:v=a^b;logical=1;break;case 2:v=sub(a,b,0,s);break;case 3:v=sub(b,a,0,s);break;case 4:v=add(a,b,0,s);break;case 5:v=add(a,b,!!(flags&C),s);break;case 6:v=sub(a,b,!(flags&C),s);break;case 7:v=sub(b,a,!(flags&C),s);break;case 8:v=a&b;logical=1;write=0;s=1;break;case 9:v=a^b;logical=1;write=0;s=1;break;case 10:sub(a,b,0,1);write=0;break;case 11:add(a,b,0,1);write=0;break;case 12:v=a|b;logical=1;break;case 13:v=b;logical=1;break;case 14:v=a&~b;logical=1;break;case 15:v=~b;logical=1;break;}if(s&&logical){nz(v);carry(co);}if(write)setreg(rd,v);if(!write||rd!=15)pc=next;return;}
 die("unimplemented ARM instruction",x);
}
static void th(void){U x=ins,next=pc+2;unsigned rd=x&7,rs=(x>>3)&7,rb=(x>>3)&7;int co;U v,a,b,addr;
 if((x&0xe000)==0){if((x&0x1800)==0x1800){a=r[rs];b=x&0x400?(x>>6)&7:r[(x>>6)&7];r[rd]=x&0x200?sub(a,b,0,1):add(a,b,0,1);}else{v=shift(r[rs],(x>>11)&3,(x>>6)&31,0,&co);r[rd]=v;nz(v);carry(co);}pc=next;return;}
 if((x&0xe000)==0x2000){rd=(x>>8)&7;a=r[rd];b=x&255;switch((x>>11)&3){case 0:r[rd]=b;nz(b);break;case 1:sub(a,b,0,1);break;case 2:r[rd]=add(a,b,0,1);break;case 3:r[rd]=sub(a,b,0,1);break;}pc=next;return;}
 if((x&0xfc00)==0x4000){a=r[rd];b=r[rs];unsigned op=(x>>6)&15;switch(op){case 0:r[rd]=a&b;nz(r[rd]);break;case 1:r[rd]=a^b;nz(r[rd]);break;case 2:case 3:case 4:case 7:r[rd]=shift(a,op==7?3:op-2,b&255,1,&co);nz(r[rd]);carry(co);break;case 5:r[rd]=add(a,b,!!(flags&C),1);break;case 6:r[rd]=sub(a,b,!(flags&C),1);break;case 8:nz(a&b);break;case 9:r[rd]=sub(0,b,0,1);break;case 10:sub(a,b,0,1);break;case 11:add(a,b,0,1);break;case 12:r[rd]=a|b;nz(r[rd]);break;case 13:r[rd]=a*b;nz(r[rd]);break;case 14:r[rd]=a&~b;nz(r[rd]);break;case 15:r[rd]=~b;nz(r[rd]);break;}pc=next;return;}
 if((x&0xfc00)==0x4400){rd|=(x>>4)&8;rs|=(x>>3)&8;a=get(rd);b=get(rs);switch((x>>8)&3){case 0:setreg(rd,a+b);break;case 1:sub(a,b,0,1);pc=next;return;case 2:setreg(rd,b);break;case 3:jump(b,1);return;}if(rd!=15)pc=next;return;}
 if((x&0xf800)==0x4800){r[(x>>8)&7]=readmem(((pc+4)&~3u)+(x&255)*4,4);pc=next;return;}
 if((x&0xf000)==0x5000){addr=r[rb]+r[(x>>6)&7];switch((x>>9)&7){case 0:write_mem(addr,r[rd],4);break;case 1:write_mem(addr,r[rd],2);break;case 2:write_mem(addr,r[rd],1);break;case 3:r[rd]=(U)(S)(int8_t)readmem(addr,1);break;case 4:r[rd]=readmem(addr,4);break;case 5:r[rd]=readmem(addr,2);break;case 6:r[rd]=readmem(addr,1);break;case 7:r[rd]=addr&1?(U)(S)(int8_t)readmem(addr,1):(U)(S)(int16_t)readmem(addr,2);break;}pc=next;return;}
 if((x&0xe000)==0x6000){int n=x&0x1000?1:4;addr=r[rb]+((x>>6)&31)*n;if(x&0x800)r[rd]=readmem(addr,n);else write_mem(addr,r[rd],n);pc=next;return;}
 if((x&0xf000)==0x8000){addr=r[rb]+((x>>6)&31)*2;if(x&0x800)r[rd]=readmem(addr,2);else write_mem(addr,r[rd],2);pc=next;return;}
 if((x&0xf000)==0x9000){rd=(x>>8)&7;addr=r[13]+(x&255)*4;if(x&0x800)r[rd]=readmem(addr,4);else write_mem(addr,r[rd],4);pc=next;return;}
 if((x&0xf000)==0xa000){r[(x>>8)&7]=(x&0x800?r[13]:(pc+4)&~3u)+(x&255)*4;pc=next;return;}
 if((x&0xff00)==0xb000){U off=(x&127)*4;r[13]+=(x&0x80)?-off:off;pc=next;return;}
 if((x&0xf600)==0xb400){int pop=!!(x&0x800),extra=!!(x&0x100);U list=x&255,n=__builtin_popcount(list)+extra,base=r[13];addr=pop?base:base-n*4;for(unsigned i=0;i<8;i++)if(list&(1u<<i)){if(pop)r[i]=readmem(addr,4);else write_mem(addr,r[i],4);addr+=4;}if(extra){if(pop)jump(readmem(addr,4),0);else write_mem(addr,r[14],4);}r[13]=pop?base+n*4:base-n*4;if(!(pop&&extra))pc=next;return;}
 if((x&0xf000)==0xc000){unsigned i,base=(x>>8)&7;U list=x&255;int load=!!(x&0x800);addr=r[base];if(!list)die("empty Thumb register list",x);for(i=0;i<8;i++)if(list&(1u<<i)){if(load)r[i]=readmem(addr,4);else write_mem(addr,r[i],4);addr+=4;}if(!load||!(list&(1u<<base)))r[base]=addr;pc=next;return;}
 if((x&0xf000)==0xd000 && ((x>>8)&15)<14){pc=cond((x>>8)&15)?pc+4+(S)(int8_t)(x&255)*2:next;return;}
 if((x&0xf800)==0xe000){pc=pc+4+((S)(x<<21)>>20);return;}
 if((x&0xf800)==0xf000){r[14]=pc+4+((S)(x<<21)>>9);pc=next;return;}
 if((x&0xf800)==0xf800){U dest=r[14]+(x&2047)*2;r[14]=next|1;jump(dest,0);return;}
 die("unimplemented Thumb instruction",x);
}
static void crew_frame(void){
    U n=0,base=(le(io,2)&16)?0xa000:0;
    unsigned char allowed[256]={0};
    for(U j=0;j<21;j++)allowed[readmem(crew_palette_addr+j,1)]=1;
    for(U i=0;i<240*160;i++)n+=allowed[vr[base+i]];
    if(n)crew_pixel_mask|=1u<<crew_last_phase;
    if(n>crew_max_pixels)crew_max_pixels=n;
    const char *prefix=getenv("NT_CREW_CAPTURE");
    if(prefix && (crew_last_phase==0 || crew_last_phase==13 || crew_last_phase==27) && !(capture_mask&(1u<<crew_last_phase))){
        char path[1024];snprintf(path,sizeof path,"%s-phase-%02u.ppm",prefix,crew_last_phase);
        FILE *f=fopen(path,"wb");if(!f)die("cannot save crew frame",0);
        fprintf(f,"P6\n240 160\n255\n");
        for(U i=0;i<240*160;i++){
            U v=le(pal+vr[base+i]*2,2);
            for(int c=0;c<3;c++)fputc(((v>>(5*c))&31)*255/31,f);
        }
        fclose(f);capture_mask|=1u<<crew_last_phase;
    }
    crew_pending=0;
}
static U hash_bytes(U h,U a,U n){const unsigned char *p=ptr(a,n,0);for(U i=0;i<n;i++)h=(h^p[i])*16777619u;return h;}
static U hash_word(U h,U v){for(int j=0;j<4;j++)h=(h^((v>>(8*j))&255u))*16777619u;return h;}
static void step(void){U old=pc;
if(rd_reset_return && pc==rd_reset_return){
    U map=readmem(race_addr+4,4);
    if(map<8||map>10)die("RD reset on invalid course",map);
    const U *expect=rd_expected_start(map-8);
    if(readmem(rd_reset_car,4)!=expect[0]||readmem(rd_reset_car+4,4)!=expect[1]||readmem(rd_reset_car+8,4)!=expect[2]||readmem(rd_reset_car+24,4)!=expect[3])die("RD reset return pose differs from donor",rd_reset_car);
    rd_reset_return=0;rd_reset_calls++;
    printf("PASS EXACT_RD_RESET map=%u x=%u y=%u z=%u heading=%u\n",map,expect[0],expect[1],expect[2],expect[3]);
}
if(rd_reset_addr && pc==rd_reset_addr){rd_reset_return=r[14]&~1u;rd_reset_car=r[0];}

if(raster_enabled && raster_return && pc==raster_return){
    U after=hash_bytes(2166136261u,raster_page,(raster_mode&1)?19200u:38400u);
    printf("RASTER input=%08x before=%08x after=%08x count=%u range=%u mode=%u ops=%" PRIu64 "\n",raster_input,raster_pre,after,raster_count_at_entry,raster_range,raster_mode,ops-raster_start);
    raster_return=0;
}
if(raster_enabled && pc==raster_addr){
    U count=readmem(raster_count,4),h=2166136261u;
    if(count>640)die("invalid raster queue",count);
    raster_count_at_entry=count;raster_range=readmem(range_addr,4);
    raster_mode=readmem(raster_half,4)|(readmem(raster_style,1)<<1)|(readmem(raster_dither,1)<<3);
    raster_page=readmem(raster_target,4);raster_pre=hash_bytes(2166136261u,raster_page,(raster_mode&1)?19200u:38400u);
    h=hash_word(h,raster_mode);h=hash_word(h,raster_range);h=hash_word(h,count);
    for(int b=511;b>=0;b--){int id=(int16_t)readmem(raster_heads+2*b,2);while(id>=0){
        if((U)id>=count)die("raster queue index outside",id);
        U f=raster_faces+30u*id,n=readmem(f+28,1);if(n<2||n>6)die("bad raster face",n);
        h=hash_word(h,b);h=hash_word(h,n);h=hash_word(h,readmem(f+29,1));h=hash_bytes(h,f,n*2);h=hash_bytes(h,f+12,n*2);
        id=(int16_t)readmem(f+26,2);
    }}
    raster_input=h;raster_start=ops;raster_return=r[14]&~1u;
}

if(source_clock_return && pc==source_clock_return){
    if(readmem(source_clock_storage,4)!=source_clock_expected)die("incorrect nominal source clock",readmem(source_clock_storage,4));
    source_clock_return=0;source_clock_calls++;
}
if(source_clock_addr && pc==source_clock_addr){
    source_clock_expected=r[0]/3u;source_clock_return=r[14]&~1u;
}
if(crew_return && pc==crew_return)crew_return=0;
if(crew_addr && pc==crew_addr){
    U source_step=readmem(r[13],4),phase=(source_step*0x3bbbu)>>16;
    if(source_step>=120)die("crew tick outside sequence",source_step);
    if(source_clock_storage && readmem(source_clock_storage,4)!=source_step)die("crew and scenery source clocks disagree",source_step);
    if(!crew_calls)crew_first_tick=ticks;
    crew_final_tick=ticks;
    if(r[0]!=crew_class)die("wrong original crew class offsets",r[0]);
    if(phase>27)phase=27;
    if(crew_calls && (phase<crew_last_phase || phase>crew_last_phase+1))die("crew animation phase skipped",phase);
    crew_pending=1;crew_last_phase=phase;crew_phase_mask|=1u<<phase;crew_calls++;crew_return=r[14]&~1u;
}
if(crew_return && crew_faces_addr && pc==crew_faces_addr)crew_face_calls++;

if(game_step_hook && pc==game_step_hook)game_step_calls++;
if(pc==present_addr && last_frame_completed){uint64_t work=ops-last_frame_completed;active_sum+=work;if(work>active_max)active_max=work;active_frames++;}
if(world_return && pc==world_return){world_ops+=ops-world_start;world_return=0;world_completed++;}
if(pc==world_addr){world_calls++;world_start=ops;world_return=r[14]&~1u;}
if(map_return && pc==map_return){uint64_t n=ops-map_begin;map_ops+=n;if(n>map_max)map_max=n;map_return=0;map_completed++;}
if(pc==rd_map_addr || pc==vrd_map_addr){map_calls++;map_begin=ops;map_return=r[14]&~1u;}
if((pc>>24)!=8 && (pc>>24)!=9 && (pc>>24)!=3)die("PC outside executable ROM/IWRAM",pc);
if((pc>>24)==3 && pc>=bss_end)die("PC past IWRAM code/data",pc);
ins=readmem(pc,thumb?2:4);ops++;ticks+=2;if(thumb)th();else arm();if(mode==0x1f && r[13]){if(!have_stack){if(r[13]==stack_hi)have_stack=1;}if(have_stack){if(r[13]<stack_lo||r[13]>stack_hi)die("system stack crossed reserved boundary",r[13]);if(r[13]<min_sp)min_sp=r[13];if(r[13]<lowest_frame_sp)lowest_frame_sp=r[13];}}if(old==pc && ops>500000000)die("stalled PC",pc);}
static U peek(U a){return readmem(a,4);}
static U frame_hash(void){
    U h=2166136261u,base=(le(io,2)&16)?0xa000:0;
    for(U i=0;i<240*160;i++)h=(h^vr[base+i])*16777619u;
    return h;
}
static U frames(void){return peek(frames_addr);}
static void stage_begin(U k){stage++;keys=k;lowest_frame_sp=stack_hi;active_sum=active_max=0;active_frames=world_calls=map_calls=map_completed=0;map_ops=map_max=0;world_ops=0;world_completed=0;}
static void stage_end(const char *label,uint64_t start){printf("PASS %-14s frames=%u track_ptr=%08x race=%u steps=%u instruction_delta=%" PRIu64 " stack_peak=%u total_peak=%u world_calls=%u map_calls=%u active_frames=%u active_mean=%" PRIu64 " active_max=%" PRIu64 " map_completed=%u map_mean=%" PRIu64 " map_max=%" PRIu64 " framebuffer_hash=%u world_mean=%" PRIu64 " range=%u\n",label,frames(),peek(track_addr),peek(race_addr+4),peek(race_addr+32),ops-start,stack_hi-lowest_frame_sp,stack_hi-min_sp,world_calls,map_calls,active_frames,active_frames?active_sum/active_frames:0,active_max,map_completed,map_completed?map_ops/map_completed:0,map_max,frame_hash(),world_completed?world_ops/world_completed:0,range_addr?peek(range_addr):0);fflush(stdout);}
static void go(U count,U k,const char *label){stage_begin(k);target_frame=frames()+count;uint64_t start=ops;while(frames()<target_frame){step();if(ops-start>180000000ull)die("frame instruction budget exhausted",target_frame);}stage_end(label,start);}
/* For flight tests, drive the real joypad for a target number of simulation
 * steps, not a target number of rendered frames. The input may overshoot by
 * up to nine steps (the shared ten-step frame catch-up limit). */
static void go_air_ticks(U a,U count,U k,const char *label){
    stage_begin(k);U end=peek(a+60)+count;uint64_t start=ops;
    do{target_frame=frames()+1;while(frames()<target_frame){step();if(ops-start>240000000ull)die("flight instruction budget exhausted",end);}}while(peek(a+60)<end);
    stage_end(label,start);
    printf("AIR_STATE ticks=%u pos=%d,%d,%d speed=%d ground=%u wings=%u deployed=%u launches=%u landings=%u recoveries=%u\n",peek(a+60),(S)peek(a),(S)peek(a+4),(S)peek(a+8),(S)peek(a+16),peek(a+32),peek(a+36),peek(a+40),peek(a+64),peek(a+68),peek(a+72));fflush(stdout);
}
/* Options and pause menus deliberately idle without flipping. Advance the
 * synthetic hardware clock instead of waiting for a presentation there. */
static void clock_go(U count,U k,const char *label){stage_begin(k);uint64_t start=ops,until=ticks+(uint64_t)280896*count;while(ticks<until){step();if(ops-start>180000000ull)die("clock budget exhausted",0);}stage_end(label,start);}
static void expect_track(U index){if(peek(track_addr)!=tracks_addr+index*68)die("unexpected selected map",peek(track_addr));}
static void tap(U k,const char *label){go(2,k,label);go(2,0,"release");}
static void clock_tap(U k,const char *label){clock_go(3,k,label);clock_go(3,0,"release");}
/* Actual controller inputs, not RAM writes, unlock and configure original
 * code equivalents. Inspect the menu state and live race in the linked ROM. */
static void cheat_setup(void){
    U unlock=envaddr("NT_CHEAT_UNLOCK"),sel=envaddr("NT_CHEAT_SELECTION"),run=envaddr("NT_CHEAT_RUN");
    if(!unlock||!sel||!run)die("missing cheat symbols",0);
    clock_tap(4,"open VR cheats");
    if(readmem(unlock,1))die("cheats were initially unlocked",unlock);
    U keys_to_unlock[]={64,64,128,128,32,16,32,16,2,1};
    for(U i=0;i<10;i++)clock_tap(keys_to_unlock[i],"unlock key");
    if(readmem(unlock,1)!=1)die("Konami unlock failed",unlock);
    clock_tap(1,"easy start options");clock_tap(128,"95 seconds");clock_tap(1,"choose 95 sec");
    for(int i=0;i<3;i++)clock_tap(128,"checkpoint group");
    clock_tap(1,"checkpoint choices");for(int i=0;i<4;i++)clock_tap(128,"checkpoint option");clock_tap(1,"choose 30 sec");
    for(int i=0;i<2;i++)clock_tap(128,"drive response group");
    clock_tap(1,"response choices");for(int i=0;i<6;i++)clock_tap(128,"response option");clock_tap(1,"choose max safe");
    clock_tap(128,"lap group");clock_tap(1,"lap choices");clock_tap(128,"one lap");clock_tap(1,"choose one lap");
    clock_tap(128,"clock group");clock_tap(1,"clock choices");clock_tap(128,"freeze clock");clock_tap(128,"infinite clock");clock_tap(1,"choose infinite");
    clock_tap(128,"finish group");clock_tap(1,"finish choices");clock_tap(128,"first place");clock_tap(1,"choose first");
    if(readmem(sel,1)!=1||readmem(sel+3,1)!=4||readmem(sel+5,1)!=6||readmem(sel+6,1)!=1||readmem(sel+7,1)!=2||readmem(sel+8,1)!=1)die("cheat menu selections mismatch",sel);
    clock_tap(2,"leave VR cheats");
    printf("PASS CHEAT_MENU unlock=1 selectable_codes=27 selected=6\n");
}
static void option_tap(U k,const char *label){clock_go(8,k,label);clock_go(8,0,"release");}
static void title_options_enter(void){
    if(getenv("NT_HAS_MUSIC"))tap(64,"mode up music");
    tap(64,"mode up records");tap(64,"mode up options");option_tap(1,"title options");
}
static void title_options_exit(void){
    option_tap(2,"options back");tap(128,"mode down records");
    if(getenv("NT_HAS_MUSIC"))tap(128,"mode down music");
    tap(128,"mode down arcade");
}
static void capture_frame(const char *path);
static void presentation_options(void){
    const char *style=getenv("NT_STYLE"),*dither=getenv("NT_DITHER");
    if(!style&&!dither)return;
    U gs=style?strtoul(style,0,0):0,ds=dither?strtoul(dither,0,0):0;
    if(gs>=4||ds>=3)die("invalid presentation settings",gs);
    title_options_enter();
    option_tap(256,"video tab");
    for(U j=0;j<gs;j++)option_tap(16,"graphics right");
    option_tap(128,"shading row");for(U j=0;j<ds;j++)option_tap(16,"shading right");
    if(readmem(opt_addr+19,1)!=gs||readmem(opt_addr+20,1)!=ds)die("presentation option not applied",readmem(opt_addr+19,1));
    const char *capture=getenv("NT_OPTIONS_CAPTURE");if(capture)capture_frame(capture);
    printf("PASS STYLE style=%u shading=%u\n",gs,ds);
    title_options_exit();
}
/* Measure actual linked clock progression against the synthetic hardware
 * timer. This tests timer/control logic, not cycle-accurate FPS. Both samples
 * are at the end of a presentation; allow one maximum catch-up window for
 * the work already rendered or in flight at the boundary. */
static void timing_options(void){
    const char *v=getenv("NT_SPEED_TEST");if(!v)return;
    U speed=strtoul(v,0,0);if(speed>2)die("invalid speed option",speed);
    if(!speed)return;
    title_options_enter();
    for(int j=0;j<8;j++)option_tap(128,"game speed row");
    for(U j=0;j<speed;j++)option_tap(16,"game speed right");
    if(readmem(opt_addr+4,1)!=speed)die("game speed menu mismatch",readmem(opt_addr+4,1));
    title_options_exit();
}
static void timing_window(U addr,U index,const char *family){
    U speed=readmem(opt_addr+4,1),len=speed==1?280896u*10/13:speed==2?280896u*4/3:280896u;
    go(4,0,"timing settle");
    uint64_t t0=ticks;U step0=addr?peek(addr):game_step_calls,frame0=frames();
    clock_go(180,0,"timed drive window");go(1,0,"finish timed draw");
    U steps=(addr?peek(addr):game_step_calls)-step0,df=frames()-frame0;uint64_t elapsed=ticks-t0;
    U expected=elapsed/len;S error=(S)steps-(S)expected;
    if(error<-10||error>10||!df)die("simulation clock drift",steps);
    printf("PASS TIMING family=%s map=%u style=%u speed=%u timer_cycles=%" PRIu64 " steps=%u expected=%u error=%d renders=%u range=%u\n",family,index,readmem(opt_addr+19,1),speed,elapsed,steps,expected,error,df,range_addr?peek(range_addr):0);
}
static void capture_frame(const char *path){FILE *f=fopen(path,"wb");if(!f)die("cannot save frame",0);U base=(le(io,2)&16)?0xa000:0;fprintf(f,"P6\n240 160\n255\n");for(U i=0;i<240*160;i++){U v=le(pal+vr[base+i]*2,2);for(int c=0;c<3;c++)fputc(((v>>(5*c))&31)*255/31,f);}fclose(f);}
static void review_check(U index){
    U n=peek(race_addr+32),x=peek(car_addr),y=peek(car_addr+4),z=peek(car_addr+8);
    go(1,512|4,"open replay");go(1,0,"release replay");
    if(getenv("NT_RD_NATIVE_START")&&index>=8 && !(le(io+0x70,2)&0x80))die("replay engine silent",le(io+0x70,2));
    tap(1,"pause playback");
    if(getenv("NT_RD_NATIVE_START")&&index>=8 && (le(io+0x70,2)&0x80))die("paused replay engine not stopped",le(io+0x70,2));
    tap(512,"seek first");tap(16,"seek forward");
    tap(4,"change replay camera");
    if(getenv("NT_REPLAY_CAMERA_CHECK")){
        U h=frame_hash();tap(256|16,"orbit right");if(frame_hash()==h)die("replay orbit no visual change",h);
        h=frame_hash();tap(512|64,"zoom in");if(frame_hash()==h)die("replay zoom no visual change",h);
        tap(256|4,"reset view");for(int i=0;i<7;i++)tap(4,"next camera");
        printf("PASS REPLAY_CAMERA map=%u orbit zoom reset seven views\n",index);
    }
    tap(64,"playback speed");tap(256,"seek last");
    if(n!=peek(race_addr+32)||x!=peek(car_addr)||y!=peek(car_addr+4)||z!=peek(car_addr+8))die("replay changed live race",peek(race_addr+32));
    const char *prefix=getenv("NT_REPLAY_CAPTURE");if(prefix){char path[1024];snprintf(path,sizeof path,"%s-%u.ppm",prefix,index);capture_frame(path);}
    printf("PASS REPLAY_FROZEN map=%u race_steps=%u\n",index,n);
    tap(2,"leave replay");go(12,1,"resume driving");
    if(peek(race_addr+32)<=n)die("race did not resume after playback",n);
}
static void pause_reentry(U index){
    U original=readmem(opt_addr+15,1),next=(original+1)%3;
    clock_tap(8,"pause");
    clock_tap(128,"pause down 1");clock_tap(128,"pause down 2");clock_tap(128,"pause down 3");clock_tap(1,"options");
    clock_tap(128,"motion row");clock_tap(16,"change motion");
    if(readmem(opt_addr+15,1)!=next || peek(motion_addr)!=next)die("motion option was not applied",peek(motion_addr));
    clock_tap(2,"options back");clock_tap(1,"resume");
    U before=peek(race_addr+32);go(10,1,"after switch");if(peek(race_addr+32)<=before)die("race stalled after switch",before);
    clock_tap(8,"pause again");clock_tap(128,"restart down1");clock_tap(128,"restart down2");clock_tap(1,"restart race");go(5,0,"reentry");
    if(peek(race_addr+4)!=index || peek(race_addr+32)!=0 || readmem(opt_addr+15,1)!=next)die("restart lost map or option",peek(race_addr+4));
    printf("PASS LIVE_SWITCH_RESTART map=%u motion=%u->%u\n",index,original,next);
}
int main(int argc,char **argv){
    if(argc!=13){fprintf(stderr,"usage: %s rom frames race car track tracks bss_end ewram_end stack_lo stack_hi map_index drive_frames\n",argv[0]);return 1;}
    FILE *f=fopen(argv[1],"rb");if(!f)return 1;fseek(f,0,SEEK_END);rom_size=ftell(f);rewind(f);rom=malloc(rom_size);if(!rom||fread(rom,1,rom_size,f)!=rom_size)return 1;fclose(f);
    U *args[]={&frames_addr,&race_addr,&car_addr,&track_addr,&tracks_addr,&bss_end,&ewram_end,&stack_lo,&stack_hi};for(int i=0;i<9;i++)*args[i]=strtoul(argv[i+2],0,0);
    U index=(U)atoi(argv[11]);int drive=atoi(argv[12]);if(index>10||drive<1)return 1;
    present_addr=envaddr("NT_PRESENT")&~1u;world_addr=envaddr("NT_WORLD")&~1u;rd_map_addr=envaddr("NT_RD_MAP")&~1u;vrd_map_addr=envaddr("NT_VRD_MAP")&~1u;opt_addr=envaddr("NT_OPT");motion_addr=envaddr("NT_MOTION");range_addr=envaddr("NT_RANGE");
    raster_addr=envaddr("NT_RASTER_ADDR")&~1u;raster_faces=envaddr("NT_RASTER_FACES");raster_heads=envaddr("NT_RASTER_HEADS");raster_count=envaddr("NT_RASTER_COUNT");raster_target=envaddr("NT_RASTER_TARGET");raster_half=envaddr("NT_RASTER_HALF");raster_style=envaddr("NT_RASTER_STYLE");raster_dither=envaddr("NT_RASTER_DITHER");
    crew_addr=envaddr("NT_CREW")&~1u;crew_faces_addr=envaddr("NT_CREW_FACE")&~1u;crew_palette_addr=envaddr("NT_CREW_PALETTE");crew_class=envaddr("NT_CREW_CLASS");
    rd_reset_addr=envaddr("NT_RD_RESET")&~1u;source_clock_addr=envaddr("NT_SOURCE_CLOCK")&~1u;source_clock_storage=envaddr("NT_SOURCE_CLOCK_STORAGE");
    if(!!source_clock_addr!=!!source_clock_storage)die("incomplete source clock probe",0);
    min_sp=stack_hi;lowest_frame_sp=stack_hi;memset(sram,255,sizeof sram);pc=0x08000000;started=1;
    const char *load_sram=getenv("NT_SRAM_IN"),*save_sram=getenv("NT_SRAM_OUT");
    if(load_sram){FILE *sf=fopen(load_sram,"rb");if(!sf || fread(sram,1,32768,sf)!=32768)return 1;fclose(sf);}
    if(getenv("NT_SQRT_SELFTEST")){
        U a=envaddr("NT_SQRT_SELFTEST");if(!a)die("missing sqrt selftest address",0);
        while(peek(a)!=0x600du && peek(a)<0xe000u){step();if(ops>450000000ull)die("sqrt instruction limit",a);}
        printf("SQRT_SELFTEST status=%x cases=%u failed_input=%u actual=%u instructions=%" PRIu64 "\n",peek(a),peek(a+4),peek(a+8),peek(a+12),ops);
        return peek(a)==0x600du && peek(a+4)==262144u?0:2;
    }
    if(getenv("NT_SPAN_SELFTEST")){
        U a=envaddr("NT_SPAN_SELFTEST");if(!a)die("missing selftest address",0);
        while(peek(a)!=0x600du && peek(a)<0xe000u){step();if(ops>450000000ull)die("selftest instruction limit",a);}
        printf("SPAN_SELFTEST status=%x cases=%u failed_case=%u failed_offset=%u instructions=%" PRIu64 "\n",peek(a),peek(a+4),peek(a+8),peek(a+12),ops);
        return peek(a)==0x600du && peek(a+4)==10240u?0:2;
    }
    go(5,0,"title");
    if(getenv("NT_MENU_MUSIC_TEST")){
        U pcm=envaddr("NT_MUSIC_PCM"),sel=envaddr("NT_MUSIC_SELECTED"),on=envaddr("NT_MUSIC_ACTIVE"),request=envaddr("NT_MUSIC_REQUEST"),begin=envaddr("NT_MUSIC_STARTED"),title_off=envaddr("NT_TITLE_CUE_OFFSET");
        U select_cue=envaddr("NT_MENU_CUE"),select_off=envaddr("NT_MENU_CUE_OFFSET");if(!select_cue)select_cue=0x81;
        U select_index=select_cue-0x81;U right_off=envaddr("NT_MENU_RIGHT_OFFSET");
        if(!pcm||!sel||!on||!request||!begin||!title_off)die("missing menu audio test symbols",pcm);
        if(!readmem(on,1)||readmem(sel,1)!=28||readmem(request,1)!=0x9d||le(io+0xbc,4)!=pcm+title_off+32||le(io+0xc4,4)!=0xb6400004)die("original title music not initialized",le(io+0xbc,4));
        tap(8,"start");
        if(!readmem(on,1)||readmem(sel,1)!=select_index||readmem(request,1)!=select_cue||le(io+0xbc,4)!=pcm+select_off+32||le(io+0xc4,4)!=0xb6400004)die("original Select BGM not initialized",le(io+0xbc,4));
        if(right_off&&(le(io+0xc8,4)!=pcm+right_off+32||le(io+0xcc,4)!=0x040000a4||le(io+0xd0,4)!=0xb6400004||le(io+0x82,2)!=0x120e))die("stereo DMA not initialized",le(io+0xd0,4));
        U started_at=peek(begin);tap(1,"course selection");expect_track(3);
        if(!readmem(on,1)||readmem(request,1)!=select_cue||peek(begin)!=started_at)die("selection song restarted unnecessarily",peek(begin));
        tap(16,"another 32X course");expect_track(4);
        if(!readmem(on,1)||peek(begin)!=started_at)die("selection song interrupted",peek(begin));
        tap(256,"RD selection");if(readmem(on,1)||readmem(request,1)||le(io+0xc4,4)||le(io+0xd0,4))die("Sega music leaked into Atari selection",le(io+0xc4,4));
        tap(256,"custom selection");if(readmem(on,1))die("Sega music leaked into custom selection",pcm);
        tap(256,"32X selection");if(!readmem(on,1)||readmem(sel,1)!=select_index||readmem(request,1)!=select_cue||le(io+0xbc,4)!=pcm+select_off+32)die("selection song did not resume",pcm);
        if(right_off&&(le(io+0xc8,4)!=pcm+right_off+32||le(io+0xd0,4)!=0xb6400004))die("stereo DMA did not resume",le(io+0xd0,4));
        tap(2,"mode selection");if(!readmem(on,1)||readmem(sel,1)!=select_index)die("mode menu lost BGM",sel);
        printf("PASS MENU_MUSIC source_title=9D source_select=%02X same_track_continuous=1 unrelated_sets_silent=1 resumed=1 DMA1_PCM=1 stereo_DMA=%u\n",select_cue,!!right_off);return 0;
    }
    const char *expect_motion=getenv("NT_EXPECT_MOTION");
    if(expect_motion){U m=strtoul(expect_motion,0,0);if(readmem(opt_addr+15,1)!=m||peek(motion_addr)!=m)die("saved motion failed to load",peek(motion_addr));printf("PASS SAVED_MOTION_BOOT motion=%u\n",m);}
    const char *expect_pit=getenv("NT_EXPECT_PIT");
    if(expect_pit){U p=strtoul(expect_pit,0,0);if(readmem(opt_addr+18,1)!=p)die("saved pit failed to load",readmem(opt_addr+18,1));printf("PASS SAVED_PIT_BOOT pit=%u\n",p);}
    if(getenv("NT_BOOT_ONLY"))return 0;
    if(getenv("NT_AIR_PREVIEW")){
        U a=envaddr("NT_AIR_STATE");if(!a || index>=6)die("bad Airborne test configuration",a);
        tap(8,"start");presentation_options();timing_options();if(getenv("NT_CHEAT_TEST"))cheat_setup();
        const char *render_preset=getenv("NT_AIR_PRESET");
        if(render_preset){
            U preset=strtoul(render_preset,0,0);if(preset>=6||!opt_addr)die("invalid Airborne render preset",preset);
            title_options_enter();
            option_tap(256,"video tab");for(int j=0;j<2;j++)option_tap(128,"range row");
            for(U j=0;j<preset;j++)option_tap(16,"range right");
            if(readmem(opt_addr+16,1)!=preset)die("Airborne range option not applied",readmem(opt_addr+16,1));
            title_options_exit();
        }
        if(getenv("NT_FREE")){tap(128,"free run row");}tap(1,"course select");expect_track(3);
        tap(256,"hard race drivin family");expect_track(8);
        for(U i=0;i<3+index;i++)tap(16,"next drivin map");
        expect_track(10);
        const char *mp=getenv("NT_AIR_CAPTURE");if(mp){char path[1024];snprintf(path,sizeof path,"%s-menu-%u.ppm",mp,index);FILE *f=fopen(path,"wb");if(!f)die("cannot save menu frame",0);U base=(le(io,2)&16)?0xa000:0;fprintf(f,"P6\n240 160\n255\n");for(U i=0;i<240*160;i++){U v=le(pal+vr[base+i]*2,2);for(int c=0;c<3;c++)fputc(((v>>(5*c))&31)*255/31,f);}fclose(f);}

        tap(1,"enter bank");if(peek(a+76)!=index || !peek(a+32))die("airborne bank or ground spawn wrong",peek(a+76));
        if(getenv("NT_TIMING_TEST")){timing_window(a+60,index,"airborne");return 0;}
        if(getenv("NT_AIR_BENCH_ONLY")){
            tap(4,"reset to spawn");go(6,0,"settle");
            U x=peek(a),y=peek(a+4),z=peek(a+8),heading=peek(a+12);
            raster_enabled=!!raster_addr;go(20,0,"stationary benchmark");raster_enabled=0;
            if(x!=peek(a)||y!=peek(a+4)||z!=peek(a+8)||heading!=peek(a+12)||peek(a+16))die("benchmark pose moved",peek(a));
            printf("PASS AIRBORNE BENCH bank=%u x=%d y=%d z=%d heading=%u range=%u active_mean=%" PRIu64 " framebuffer_hash=%u\n",index,(S)x,(S)y,(S)z,heading,peek(range_addr),active_frames?active_sum/active_frames:0,frame_hash());return 0;
        }

        go(10,2,"reverse from stop");if((S)peek(a+16)>=0)die("reverse not engaged",peek(a+16));tap(4,"reset after reverse");
        if(getenv("NT_AIR_REQUIRE_LANDING")){
            // Reset the course itself (SELECT returns to the last safe pose,
            // not necessarily to the initial spawn after reversing).
            tap(8,"leave after reverse");expect_track(10);tap(1,"fresh flight start");
            if(peek(a+76)!=index || !peek(a+32)||peek(a+72))die("fresh flight spawn invalid",peek(a+76));
            U before=peek(a+60),x=peek(a),z=peek(a+8);
            go_air_ticks(a,35,1,"accelerate to deployment");
            if(peek(a+60)<=before || (peek(a)==x&&peek(a+8)==z))die("airborne stalled",peek(a+60));
            go_air_ticks(a,3,1|256,"toggle wings with throttle");
            if(peek(a+60)-before<85)go_air_ticks(a,85-(peek(a+60)-before),1,"finish deployment and roll");
            if(!peek(a+36)||peek(a+40)!=16 || peek(a+72))die("wing deployment or runway failed",peek(a+40));
            // A slope or runway lip may launch the deployed car slightly
            // before the pitch command. Still require controlled climb and
            // a real landing with no automatic recovery below.
            go_air_ticks(a,70,1|64,"takeoff and climb");
        }else{
            U x=peek(a),z=peek(a+8),before=peek(a+60);go(20,1,"accelerate");
            if(peek(a+60)<=before || (peek(a)==x&&peek(a+8)==z))die("airborne stalled",peek(a+60));
            tap(256,"toggle wings");go(25,1,"deploy and accelerate");
            if(!peek(a+36)||peek(a+40)!=16)die("wing deployment incomplete",peek(a+40));
            go(30,1|64,"takeoff");
        }
        if(!peek(a+64))die("airborne did not launch",peek(a+64));
        const char *prefix=getenv("NT_AIR_CAPTURE");if(prefix){char path[1024];snprintf(path,sizeof path,"%s-bank-%u.ppm",prefix,index);FILE *f=fopen(path,"wb");if(!f)die("cannot save airborne frame",0);U base=(le(io,2)&16)?0xa000:0;fprintf(f,"P6\n240 160\n255\n");for(U i=0;i<240*160;i++){U v=le(pal+vr[base+i]*2,2);for(int c=0;c<3;c++)fputc(((v>>(5*c))&31)*255/31,f);}fclose(f);}
        U launches=peek(a+64),alt=peek(a+4);
        if(getenv("NT_AIR_REQUIRE_LANDING")){
            U prev_landings=peek(a+68);if(peek(a+72)||peek(a+32))die("climb failed or recovered",peek(a+72));
            go_air_ticks(a,150,2|512|128,"brake and descend");
            if(peek(a+68)<=prev_landings || peek(a+72))die("Airborne landing not achieved without recovery",peek(a+68));
        }else go(50,2|512|128,"brake and descend");
        if(getenv("NT_REPLAY_CHECK")){
            U live_ticks=peek(a+60),live_launches=peek(a+64),live_landings=peek(a+68),live_rec=peek(a+72);
            go(1,512|4,"open air replay");go(1,0,"release");tap(1,"pause playback");tap(512,"seek first");tap(16,"seek forward");tap(4,"change camera");
            if(peek(a+60)>=live_ticks)die("air replay did not seek historical pose",peek(a+60));
            tap(2,"leave air replay");
            if(peek(a+60)<live_ticks||peek(a+64)!=live_launches||peek(a+68)!=live_landings||peek(a+72)!=live_rec)die("air replay did not restore live flight",peek(a+60));
            printf("PASS AIR_REPLAY bank=%u restored_ticks=%u\n",index,peek(a+60));
        }
        U landed=peek(a+68),rec=peek(a+72);tap(4,"recovery reset");
        if(peek(a+72)<=rec || !peek(a+32))die("airborne reset failed",peek(a+72));
        U final_ticks=peek(a+60),final_recoveries=peek(a+72);
        tap(8,"airborne leave");expect_track(10);
        for(U i=0;i<index+1;i++){tap(32,"back to autocross");}expect_track(10);
        tap(1,"enter legacy RD");if(peek(race_addr+4)!=10)die("legacy track reentry failed",peek(race_addr+4));
        U legacy=peek(race_addr+32);go(220,1,"legacy drive after flight");if(peek(race_addr+32)<=legacy)die("legacy RD stalled after flight",legacy);
        printf("PASS AIRBORNE bank=%u ticks=%u launches=%u landings=%u recoveries=%u flight_alt_q8=%d stack_free=%u legacy_reentry=1\n",index,final_ticks,launches,landed,final_recoveries,(S)alt,min_sp-stack_lo);return 0;
    }

    int free_run=getenv("NT_FREE")!=NULL;
    tap(8,"start");presentation_options();timing_options();if(getenv("NT_CHEAT_TEST"))cheat_setup();
    if(getenv("NT_CITY_BENCH")||getenv("NT_CITY_TIMING")){
        tap(128,"free run row");tap(128,"stunt city row");tap(1,"enter city garage");tap(1,"enter city");go(8,0,"settle city");
        if(peek(track_addr))die("city track not cleared",peek(track_addr));
        if(getenv("NT_CITY_TIMING")){game_step_hook=envaddr("NT_GAME_STEP")&~1u;if(!game_step_hook)die("missing city step hook",0);timing_window(0,0,"city");return 0;}
        raster_enabled=!!raster_addr;go(12,0,"city raster benchmark");raster_enabled=0;
        printf("PASS CITY BENCH range=%u framebuffer_hash=%u\n",peek(range_addr),frame_hash());return 0;
    }
    if(getenv("NT_WIDE")){
        title_options_enter();option_tap(256,"video tab");for(int j=0;j<2;j++)option_tap(128,"range row");
        option_tap(32,"range left");option_tap(32,"range left");
        if(readmem(opt_addr+16,1)!=4)die("wide range not selected",readmem(opt_addr+16,1));
        title_options_exit();
    }
    if(free_run){tap(128,"free run row");}tap(1,free_run?"free run":"arcade");expect_track(3);
    U first=3;if(index>=8){tap(256,"RD set");first=8;expect_track(first);}else if(index<3){tap(256,"RD set");expect_track(8);tap(256,"custom set");first=0;expect_track(first);}
    for(U i=first;i<index;i++){tap(16,"next map");expect_track(i+1);}
    go(4,0,"map preview");if(index>=3 && world_addr && world_calls)die("imported menu drew world",world_calls);if(index>=3 && rd_map_addr && vrd_map_addr && map_calls!=4)die("thumbnail draws mismatched",map_calls);
    if(getenv("NT_PREVIEW_ONLY")){printf("PASS PREVIEW map=%u stack_peak=%u stack_free=%u\n",index,stack_hi-min_sp,min_sp-stack_lo);return 0;}
    if(getenv("NT_PIT")){
        for(U c=0;c<crew_class;c++)tap(128,"select class");
        if(index<3||index>=8)die("pit test on non-source course",index);
        tap(4,"select pit");if(readmem(opt_addr+18,1)!=1)die("pit preference not selected",readmem(opt_addr+18,1));
        U pp=envaddr("NT_PIT_POSES")+(index-3)*16;
        U exact=envaddr("NT_EXACT_PIT");
        if(exact){U ep=exact+(index-3)*20;if(peek(ep+16))pp=ep;}
        tap(1,"enter pit");
        if(peek(car_addr)!=peek(pp)*256 || peek(car_addr+8)!=peek(pp+4)*256)die("pit pose not entered",peek(car_addr));
        U intro_frames=frames();
        for(int j=0;j<320 && peek(race_addr+4)!=index;j++)go(1,0,"pit animation");
        if(peek(race_addr+4)!=index || frames()<=intro_frames)die("pit intro handoff failed",peek(car_addr));
        int at_pit=peek(car_addr)==peek(pp)*256 && peek(car_addr+8)==peek(pp+4)*256;
        if(at_pit!=free_run)die("incorrect pit or grid spawn",peek(car_addr));
        printf("PASS PIT_INTRO map=%u intro_frames_after_entry=%u\n",index,frames()-intro_frames);
        if(crew_addr){
            if(crew_phase_mask!=0x0fffffffu || crew_calls<28 || crew_face_calls<1000 || crew_max_pixels<25 || crew_pixel_mask!=0x0fffffffu){fprintf(stderr,"crew calls=%u face_calls=%u maxpixels=%u pixelmask=%08x\n",crew_calls,crew_face_calls,crew_max_pixels,crew_pixel_mask);die("missing extracted crew phases or geometry",crew_phase_mask);}
            printf("PASS ORIGINAL_CREW map=%u class=%u phases=28 draw_calls=%u submitted_faces=%u source_position=%u peak_visible_pixels=%u pixel_phase_mask=%u\n",index,crew_class,crew_calls,crew_face_calls,exact&&pp>=exact&&pp<exact+100,crew_max_pixels,crew_pixel_mask);
        }
    }else tap(1,"enter race");if(peek(race_addr+4)!=index||peek(race_addr)!=((index>=8||free_run)?1u:0u))die("race not loaded",peek(race_addr+4));
    if(getenv("NT_CHEAT_TEST")){
        U run=envaddr("NT_CHEAT_RUN"),power=envaddr("NT_CHEAT_POWER");
        if(index<8&&!free_run){
            if(readmem(run+2,1)!=32||readmem(run+3,1)!=1||readmem(run+4,1)!=1||readmem(run+5,1)!=1||peek(race_addr+8)!=1)die("race cheat not applied",run);
            if(index==0||index==3){if(readmem(run,1)!=95||readmem(run+1,1)!=30||peek(race_addr+72)!=5700)die("timer setup mismatch",run);}
            U initial=peek(race_addr+72);go(200,1,"cheat driving");
            if(peek(race_addr+72)!=initial||!peek(race_addr+32)||peek(power)!=192000)die("frozen clock or response mismatch",race_addr);
            printf("PASS CHEAT_RACE map=%u laps=%u clock=%u ticks=%u power=%u stack_free=%u\n",index,peek(race_addr+8),initial,peek(race_addr+32),peek(power),min_sp-stack_lo);
        }else{
            for(U i=0;i<6;i++)if(readmem(run+i,1))die("VR cheat leaked into another mode",run+i);
            printf("PASS CHEAT_SCOPE map=%u mode=%u power=%u stack_free=%u\n",index,peek(race_addr),peek(power),min_sp-stack_lo);
        }
        return 0;
    }
    if(getenv("NT_TIMING_TEST")){clock_go(215,0,"countdown complete");timing_window(race_addr+32,index,"circuit");return 0;}
    if(getenv("NT_RASTER_BENCH")){
        go(8,0,"settle benchmark");raster_enabled=!!raster_addr;go(12,0,"matched raster benchmark");raster_enabled=0;
        printf("PASS RASTER BENCH map=%u range=%u framebuffer_hash=%u\n",index,peek(range_addr),frame_hash());return 0;
    }
    if(getenv("NT_RD_NATIVE_START")){
        if(index<8||index>10)die("native start requires RD course",index);
        const U *start=rd_expected_start(index-8);
        /* Exact return from the initialization routine, then normal vertical
           settling and 1/1024-turn solver orientation resolution. */
        if(!rd_reset_calls)die("RD exact reset was not observed",index);
        if(peek(car_addr)!=start[0]||peek(car_addr+8)!=start[2]||abs((S)peek(car_addr+4)-(S)start[1])>16||abs((int16_t)(peek(car_addr+24)-start[3]))>64)die("RD starting pose moved beyond settle tolerance",peek(car_addr));
        printf("PASS RD_SETTLED_START map=%u x=%d y=%d z=%d yaw=%d\n",index,(S)peek(car_addr),(S)peek(car_addr+4),(S)peek(car_addr+8),(S)peek(car_addr+24));
        if(!(le(io+0x84,2)&0x80)||le(io+0x88,2)!=0x0200||le(io+0x80,2)!=0xff77)die("default sound master/bias/routing incorrect",le(io+0x80,2));
        printf("PASS RD_NATIVE_START map=%u x=%d z=%d sound_master=%04x bias=%04x route=%04x\n",index,(S)peek(car_addr),(S)peek(car_addr+8),le(io+0x84,2),le(io+0x88,2),le(io+0x80,2));
        const char *start_capture=getenv("NT_RD_START_CAPTURE");if(start_capture){char path[1024];snprintf(path,sizeof path,"%s-%u.ppm",start_capture,index);capture_frame(path);}
    }
    if(getenv("NT_RD_GRID_CHECK")){
        if(index<8||free_run)die("grid check requires RD arcade",index);
        U x=peek(car_addr),z=peek(car_addr+8),steps=peek(race_addr+32);
        go(10,1,"hold throttle before GO");
        if(steps||peek(race_addr+32)||x!=peek(car_addr)||z!=peek(car_addr+8))die("RD countdown drift",peek(car_addr));
        printf("PASS RD_GRID_HOLD map=%u x=%d z=%d ticks=0\n",index,(S)x,(S)z);
    }
    if(getenv("NT_RD_BENCH_ONLY")){
        if(index<8)die("RD benchmark requires source course",index);
        go(24,0,"no-input settle");U x=peek(car_addr),y=peek(car_addr+4),z=peek(car_addr+8),h=peek(car_addr+24);
        go(20,0,"no-input RD benchmark");
        const char *capture=getenv("NT_DRIVE_CAPTURE");if(capture){char path[1024];snprintf(path,sizeof path,"%s-%u.ppm",capture,index);capture_frame(path);}
        printf("PASS RD BENCH map=%u x=%d y=%d z=%d heading=%u end_x=%d end_y=%d end_z=%d end_heading=%u range=%u world_mean=%" PRIu64 " framebuffer_hash=%u\n",index,(S)x,(S)y,(S)z,h,(S)peek(car_addr),(S)peek(car_addr+4),(S)peek(car_addr+8),peek(car_addr+24),peek(range_addr),world_completed?world_ops/world_completed:0,frame_hash());return 0;
    }
    U start_x=peek(car_addr),start_z=peek(car_addr+8),old_steps=peek(race_addr+32);for(int i=0;i<drive;i+=10)go(drive-i<10?drive-i:10,1,"drive");U end_steps=peek(race_addr+32);
    printf("PASS ROM map=%u frames=%u steps_before=%u steps_after=%u x_before=%d z_before=%d x_after=%d z_after=%d stack_peak=%u stack_free=%u total_instructions=%" PRIu64 " dma_units=%" PRIu64 "\n",index,frames(),old_steps,end_steps,(S)start_x,(S)start_z,(S)peek(car_addr),(S)peek(car_addr+8),stack_hi-min_sp,min_sp-stack_lo,ops,dma_words);
    if(end_steps<=old_steps||(start_x==peek(car_addr)&&start_z==peek(car_addr+8)))return 3;
    if(getenv("NT_RD_NATIVE_START")){
        if(!(le(io+0x84,2)&0x80)||le(io+0x88,2)!=0x0200||le(io+0x80,2)!=0xff77)die("driving sound master/bias/routing incorrect",le(io+0x80,2));
        if(!(le(io+0x70,2)&0x80)||!(le(io+0x72,2)&0xe000))die("engine DAC not enabled after driving",le(io+0x70,2));
        printf("PASS RD_ENGINE_ROUTE map=%u wave=%04x volume=%04x pitch=%04x gate_crossings=%u\n",index,le(io+0x70,2),le(io+0x72,2),le(io+0x74,2),peek(race_addr+76));
        /* The native playable start is after the gate; straight input need not cross it. */
    }

    const char *capture=getenv("NT_DRIVE_CAPTURE");if(capture){char path[1024];snprintf(path,sizeof path,"%s-%u.ppm",capture,index);capture_frame(path);}
    if(getenv("NT_REPLAY_CHECK"))review_check(index);
    if(getenv("NT_PAUSE") && opt_addr && motion_addr)pause_reentry(index);
    if(source_clock_addr){
        if(!source_clock_calls)die("source clock never executed",0);
        printf("PASS SOURCE_CLOCK map=%u checked_calls=%u crew_interval_ticks=%" PRIu64 "\n",index,source_clock_calls,crew_calls?crew_final_tick-crew_first_tick:0);
    }
    if(save_sram){FILE *sf=fopen(save_sram,"wb");if(!sf||fwrite(sram,1,32768,sf)!=32768)return 1;fclose(sf);}
    return 0;
}
