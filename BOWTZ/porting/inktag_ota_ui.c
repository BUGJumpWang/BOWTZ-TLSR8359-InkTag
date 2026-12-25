#include <stdint.h>
#include "tl_common.h"
#include "stack/ble/ble.h"
#include "stack/ble/service/ble_ll_ota.h"
#include "ota.h"
#include "epd.h"
#include "inktag_ota_ui.h"
#include "inktag_ota_progress.h"

#define INKTAG_OTA_ATT_DATA_BYTES 20u
#define INKTAG_OTA_DISPLAY_BUCKET 20u
#define INKTAG_OTA_COMMIT_SETTLE_MS 250u
#ifndef CLOCK_16M_SYS_TIMER_CLK_1MS
#define CLOCK_16M_SYS_TIMER_CLK_1MS 16000u
#endif
extern uint32_t clock_time(void);
static RAM inktag_ota_progress_t m_progress;
static RAM rf_packet_att_write_t m_pending_end_packet;
static RAM uint16_t m_session;
static RAM uint8_t m_failure_pending;
static RAM uint8_t m_recovery_mode,m_recovery_page_pending;
static RAM uint8_t m_ui_drawn;
static RAM uint8_t m_ui_bucket=0xffu;
static RAM uint8_t m_ui_total_known=0xffu;
static RAM uint16_t m_ui_session;
static RAM uint8_t m_commit_pending,m_commit_wait_display,m_commit_failed;
static RAM uint8_t m_commit_bucket=0xffu;
static RAM uint32_t m_commit_verified,m_commit_total,m_commit_reboot_deadline;

void inktag_ota_ui_begin(void)
{
    m_recovery_mode=0u;m_recovery_page_pending=0u;
    ++m_session;if(!m_session)++m_session;
    m_failure_pending=0u;m_commit_pending=0u;m_commit_wait_display=0u;m_commit_failed=0u;
    m_commit_bucket=0xffu;m_commit_reboot_deadline=0u;
    inktag_ota_progress_begin(&m_progress,BOWTZ_OTA_MAX_FW_SIZE_K*1024u);
    m_ui_drawn=0u;m_ui_bucket=0xffu;m_ui_total_known=0xffu;
}

void inktag_ota_ui_recovery_start(void)
{
    m_recovery_mode=1u;m_recovery_page_pending=1u;
    ++m_session;if(!m_session)++m_session;
    m_failure_pending=0u;m_commit_pending=0u;m_commit_wait_display=0u;m_commit_failed=0u;
    m_commit_bucket=0xffu;m_commit_reboot_deadline=0u;
    inktag_ota_progress_begin(&m_progress,BOWTZ_OTA_MAX_FW_SIZE_K*1024u);
    m_ui_drawn=0u;m_ui_bucket=0xffu;m_ui_total_known=0u;m_ui_session=m_session;
}

void inktag_ota_ui_result(int result)
{
    if(result!=OTA_SUCCESS){
        m_progress.active=0u;m_failure_pending=1u;
        m_commit_pending=0u;m_commit_wait_display=0u;
    }
}

