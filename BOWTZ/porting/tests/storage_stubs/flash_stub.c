#include <string.h>
static unsigned char f[0x80000];
void flash_read_page(unsigned long a,unsigned long n,unsigned char*p){memcpy(p,f+a,n);}
void flash_write_page(unsigned long a,unsigned long n,unsigned char*p){memcpy(f+a,p,n);}
void flash_erase_sector(unsigned long a){memset(f+a,255,4096);}
void storage_stub_reset(void){memset(f,255,sizeof(f));}
