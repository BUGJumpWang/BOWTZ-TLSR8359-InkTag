#include <stdint.h>
#if defined(WZBZ_HOST_TEST)
#include <string.h>
#else
#include "tl_common.h"
#include "app_config.h"
#endif
#include "wzbz_legacy_ota.h"

#ifndef _attribute_ram_code_
#define _attribute_ram_code_
#endif
#ifndef WZBZ_OTA_CMD_OUT_DP_H
#error WZBZ_OTA_CMD_OUT_DP_H must be supplied by app_config.h
#endif
#ifndef REG_ADDR8
#define REG_ADDR8(a) (*(volatile uint8_t *)(uintptr_t)(a))
#endif
extern void flash_write_page(unsigned long addr, unsigned long len, unsigned char *buf);
extern void flash_read_page(unsigned long addr, unsigned long len, unsigned char *buf);
extern void flash_erase_sector(unsigned long addr);
extern unsigned char irq_disable(void);
extern uint8_t analog_read(uint8_t addr);
extern void analog_write(uint8_t addr, uint8_t value);
extern int bls_att_pushNotifyData(uint16_t handle, uint8_t *data, int len);
extern void epd_ota_display(uint32_t received, uint32_t total, uint8_t known, uint8_t failed);

#define SECTOR_SIZE 4096u
#define SYS_DEEP_ANA_REG 0x3cu
#define SYS_NEED_REINIT_EXT32K 0x01u
typedef struct { uint32_t size,expected_crc,received,crc; uint8_t active,finished,failed,apply_pending,apply_delay,shown_bucket,display_started; } ota_state_t;
static ota_state_t s;
uint8_t wzbz_legacy_ota_ccc[2];
extern uint8_t epd_update_state;
typedef struct { uint32_t dma_len; uint8_t type,rf_len; uint16_t l2capLen,chanId; uint8_t opcode,handle,handle1,value; } rf_packet_att_write_t;
static uint32_t get32(const uint8_t*p){return(uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void put32(uint8_t*p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static uint32_t crc_add(uint32_t c,const uint8_t*p,uint32_t n){uint32_t i;unsigned b;for(i=0;i<n;i++){c^=p[i];for(b=0;b<8;b++)c=(c>>1)^((c&1u)?0xedb88320u:0u);}return c;}
static void notify(uint8_t*p,uint8_t n){if(wzbz_legacy_ota_ccc[0]&1u)(void)bls_att_pushNotifyData(WZBZ_OTA_CMD_OUT_DP_H,p,n);}
static void reply(uint8_t op,uint8_t status){uint8_t p[2]={op,status};notify(p,2);}
static void data_error(uint8_t status){reply(0x82,status);s.failed=1;s.active=0;}
static void handle(const uint8_t*p,uint16_t len){uint8_t out[11],buf[256];uint32_t off,n,pos,c;if(!len)return;
 switch(p[0]){
 case 1:
  if(len!=9){reply(0x81,1);return;}s.size=get32(p+1);s.expected_crc=get32(p+5);s.received=0;s.crc=0xffffffffu;s.finished=0;s.failed=0;s.apply_pending=0;s.display_started=0;
  if(!s.size||s.size>WZBZ_LEGACY_OTA_MAX_SIZE){s.active=0;reply(0x81,1);return;}
  for(pos=0;pos<s.size;pos+=SECTOR_SIZE)flash_erase_sector(WZBZ_LEGACY_OTA_STAGE_BASE+pos);
  s.active=1;reply(0x81,0);break;
 case 2:
  if(!s.active){data_error(5);return;}if(len<5){data_error(1);return;}
  off=(uint32_t)p[1]|((uint32_t)p[2]<<8)|((uint32_t)p[3]<<16);n=len-4u;
  if(n>WZBZ_LEGACY_OTA_MAX_CHUNK){data_error(1);return;}if(off!=s.received){data_error(4);return;}if(n>s.size-s.received){data_error(6);return;}
  flash_write_page(WZBZ_LEGACY_OTA_STAGE_BASE+off,n,(uint8_t*)(p+4));flash_read_page(WZBZ_LEGACY_OTA_STAGE_BASE+off,n,buf);if(memcmp(buf,p+4,n)){data_error(7);return;}s.crc=crc_add(s.crc,p+4,n);s.received+=n;break;
 case 3:
  if(len!=1||!s.active){reply(0x83,5);return;}if(s.received!=s.size){s.active=0;reply(0x83,6);return;}
  if((s.crc^0xffffffffu)!=s.expected_crc){s.active=0;reply(0x83,2);return;}
  flash_read_page(WZBZ_LEGACY_OTA_STAGE_BASE,sizeof(buf),buf);if(memcmp(buf+8,"KNLT",4)||get32(buf+0x18)+4u!=s.size){s.active=0;reply(0x83,6);return;}
  c=0xffffffffu;for(pos=0;pos<s.size;pos+=sizeof(buf)){n=s.size-pos;if(n>sizeof(buf))n=sizeof(buf);flash_read_page(WZBZ_LEGACY_OTA_STAGE_BASE+pos,n,buf);c=crc_add(c,buf,n);}if((c^0xffffffffu)!=s.expected_crc){s.active=0;reply(0x83,7);return;}
  s.active=0;s.finished=1;reply(0x83,0);break;
 case 4:
  if(len!=1)return;
  out[0]=0x84;put32(out+1,s.received);put32(out+5,s.crc^0xffffffffu);out[9]=(uint8_t)WZBZ_LEGACY_OTA_MAX_CHUNK;out[10]=0;notify(out,11);break;
 case 5:
  if(len!=1)return;
  if(s.finished){s.apply_pending=1;s.apply_delay=2;reply(0x85,0);}else reply(0x85,5);break;
 default:break;
 }}
void wzbz_legacy_ota_write(void*packet){const rf_packet_att_write_t*r=(const rf_packet_att_write_t*)packet;uint16_t len;if(!r||r->l2capLen<4u)return;len=(uint16_t)(r->l2capLen-3u);handle(&r->value,len);}
_attribute_ram_code_ static void legacy_apply_copy(uint32_t size){uint32_t a;uint8_t buf[256];(void)irq_disable();for(a=0;a<WZBZ_LEGACY_OTA_MAX_SIZE;a+=SECTOR_SIZE)flash_erase_sector(a);for(a=0;a<size;a+=sizeof(buf)){uint32_t n=size-a;if(n>sizeof(buf))n=sizeof(buf);flash_read_page(WZBZ_LEGACY_OTA_STAGE_BASE+a,n,buf);flash_write_page(a,n,buf);}
#ifndef WZBZ_HOST_TEST
 analog_write(SYS_DEEP_ANA_REG,(uint8_t)(analog_read(SYS_DEEP_ANA_REG)&~SYS_NEED_REINIT_EXT32K));REG_ADDR8(0x6f)=0x20;while(1){}
#endif
}
void wzbz_legacy_ota_process(void){uint8_t b=s.size?(uint8_t)((s.received*100u)/s.size/5u):0;if(b>20)b=20;if((s.active||s.finished||s.failed||s.apply_pending)&&(!s.display_started||b!=s.shown_bucket||s.failed)&&!epd_update_state){s.display_started=1;s.shown_bucket=b;epd_ota_display(s.received,s.size,s.size!=0,s.failed);}if(!s.apply_pending)return;if(s.apply_delay){s.apply_delay--;return;}if(epd_update_state)return;s.apply_pending=0;legacy_apply_copy(s.size);}
uint8_t wzbz_legacy_ota_active(void){return s.active;}
