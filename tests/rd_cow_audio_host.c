/* DMA/control-state witness: not an audio-output or hardware sound test. */
#include <assert.h>
#include <stdio.h>
#include <sys/mman.h>
#include "sound.c"
s32 rd_current_slot=0;
static s32 music_on;
s32 music_active(void){return music_on;}
void music_set_mute(s32 mute){if(mute)music_on=0;}
static void clock_set(u32 now){REG_GAME_TLO=(u16)now;REG_GAME_THI=(u16)(now>>16);}
int main(void){
 void *mem=mmap((void*)0x04000000,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);assert(mem==(void*)0x04000000);
 Car c={0};c.x=10983*256;c.y=146*256;c.z=6333*256;clock_set(0xffff0000u);
 cow_step(&c);assert(cow_active&&cow_latched);assert(COW_DMA_CTL==0xB6400004&&COW_TIMER==0x0080FC00&&COW_DMA_DST==0x040000A0&&REG_SNDDSCNT==0x0306);
 u32 started=cow_started;clock_set(started+RD_COW_SAMPLES*1024u);cow_step(&c);assert(!cow_active&&cow_latched&&!COW_DMA_CTL&&!COW_TIMER);
 cow_step(&c);assert(!cow_active);c.x+=300*256;cow_step(&c);assert(!cow_latched);c.x-=300*256;cow_step(&c);assert(cow_active);
 sound_mode(2);assert(!cow_active&&!COW_DMA_CTL&&cow_muted);cow_step(&c);assert(!cow_active);
 sound_mode(0);c.x+=300*256;cow_step(&c);c.x-=300*256;music_on=1;COW_DMA_CTL=0x12345678;cow_step(&c);assert(!cow_active&&COW_DMA_CTL==0x12345678);
 music_on=0;cow_step(&c);assert(cow_active);music_on=1;COW_DMA_CTL=0x87654321;cow_step(&c);assert(!cow_active&&COW_DMA_CTL==0x87654321);
 #ifdef WITH_RD_ORIGINAL_COW
 assert(RD_COW_SAMPLES>=15290 && RD_COW_SAMPLES<=15340);
 #endif
 // Encounter a different cow without leaving the first cow's rearm radius.
 music_on=0;sound_silence();rd_current_slot=1;c.x=8411*256;c.y=0;c.z=9025*256;
 cow_step(&c);assert(cow_active);clock_set(cow_started+RD_COW_SAMPLES*1024u);cow_step(&c);assert(!cow_active);
 c.x=8493*256;c.z=9073*256;cow_step(&c);assert(cow_active);
 sound_silence();
 assert(sizeof(rd_cow_pcm)>=RD_COW_SAMPLES+32768);int peak=0;for(u32 i=0;i<RD_COW_SAMPLES;i++){int a=rd_cow_pcm[i];if(a<0)a=-a;if(a>peak)peak=a;}assert(peak>30);for(u32 i=RD_COW_SAMPLES;i<sizeof(rd_cow_pcm);i++)assert(rd_cow_pcm[i]==0);
 printf("PASS cow PCM peak=%d/127, %u samples, hardware timer wrap, one-shot, rearm, mute and music ownership\n",peak,RD_COW_SAMPLES);
}
