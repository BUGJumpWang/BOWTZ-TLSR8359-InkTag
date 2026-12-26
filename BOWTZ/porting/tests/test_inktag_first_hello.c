#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "inktag_protocol_core.h"

#define CLOCK_SYS_CLOCK_1S 24000000u
#define CLOCK_16M_SYS_TIMER_CLK_1S 16000000u
#define CLOCK_16M_SYS_TIMER_CLK_1MS 16000u
#define EPD_BLE_CMD_OUT_DP_H 23u
#define BLE_SUCCESS 0u
#define LL_ERR_TX_FIFO_NOT_ENOUGH 0x81u
#define BOWTZ_CONN_MIN 12u
#define BOWTZ_CONN_MAX 24u
#define BOWTZ_CONN_TIMEOUT 400u
#define SUSPEND_DISABLE 0u
#define SUSPEND_ADV 1u
#define DEEPSLEEP_RETENTION_ADV 2u
#define SUSPEND_CONN 4u
#define DEEPSLEEP_RETENTION_CONN 8u
#define FRAME_MAX 247u

typedef struct {
    uint32_t dma_len;
    uint8_t type, rf_len;
    uint16_t l2capLen, chanId;
    uint8_t opcode, handle, handle1, value, rest[FRAME_MAX - 1u];
} rf_packet_att_write_t;

static uint8_t m_display_mode,m_display_auto_refresh_hold,m_connect_mode_guard_armed;
static uint8_t m_native_page_select_armed,m_recovery_mode_active;
static uint32_t m_connect_mode_guard_deadline,m_native_page_select_deadline;
static uint8_t first_draw_pending,force_refresh_flag,m_led_test_active,m_indicator_active;
static uint8_t m_indicator_is_on,m_indicator_pulses_remaining,m_disconnect_pending;
static uint8_t my_EPD_BLE_CCC[2],m_display_completion;
static uint8_t m_rx_pending,m_rx_packet[FRAME_MAX],m_commit_pending,m_hello_transaction;
static uint16_t m_rx_length;
static uint32_t m_hello_received_at,m_hello_try_at,m_led_test_deadline;
static uint8_t ble_connected,ble_connection_warming_up,ble_connection_params_pending;
static uint32_t ble_connection_started,ble_hello_queued_at;
static struct {uint8_t active;} m_transfer;
static unsigned transfer_aborts,attempts,accepted,fifo_busy,normal_dispatches,conn_updates,suspend_mask;
static unsigned connection_interval=40u,connection_latency;
static uint32_t ticks;
static uint8_t sent[9],normal_rx[FRAME_MAX];
static uint16_t normal_len;

static uint32_t clock_time(void) {return ticks;}
static int clock_time_exceed(uint32_t since,uint32_t duration) {return ticks-since>duration;}
static void bowtz_rgb_led_all_off(void) {}
static void inktag_display_completion_reset(void *p) {(void)p;}
static void inktag_transfer_abort_internal(void) {m_transfer.active=0u;++transfer_aborts;}
static void inktag_indicator_signal(inktag_status_v2_t status) {assert(status==INKTAG_STATUS_OK);}
static void inktag_indicator_process(void) {}
static uint8_t inktag_gallery_upload_active(void) {return 0u;}
static void inktag_gallery_abort_upload(void) {}
static void inktag_finish_commit_if_ready(void) {}
static void inktag_finish_display_if_ready(void) {}
static void inktag_process_command(const uint8_t *packet,uint16_t len)
{
    memcpy(normal_rx,packet,len);normal_len=len;++normal_dispatches;
}
static void bls_pm_setSuspendMask(unsigned mask) {suspend_mask=mask;}
static unsigned bls_ll_getConnectionInterval(void) {return connection_interval;}
static unsigned bls_ll_getConnectionLatency(void) {return connection_latency;}
static void bls_l2cap_requestConnParamUpdate(unsigned min,unsigned max,unsigned latency,unsigned timeout)
{
    assert(min==BOWTZ_CONN_MIN && max==BOWTZ_CONN_MAX && !latency && timeout==BOWTZ_CONN_TIMEOUT);
    ++conn_updates;
}
static unsigned bls_att_pushNotifyData(uint16_t att,uint8_t *data,int length)
{
    assert(att==EPD_BLE_CMD_OUT_DP_H && length==9 && (my_EPD_BLE_CCC[0]&1u));
    ++attempts;
    if (fifo_busy) {--fifo_busy;return LL_ERR_TX_FIFO_NOT_ENOUGH;}
    memcpy(sent,data,(size_t)length);++accepted;
    return BLE_SUCCESS;
}