int inktag_ota_ui_write(void *packet)
{
    rf_packet_att_write_t *request=(rf_packet_att_write_t *)packet;
    uint8_t *payload;uint16_t payload_length,index;int result;
    if(!request||request->l2capLen<3u)return 0;
    payload=(uint8_t *)&request->value;payload_length=(uint16_t)(request->l2capLen-3u);
    if(payload_length<2u)return 0;
    index=(uint16_t)(payload[0]|((uint16_t)payload[1]<<8));
    if(index==CMD_OTA_FW_VERSION||index==CMD_OTA_START){
        if(payload_length!=2u||blcOta.ota_start_flag)return 0;
        return otaWrite(packet);
    }
    if(!blcOta.ota_start_flag||!m_progress.active)return 0;
    if(index==CMD_OTA_END){
        uint16_t last,check;
        if(payload_length!=6u||!m_progress.total_known||m_commit_pending||m_commit_wait_display)return 0;
        last=(uint16_t)(payload[2]|((uint16_t)payload[3]<<8));
        check=(uint16_t)(payload[4]|((uint16_t)payload[5]<<8));
        if((uint16_t)(last^check)!=0xffffu||last+1u!=m_progress.next_packet_index||
           m_progress.received_bytes!=m_progress.total_bytes||
           !bowtz_ota_staged_verify_begin(m_progress.total_bytes))return 0;
        {uint8_t i;for(i=0u;i<sizeof(m_pending_end_packet);++i)
            ((uint8_t *)&m_pending_end_packet)[i]=((uint8_t *)request)[i];}
        m_commit_pending=1u;m_commit_wait_display=0u;m_commit_failed=0u;
        m_commit_bucket=0xffu;m_commit_verified=0u;m_commit_total=m_progress.total_bytes;
        return 0;
    }
    if(payload_length!=INKTAG_OTA_ATT_DATA_BYTES||index!=m_progress.next_packet_index||
       (uint32_t)index*16u>=m_progress.max_bytes||
       (m_progress.total_known&&(uint32_t)index*16u>=m_progress.total_bytes)||
       (index>=2u&&!m_progress.total_known))return 0;
    if(crc16(payload,18)!=(uint16_t)(payload[18]|((uint16_t)payload[19]<<8)))return 0;
    if(!inktag_ota_progress_accept(&m_progress,index,payload+2u,16u))return 0;
    result=otaWrite(packet);return result;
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
    inktag_ota_ui_progress_t snapshot;uint8_t percent,bucket,verify_result;
    if(m_recovery_page_pending){
        if(epd_update_state&&epd_state_handler())return 1u;
        epd_invalidate_reference_frame();epd_ota_recovery_display();m_recovery_page_pending=0u;
        m_ui_drawn=1u;m_ui_session=m_session;m_ui_total_known=0u;m_ui_bucket=0u;return 1u;
    }
    if(ota_active){
        if(epd_update_state&&epd_state_handler())return 1u;
        if(m_commit_pending){
            verify_result=bowtz_ota_staged_verify_step(&m_commit_verified,&m_commit_total);
            percent=m_commit_total?(uint8_t)((m_commit_verified*100u)/m_commit_total):0u;
            if(percent>100u)percent=100u;
            bucket=(uint8_t)(percent/INKTAG_OTA_DISPLAY_BUCKET);
            if(verify_result==2u){
                m_commit_pending=0u;m_commit_failed=1u;
                epd_ota_display_text(m_commit_verified,m_commit_total,1u,"UPDATE FAILED");
                m_ui_bucket=0xffu;return 1u;
            }
            if(verify_result==1u){
                m_commit_pending=0u;m_commit_wait_display=1u;m_commit_verified=m_commit_total;
                epd_invalidate_reference_frame();
                epd_ota_display_text(m_commit_total,m_commit_total,1u,"OTA Complete. Resetting.");
                m_ui_bucket=0xffu;return 1u;
            }
            if(!m_ui_drawn||bucket!=m_commit_bucket){
                epd_ota_display_text(m_commit_verified,m_commit_total,1u,"VERIFYING FIRMWARE");
                m_ui_drawn=1u;m_commit_bucket=bucket;m_ui_bucket=bucket;return 1u;
            }
            return 1u;
        }
        if(m_commit_wait_display){
            if(epd_update_state&&epd_state_handler())return 1u;
            if(!m_commit_reboot_deadline){
                m_commit_reboot_deadline=clock_time()+INKTAG_OTA_COMMIT_SETTLE_MS*CLOCK_16M_SYS_TIMER_CLK_1MS;
                return 1u;
            }
            if((int32_t)(clock_time()-m_commit_reboot_deadline)<0)return 1u;
            m_commit_wait_display=0u;
            (void)otaWrite(&m_pending_end_packet);
            return 1u;
        }
        if(m_commit_failed){m_commit_failed=0u;return 1u;}
        if(!m_ui_drawn){
            epd_invalidate_reference_frame();
            if(m_recovery_mode)epd_ota_recovery_display();
            else epd_ota_display_text(0u,0u,0u,"READY TO WRITE");
            m_ui_drawn=1u;m_ui_session=m_session;m_ui_total_known=0u;m_ui_bucket=0u;return 1u;
        }
        return 1u;
    }
    if(!m_failure_pending)return 0u;
    if(epd_update_state&&epd_state_handler())return 1u;
    inktag_ota_ui_snapshot(&snapshot);
    epd_ota_display_text(snapshot.received_bytes,snapshot.total_bytes,snapshot.total_known,"UPDATE FAILED");
    inktag_ota_ui_failure_ack();m_ui_drawn=0u;return 1u;
}
