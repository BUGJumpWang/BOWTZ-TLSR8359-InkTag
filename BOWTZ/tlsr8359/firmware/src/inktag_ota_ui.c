#include <stdint.h>
#include <stddef.h>
#include "tl_common.h"
#include "stack/ble/ble.h"
#include "stack/ble/service/ble_ll_ota.h"
#include "ota.h"
#include "epd.h"
#include "inktag_ota_ui.h"
#include "inktag_ota_progress.h"

#define INKTAG_OTA_ATT_DATA_BYTES 20u
#define DISPLAY_BUDGET (20000u * CLOCK_16M_SYS_TIMER_CLK_1MS)
#define MESSAGE_HOLD (500u * CLOCK_16M_SYS_TIMER_CLK_1MS)

enum { IDLE, RECEIVING, STAGED, VERIFYING, VERIFIED, SUBMITTED, FAILED };
enum { BAD_INDEX=1, BAD_CRC, BAD_HEADER, BAD_END, BAD_STAGE, BAD_IMAGE, BAD_FRAME };
static RAM inktag_ota_progress_t m_progress;
static RAM uint16_t m_session;
static RAM uint8_t phase,reason,waiting_drawn,recovery_pending,m_failure_pending;
static RAM uint8_t shown,receiving_drawn;
static RAM volatile uint8_t query_token;
static RAM uint32_t query_tick;
static RAM uint32_t verified,total,commit_tick,shown_tick;
static RAM union {
    uint32_t align;
    uint8_t raw[offsetof(rf_packet_att_write_t,value)+6u];
} pending_end;

static void put32(uint8_t *out,uint32_t value)
{
    unsigned i;
    for(i=0u;i<4u;i++) out[i]=(uint8_t)(value>>(8u*i));
}

void inktag_ota_ui_status(uint8_t out[20])
{
    out[0]='B';out[1]='Z';out[2]='O';out[3]=3u;
    out[4]=phase;out[5]=reason;
    out[6]=(uint8_t)m_session;out[7]=(uint8_t)(m_session>>8);
    out[8]=(uint8_t)m_progress.next_packet_index;out[9]=(uint8_t)(m_progress.next_packet_index>>8);
    put32(out+10u,m_progress.total_bytes);
    if(phase==IDLE || phase==RECEIVING){
        uint16_t interval=bls_ll_getConnectionInterval();
        uint16_t latency=bls_ll_getConnectionLatency();
        put32(out+14u,(uint32_t)interval|((uint32_t)latency<<16));
        out[18]=(uint8_t)blc_att_getEffectiveMtuSize(0u);
    }else{
        put32(out+14u,verified);
        out[18]=shown;
    }
    out[19]=epd_update_state;
}

void inktag_ota_ui_begin(void)
{
    if(!++m_session) ++m_session;
    inktag_ota_progress_begin(&m_progress,BOWTZ_OTA_MAX_FW_SIZE_K*1024u);
    phase=RECEIVING; reason=waiting_drawn=recovery_pending=m_failure_pending=shown=0u;
    verified=total=commit_tick=shown_tick=0u;
    query_token=receiving_drawn=0u;
}

void inktag_ota_ui_recovery_start(void)
{
    inktag_ota_ui_begin();
    recovery_pending=1u;
    if(!blcOta.ota_start_flag){phase=IDLE;m_progress.active=0u;}
}

static int fail(uint8_t code)
{
    reason=code;phase=FAILED;m_progress.active=0u;m_failure_pending=1u;
    return 0;
}

void inktag_ota_ui_result(int result)
{
    if(result!=OTA_SUCCESS) fail((uint8_t)(0x80u+result));
}