void ble_note_handshake_complete(void);
#include "ble_policy_impl.h"

static void start_connection(void)
{
    ble_connected=1u;
    inktag_telink_ble_connect();
    ble_connection_started=ticks;
    ble_connection_warming_up=1u;
    ble_connection_params_pending=1u;
}

static void receive(uint8_t opcode,uint8_t tx,uint8_t flags,uint8_t extra)
{
    rf_packet_att_write_t write={0};
    write.l2capLen=(uint16_t)(6u+extra);
    write.value=opcode;write.rest[0]=tx;write.rest[1]=flags;
    assert(inktag_telink_ble_write(&write)==0);
}

static void test_display_hold(void)
{
    uint8_t modes[]={INKTAG_DISPLAY_MODE_CLOCK,INKTAG_DISPLAY_MODE_CALENDAR,
                     INKTAG_DISPLAY_MODE_DEVICE_INFO,INKTAG_DISPLAY_MODE_CLEAR,
                     INKTAG_DISPLAY_MODE_DIRECT_IMAGE};
    unsigned i;
    for (i=0;i<sizeof(modes)/sizeof(modes[0]);++i) {
        m_display_mode=modes[i];first_draw_pending=1u;force_refresh_flag=1u;
        m_disconnect_pending=1u;m_rx_pending=1u;m_rx_length=7u;m_transfer.active=1u;m_commit_pending=0u;
        m_hello_transaction=17u;
        start_connection();
        assert(!m_disconnect_pending&&!m_rx_pending&&!m_rx_length&&!m_transfer.active);
        assert(!inktag_telink_hello_pending() && !my_EPD_BLE_CCC[0]);
        assert(transfer_aborts==i+1u);
        assert(inktag_telink_auto_refresh_held()==(uint8_t)(i>=2u) &&
               !first_draw_pending && !force_refresh_flag);
        inktag_telink_ble_disconnect();
        assert(m_display_mode==modes[i] && inktag_telink_auto_refresh_held()==(i>=3u));
        assert(!first_draw_pending);
        assert(!force_refresh_flag);
    }
}

static void test_reconnect_page_guard(void)
{
    ticks=1000u;
    m_display_auto_refresh_hold=1u;
    m_connect_mode_guard_armed=1u;
    m_connect_mode_guard_deadline=ticks+INKTAG_CONNECT_MODE_GUARD_US;
    m_native_page_select_armed=0u;
    assert(inktag_native_page_request_is_guarded(INKTAG_DISPLAY_MODE_CLOCK));
    m_native_page_select_armed=1u;
    m_native_page_select_deadline=ticks+INKTAG_NATIVE_PAGE_INTENT_TICKS;
    assert(!inktag_native_page_request_is_guarded(INKTAG_DISPLAY_MODE_CLOCK));
    assert(!m_native_page_select_armed);
    m_native_page_select_armed=1u;
    m_native_page_select_deadline=ticks-1u;
    assert(inktag_native_page_request_is_guarded(INKTAG_DISPLAY_MODE_CALENDAR));
    m_native_page_select_armed=0u;
    m_connect_mode_guard_armed=0u;
    m_display_auto_refresh_hold=0u;
}

