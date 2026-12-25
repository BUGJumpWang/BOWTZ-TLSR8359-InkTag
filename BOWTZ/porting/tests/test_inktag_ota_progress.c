#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "inktag_ota_progress.h"

static void packet(inktag_ota_progress_t *progress,uint16_t index,const uint8_t *data)
{
    assert(inktag_ota_progress_accept(progress,index,data,INKTAG_OTA_DATA_BYTES));
}

int main(void)
{
    inktag_ota_progress_t progress;
    uint8_t image[64];
    uint32_t declared=60u;
    unsigned i;
    memset(image,0,sizeof(image));
    image[8]='K';image[9]='N';image[10]='L';image[11]='T';
    image[0x18]=(uint8_t)declared;image[0x19]=(uint8_t)(declared>>8);
    image[0x1a]=(uint8_t)(declared>>16);image[0x1b]=(uint8_t)(declared>>24);
    inktag_ota_progress_begin(&progress,192u*1024u);
    assert(progress.max_bytes==196608u);
    assert(!progress.total_known && progress.active);
    assert(!inktag_ota_progress_accept(&progress,1u,image+16,16u));
    packet(&progress,0u,image);
    assert(progress.received_bytes==16u && !progress.total_known);
    packet(&progress,1u,image+16);
    assert(progress.total_known && progress.total_bytes==64u);
    assert(progress.received_bytes==32u && inktag_ota_progress_percent(&progress)==50u);
    assert(!inktag_ota_progress_accept(&progress,1u,image+16,16u));
    packet(&progress,2u,image+32);
    packet(&progress,3u,image+48);
    assert(progress.received_bytes==64u && inktag_ota_progress_percent(&progress)==100u);
    progress.active=0u;
    assert(inktag_ota_progress_percent(&progress)==100u);
    inktag_ota_progress_begin(&progress,32u);
    packet(&progress,0u,image);packet(&progress,1u,image+16);packet(&progress,2u,image+32);
    assert(!progress.active && progress.received_bytes==32u);

    declared=192u*1024u-4u;
    image[0x18]=(uint8_t)declared;image[0x19]=(uint8_t)(declared>>8);
    image[0x1a]=(uint8_t)(declared>>16);image[0x1b]=(uint8_t)(declared>>24);
    inktag_ota_progress_begin(&progress,192u*1024u);
    packet(&progress,0u,image);packet(&progress,1u,image+16);
    assert(progress.total_known && progress.total_bytes==192u*1024u);
    declared=192u*1024u-3u;
    image[0x18]=(uint8_t)declared;image[0x19]=(uint8_t)(declared>>8);
    image[0x1a]=(uint8_t)(declared>>16);image[0x1b]=(uint8_t)(declared>>24);
    inktag_ota_progress_begin(&progress,192u*1024u);
    packet(&progress,0u,image);packet(&progress,1u,image+16);
    assert(!progress.total_known && progress.received_bytes==32u);
    inktag_ota_progress_begin(&progress,192u*1024u);
    for(i=8u;i<12u;++i) image[i]=0u;
    packet(&progress,0u,image);packet(&progress,1u,image+16);
    assert(!progress.total_known && progress.received_bytes==32u);
    assert(!inktag_ota_progress_accept(&progress,3u,image+48,16u));
    puts("InkTag native full-BIN OTA progress: exact full-BIN bound, ordered packets, padding clamp and header rejection: PASS");
    return 0;
}