static int receive_block(void *packet,uint8_t *payload,uint16_t index,uint16_t payload_length)
{
    if(phase!=RECEIVING) return 0;
    if(payload_length!=INKTAG_OTA_ATT_DATA_BYTES) return fail(BAD_FRAME);
    if(index!=m_progress.next_packet_index){if(!reason) reason=BAD_INDEX;return 0;}
    if((uint32_t)index*16u>=m_progress.max_bytes) return fail(BAD_HEADER);
    if(crc16(payload,18)!=(uint16_t)(payload[18]|((uint16_t)payload[19]<<8))){reason=BAD_CRC;return 0;}
    if(!inktag_ota_progress_accept(&m_progress,index,payload+2u,16u)) return fail(BAD_FRAME);
    if(index==1u && (!m_progress.total_known || m_progress.total_bytes<36u ||
        (m_progress.total_bytes&3u) || m_progress.header[6]!=0u)) return fail(BAD_HEADER);
    reason=0u;
    {
        int result=otaWrite(packet);
        if(phase==RECEIVING && blcOta.ota_start_flag) blt_ota_start_tick=clock_time();
        if(phase==RECEIVING && m_progress.total_known && m_progress.received_bytes==m_progress.total_bytes)
            phase=STAGED;
        return result;
    }
}

static void queue_status(uint8_t token)
{
    query_tick=clock_time();
    query_token=token;
}

static uint16_t read16(const uint8_t *p)
{
    return (uint16_t)(p[0]|((uint16_t)p[1]<<8));
}

static int receive_group(const uint8_t *packet,uint8_t *payload,uint16_t length)
{
    static RAM union {
        uint32_t align;
        uint8_t raw[offsetof(rf_packet_att_write_t,value)+INKTAG_OTA_ATT_DATA_BYTES];
    } frame;
    uint8_t *block=frame.raw+offsetof(rf_packet_att_write_t,value);
    uint16_t first,count,n,i,crc;
    if(length<25u || length>233u || (length-9u)%16u || !payload[2]) return 0;
    if(read16(payload+3u)!=m_session) return 0;
    queue_status(payload[2]);
    if(phase!=RECEIVING) return 0;
    if(crc16(payload,length-2u)!=read16(payload+length-2u)){reason=BAD_CRC;return 0;}
    first=read16(payload+5u);
    count=(uint16_t)((length-9u)/16u);
    if(first<m_progress.next_packet_index) return 0;
    if(first!=m_progress.next_packet_index){reason=BAD_INDEX;return 0;}
    if((!m_progress.total_known && first+count>2u) ||
       (m_progress.total_known && first+count>(m_progress.total_bytes+15u)/16u)) return fail(BAD_FRAME);
    for(i=0;i<offsetof(rf_packet_att_write_t,value);++i) frame.raw[i]=packet[i];
    frame.raw[offsetof(rf_packet_att_write_t,l2capLen)]=23u;
    frame.raw[offsetof(rf_packet_att_write_t,l2capLen)+1u]=0u;
    for(n=0;n<count && phase==RECEIVING && blcOta.ota_start_flag;n++){
        uint16_t index=(uint16_t)(first+n);
        block[0]=(uint8_t)index;block[1]=(uint8_t)(index>>8);
        for(i=0;i<16u;i++) block[2u+i]=payload[7u+16u*n+i];
        crc=crc16(block,18);
        block[18]=(uint8_t)crc;block[19]=(uint8_t)(crc>>8);
        receive_block(frame.raw,block,index,INKTAG_OTA_ATT_DATA_BYTES);
        if(reason) break;
    }
    return 0;
}

int inktag_ota_ui_write(void *packet)
{
    rf_packet_att_write_t *request=(rf_packet_att_write_t *)packet;
    uint8_t *payload;
    uint16_t payload_length,index;
    if(!request || request->l2capLen<5u) return 0;
    payload=(uint8_t *)packet+offsetof(rf_packet_att_write_t,value);
    payload_length=(uint16_t)(request->l2capLen-3u);
    index=(uint16_t)(payload[0]|((uint16_t)payload[1]<<8));
    if(index==0xfef0u){
        if(payload_length==3u && payload[2]) queue_status(payload[2]);
        return 0;
    }
    if(index==CMD_OTA_FW_VERSION || index==CMD_OTA_START){
        if(payload_length!=2u || blcOta.ota_start_flag) return 0;
        return otaWrite(packet);
    }
    if(!blcOta.ota_start_flag || !m_progress.active || (phase!=RECEIVING && phase!=STAGED)) return 0;
    if(index==0xfef1u) return receive_group((const uint8_t *)packet,payload,payload_length);
    if(index==CMD_OTA_END){
        uint16_t last,check;
        unsigned i;
        if(payload_length!=6u || phase!=STAGED) return fail(BAD_END);
        last=(uint16_t)(payload[2]|((uint16_t)payload[3]<<8));
        check=(uint16_t)(payload[4]|((uint16_t)payload[5]<<8));
        if((uint16_t)(last^check)!=0xffffu || last+1u!=m_progress.next_packet_index ||
           !m_progress.total_known || m_progress.received_bytes!=m_progress.total_bytes) return fail(BAD_END);
        if(!bowtz_ota_staged_verify_begin(m_progress.total_bytes)) return fail(BAD_STAGE);
        for(i=0u;i<sizeof(pending_end.raw);i++) pending_end.raw[i]=((uint8_t *)packet)[i];
        total=m_progress.total_bytes;commit_tick=clock_time();phase=VERIFYING;
        return 0;
    }
    return receive_block(packet,payload,index,payload_length);
}

