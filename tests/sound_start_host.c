/* Verify actual GBA MMIO initialization and immediate UI note, not speaker output. */
#include <assert.h>
#include <stdio.h>
#include <sys/mman.h>
#include "sound.c"
s32 car_speed(const Car*c){(void)c;return 0;}
int main(void){void*p=mmap((void*)0x04000000,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);assert(p==(void*)0x04000000);int bad=0;
 sound_init();u16 bias=*(volatile u16*)0x04000088;printf("bias=%04x master=%04x\n",bias,REG_SNDSTAT);bad+=bias!=0x200||!(REG_SNDSTAT&0x80);
 sound_play(SFX_BEEP);printf("menu tone %04x %04x\n",REG_SND1CNT,REG_SND1FREQ);bad+=!(REG_SND1CNT&0xf000)||!(REG_SND1FREQ&RESTART);
 sound_mode(2);bad+=REG_SNDDMGCNT!=0||REG_SND3SEL!=0;sound_mode(0);Car c={0};c.rpm=2000;c.throttle=1;sound_step(&c);printf("engine wave=%04x volume=%04x frequency=%04x route=%04x\n",REG_SND3SEL,REG_SND3CNT,REG_SND3FREQ,REG_SNDDMGCNT);bad+=!(REG_SND3SEL&0x80)||!(REG_SND3CNT&0xe000)||REG_SNDDMGCNT!=0xff77;
 // The recorded RPM must produce engine audio during replay, pause must mute it.
 sound_silence();sound_replay_step(&c,0);bad+=!(REG_SND3SEL&0x80)||!(REG_SND3CNT&0xe000);sound_replay_step(&c,1);bad+=REG_SND3SEL!=0||REG_SND1CNT!=0;
 sound_mode(2);sound_replay_step(&c,0);bad+=REG_SND3SEL!=0||REG_SNDDMGCNT!=0;
 return bad!=0;}
