// Actual race/menu persistence logic with a synthetic 32 KiB battery save.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "race.c"
volatile u8 test_sram[0x8000];
u8 g_stunt_vehicle,g_vrd_race_vehicle;
int main(void){
    memset((void*)test_sram,0xA5,sizeof(test_sram));
    SourceRecords old={{101,102,103,104,105},{201,202,203,204,205}};
    save_blob(SOURCE_RECORD_MAGIC,SOURCE_RECORD_AT,&old,sizeof(old));
    u8 before[0x8000];memcpy(before,(const void*)test_sram,sizeof(before));
    race_records_load();
    for(int k=0;k<3;k++){
        g_vrd_race_vehicle=k;
        for(int i=0;i<5;i++){
            assert(race_best_lap(TRACK_VRD_FIRST+i)==(k?0:old.best_lap[i]));
            assert(race_best_time(TRACK_VRD_FIRST+i)==(k?0:old.best_race[i]));
        }
    }
    assert(memcmp(before,(const void*)test_sram,sizeof(before))==0);
    for(int k=1;k<3;k++){
        g_vrd_race_vehicle=k;class_records()->best_lap[2]=1000*k;class_records()->best_race[2]=3000*k;
        u32 address=ALT_RECORD_AT(k-1);memcpy(before,(const void*)test_sram,sizeof(before));race_records_save(TRACK_VRD_FIRST+2);
        assert(memcmp(before,(const void*)test_sram,address)==0);
        assert(memcmp(before+address+48,(const void*)test_sram+address+48,sizeof(before)-address-48)==0);
    }
    memset(alt_recs,0,sizeof(alt_recs));race_records_load();
    for(int k=1;k<3;k++){g_vrd_race_vehicle=k;assert(race_best_lap(TRACK_VRD_FIRST+2)==1000*k);assert(race_best_time(TRACK_VRD_FIRST+2)==3000*k);}
    test_sram[ALT_RECORD_AT(0)+4]^=1;race_records_load();
    g_vrd_race_vehicle=1;assert(race_best_lap(TRACK_VRD_FIRST+2)==0);
    g_vrd_race_vehicle=2;assert(race_best_lap(TRACK_VRD_FIRST+2)==2000);
    g_vrd_race_vehicle=0;assert(race_best_lap(TRACK_VRD_FIRST+2)==103);
    // Preference bank is independent of Formula, Stock, Prototype and stunt banks.
    g_vrd_race_vehicle=2;memcpy(before,(const void*)test_sram,sizeof(before));save_race_vehicle();
    assert(memcmp(before,(const void*)test_sram,0x7D80)==0);
    assert(memcmp(before+0x7D89,(const void*)test_sram+0x7D89,sizeof(before)-0x7D89)==0);
    assert(sizeof(Car)==224 && sizeof(Race)==116);
    puts("PASS: three class records, legacy Formula, corrupted-bank isolation, preference address and unchanged state sizes");
}
