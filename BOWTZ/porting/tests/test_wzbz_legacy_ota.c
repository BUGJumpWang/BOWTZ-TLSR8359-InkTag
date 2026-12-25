#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define WZBZ_HOST_TEST 1
#define WZBZ_OTA_CMD_OUT_DP_H 7
#include "../wzbz_legacy_ota.c"
static uint8_t flash[0x80000],last[16];uint8_t epd_update_state;static int reboots,notify_count;
void flash_write_page(unsigned long a,unsigned long n,unsigned char*p){memcpy(flash+a,p,n);}
void flash_read_page(unsigned long a,unsigned long n,unsigned char*p){memcpy(p,flash+a,n);}
void flash_erase_sector(unsigned long a){memset(flash+a,0xff,4096);}
unsigned char irq_disable(void){return 0;}
uint8_t analog_read(uint8_t a){(void)a;return 0xff;}
void analog_write(uint8_t a,uint8_t v){(void)a;(void)v;}
int bls_att_pushNotifyData(uint16_t h,uint8_t*p,int n){assert(h==7);memcpy(last,p,n);notify_count++;return 0;}
void epd_ota_display(uint32_t r,uint32_t t,uint8_t k,uint8_t f){(void)r;(void)t;(void)k;(void)f;}
void start_reboot(void){reboots++;}
static uint32_t crc(const uint8_t*p,uint32_t n){return crc_add(0xffffffffu,p,n)^0xffffffffu;}
static void send(const uint8_t*p,uint16_t n){struct packet {uint32_t dma_len;uint8_t type,rf_len;uint16_t l2capLen,chanId;uint8_t opcode,handle,handle1,value[80];}a={0};a.l2capLen=n+3;memcpy(&a.value,p,n);wzbz_legacy_ota_write(&a);}
int main(void){uint8_t image[64]={0},p[80];uint32_t c;wzbz_legacy_ota_ccc[0]=1u;memset(flash,0,sizeof(flash));memcpy(image+8,"KNLT",4);for(unsigned i=0;i<64;i++)if(i<8||i>=12)image[i]=(uint8_t)i;image[0x18]=60;image[0x19]=image[0x1a]=image[0x1b]=0;c=crc(image,64);
 p[0]=1;put32(p+1,64);put32(p+5,c);send(p,9);assert(s.active&&last[0]==0x81&&last[1]==0);
 p[0]=2;p[1]=p[2]=p[3]=0;memcpy(p+4,image,64);send(p,68);assert(s.received==64);
 p[0]=4;send(p,1);assert(last[0]==0x84&&last[1]==64&&last[9]==240&&last[10]==0);
 p[0]=3;send(p,1);assert(s.finished&&last[0]==0x83&&last[1]==0);
 p[0]=5;send(p,1);assert(s.apply_pending&&last[0]==0x85);wzbz_legacy_ota_process();assert(!reboots);wzbz_legacy_ota_process();assert(!reboots);wzbz_legacy_ota_process();assert(!memcmp(flash,image,64));
 puts("WZBZ legacy OTA framing, notifications, validation and deferred apply: PASS");return 0;}
