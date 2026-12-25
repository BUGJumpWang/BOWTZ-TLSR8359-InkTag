#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ota.h"
#include "inktag_ota_ui.h"
#include "inktag_protocol_core.h"
#include "stack/ble/service/ble_ll_ota.h"

#define SLOT (BOWTZ_OTA_MAX_FW_SIZE_K*1024u)
#define BANK_B 0x40000u
static uint8_t flash[0x80000u], before[SLOT], image[SLOT];
static unsigned accepted, ends;
static uint8_t marker;
uint32_t ota_program_offset;
uint8_t ota_started, epd_update_state;
struct host_ota_service blcOta;
static ota_startCb_t start_cb;
static ota_resIndicateCb_t result_cb;

uint32_t clock_time(void) {static uint32_t ticks;return ticks+=500000u;}
void start_reboot(void) {assert(0);}
void bls_pm_setSuspendMask(unsigned mask) {(void)mask;}
void ble_set_connection_speed(uint16_t speed) {assert(speed==6u);}
void bls_ota_set_fwSize_and_fwBootAddr(int size,int address) {assert(size==192 && address==BANK_B);}
void bls_ota_clearNewFwDataArea(void) {memset(flash+ota_program_offset,255,SLOT);}
void bls_ota_setTimeout(uint32_t timeout) {assert(timeout==180000000u);}
void bls_ota_registerStartCmdCb(ota_startCb_t cb) {start_cb=cb;}
void bls_ota_registerResultIndicateCb(ota_resIndicateCb_t cb) {result_cb=cb;}
uint8_t bowtz_ota_recovery_marker_load(void) {return marker;}
uint8_t bowtz_ota_recovery_marker_store(uint8_t active) {marker=active;return 1u;}
void flash_read_page(unsigned long addr,unsigned long n,uint8_t *out)
{
    assert(addr<=sizeof(flash) && n<=sizeof(flash)-addr);
    memcpy(out,flash+addr,n);
}
void epd_invalidate_reference_frame(void) {}
uint8_t epd_state_handler(void) {return 0;}
void epd_ota_recovery_display(void) {}
void epd_ota_display(uint32_t r,uint32_t t,uint8_t known,uint8_t failed)
{(void)r;(void)t;(void)known;(void)failed;}
void epd_ota_display_text(uint32_t r,uint32_t t,uint8_t known,const char *message)
{(void)r;(void)t;(void)known;(void)message;}
unsigned short crc16(unsigned char *p,int n)
{
    unsigned crc=0xffffu;
    while (n--) {
        crc^=*p++;
        for (unsigned k=0;k<8u;k++) crc=(crc>>1)^((crc&1u)?0xa001u:0u);
    }
    return (unsigned short)crc;
}

int otaWrite(void *packet)
{
    rf_packet_att_write_t *request=packet;
    uint8_t *data=request->value;
    uint16_t op=inktag_read_u16_le(data);
    uint8_t *staged=flash+ota_program_offset;
    if (op==CMD_OTA_START) {
        assert(request->l2capLen==5u && start_cb && !blcOta.ota_start_flag);
        blcOta.ota_start_flag=1u;
        start_cb();
    } else if (op==CMD_OTA_END) {
        assert(request->l2capLen==9u && accepted);
        assert(inktag_read_u16_le(data+2u)==accepted-1u);
        assert((inktag_read_u16_le(data+2u)^inktag_read_u16_le(data+4u))==0xffffu);
        assert(staged[8]==255u);
        ++ends;
        result_cb(OTA_SUCCESS);
    } else {
        assert(request->l2capLen==23u && op==accepted && op*16u<SLOT);
        assert(crc16(data,18)==inktag_read_u16_le(data+18u));
        if (!op) data[10]=255u;
        for (unsigned i=0;i<16u;i++) staged[op*16u+i]&=data[2u+i];
        ++accepted;
    }
    return 0;
}

int main(int argc,char **argv)
{
    assert(argc==5);
    ota_program_offset=(uint32_t)strtoul(argv[3],NULL,0);
    assert(ota_program_offset==0u || ota_program_offset==BANK_B);
    unsigned corrupt=(unsigned)strtoul(argv[4],NULL,10);
    FILE *bin=fopen(argv[1],"rb"),*frames=fopen(argv[2],"rb");
    assert(bin && frames);
    size_t total=fread(image,1,sizeof(image),bin);
    assert(total>=36u && fgetc(bin)==EOF);
    fclose(bin);
    uint8_t *active=flash+(ota_program_offset^BANK_B),*staged=flash+ota_program_offset;
    memset(flash,0x5a,sizeof(flash));
    memcpy(active,image,total);
    memcpy(before,active,SLOT);
    bowtz_ota_configure_early();
    bowtz_ota_recovery_init();
    bowtz_ota_init();
    uint32_t size,checksum;
    bowtz_ota_running_image(&size,&checksum);
    assert(size==total-4u);
    assert(checksum==((uint32_t)image[total-4]<<24 | (uint32_t)image[total-3]<<16 |
                     (uint32_t)image[total-2]<<8 | image[total-1]));
    int len;
    unsigned saw_end=0;
    while ((len=fgetc(frames))!=EOF) {
        rf_packet_att_write_t packet={0};
        assert(len==2 || len==6 || len==20);
        assert(fread(packet.value,1,(size_t)len,frames)==(size_t)len);
        packet.l2capLen=(uint16_t)(len+3);
        if (len==20) assert(crc16(packet.value,18)==inktag_read_u16_le(packet.value+18));
        if (len==6) {
            assert(inktag_read_u16_le(packet.value)==CMD_OTA_END && !saw_end++);
            if (corrupt) staged[total/2u]^=1u;
        }
        (void)inktag_ota_ui_write(&packet);

    }
    fclose(frames);
    for (unsigned step=0u;step<20000u && ends==0u;++step) (void)inktag_ota_ui_process(blcOta.ota_start_flag);
    assert(saw_end==1 && accepted==(total+15u)/16u && ends==!corrupt);
    assert(staged[8]==255u && memcmp(active,before,SLOT)==0);
    assert(flash[0x78000u]==0x5a && flash[0x78150u]==0x5a);
    if (!corrupt) {
        staged[8]='K';
        assert(memcmp(staged,image,total)==0);
    }
    printf("JS uploader -> native handler, %lu B, bank 0x%05lx, %s: PASS\n",(unsigned long)total,
        (unsigned long)ota_program_offset,corrupt?"corrupted stage blocked":"all bytes match, END passed");
    return 0;
}
