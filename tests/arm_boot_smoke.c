/* Narrow ARM-state instruction/MMIO smoke harness for this freestanding ROM.
 * NOT a GBA emulator: synthetic scanline/timer timing, no BIOS execution,
 * audio, bus timing or sprite compositor. It fails on unimplemented opcodes
 * or out-of-range memory. Exercises the actual compiled ARM binary, not C.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
typedef uint32_t U; typedef int32_t S; typedef uint64_t Q;
static unsigned char rom[32<<20], ew[256<<10], iw[32<<10], io[1024], pal[1024], vr[96<<10], oam[1024], sr[64<<10];
static U r[16], pc, op, cpsr=0xdf, n,z,c,v, irq_sp, sys_sp;
static U frames_addr, track_addr, expected_track, race_addr, car_addr, slot;
static Q ticks,steps; static U dma_count, min_sp=0x03008000, last_frame;
static size_t rom_size;
static void die(const char *s,U a){fprintf(stderr,"%s %08x (pc=%08x op=%08x steps=%llu)\n",s,a,pc,op,(unsigned long long)steps);exit(1);}
static unsigned char *ptr(U a,U len){
 U off=a&0xffffff;unsigned char *p=0;U max=0;
 switch(a>>24){case 2:p=ew;max=sizeof ew;break;case 3:p=iw;max=sizeof iw;break;case 4:p=io;max=sizeof io;break;case 5:p=pal;max=sizeof pal;break;case 6:p=vr;max=sizeof vr;break;case 7:p=oam;max=sizeof oam;break;case 8:case 9:case 10:case 11:case 12:case 13:p=rom;off=a&0x1ffffff;max=rom_size;break;case 14:p=sr;max=sizeof sr;break;default:die("unmapped",a);}
 if(off>max || len>max-off)die("out-of-range",a);return p+off;
}
static U raw(U a,U len){unsigned char*p=ptr(a,len);U w=0;for(U i=0;i<len;i++)w|=(U)p[i]<<(8*i);return w;}
static void raww(U a,U len,U w){unsigned char*p=ptr(a,len);for(U i=0;i<len;i++)p[i]=w>>(8*i);}
static U readm(U a,U len){
 if(a==0x04000006&&len==2)return (ticks/1232)%228;
 if((a==0x04000100||a==0x04000108)&&len==2)return ticks&65535;
 if((a==0x04000104||a==0x0400010c)&&len==2)return (ticks>>16)&65535;
 if(a==0x04000130&&len==2){
  U f=raw(frames_addr,4), select=6+2*slot;
  if(f==2||f==4||f==select||f>=30)return 0x3fe;
  if(f>=6&&f<select&&!(f&1))return 0x3ef; // RIGHT: select actual original course
  return 0x3ff;
 }
 if(len==4&&(a&3)){U x=raw(a&~3u,4),s=(a&3)*8;return (x>>s)|(x<<(32-s));}
 return raw(a,len);
}
static void writem(U a,U len,U w){
 if((a>>24)>=8&&(a>>24)<=13)die("ROM write",a);
 if(len>1 && (a&(len-1)))die("unaligned store",a);
 raww(a,len,w);
 if((a==0x040000dc && len==4)||(a==0x040000de&&len==2)){
  U ctl=raw(0x040000dc,4);if(!(ctl&0x80000000))return;
  if(ctl&0x30000000)die("non-immediate DMA",ctl);
  U src=raw(0x040000d4,4),dst=raw(0x040000d8,4),count=ctl&65535,sz=(ctl&(1u<<26))?4:2;
  if(!count)count=65536;
  U sm=(ctl>>23)&3,dm=(ctl>>21)&3;
  for(U i=0;i<count;i++){raww(dst,sz,raw(src,sz));if(sm==0)src+=sz;else if(sm==1)src-=sz;if(dm==0||dm==3)dst+=sz;else if(dm==1)dst-=sz;}
  raww(0x040000dc,4,ctl&~0x80000000u);dma_count++;ticks+=count*2;
 }
}
static U reg(U i){return i==15?pc+8:r[i];}
static U ror(U a,U k){k&=31;return k?(a>>k)|(a<<(32-k)):a;}
static U shift(U a,U kind,U k,int byreg,U *carry){
 if(byreg&&!k)return a;
 if(!k){if(kind==0)return a;if(kind==3){U b=*carry;*carry=a&1;return (b<<31)|(a>>1);}k=32;}
 switch(kind){case 0:*carry=k>32?0:(a>>(32-k))&1;return k>=32?0:a<<k;
 case 1:*carry=k>32?0:(a>>(k-1))&1;return k>=32?0:a>>k;
 case 2:*carry=k>=32?a>>31:(a>>(k-1))&1;return k>=32?(a>>31?~0u:0):(U)((S)a>>k);
 default:*carry=(a>>((k-1)&31))&1;return ror(a,k);}
}
static int cond(U q){switch(q){case 0:return z;case 1:return !z;case 2:return c;case 3:return !c;case 4:return n;case 5:return !n;case 6:return v;case 7:return !v;case 8:return c&&!z;case 9:return !c||z;case 10:return n==v;case 11:return n!=v;case 12:return !z&&n==v;case 13:return z||n!=v;case 14:return 1;default:return 0;}}
static void nz(U a){n=a>>31;z=!a;}
static void addflags(U a,U b,U ci,U result){Q w=(Q)a+b+ci;c=w>>32;v=((~(a^b)&(a^result))>>31);nz(result);}
static void subflags(U a,U b,U borrow,U result){c=(Q)a>=(Q)b+borrow;v=(((a^b)&(a^result))>>31);nz(result);}
static void putreg(U d,U w){if(d==15){if(w&3)die("non-ARM branch",w);r[15]=w;}else r[d]=w;}
static void mode(U value){U old=cpsr&31, next=value&31;if(old!=next){if(old==0x12)irq_sp=r[13];else sys_sp=r[13];r[13]=next==0x12?irq_sp:sys_sp;}cpsr=value;}
static U frame_colors(U fno,int save){
 U offset=(raw(0x04000000,2)&16)?0xa000:0, colors[256]={0},unique=0;
 for(U i=0;i<240*160;i++)colors[vr[offset+i]]++;
 for(U i=0;i<256;i++)unique+=colors[i]>0;
 if(save){char path[100];snprintf(path,sizeof path,"/tmp/arm-smoke-%u-%u.ppm",slot,fno);FILE*f=fopen(path,"wb");assert(f);fprintf(f,"P6\n240 160\n255\n");for(U i=0;i<240*160;i++){U rgb=raw(0x05000000+2*vr[offset+i],2);fputc((rgb&31)*255/31,f);fputc(((rgb>>5)&31)*255/31,f);fputc(((rgb>>10)&31)*255/31,f);}fclose(f);}
 return unique;
}
static void step(void){
 pc=r[15];op=raw(pc,4);r[15]=pc+4;ticks+=2;steps++;
 if(!cond(op>>28))return;U a,b,d,result,cc=c;
 if((op&0x0ffffff0)==0x012fff10){putreg(15,reg(op&15));return;}
 if((op&0x0fb0fff0)==0x0120f000){mode(reg(op&15));return;} // MSR CPSR_c,Rm
 if((op&0x0fbf0fff)==0x010f0000){putreg((op>>12)&15,(cpsr&0x0fffffff)|(n<<31)|(z<<30)|(c<<29)|(v<<28));return;}
 if((op&0x0e000000)==0x0a000000){if(op&(1u<<24))r[14]=pc+4;r[15]=pc+8+(U)(((S)(op<<8))>>6);return;}
 if((op&0x0e000000)==0x08000000){U rn=(op>>16)&15,list=op&65535,num=__builtin_popcount(list);if(!num)die("empty register list",op);U base=reg(rn),up=(op>>23)&1,pre=(op>>24)&1,load=(op>>20)&1;U at=up?base+pre*4:base-num*4+(pre?0:4);for(U i=0;i<16;i++)if(list&(1u<<i)){if(load)putreg(i,readm(at,4));else writem(at,4,i==15?pc+12:r[i]);at+=4;}if(op&(1u<<21))r[rn]=up?base+num*4:base-num*4;return;}
 if((op&0x0c000000)==0x04000000){U rn=(op>>16)&15,d=(op>>12)&15;U offset=op&4095;if(op&(1u<<25)){if(op&16)die("invalid reg offset",op);offset=shift(reg(op&15),(op>>5)&3,(op>>7)&31,0,&cc);}U base=reg(rn),next=(op&(1u<<23))?base+offset:base-offset;U at=op&(1u<<24)?next:base;U sz=op&(1u<<22)?1:4;if(op&(1u<<20))putreg(d,readm(at,sz));else writem(at,sz,d==15?pc+12:r[d]);if(!(op&(1u<<24))||(op&(1u<<21)))r[rn]=next;return;}
 if((op&0x0f8000f0)==0x00800090){U hi=(op>>16)&15,lo=(op>>12)&15;Q q=(op&(1u<<22))?(Q)((int64_t)(S)reg(op&15)*(S)reg((op>>8)&15)):(Q)reg(op&15)*reg((op>>8)&15);if(op&(1u<<21))q+=((Q)r[hi]<<32)|r[lo];r[lo]=q;r[hi]=q>>32;if(op&(1u<<20)){n=q>>63;z=!q;}return;}
 if((op&0x0fc000f0)==0x00000090){U dst=(op>>16)&15;result=reg(op&15)*reg((op>>8)&15);if(op&(1u<<21))result+=reg((op>>12)&15);r[dst]=result;if(op&(1u<<20))nz(result);return;}
 if((op&0x0e000090)==0x00000090){U rn=(op>>16)&15,d=(op>>12)&15,kind=(op>>5)&3,offset=(op&(1u<<22))?((op>>4)&0xf0)|(op&15):reg(op&15);U base=reg(rn),next=(op&(1u<<23))?base+offset:base-offset,at=op&(1u<<24)?next:base;if(!kind)die("unknown extra load/store",op);if(op&(1u<<20)){result=kind==1?readm(at,2):kind==2?(U)(S)(int8_t)readm(at,1):(U)(S)(int16_t)readm(at,2);putreg(d,result);}else{if(kind!=1)die("unknown extra store",op);writem(at,2,reg(d));}if(!(op&(1u<<24))||(op&(1u<<21)))r[rn]=next;return;}
 if((op&0x0c000000)==0){U type=(op>>21)&15,flags=(op>>20)&1;d=(op>>12)&15;a=reg((op>>16)&15);if(op&(1u<<25)){U k=((op>>8)&15)*2;b=ror(op&255,k);if(k)cc=b>>31;}else{int by=(op>>4)&1;if(by&&(op&128))die("unimplemented data processing",op);b=shift(reg(op&15),(op>>5)&3,by?reg((op>>8)&15)&255:(op>>7)&31,by,&cc);}int logical=0,write=1;
 switch(type){case 0:result=a&b;logical=1;break;case 1:result=a^b;logical=1;break;case 2:result=a-b;if(flags)subflags(a,b,0,result);break;case 3:result=b-a;if(flags)subflags(b,a,0,result);break;case 4:result=a+b;if(flags)addflags(a,b,0,result);break;case 5:result=a+b+c;if(flags)addflags(a,b,c,result);break;case 6:result=a-b-!c;if(flags)subflags(a,b,!c,result);break;case 7:result=b-a-!c;if(flags)subflags(b,a,!c,result);break;case 8:result=a&b;logical=1;flags=1;write=0;break;case 9:result=a^b;logical=1;flags=1;write=0;break;case 10:result=a-b;subflags(a,b,0,result);write=0;break;case 11:result=a+b;addflags(a,b,0,result);write=0;break;case 12:result=a|b;logical=1;break;case 13:result=b;logical=1;break;case 14:result=a&~b;logical=1;break;default:result=~b;logical=1;}
 if(flags&&logical){nz(result);c=cc;}if(write)putreg(d,result);return;}
 die("unsupported instruction",op);
}
int main(int argc,char**argv){
 if(argc!=8){fprintf(stderr,"usage: harness rom frames_addr track_addr expected_track race_addr car_addr slot\n");return 2;}
 FILE*f=fopen(argv[1],"rb");assert(f);rom_size=fread(rom,1,sizeof rom,f);fclose(f);frames_addr=strtoul(argv[2],0,16);track_addr=strtoul(argv[3],0,16);expected_track=strtoul(argv[4],0,16);race_addr=strtoul(argv[5],0,16);car_addr=strtoul(argv[6],0,16);slot=strtoul(argv[7],0,10);assert(slot<5);
 memset(iw,0xa5,sizeof iw);memset(ew,0xa5,sizeof ew);memset(sr,0xff,sizeof sr);r[15]=0x08000000;
 for(;steps<400000000;){step();if(r[13]>=0x03000000&&r[13]<min_sp)min_sp=r[13];if((steps&4095)==0){U fno=raw(frames_addr,4);if(fno<1000000&&fno!=last_frame){last_frame=fno;if(fno<=10||fno%10==0){printf("frame %u track=%08x race=%u/%u display=%04x dma=%u pc=%08x\n",fno,raw(track_addr,4),raw(race_addr,4),raw(race_addr+4,4),raw(0x04000000,2),dma_count,pc);fflush(stdout);}if(fno==30||fno==90||fno==120||fno==150||fno==180)printf("VIEW slot %u frame %u colors %u x %d y %d z %d progress %d steps %u\n",slot,fno,frame_colors(fno,1),(S)raw(car_addr,4)/256,(S)raw(car_addr+4,4)/256,(S)raw(car_addr+8,4)/256,(S)raw(race_addr+12,4),raw(race_addr+32,4));if(fno>=180)break;}}}
 if(last_frame<180)die("frame timeout",last_frame);if(raw(track_addr,4)!=expected_track)die("wrong default track",raw(track_addr,4));if(raw(0x04000020,2)!=256||raw(0x04000026,2)!=256)die("BG2 affine not identity",raw(0x04000020,2));
 if(raw(race_addr+4,4)!=3+slot || raw(race_addr,4)!=0 || raw(race_addr+8,4)!=3)die("original arcade race not active",raw(race_addr+4,4));
 if(raw(race_addr+32,4)<60 || (S)raw(race_addr+12,4)<=-1050)die("no actual driven race progress",raw(race_addr+12,4));
 U offset=(raw(0x04000000,2)&16)?0xa000:0;U colors[256]={0},unique=0;for(U i=0;i<240*160;i++)colors[vr[offset+i]]++;for(U i=0;i<256;i++)unique+=colors[i]>0;fprintf(stderr,"final unique colors %u\n",unique);assert(unique>12);assert(dma_count>100);
 printf("PASS: slot %u, %u ARM-rendered/presented frames; %u framebuffer colors; %llu instructions; stack low %08x; car (%d,%d,%d); race steps %u, progress %d\n",slot,last_frame,unique,(unsigned long long)steps,min_sp,(S)raw(car_addr,4),(S)raw(car_addr+4,4),(S)raw(car_addr+8,4),raw(race_addr+32,4),(S)raw(race_addr+12,4));
 return 0;
}