int main(void)
{
    const uint8_t hello_reply[9]={0x01,0x01,0x00,0x01,0x10,0xf7,0x00,0xf0,0x00};
    assert(INKTAG_HELLO_RETRY_TICKS==320000u && INKTAG_HELLO_TTL_TICKS==48000000u);
    test_reconnect_page_guard();
    test_display_hold();
    ticks=UINT32_MAX-10000u;
    start_connection();
    receive(INKTAG_CMD_GET_CAPABILITIES,7u,0x10u,0u);
    receive(INKTAG_CMD_HELLO,1u,0x10u,0u);
    assert(inktag_telink_hello_pending() && m_rx_pending && !attempts);
    inktag_telink_ble_process();
    assert(normal_dispatches==1u && normal_len==3u && normal_rx[1]==7u);
    assert(!attempts && inktag_telink_hello_pending());

    my_EPD_BLE_CCC[0]=1u;fifo_busy=1u;
    inktag_telink_ble_process();
    assert(attempts==1u && !accepted && inktag_telink_hello_pending());
    assert(ble_connection_params_pending==1u);
    ticks+=INKTAG_HELLO_RETRY_TICKS-1u;
    inktag_telink_ble_process();
    assert(attempts==1u);
    ++ticks;
    inktag_telink_ble_process();
    assert(attempts==2u && accepted==1u && !inktag_telink_hello_pending());
    assert(memcmp(sent,hello_reply,sizeof(sent))==0);
    assert(ble_connection_params_pending==2u && ble_hello_queued_at==ticks);
    inktag_telink_ble_process();
    assert(attempts==2u);
    blt_pm_proc();assert(suspend_mask==SUSPEND_DISABLE && !conn_updates);
    ticks+=2000u*CLOCK_16M_SYS_TIMER_CLK_1MS;
    blt_pm_proc();assert(conn_updates==1u && suspend_mask!=SUSPEND_DISABLE);
    blt_pm_proc();assert(conn_updates==1u);

    start_connection();
    ticks+=2100u*CLOCK_16M_SYS_TIMER_CLK_1MS;
    my_EPD_BLE_CCC[0]=1u;
    receive(INKTAG_CMD_HELLO,2u,0x10u,0u);
    blt_pm_proc();assert(suspend_mask==SUSPEND_DISABLE);
    inktag_telink_ble_process();
    assert(accepted==2u && sent[1]==2u);
    blt_pm_proc();assert(conn_updates==1u && suspend_mask!=SUSPEND_DISABLE);
    ticks+=1001u*CLOCK_16M_SYS_TIMER_CLK_1MS;
    blt_pm_proc();assert(conn_updates==2u);

    start_connection();
    receive(INKTAG_CMD_HELLO,3u,0x10u,0u);
    ticks+=INKTAG_HELLO_TTL_TICKS;
    my_EPD_BLE_CCC[0]=1u;
    inktag_telink_ble_process();
    assert(!inktag_telink_hello_pending() && accepted==2u && ble_connection_params_pending==1u);
    receive(INKTAG_CMD_HELLO,4u,0x00u,0u);
    assert(!inktag_telink_hello_pending() && m_rx_pending);
    inktag_telink_ble_process();
    assert(normal_dispatches==2u && accepted==2u);
    receive(INKTAG_CMD_HELLO,5u,0x10u,1u);
    assert(!inktag_telink_hello_pending() && m_rx_pending);
    inktag_telink_ble_process();
    assert(normal_dispatches==3u && accepted==2u);
    receive(INKTAG_CMD_HELLO,6u,0x10u,0u);
    assert(inktag_telink_hello_pending());
    inktag_telink_ble_disconnect();
    assert(!inktag_telink_hello_pending());
    start_connection();my_EPD_BLE_CCC[0]=1u;
    inktag_telink_ble_process();assert(accepted==2u);
    puts("InkTag HELLO: CCC, TX FIFO retry, transaction ID, expiry, reconnect, delayed parameters and display hold: PASS");
    return 0;
}