void inktag_ota_ui_snapshot(inktag_ota_ui_progress_t *snapshot)
{
    if(!snapshot)return;
    snapshot->received_bytes=m_progress.received_bytes;snapshot->total_bytes=m_progress.total_bytes;
    snapshot->session=m_session;snapshot->total_known=m_progress.total_known;snapshot->active=m_progress.active;
}
uint8_t inktag_ota_ui_failure_pending(void){return m_failure_pending;}
void inktag_ota_ui_failure_ack(void){m_failure_pending=0u;}

uint8_t inktag_ota_ui_process(uint8_t ota_active)
{
    uint32_t now;
    uint8_t step,token=query_token;
    if(token){
        if((uint32_t)(clock_time()-query_tick)>=1000u*CLOCK_16M_SYS_TIMER_CLK_1MS ||
           bowtz_ota_notify_status(token)){
            if(query_token==token) query_token=0u;
        }
        if(!ota_active && query_token) return 1u;
    }
    if(!ota_active && !recovery_pending && !m_failure_pending) return 0u;
    if(epd_update_state) (void)epd_state_handler();
    if(ota_active && phase==VERIFYING){
        uint8_t result=bowtz_ota_staged_verify_step(&verified,&total);
        if(result==2u) fail(BAD_IMAGE);
        else if(result==1u) phase=VERIFIED;
    }
    if(m_failure_pending){
        if(!epd_update_state){
            epd_ota_display_text(verified,total,total!=0u,"UPDATE FAILED");
            inktag_ota_ui_failure_ack();
        }
        return 1u;
    }
    if(recovery_pending && !epd_update_state && (phase==IDLE || phase==RECEIVING)){
        epd_invalidate_reference_frame();epd_ota_recovery_display();
        recovery_pending=0u;receiving_drawn=1u;
        return 1u;
    }
    if(!ota_active) return 1u;
    if(phase==RECEIVING && !receiving_drawn && !epd_update_state){
        epd_invalidate_reference_frame();
        epd_ota_display_text(0u,0u,0u,"RECEIVING FIRMWARE");
        receiving_drawn=1u;
    }
    if((phase==STAGED || phase==VERIFYING) && !waiting_drawn && !epd_update_state){
        if(!receiving_drawn) epd_invalidate_reference_frame();
        epd_ota_display_text(m_progress.received_bytes,0u,0u,"READY TO WRITE");
        waiting_drawn=1u;
    }
    if(phase!=VERIFYING && phase!=VERIFIED) return 1u;
    now=clock_time();
    if(phase==VERIFIED && ((uint32_t)(now-commit_tick)>=DISPLAY_BUDGET ||
       (shown==100u && !epd_update_state && (uint32_t)(now-shown_tick)>=MESSAGE_HOLD))){
        if(!blcOta.ota_start_flag) return fail(BAD_STAGE);
        phase=SUBMITTED;m_progress.active=0u;
        (void)otaWrite(pending_end.raw);
        return 1u;
    }
    if(epd_update_state || shown>=100u) return 1u;
    step=(uint8_t)(shown+20u);
    if(verified*100u>=(uint32_t)step*total && (step<100u || phase==VERIFIED)){
        epd_ota_display_text((total*step+99u)/100u,total,1u,
            step==100u?"OTA Complete. Resetting.":"VERIFYING FIRMWARE");
        shown=step;shown_tick=clock_time();
    }
    return 1u;
}
