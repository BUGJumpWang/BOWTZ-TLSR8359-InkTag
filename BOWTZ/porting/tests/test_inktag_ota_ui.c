#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "inktag_ota_ui.h"
#include "stack/ble/service/ble_ll_ota.h"

uint8_t epd_update_state;
uint32_t blt_ota_start_tick;
struct host_ota_service blcOta={1u};
static unsigned display_count,recovery_display_count,invalidate_count,native_write_count,verify_count;
static uint32_t last_received,last_total,ticks;
static unsigned attempts;
uint8_t bowtz_ota_notify_status(uint8_t token){assert(token==17u);return ++attempts==2u;}
static uint8_t last_known,last_failed;
static const char *last_message;
uint32_t clock_time(void){ticks+=500000u;return ticks;}
unsigned short crc16(unsigned char *p,int n){(void)p;assert(n==18);return 0u;}
uint8_t bowtz_ota_staged_verify_begin(uint32_t bytes){assert(bytes==160u);verify_count=0u;return 1u;}
uint8_t bowtz_ota_staged_verify_step(uint32_t *verified,uint32_t *total){
    *total=160u;*verified=160u;return 1u;
}
int otaWrite(void *packet){
    rf_packet_att_write_t *request=(rf_packet_att_write_t *)packet;
    assert(request);
    if(request->l2capLen==23u)return 0;
    assert(request->l2capLen==9u);
    assert(request->value[0]==2u && request->value[1]==255u);
    ++native_write_count;return 0;
}
uint8_t epd_state_handler(void){epd_update_state=0u;return 0u;}
void epd_ota_display(uint32_t received,uint32_t total,uint8_t known,uint8_t failed){
    ++display_count;last_received=received;last_total=total;last_known=known;last_failed=failed;last_message=0;epd_update_state=1u;
}
void epd_ota_display_text(uint32_t received,uint32_t total,uint8_t known,const char *message){
    if(known) assert(received==32u*(display_count-1u));
    ++display_count;last_received=received;last_total=total;last_known=known;last_failed=0u;last_message=message;epd_update_state=1u;
}
void epd_ota_recovery_display(void){++recovery_display_count;epd_ota_display(0u,0u,0u,0u);}
void epd_invalidate_reference_frame(void){++invalidate_count;}
static void send_block(uint16_t index,const uint8_t data[16]){
    rf_packet_att_write_t packet;packet.l2capLen=23u;
    packet.value[0]=(uint8_t)index;packet.value[1]=(uint8_t)(index>>8);
    memcpy(packet.value+2u,data,16u);packet.value[18]=0u;packet.value[19]=0u;
    assert(inktag_ota_ui_write(&packet)==0);
}
int main(void){
    uint8_t block[16]={0};rf_packet_att_write_t end={.l2capLen=9u,.value={2u,255u,9u,0u,246u,255u}};
    inktag_ota_ui_begin();
    assert(inktag_ota_ui_process(1u));
    assert(display_count==1u && last_message && !strcmp(last_message,"RECEIVING FIRMWARE"));
    rf_packet_att_write_t query={.l2capLen=6u,.value={0xf0u,0xfeu,17u}};
    assert(inktag_ota_ui_write(&query)==0);
    for(unsigned i=0;i<4;++i)assert(inktag_ota_ui_process(1u));
    assert(attempts==2u && display_count==1u);
    for(unsigned i=0u;i<10u;++i){
        memset(block,0,sizeof(block));
        if(i==0u){block[8]='K';block[9]='N';block[10]='L';block[11]='T';}
        if(i==1u)block[8]=156u;
        send_block((uint16_t)i,block);
    }
    {inktag_ota_ui_progress_t snapshot;inktag_ota_ui_snapshot(&snapshot);
     assert(snapshot.received_bytes==160u && snapshot.total_bytes==160u && snapshot.total_known);}
    assert(inktag_ota_ui_process(1u));
    assert(last_message && !strcmp(last_message,"READY TO WRITE"));
    assert(inktag_ota_ui_write(&end)==0);
    assert(inktag_ota_ui_write(&end)==0);
    assert(native_write_count==0u);
    for(unsigned i=0u;i<50u && native_write_count==0u;++i)(void)inktag_ota_ui_process(1u);
    assert(native_write_count==1u && last_message && !strcmp(last_message,"OTA Complete. Resetting."));
    assert(last_received==160u && last_total==160u && last_known && !last_failed);
    assert(display_count==7u);
    (void)inktag_ota_ui_write(&end);
    for(unsigned i=0;i<50u;i++) (void)inktag_ota_ui_process(1u);
    assert(native_write_count==1u);
    inktag_ota_ui_recovery_start();
    assert(inktag_ota_ui_process(0u));
    assert(recovery_display_count==1u && invalidate_count>=2u);
    puts("InkTag OTA UI: staged send, deferred END, verified completion, recovery page: PASS");
    return 0;
}
