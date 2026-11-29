/* Isolated instruction-level Genesis Z80 sound-board research harness.
 * Original donor program executes in 8 KiB sound RAM, with banked ROM and
 * YM2612/PSG register capture. Approximate instruction/interrupt timing;
 * no full console/video/SVP emulation. Fail closed on unsupported opcodes.
 * Not part of the GBA executable. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
enum {CF=1,NF=2,PF=4,XF=8,HF=16,YF=32,ZF=64,SF=128};
typedef struct {u8 a,f,b,c,d,e,h,l,aa,ff,bb,cc,dd,ee,hh,ll,i,r,iff,iff2,im,halt,delay;u16 ix,iy,sp,pc;u64 cycles;} CPU;
static CPU q; static u8 ram[8192],*rom;static size_t romsize;static u32 bank;static int family;static FILE *trace;static u8 addr[2],timerreg[4];static u64 next_irq,timA,timB;static u8 ymstatus;static u64 fmcount,psgcount,bankreads,badreads,irqcount;static int quiet;static u64 capture_start;static int failed;static u16 lastpc;static int writes;
#define A q.a
#define F q.f
static void fail(const char *s,unsigned v){if(!failed)fprintf(stderr,"%s %04x at PC %04x cycle %"PRIu64"\n",s,v,lastpc,q.cycles);failed=1;}
static void event(u8 cmd,u8 a,u8 b){if(trace&&q.cycles>=capture_start){fprintf(trace,"%"PRIu64" %02x %02x %02x\n",q.cycles-capture_start,cmd,a,b);}}
static u64 perA(void){unsigned t=((unsigned)timerreg[0]<<2)|(timerreg[1]&3);return ((1024-t)*72ull*3579545+7670453)/7670454;}
static u64 perB(void){return ((256-timerreg[2])*1152ull*3579545+7670453)/7670454;}
static void timers(void){u8 t=timerreg[3];if((t&1)&&q.cycles>=timA){if(t&4)ymstatus|=1;u64 p=perA();timA+=((q.cycles-timA)/p+1)*p;}if((t&2)&&q.cycles>=timB){if(t&8)ymstatus|=2;u64 p=perB();timB+=((q.cycles-timB)/p+1)*p;}}
static u8 rd(u16 p){if(p<0x4000)return ram[p&8191];if(p>=0x8000){u32 a=(bank<<15)|(p&32767);if(family==2 && a>=0x880000 && a<0x900000)a-=0x880000;bankreads++;if(a<romsize)return rom[a];badreads++;return 0xff;}if(p>=0x4000&&p<=0x4003){timers();return ymstatus;}return 0xff;}
static void wr(u16 p,u8 v){if(p<0x4000){ram[p&8191]=v;return;}if(p>=0x4000&&p<=0x4003){int port=(p>>1)&1;if(!(p&1)){addr[port]=v;return;}u8 r=addr[port];if(!port&&r>=0x24&&r<=0x27){timers();u8 old=timerreg[3];timerreg[r-0x24]=v;if(r==0x27){if(v&0x10)ymstatus&=~1;if(v&0x20)ymstatus&=~2;if((v&1)&&!(old&1))timA=q.cycles+perA();if((v&2)&&!(old&2))timB=q.cycles+perB();}}fmcount++;event(0x52+port,r,v);return;}if(p==0x6000||p==0x6001){bank=(bank>>1)|((v&1u)<<8);return;}if(p==0x7f11||p==0x7f13||p==0x7f15||p==0x7f17){psgcount++;event(0x50,v,0);return;}if(p>=0x8000){u32 a=(bank<<15)|(p&32767);if(a>=0xa04000&&a<=0xa04003)wr((u16)(a-0xa00000),v);else if(a==0xc00011)wr(0x7f11,v);return;}}
static u8 fetch(void){return rd(q.pc++);}static u8 opcode(void){q.r=(q.r&128)|((q.r+1)&127);return fetch();}static u16 imm16(void){u8 a=fetch();return a|(fetch()<<8);}static u16 read16(u16 a){return rd(a)|(rd(a+1)<<8);}static void write16(u16 a,u16 v){wr(a,v);wr(a+1,v>>8);}static void push(u16 v){wr(--q.sp,v>>8);wr(--q.sp,v);}static u16 pop(void){u8 a=rd(q.sp++);return a|(rd(q.sp++)<<8);}
static u16 hl(int pref){return pref==1?q.ix:pref==2?q.iy:(q.h<<8)|q.l;}static void sethl(int pref,u16 v){if(pref==1)q.ix=v;else if(pref==2)q.iy=v;else{q.h=v>>8;q.l=v;}}
static u16 rp(int p,int pref){return p==0?(q.b<<8)|q.c:p==1?(q.d<<8)|q.e:p==2?hl(pref):q.sp;}
static void srp(int p,int pref,u16 v){if(p==0){q.b=v>>8;q.c=v;}else if(p==1){q.d=v>>8;q.e=v;}else if(p==2)sethl(pref,v);else q.sp=v;}
static u16 rp2(int p,int pref){return p==3?(A<<8)|F:rp(p,pref);}static void srp2(int p,int pref,u16 v){if(p==3){A=v>>8;F=v;}else srp(p,pref,v);}
static u8 getr(int r,int pref,u16 a){switch(r){case 0:return q.b;case 1:return q.c;case 2:return q.d;case 3:return q.e;case 4:return hl(pref)>>8;case 5:return hl(pref);case 6:return rd(a);default:return A;}}
static void setr(int r,int pref,u16 a,u8 v){switch(r){case 0:q.b=v;break;case 1:q.c=v;break;case 2:q.d=v;break;case 3:q.e=v;break;case 4:sethl(pref,(hl(pref)&255)|(v<<8));break;case 5:sethl(pref,(hl(pref)&0xff00)|v);break;case 6:wr(a,v);break;default:A=v;}}
static int parity(u8 v){v^=v>>4;v^=v>>2;v^=v>>1;return !(v&1);}static u8 sz(u8 v){return (v&(SF|XF|YF))|(!v?ZF:0);}static u8 szp(u8 v){return sz(v)|(parity(v)?PF:0);}static int cc(int c){switch(c){case 0:return !(F&ZF);case 1:return !!(F&ZF);case 2:return !(F&CF);case 3:return !!(F&CF);case 4:return !(F&PF);case 5:return !!(F&PF);case 6:return !(F&SF);default:return !!(F&SF);}}
static u8 add8(u8 x,u8 y,int c){unsigned z=x+y+c;u8 v=z;F=sz(v)|((x^y^v)&16)|((~(x^y)&(x^v)&128)?PF:0)|(z>255?CF:0);return v;}
static u8 sub8(u8 x,u8 y,int c){int z=x-y-c;u8 v=z;F=sz(v)|NF|((x^y^v)&16)|(((x^y)&(x^v)&128)?PF:0)|(z<0?CF:0);return v;}
static void alu(int y,u8 v){switch(y){case 0:A=add8(A,v,0);break;case 1:A=add8(A,v,F&CF);break;case 2:A=sub8(A,v,0);break;case 3:A=sub8(A,v,F&CF);break;case 4:A&=v;F=szp(A)|HF;break;case 5:A^=v;F=szp(A);break;case 6:A|=v;F=szp(A);break;case 7:sub8(A,v,0);F=(F&~(XF|YF))|(v&(XF|YF));break;}}
static void add16(int pref,u16 v){u16 x=hl(pref);u32 y=(u32)x+v;F=(F&(SF|ZF|PF))|((y>>8)&(XF|YF))|(((x^v^y)&0x1000)?HF:0)|(y>65535?CF:0);sethl(pref,y);}
static void adc16(u16 v,int sub){u16 x=hl(0);int c=F&CF;int z=sub?(int)x-v-c:(int)x+v+c;u16 y=z;F=((y>>8)&(SF|XF|YF))|(!y?ZF:0)|(((x^v^y)&0x1000)?HF:0)|(sub?NF:0)|((sub?((x^v)&(x^y)&0x8000):(~(x^v)&(x^y)&0x8000))?PF:0)|((z<0||z>65535)?CF:0);sethl(0,y);}
static u8 rot(int y,u8 v){u8 c=0,o;switch(y){case 0:c=v>>7;o=(v<<1)|c;break;case 1:c=v&1;o=(v>>1)|(c<<7);break;case 2:c=v>>7;o=(v<<1)|(F&CF);break;case 3:c=v&1;o=(v>>1)|((F&CF)<<7);break;case 4:c=v>>7;o=v<<1;break;case 5:c=v&1;o=(v>>1)|(v&128);break;case 6:c=v>>7;o=(v<<1)|1;break;default:c=v&1;o=v>>1;}F=szp(o)|c;return o;}
static void cb(int pref,u16 a,u8 op){int x=op>>6,y=(op>>3)&7,z=op&7;u8 v=getr(pref?6:z,0,a),o=v;if(x==0)o=rot(y,v);else if(x==1){F=(F&CF)|HF|((v&(1<<y))?0:ZF|PF)|((y==7&&v&128)?SF:0)|((pref?(a>>8):v)&(XF|YF));}else if(x==2)o=v&~(1<<y);else o=v|(1<<y);if(x!=1){if(pref){wr(a,o);if(z!=6)setr(z,0,a,o);}else setr(z,0,a,o);}q.cycles+=pref?((x==1)?20:23):z==6?(x==1?12:15):8;}
static void ed(u8 op){int x=op>>6,y=(op>>3)&7,z=op&7,p=y>>1,k=y&1;u16 a,v;u8 t;if(x==1){switch(z){case 0: t=0xff;if(y!=6)setr(y,0,0,t);F=(F&CF)|szp(t);q.cycles+=12;return;case 1:q.cycles+=12;return;case 2:adc16(rp(p,0),!k);q.cycles+=15;return;case 3:a=imm16();if(k)srp(p,0,read16(a));else write16(a,rp(p,0));q.cycles+=20;return;case 4:A=sub8(0,A,0);q.cycles+=8;return;case 5:q.pc=pop();q.iff=q.iff2;q.cycles+=14;return;case 6:q.im=(y==2||y==6)?1:(y==3||y==7)?2:0;q.cycles+=8;return;case 7:switch(y){case 0:q.i=A;break;case 1:q.r=A;break;case 2:A=q.i;F=(F&CF)|sz(A)|(q.iff2?PF:0);break;case 3:A=q.r;F=(F&CF)|sz(A)|(q.iff2?PF:0);break;case 4:a=hl(0);t=rd(a);wr(a,(A<<4)|(t>>4));A=(A&240)|(t&15);F=(F&CF)|szp(A);q.cycles+=9;break;case 5:a=hl(0);t=rd(a);wr(a,(t<<4)|(A&15));A=(A&240)|(t>>4);F=(F&CF)|szp(A);q.cycles+=9;break;default:break;}q.cycles+=9;return;}}
 if(x==2&&y>=4&&z<=3){int d=(y&1)?-1:1,repeat=y>=6;u16 bc=rp(0,0),de=rp(1,0),h=hl(0);t=rd(h);if(z==0){wr(de,t);srp(1,0,de+d);sethl(0,h+d);srp(0,0,--bc);F=(F&(SF|ZF|CF))|(bc?PF:0)|((A+t)&XF)|(((A+t)&2)?YF:0);}else if(z==1){u8 old=F&CF;u8 r=sub8(A,t,0);sethl(0,h+d);srp(0,0,--bc);F=(F&~(CF|PF|XF|YF))|old|(bc?PF:0)|((r-!!(F&HF))&XF)|(((r-!!(F&HF))&2)?YF:0);}else {fail("unsupported block I/O",op);return;}int more=repeat&&bc&&(z==0||!(F&ZF));if(more)q.pc-=2;q.cycles+=more?21:16;return;}
 // Undefined ED opcodes are two-byte NOPs on Z80.
 q.cycles+=8;}
static void step(void){lastpc=q.pc;int pref=0,np=0;u8 op=opcode();while(op==0xdd||op==0xfd){pref=op==0xdd?1:2;np++;if(np>8){fail("prefix loop",op);return;}op=opcode();}if(op==0xcb){if(pref){u16 a=hl(pref)+(int8_t)fetch();cb(pref,a,fetch());q.cycles+=4*(np-1);}else cb(0,hl(0),opcode());return;}if(op==0xed){ed(opcode());q.cycles+=np*4;return;}int x=op>>6,y=(op>>3)&7,z=op&7,p=y>>1,k=y&1;u16 a=hl(pref),v,b;u8 t,old;int mem=0,cy=4,extra=0;int8_t dis;
 if(pref&&((x==0&&(z==4||z==5||z==6)&&y==6)||(x==1&&op!=0x76&&(y==6||z==6))||(x==2&&z==6))){a+=(int8_t)fetch();mem=1;extra=(x==0&&z==6)?5:8;}
 if(x==0){switch(z){case 0:switch(y){case 0:break;case 1:t=A;A=q.aa;q.aa=t;t=F;F=q.ff;q.ff=t;break;case 2:dis=(int8_t)fetch();q.b--;cy=8;if(q.b){q.pc+=dis;cy=13;}break;case 3:dis=(int8_t)fetch();q.pc+=dis;cy=12;break;default:dis=(int8_t)fetch();cy=7;if(cc(y-4)){q.pc+=dis;cy=12;}break;}break;
 case 1:if(!k){srp(p,pref,imm16());cy=10;}else{add16(pref,rp(p,pref));cy=11;}break;
 case 2:if(!k){if(p<2){wr(rp(p,0),A);cy=7;}else{v=imm16();if(p==2){write16(v,hl(pref));cy=16;}else{wr(v,A);cy=13;}}}else{if(p<2){A=rd(rp(p,0));cy=7;}else{v=imm16();if(p==2){sethl(pref,read16(v));cy=16;}else{A=rd(v);cy=13;}}}break;
 case 3:srp(p,pref,rp(p,pref)+(k?-1:1));cy=6;break;
 case 4:t=getr(y,pref,a);old=F&CF;setr(y,pref,a,add8(t,1,0));F=(F&~CF)|old;cy=y==6?11:4;break;
 case 5:t=getr(y,pref,a);old=F&CF;setr(y,pref,a,sub8(t,1,0));F=(F&~CF)|old;cy=y==6?11:4;break;
 case 6:t=fetch();setr(y,pref,a,t);cy=y==6?10:7;break;
 case 7:if(y<4){old=F&(SF|ZF|PF);A=rot(y,A);F=old|(F&(CF|XF|YF));}else if(y==4){u8 c=F&CF,delta=0;u8 orig=A;int sub=F&NF;if((F&HF)||(!sub&&(A&15)>9))delta|=6;if(c||(!sub&&A>0x99)){delta|=0x60;c=CF;}A=sub?A-delta:A+delta;F=szp(A)|c|(sub?NF:0)|((orig^A)&HF);}else if(y==5){A=~A;F=(F&(SF|ZF|PF|CF))|HF|NF|(A&(XF|YF));}else if(y==6)F=(F&(SF|ZF|PF))|CF|(A&(XF|YF));else F=(F&(SF|ZF|PF))|((F&CF)?HF:CF)|(A&(XF|YF));break;}}
 else if(x==1){if(op==0x76){q.halt=1;cy=4;}else{int pr=(mem?0:pref);t=getr(z,pr,a);setr(y,pr,a,t);cy=(y==6||z==6)?7:4;}}
 else if(x==2){alu(y,getr(z,pref,a));cy=z==6?7:4;}
 else {switch(z){case 0:cy=5;if(cc(y)){q.pc=pop();cy=11;}break;case 1:if(!k){srp2(p,pref,pop());cy=10;}else{switch(p){case 0:q.pc=pop();cy=10;break;case 1:v=rp(0,0);srp(0,0,(q.bb<<8)|q.cc);q.bb=v>>8;q.cc=v;v=rp(1,0);srp(1,0,(q.dd<<8)|q.ee);q.dd=v>>8;q.ee=v;v=hl(0);sethl(0,(q.hh<<8)|q.ll);q.hh=v>>8;q.ll=v;break;case 2:q.pc=hl(pref);break;case 3:q.sp=hl(pref);cy=6;break;}}break;
 case 2:v=imm16();if(cc(y))q.pc=v;cy=10;break;
 case 3:switch(y){case 0:q.pc=imm16();cy=10;break;case 2:fetch();cy=11;break;case 3:fetch();A=0xff;cy=11;break;case 4:v=read16(q.sp);write16(q.sp,hl(pref));sethl(pref,v);cy=19;break;case 5:v=hl(0);sethl(0,rp(1,0));srp(1,0,v);break;case 6:q.iff=q.iff2=0;q.delay=0;break;case 7:q.iff=q.iff2=1;q.delay=2;break;default:fail("bad prefix",op);return;}break;
 case 4:v=imm16();cy=10;if(cc(y)){push(q.pc);q.pc=v;cy=17;}break;
 case 5:if(!k){push(rp2(p,pref));cy=11;}else if(p==0){v=imm16();push(q.pc);q.pc=v;cy=17;}else{fail("unexpected prefix",op);return;}break;
 case 6:alu(y,fetch());cy=7;break;case 7:push(q.pc);q.pc=y*8;cy=11;break;}}
 q.cycles+=cy+np*4+extra;}
static void irq(void){q.halt=0;q.iff=q.iff2=0;push(q.pc);q.pc=q.im==2?read16((q.i<<8)|0xff):0x38;q.cycles+=q.im==2?19:13;irqcount++;}
static void run(u64 until){while(q.cycles<until&&!failed){if(family==0&&q.cycles>=next_irq){next_irq+=59659;if(q.iff&&!q.delay)irq();}if(q.halt){q.cycles+=4;continue;}step();if(q.delay)q.delay--;}}
static unsigned be32(size_t a){return (rom[a]<<24)|(rom[a+1]<<16)|(rom[a+2]<<8)|rom[a+3];}
static u32 stream,endstream;static int vr_next;static void feed_vr(void){if(ram[0x1f81])return;if(stream>=endstream)return;unsigned dest; if(vr_next==0){if((ram[0x1f94]&1)&&!ram[0x1f83])return;dest=0x1e80;}else{if((ram[0x1f95]&1)&&!ram[0x1f83])return;dest=0x1ebc;}
 // Exact fixed 60-byte transfer. The original 68K loop stops at table end.
 if(stream+60>romsize){fail("stream source bounds",stream);return;}memcpy(ram+dest,rom+stream,60);stream+=60;ram[0x1f94]=!vr_next;ram[0x1f95]=vr_next;ram[vr_next?0x1faa:0x1fa9]=1;vr_next^=1;}
int main(int argc,char **argv){if(argc!=6){fprintf(stderr,"usage: %s vr|rd donor cue seconds trace.txt\n",argv[0]);return 2;}family=strcmp(argv[1],"rd")==0;int cue=strtol(argv[3],0,0);double sec=atof(argv[4]);if(cue<0||cue>255||sec<0.2||sec>180)return 2;FILE *f=fopen(argv[2],"rb");if(!f)return 2;fseek(f,0,SEEK_END);romsize=ftell(f);rewind(f);rom=malloc(romsize);if(!rom||fread(rom,1,romsize,f)!=romsize)return 2;fclose(f);if((family&&romsize!=524288)||(!family&&romsize!=2097152))return 2;memcpy(ram,rom+(family?0x60000:0xc0000),family?8192:0x1abe);if(!family)ram[0x1bff]=0;next_irq=59659;q.sp=0x1fff;run(3579545/4);fprintf(stderr,"boot PC=%04x bank=%03x FM=%"PRIu64" IRQ=%"PRIu64" state=%02x:%02x:%02x:%02x\n",q.pc,bank,fmcount,irqcount,ram[0x1f80],ram[0x1f81],ram[0x1f92],ram[0x1f96]);if(failed)return 1;
 trace=fopen(argv[5],"w");if(!trace)return 2;capture_start=q.cycles;fmcount=psgcount=bankreads=badreads=0;if(family){ram[0x1f93]=cue;ram[0x1f92]=2;}else{if(cue>30)return 2;size_t ix=0xe77e0+cue*8;stream=be32(ix);endstream=be32(ix+4);if(stream>=endstream||endstream>romsize)return 3;ram[0x1f80]=cue*8;ram[0x1f81]=0;ram[0x1f94]=0;vr_next=0;}
 u64 end=q.cycles+(u64)(3579545*sec);while(q.cycles<end&&!failed){if(!family)feed_vr();run(q.cycles+59659);}fprintf(stderr,"cue %02x PC=%04x bank=%03x FM=%"PRIu64" PSG=%"PRIu64" reads=%"PRIu64" invalid=%"PRIu64" IRQ=%"PRIu64" stream=%x/%x state=%02x:%02x:%02x:%02x\n",cue,q.pc,bank,fmcount,psgcount,bankreads,badreads,irqcount,stream,endstream,ram[0x1f80],ram[0x1f81],ram[0x1f92],ram[0x1f96]);fclose(trace);free(rom);return failed?1:0;}
