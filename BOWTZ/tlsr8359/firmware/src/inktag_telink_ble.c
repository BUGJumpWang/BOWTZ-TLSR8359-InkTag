#include <stdint.h>

/* Telink's tl_common.h provides the SDK-specific declarations from
 * components/common/string.h. Do not include the C library <string.h> here:
 * this legacy TC32 SDK uses unsigned int lengths while newlib uses size_t,
 * which causes conflicting declarations for memcpy/memset/memmove, etc.
 */
#include "tl_common.h"
#include "drivers.h" /* clock_time() and CLOCK_SYS_CLOCK_1S for bounded LED test */
#include "stack/ble/ble.h"
#include "stack/ble/ble_common.h"

#include "app_config.h"
#include "main.h"
#include "ota.h"
#include "ble.h"
#include "battery.h"
#include "cmd_parser.h"
#include "epd.h"

void EPD_420_refresh_start(void);
#include "epd_spi.h"
#include "flash.h"
#include "time.h"

#include "inktag_protocol_core.h"
#include "inktag_epd_screen.h"
#include "inktag_packbits.h"
#include "inktag_display_completion.h"
#include "inktag_gallery.h"
#include "bowtz_board.h"
#include "inktag_bowtz_plane.h"
#include "inktag_ota_ui.h"
#include "inktag_telink_ble.h"
#include "bowtz_rgb_led.h"
#include "bowtz_led_pins.h" /* BOWTZ_RGB_* channel masks used by the indicator backend */

/* InkTag App V2 uses the same command/status characteristic for writes and
 * notifications. This port keeps the Nordic wire protocol and replaces only
 * the transport and board operations with Telink/BOWTZ implementations.
 */
#define INKTAG_TELINK_MAX_PACKET 247u
#define INKTAG_TELINK_MAX_REPLY 247u /* negotiated MTU also limits gallery responses */
#define INKTAG_TELINK_HEADER_SIZE 3u
#define INKTAG_TELINK_TRANSFER_BYTES (EPD_PLANE_SIZE * 2u)
#define INKTAG_TELINK_BOARD_NAME "BOWTZ"
#define INKTAG_TELINK_BOARD_NAME_LEN 5u
#define BOWTZ_CMD_SET_BLE_SUFFIX 0x7au
#define INKTAG_TELINK_FW_VERSION (((uint32_t)FW_VERSION_MAJOR << 16) | ((uint32_t)FW_VERSION_MINOR << 8) | FW_VERSION_PATCH)
#define INKTAG_HELLO_TTL_TICKS (3000u * CLOCK_16M_SYS_TIMER_CLK_1MS)
#define INKTAG_HELLO_RETRY_TICKS (20u * CLOCK_16M_SYS_TIMER_CLK_1MS)

typedef struct {
    uint8_t active;
    uint8_t transaction_id;
    inktag_transfer_descriptor_t descriptor;
    uint32_t written;
    uint32_t sink_cursor;
    uint32_t running_crc;
} inktag_telink_transfer_t;

static uint8_t m_rx_packet[INKTAG_TELINK_MAX_PACKET];
/* Keep BLE replies off the limited Telink application stack. */
static uint8_t m_tx_packet[INKTAG_TELINK_MAX_REPLY];
static uint16_t m_rx_length;
static volatile uint8_t m_rx_pending;
static volatile uint8_t m_hello_transaction;
static uint32_t m_hello_received_at;
static uint32_t m_hello_try_at;
static volatile uint8_t m_disconnect_pending;
static uint8_t m_commit_pending;
static uint8_t m_commit_opcode;
static uint8_t m_commit_transaction;
static inktag_telink_transfer_t m_transfer;
/* Keep UI policy across Telink DEEPSLEEP_MODE_RET_SRAM_LOW32K wakeups. */
static RAM uint8_t m_display_mode = INKTAG_DISPLAY_MODE_CLOCK;
static RAM uint8_t m_recovery_mode_active=0u;
static inktag_display_completion_t m_display_completion;
static RAM int16_t m_timezone_minutes = 0;
static RAM uint8_t m_week_start = 1u;
static uint8_t m_led_test_active;
static uint32_t m_led_test_deadline;
/* Pause automatic display work during reconnect initialization. Static
 * pages remain held after disconnect; CLOCK/CALENDAR resume their existing
 * cadence. A client default mode request still cannot replace a held page.
 */
static RAM volatile uint8_t m_display_auto_refresh_hold = 0u;
static RAM volatile uint8_t m_connect_mode_guard_armed = 0u;
static RAM volatile uint32_t m_connect_mode_guard_deadline = 0u;
static RAM volatile uint8_t m_native_page_select_armed = 0u;
static RAM volatile uint32_t m_native_page_select_deadline = 0u;
#define INKTAG_CONNECT_MODE_GUARD_US (10u * CLOCK_SYS_CLOCK_1S)
#define INKTAG_NATIVE_PAGE_INTENT_TICKS (2u * CLOCK_16M_SYS_TIMER_CLK_1S)
/* The board has a common-anode RGB package, but its individual R/G/B
 * channel-to-pin assignment is not qualified. The status indicator therefore
 * uses all three channels together (white) and never claims semantic colors.
 * Policy values follow InkTag: 0=off, 1=all events, 3=critical errors only.
 * The policy is runtime-only until a safe, versioned settings slot is added.
 */
static uint8_t m_indicator_policy;
static uint8_t m_indicator_active;
static uint8_t m_indicator_is_on;
static uint8_t m_indicator_pulses_remaining;
static uint32_t m_indicator_deadline;

/* The CCC descriptor is declared in app_att.c. A notification is sent only
 * after the browser has enabled it; this matches the official service's
 * subscription requirement.
 */
extern uint8_t my_EPD_BLE_CCC[2];
extern uint8_t mac_public[6];
extern uint8_t force_refresh_flag;
extern uint8_t epd_update_state;
extern uint32_t last_draw_unix;
extern uint8_t first_draw_pending;

/* The 17-byte App V2 screen profile is a protocol record, not an EPD pin map.
 * Controller ID 0x24 is SSD1683; BOWTZ uses the already-tested compatible
 * command sequence, but the physical IC itself is not independently proven.
 */
static const uint8_t m_screen_profile[INKTAG_SCREEN_PROFILE_V2_WIRE_SIZE] = {
    0x01u, 0x24u, 0x00u, 0x02u, 0x00u,
    0x90u, 0x01u, 0x2Cu, 0x01u,
    0x00u, 0x00u, 0x00u, 0x00u,
    0x90u, 0x01u, 0x2Cu, 0x01u
};

static uint8_t inktag_send_packet(const uint8_t *packet, uint16_t length)
{
    if (packet == 0 || length == 0u || length > INKTAG_TELINK_MAX_PACKET)
        return 0u;
    if ((my_EPD_BLE_CCC[0] & 0x01u) == 0u)
        return 0u;
    return (uint8_t)(bls_att_pushNotifyData(EPD_BLE_CMD_OUT_DP_H, (uint8_t *)packet, length) == BLE_SUCCESS);
}

static void inktag_indicator_signal(inktag_status_v2_t status)
{
    uint8_t critical;

    if (m_led_test_active || m_indicator_policy == 0u)
        return;

    critical = (uint8_t)(status == INKTAG_STATUS_TIMEOUT ||
                         status == INKTAG_STATUS_IO_ERROR ||
                         status == INKTAG_STATUS_PERSISTENCE_ERROR ||
                         status == INKTAG_STATUS_INTERNAL_ERROR ||
                         status == INKTAG_STATUS_LOW_POWER);
    if (m_indicator_policy == 3u && !critical)
        return;

    m_indicator_pulses_remaining = (m_indicator_policy == 3u) ? 3u : 1u;
    m_indicator_active = 1u;
    m_indicator_is_on = 1u;
    m_indicator_deadline = clock_time() + (CLOCK_SYS_CLOCK_1S / 12u);
    /* Deep-retention startup may have reset PD2/PD3/PD4 to inputs. */
    bowtz_rgb_led_init();
    bowtz_rgb_led_set_channels(BOWTZ_RGB_ALL_MASK);
}

static void inktag_indicator_process(void)
{
    uint32_t now;

    if (m_led_test_active || !m_indicator_active)
        return;
    now = clock_time();
    if ((int32_t)(now - m_indicator_deadline) < 0)
        return;

    if (m_indicator_is_on) {
        bowtz_rgb_led_all_off();
        m_indicator_is_on = 0u;
        if (m_indicator_pulses_remaining <= 1u) {
            m_indicator_active = 0u;
            m_indicator_pulses_remaining = 0u;
        } else {
            --m_indicator_pulses_remaining;
            m_indicator_deadline = now + (CLOCK_SYS_CLOCK_1S / 10u);
        }
    } else {
        bowtz_rgb_led_set_channels(BOWTZ_RGB_ALL_MASK);
        m_indicator_is_on = 1u;
        m_indicator_deadline = now + (CLOCK_SYS_CLOCK_1S / 12u);
    }
}

static void inktag_reply(uint8_t opcode, uint8_t transaction_id,
                         inktag_status_v2_t status,
                         const uint8_t *payload, uint16_t payload_length)
{
    uint8_t *packet = m_tx_packet;
    uint16_t length = INKTAG_TELINK_HEADER_SIZE;

    if (payload_length > sizeof(m_tx_packet) - INKTAG_TELINK_HEADER_SIZE) {
        status = INKTAG_STATUS_INTERNAL_ERROR;
        payload = 0;
        payload_length = 0u;
    }
    packet[0] = opcode;
    packet[1] = transaction_id;
    packet[2] = (uint8_t)status;
    if (payload != 0 && payload_length != 0u) {
        memcpy(packet + INKTAG_TELINK_HEADER_SIZE, payload, payload_length);
        length = (uint16_t)(length + payload_length);
    }
    if (opcode != INKTAG_CMD_RUN_TEST)
        inktag_indicator_signal(status);
    inktag_send_packet(packet, length);
}

static void inktag_reply_status(uint8_t opcode, uint8_t transaction_id,
                                inktag_status_v2_t status)
{
    inktag_reply(opcode, transaction_id, status, 0, 0u);
}

static void inktag_send_event(uint8_t event, inktag_status_v2_t status,
                              uint8_t origin_opcode, uint8_t origin_transaction,
                              const uint8_t *payload, uint16_t payload_length)
{
    uint8_t *packet = m_tx_packet;
    uint16_t prefix = INKTAG_TELINK_HEADER_SIZE + 2u;
    if (payload_length > sizeof(m_tx_packet) - prefix)
        payload_length = (uint16_t)(sizeof(m_tx_packet) - prefix);
    packet[0] = event;
    packet[1] = 0u;
    packet[2] = (uint8_t)status;
    packet[3] = origin_opcode;
    packet[4] = origin_transaction;
    if (payload != 0 && payload_length != 0u)
        memcpy(packet + prefix, payload, payload_length);
    inktag_send_packet(packet, (uint16_t)(prefix + payload_length));
}

static void inktag_transfer_abort_internal(void)
{
    if (m_transfer.active) {
        /* The EPD RAM may contain an incomplete frame. Do not refresh it. */
        EPD_420_sleep();
    }
    memset(&m_transfer, 0, sizeof(m_transfer));
}

uint8_t inktag_telink_hello_pending(void)
{
    return (uint8_t)(m_hello_transaction != 0u);
}

static void inktag_process_hello(void)
{
    uint32_t now;
    uint8_t transaction = m_hello_transaction;
    uint8_t reply[9] = {INKTAG_CMD_HELLO, transaction, INKTAG_STATUS_OK,
                        1u, INKTAG_PROTOCOL_V2_VERSION, 0u, 0u, 0u, 0u};
    if (!transaction) return;
    now = clock_time();
    if (now - m_hello_received_at >= INKTAG_HELLO_TTL_TICKS) {
        m_hello_transaction = 0u;
        return;
    }
    if ((my_EPD_BLE_CCC[0] & 1u) == 0u || (int32_t)(now - m_hello_try_at) < 0)
        return;

    inktag_write_u16_le(&reply[5], INKTAG_TELINK_MAX_PACKET);
    inktag_write_u16_le(&reply[7], INKTAG_TELINK_MAX_PACKET - 7u);
    if (inktag_send_packet(reply, sizeof(reply))) {
        m_hello_transaction = 0u;
        ble_note_handshake_complete();
        inktag_indicator_signal(INKTAG_STATUS_OK);
    } else {
        /* The Telink TX FIFO may still hold CCC/MTU traffic. Retry without
         * waiting inside the ATT callback or requiring a new client write. */
        m_hello_try_at = now + INKTAG_HELLO_RETRY_TICKS;
    }
}

static uint32_t inktag_capabilities(void)
{
    /* Advertise only the features with live BOWTZ backends. Indicator policy
     * is implemented as a low-active white activity/error pulse across all
     * three LED channels; individual RGB color mapping is not claimed.
     */
    return INKTAG_CAPABILITY_PIN_CONFIG |
           (!m_recovery_mode_active && inktag_gallery_enabled()?INKTAG_CAPABILITY_RESOURCES:0u) |
           (!m_recovery_mode_active && inktag_gallery_slideshow_supported()?INKTAG_CAPABILITY_SLIDESHOW:0u) |
           INKTAG_CAPABILITY_TIME |
           INKTAG_CAPABILITY_SCREEN_PROFILE |
           INKTAG_CAPABILITY_DIRECT_TRANSFER |
           INKTAG_CAPABILITY_TRANSFER_PACKBITS_RLE |
           INKTAG_CAPABILITY_TEST |
           INKTAG_CAPABILITY_TELEMETRY |
           INKTAG_CAPABILITY_INDICATOR |
           INKTAG_CAPABILITY_DEVICE_NAME |
           INKTAG_CAPABILITY_OTA_RECOVERY;
}

static void inktag_send_capabilities(uint8_t opcode, uint8_t transaction_id)
{
    uint8_t payload[INKTAG_CAPABILITIES_EXTENDED_SIZE] = {0};
    uint16_t modes = (uint16_t)((1u << INKTAG_DISPLAY_MODE_DEVICE_INFO) |
                                (1u << INKTAG_DISPLAY_MODE_CALENDAR) |
                                (1u << INKTAG_DISPLAY_MODE_CLOCK) |
                                (1u << INKTAG_DISPLAY_MODE_CLEAR) |
                                (1u << INKTAG_DISPLAY_MODE_DIRECT_IMAGE));
    uint16_t actions = (uint16_t)((1u << INKTAG_DISPLAY_ACTION_REFRESH) |
                                (1u << INKTAG_DISPLAY_ACTION_GHOST_CLEAN) |
                                (1u << INKTAG_DISPLAY_ACTION_SLEEP));

    uint32_t capabilities=inktag_capabilities();
    if (capabilities&INKTAG_CAPABILITY_RESOURCES) modes|=1u<<INKTAG_DISPLAY_MODE_RESOURCE;
    if (capabilities&INKTAG_CAPABILITY_SLIDESHOW) {
        modes|=1u<<INKTAG_DISPLAY_MODE_SLIDESHOW;actions|=1u<<INKTAG_DISPLAY_ACTION_PAUSE;
    }
    payload[0] = 1u;
    inktag_write_u32_le(&payload[1], capabilities);
    inktag_write_u16_le(&payload[5], modes);
    inktag_write_u16_le(&payload[7], actions);
    inktag_write_u16_le(&payload[9], INKTAG_TELINK_MAX_PACKET);
    inktag_write_u16_le(&payload[11], INKTAG_TELINK_MAX_PACKET - 7u);
    payload[13] = 1u; /* BOWTZ accepts a six-hex-digit GAP name suffix */
    payload[14] = 0u; /* no device label backend yet */
    if (capabilities&INKTAG_CAPABILITY_RESOURCES)
        inktag_write_u16_le(&payload[15],inktag_gallery_total_sectors());
    /* No reading-rotation transform is implemented in the BOWTZ data path. */
    inktag_write_u32_le(&payload[INKTAG_CAPABILITIES_EXTENSION_OFFSET], 0u);
    inktag_reply(opcode, transaction_id, INKTAG_STATUS_OK, payload, sizeof(payload));
}

static void inktag_send_device_info(uint8_t opcode, uint8_t transaction_id)
{
    /* Wire layout uses 23 fixed bytes + 5 board-name bytes + 13 GAP-name bytes. */
    uint8_t payload[48] = {0};
    uint8_t i;
    uint16_t offset = 23u;
    uint8_t name_length = inktag_device_name_length;
    static const char board[] = INKTAG_TELINK_BOARD_NAME;

    payload[0] = 1u;
    payload[1] = INKTAG_TELINK_BOARD_NAME_LEN;
    payload[2] = name_length;
    payload[3] = 0u; /* label length */
    payload[4] = 1u; /* valid BLE address */
    for (i = 0u; i < 6u; ++i)
        payload[5u + i] = mac_public[5u - i];
    inktag_write_u32_le(&payload[11], INKTAG_TELINK_FW_VERSION);
    {
        uint32_t size,crc;
        bowtz_ota_running_image(&size,&crc);
        inktag_write_u32_le(&payload[15],size);
        inktag_write_u32_le(&payload[19],crc);
    }
    memcpy(payload + offset, board, INKTAG_TELINK_BOARD_NAME_LEN);
    offset = (uint16_t)(offset + INKTAG_TELINK_BOARD_NAME_LEN);
    memcpy(payload + offset, inktag_device_name_plain, name_length);
    offset = (uint16_t)(offset + name_length);
    inktag_reply(opcode, transaction_id, INKTAG_STATUS_OK, payload, offset);
}

static void inktag_send_status(uint8_t opcode, uint8_t transaction_id)
{
    uint8_t payload[16u + 9u] = {0};
    const battery_reading_t *reading = battery_get_reading();
    int16_t temperature;
    payload[0] = 1u;
    payload[1] = m_display_mode;
    payload[2] = 0u;
    if (reading->valid & BATTERY_READING_VOLTAGE_VALID) payload[2] |= 0x04u;
    if (reading->valid & BATTERY_READING_TEMPERATURE_VALID) payload[2] |= 0x08u;
    if (epd_update_state || inktag_display_completion_active(&m_display_completion)) payload[2] |= 0x01u;
    if (m_transfer.active) payload[2] |= 0x10u;
    if (m_transfer.active && m_transfer.descriptor.total_size != 0u) {
        payload[3] = (uint8_t)((m_transfer.written * 100u) /
                               m_transfer.descriptor.total_size);
        payload[4] = INKTAG_CMD_TRANSFER_WRITE;
        payload[5] = m_transfer.transaction_id;
    }
    payload[6] = reading->percent;
    temperature = reading->temperature_centi_c;
    payload[7] = (reading->valid & BATTERY_READING_TEMPERATURE_VALID) ?
        (uint8_t)((temperature >= 0 ? temperature + 50 : temperature - 50) / 100) : (uint8_t)-127;
    inktag_write_u16_le(&payload[8], reading->voltage_mv);
    inktag_write_u32_le(&payload[10], 0u);
    inktag_write_u16_le(&payload[14], (uint16_t)m_timezone_minutes);
    payload[16] = 'I'; payload[17] = 'T'; payload[18] = 'T'; payload[19] = 1u;
    /* ITT v1 carries distinct MCU and last measured panel values in Q4.
     * GET_STATUS never wakes the panel. The legacy byte remains MCU-only.
     */
    payload[20] = 0u;
    if (reading->valid & BATTERY_READING_TEMPERATURE_VALID) {
        int32_t scaled = (int32_t)temperature * 16;
        payload[20] = 0x01u;
        inktag_write_u16_le(&payload[21], (uint16_t)((scaled >= 0 ? scaled + 50 : scaled - 50) / 100));
    }
    temperature=epd_panel_temperature_c();
    if (temperature!=EPD_TEMP_UNKNOWN) {
        payload[20]|=0x02u;
        inktag_write_u16_le(&payload[23], (uint16_t)(temperature * 16));
    }
    inktag_reply(opcode, transaction_id, INKTAG_STATUS_OK, payload, sizeof(payload));
}

static void inktag_send_time(uint8_t opcode, uint8_t transaction_id)
{
    uint8_t payload[7];
    inktag_write_u32_le(payload, (uint32_t)((int64_t)get_time() -
                              (int32_t)m_timezone_minutes * 60));
    inktag_write_u16_le(payload + 4, (uint16_t)m_timezone_minutes);
    payload[6] = m_week_start;
    inktag_reply(opcode, transaction_id, INKTAG_STATUS_OK, payload, sizeof(payload));
}

static void inktag_send_screen_profile(uint8_t opcode, uint8_t transaction_id)
{
    inktag_reply(opcode, transaction_id, INKTAG_STATUS_OK,
                 m_screen_profile, sizeof(m_screen_profile));
}

static void inktag_clear_display(void)
{
    EPD_420_init();
    /* Both InkTag dual-plane values are active-low on the BOWTZ controller:
     * an all-zero controller RAM represents white/no accent. */
    memset(epd_buffer, 0x00, EPD_PLANE_SIZE);
    EPD_420_write_plane(0x24u, epd_buffer, EPD_PLANE_SIZE);
    EPD_420_write_plane(0x26u, epd_buffer, EPD_PLANE_SIZE);
    /* Keep the BLE/main loop alive during a full-screen EPD waveform. */
    m_display_mode = INKTAG_DISPLAY_MODE_CLEAR;
    EPD_420_refresh_start();
    epd_update_state = 1u;
    force_refresh_flag = 0u;
    first_draw_pending = 0u;
    last_draw_unix = get_time();
}

static void inktag_send_transfer_status(uint8_t opcode, uint8_t transaction_id)
{
    uint8_t payload[11] = {0};
    payload[0] = m_transfer.active ? 1u : 0u;
    payload[1] = m_transfer.descriptor.object_type;
    payload[2] = m_transfer.transaction_id;
    inktag_write_u32_le(&payload[3], m_transfer.written);
    inktag_write_u32_le(&payload[7], m_transfer.descriptor.total_size);
    inktag_reply(opcode, transaction_id, INKTAG_STATUS_OK, payload, sizeof(payload));
}

static void inktag_transfer_begin(uint8_t opcode, uint8_t transaction_id,
                                  const uint8_t *payload, uint16_t length)
{
    if (epd_update_state || inktag_display_completion_active(&m_display_completion)) {
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_BUSY);
        return;
    }
    inktag_transfer_descriptor_t descriptor;
    uint8_t response[5];
    if (m_recovery_mode_active) {
        inktag_reply_status(opcode,transaction_id,INKTAG_STATUS_UNSUPPORTED);
        return;
    }

    if (m_transfer.active) {
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_BUSY);
        return;
    }
    if (inktag_transfer_descriptor_decode(payload, length, &descriptor) !=
        INKTAG_STATUS_OK) {
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        return;
    }
    if (descriptor.object_type != INKTAG_TRANSFER_OBJECT_DIRECT_FRAME) {
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_UNSUPPORTED);
        return;
    }
    if (descriptor.format != EPD_SCREEN_TRANSFER_DUAL_1BPP ||
        descriptor.segment_count != 2u ||
        descriptor.total_size != INKTAG_TELINK_TRANSFER_BYTES ||
        descriptor.segment_size[0] != EPD_PLANE_SIZE ||
        descriptor.segment_size[1] != EPD_PLANE_SIZE ||
        (descriptor.black_mask & (uint8_t)~INKTAG_TRANSFER_DESCRIPTOR_FLAG_PACKBITS_RLE) != 0x01u) {
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_INCOMPATIBLE);
        return;
    }

    EPD_420_init();
    memset(&m_transfer, 0, sizeof(m_transfer));
    m_transfer.active = 1u;
    m_transfer.transaction_id = transaction_id;
    m_transfer.descriptor = descriptor;
    m_transfer.running_crc = 0xFFFFFFFFu;

    response[0] = descriptor.object_type;
    response[1] = 0xFFu; /* direct frame has no resource slot */
    inktag_write_u16_le(&response[2], INKTAG_TELINK_MAX_PACKET - 7u);
    response[4] = descriptor.segment_count;
    inktag_reply(opcode, transaction_id, INKTAG_STATUS_OK, response, sizeof(response));
}

typedef struct {
    uint8_t failed;
} inktag_telink_sink_context_t;

static bool inktag_transfer_sink(void *context, uint8_t *data,
                                 uint16_t data_length)
{
    uint32_t cursor = m_transfer.sink_cursor;
    uint16_t consumed = 0u;
    (void)context;

    while (consumed < data_length) {
        uint8_t segment = (cursor < m_transfer.descriptor.segment_size[0]) ? 0u : 1u;
        uint32_t segment_start = (segment == 0u) ? 0u :
                                 m_transfer.descriptor.segment_size[0];
        uint32_t segment_size = m_transfer.descriptor.segment_size[segment];
        uint32_t in_segment = cursor - segment_start;
        uint32_t remaining = segment_size - in_segment;
        uint16_t count = (uint16_t)(data_length - consumed);
        if (count > remaining) count = (uint16_t)remaining;
        memcpy(epd_buffer + in_segment, data + consumed, count);
        m_transfer.running_crc = inktag_crc32_update(
            m_transfer.running_crc, data + consumed, count);
        cursor += count;
        consumed = (uint16_t)(consumed + count);

        if (in_segment + count == segment_size) {
            uint8_t black = (uint8_t)((m_transfer.descriptor.black_mask &
                                       (1u << segment)) != 0u);
            /* Both InkTag dual-plane streams use the inverse bit convention
             * to BOWTZ controller RAM: invert only around the SPI write, then
             * restore canonical bytes for subsequent staging/CRC operations.
             * Segment 0 is BW RAM 0x24; segment 1 is red RAM 0x26.
             */
            inktag_bowtz_invert_plane(epd_buffer,
                                              (uint16_t)EPD_PLANE_SIZE);
            EPD_420_write_plane(black ? 0x24u : 0x26u,
                                epd_buffer, EPD_PLANE_SIZE);
            inktag_bowtz_invert_plane(epd_buffer,
                                              (uint16_t)EPD_PLANE_SIZE);
        }
    }
    m_transfer.sink_cursor = cursor;
    return true;
}

static void inktag_transfer_write(uint8_t opcode, uint8_t transaction_id,
                                  const uint8_t *payload, uint16_t length)
{
    uint32_t offset;
    uint16_t prefix;
    uint16_t decoded_length;
    bool compressed;
    inktag_telink_sink_context_t sink_context;

    if (m_commit_pending) {
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_BUSY);
        return;
    }
    if (!m_transfer.active || transaction_id != m_transfer.transaction_id) {
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_INVALID_STATE);
        return;
    }
    compressed = (m_transfer.descriptor.black_mask &
                  INKTAG_TRANSFER_DESCRIPTOR_FLAG_PACKBITS_RLE) != 0u;
    prefix = compressed ? 6u : 4u;
    if (length <= prefix) {
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        return;
    }
    offset = inktag_read_u32_le(payload);
    decoded_length = compressed ? inktag_read_u16_le(payload + 4u) :
                                  (uint16_t)(length - prefix);
    if (m_transfer.written > m_transfer.descriptor.total_size ||
        offset != m_transfer.written || decoded_length == 0u ||
        decoded_length > m_transfer.descriptor.total_size - m_transfer.written ||
        m_transfer.sink_cursor != m_transfer.written) {
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        return;
    }

    sink_context.failed = 0u;
    if (compressed) {
        uint16_t encoded_len = (uint16_t)(length - prefix);
        if (encoded_len > UINT8_MAX ||
            !inktag_packbits_validate_block(payload + prefix,
                                            (uint8_t)encoded_len,
                                            decoded_length) ||
            !inktag_packbits_stream_block(payload + prefix,
                                           (uint8_t)encoded_len,
                                           decoded_length,
                                           inktag_transfer_sink,
                                           &sink_context)) {
            inktag_transfer_abort_internal();
            inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_INVALID_REQUEST);
            return;
        }
    } else if (!inktag_transfer_sink(&sink_context,
                                     (uint8_t *)(payload + prefix),
                                     decoded_length)) {
        inktag_transfer_abort_internal();
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_IO_ERROR);
        return;
    }

    m_transfer.written = m_transfer.sink_cursor;
    {
        uint8_t response[4];
        inktag_write_u32_le(response, m_transfer.written);
        inktag_reply(opcode, transaction_id, INKTAG_STATUS_OK,
                     response, sizeof(response));
    }
}

static void inktag_transfer_commit(uint8_t opcode, uint8_t transaction_id,
                                   uint16_t payload_length)
{
    if (m_commit_pending || epd_update_state) {
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_BUSY);
        return;
    }
    if (payload_length != 0u || !m_transfer.active ||
        transaction_id != m_transfer.transaction_id ||
        m_transfer.written != m_transfer.descriptor.total_size) {
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_INVALID_STATE);
        return;
    }
    if ((m_transfer.running_crc ^ 0xFFFFFFFFu) !=
        m_transfer.descriptor.expected_crc) {
        inktag_transfer_abort_internal();
        inktag_reply_status(opcode, transaction_id, INKTAG_STATUS_CHECKSUM_ERROR);
        return;
    }

    /* Start the EPD waveform without blocking the BLE/main-loop timebase.
     * app.c's existing busy-state handler sleeps the panel after BUSY falls;
     * the next main-loop pass then emits the protocol response and event.
     */
    inktag_gallery_stop();
    m_display_mode = INKTAG_DISPLAY_MODE_DIRECT_IMAGE;
    m_commit_opcode = opcode;
    m_commit_transaction = transaction_id;
    m_commit_pending = 1u;
    EPD_420_refresh_start();
    epd_update_state = 1u;
}

static void inktag_arm_display_completion(uint8_t opcode,
                                           uint8_t transaction_id,
                                           uint8_t wait_for_start)
{
    inktag_display_completion_arm(&m_display_completion, opcode,
                                      transaction_id, wait_for_start);
}

static void inktag_finish_display_if_ready(void)
{
    uint8_t opcode;
    uint8_t transaction_id;

    if (!inktag_display_completion_poll(&m_display_completion,
                                        epd_update_state))
        return;

    opcode = m_display_completion.opcode;
    transaction_id = m_display_completion.transaction_id;
    inktag_send_event(INKTAG_EVENT_COMPLETE, INKTAG_STATUS_OK,
                      opcode, transaction_id, 0, 0u);
}

static void inktag_finish_commit_if_ready(void)
{
    uint8_t response = 0xFFu;
    uint8_t opcode;
    uint8_t transaction_id;

    if (!m_commit_pending || epd_update_state)
        return;

    opcode = m_commit_opcode;
    transaction_id = m_commit_transaction;
    m_commit_pending = 0u;
    force_refresh_flag = 0u;
    first_draw_pending = 0u;
    last_draw_unix = get_time();

    inktag_reply(opcode, transaction_id, INKTAG_STATUS_OK, &response, 1u);
    inktag_send_event(INKTAG_EVENT_COMPLETE, INKTAG_STATUS_OK,
                      opcode, transaction_id, &response, 1u);
    memset(&m_transfer, 0, sizeof(m_transfer));
}

static uint8_t inktag_native_page_request_is_guarded(uint8_t requested_mode)
{
    uint8_t explicit_native_page=(uint8_t)(m_native_page_select_armed &&
        (int32_t)(clock_time()-m_native_page_select_deadline)<0);
    m_native_page_select_armed=0u;
    return (uint8_t)(requested_mode!=INKTAG_DISPLAY_MODE_DEVICE_INFO &&
        m_display_auto_refresh_hold && m_connect_mode_guard_armed &&
        (int32_t)(clock_time()-m_connect_mode_guard_deadline)<0 &&
        !explicit_native_page);
}

#include "inktag_gallery_hooks.inc"

static void inktag_process_command(const uint8_t *packet, uint16_t length)
{
    inktag_protocol_request_t request;
    inktag_status_v2_t status = inktag_protocol_parse_request(packet, length, &request);
    if (status != INKTAG_STATUS_OK) {
        if (packet != 0 && length >= INKTAG_TELINK_HEADER_SIZE)
            inktag_reply_status(packet[0], packet[1], status);
        return;
    }

    if (inktag_gallery_dispatch(&request)) return;
    switch (request.opcode) {
    case INKTAG_CMD_HELLO:
        /* Only malformed HELLOs take the normal command queue. */
        inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        break;
    case INKTAG_CMD_GET_CAPABILITIES:
        if (request.payload_length != 0u) inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        else inktag_send_capabilities(request.opcode, request.transaction_id);
        break;
    case INKTAG_CMD_GET_DEVICE_INFO:
        if (request.payload_length != 0u) inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        else inktag_send_device_info(request.opcode, request.transaction_id);
        break;
    case INKTAG_CMD_GET_STATUS:
        if (request.payload_length != 0u) inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        else inktag_send_status(request.opcode, request.transaction_id);
        break;
    case INKTAG_CMD_GET_TIME:
        if (request.payload_length != 0u) inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        else inktag_send_time(request.opcode, request.transaction_id);
        break;
    case INKTAG_CMD_SET_TIME:
        if (request.payload_length != 7u) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        } else {
            int16_t zone = (int16_t)inktag_read_u16_le(request.payload + 4u);
            uint8_t week = request.payload[6];
            uint32_t utc = inktag_read_u32_le(request.payload);
            uint32_t local = utc + (uint32_t)((int32_t)zone * 60);
            if (zone < -840 || zone > 840 || week > 6u) {
                inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
            } else if ((zone > 0 && local < utc) || (zone < 0 && local > utc)) {
                inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
            } else {
                m_timezone_minutes = zone;
                m_week_start = week;
                set_time(local);
                settings.unix_time = local;
                save_settings_to_flash();
                m_native_page_select_armed = 1u;
                m_native_page_select_deadline = clock_time() +
                    INKTAG_NATIVE_PAGE_INTENT_TICKS;
                inktag_send_time(request.opcode, request.transaction_id);
            }
        }
        break;
    case INKTAG_CMD_GET_SCREEN_PROFILE:
        if (request.payload_length != 0u) inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        else inktag_send_screen_profile(request.opcode, request.transaction_id);
        break;
    case INKTAG_CMD_SET_SCREEN_PROFILE:
        if (request.payload_length != sizeof(m_screen_profile)) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        } else if (memcmp(request.payload, m_screen_profile, sizeof(m_screen_profile)) != 0) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INCOMPATIBLE);
        } else {
            inktag_send_screen_profile(request.opcode, request.transaction_id);
        }
        break;
    case INKTAG_CMD_SET_DISPLAY_MODE:
        /* InkTag's CLEAR form carries [mode=0x03, clear-option=0x01].
         * Other currently implemented display modes carry only the mode byte.
         */
        if (request.payload_length == 0u ||
            (request.payload[0] == INKTAG_DISPLAY_MODE_CLEAR &&
             (request.payload_length != 2u || request.payload[1] != 0x01u)) ||
            (request.payload[0] != INKTAG_DISPLAY_MODE_CLEAR &&
             request.payload_length != 1u)) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        } else if (epd_update_state || m_transfer.active || m_commit_pending ||
                   inktag_display_completion_active(&m_display_completion) || inktag_gallery_upload_active()) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_BUSY);
        } else if (m_recovery_mode_active) {
            inktag_reply_status(request.opcode,request.transaction_id,INKTAG_STATUS_OK);
            inktag_send_event(INKTAG_EVENT_COMPLETE,INKTAG_STATUS_OK,
                              request.opcode,request.transaction_id,0,0u);
        } else if (request.payload[0] == INKTAG_DISPLAY_MODE_DEVICE_INFO ||
                   request.payload[0] == INKTAG_DISPLAY_MODE_CALENDAR ||
                   request.payload[0] == INKTAG_DISPLAY_MODE_CLOCK) {
            /* Some client builds send a default CLOCK with reconnect setup.
             * Preserve held static pages for that request, but an explicit
             * WebUI clock/calendar action is preceded by SET_TIME and bypasses
             * the guard for this short, one-shot intent window.
             */
            if (inktag_native_page_request_is_guarded(request.payload[0])) {
                m_connect_mode_guard_armed = 0u;
                inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_OK);
                inktag_send_event(INKTAG_EVENT_COMPLETE, INKTAG_STATUS_OK,
                                  request.opcode, request.transaction_id, 0, 0u);
            } else {
                m_connect_mode_guard_armed = 0u;
                m_display_auto_refresh_hold = 0u;
                inktag_gallery_stop();
                m_display_mode = request.payload[0];
                epd_invalidate_reference_frame();
                inktag_arm_display_completion(request.opcode, request.transaction_id, 1u);
                force_refresh_flag = 1u;
                inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_OK);
            }
        } else if (request.payload[0] == INKTAG_DISPLAY_MODE_DIRECT_IMAGE) {
            inktag_gallery_stop();
            m_native_page_select_armed = 0u;
            m_display_mode = request.payload[0];
            inktag_arm_display_completion(request.opcode, request.transaction_id, 0u);
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_OK);
            inktag_finish_display_if_ready();
        } else if (request.payload[0] == INKTAG_DISPLAY_MODE_CLEAR) {
            inktag_gallery_stop();
            m_native_page_select_armed = 0u;
            m_display_mode = request.payload[0];
            inktag_arm_display_completion(request.opcode, request.transaction_id, 0u);
            inktag_clear_display();
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_OK);
        } else {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_UNSUPPORTED);
        }
        break;
    case INKTAG_CMD_SYSTEM_ACTION:
        if (request.payload_length!=1u) {
            inktag_reply_status(request.opcode,request.transaction_id,INKTAG_STATUS_INVALID_REQUEST);
        } else if (request.payload[0]!=INKTAG_SYSTEM_ACTION_OTA_RECOVERY) {
            inktag_reply_status(request.opcode,request.transaction_id,INKTAG_STATUS_UNSUPPORTED);
        } else if (epd_update_state || m_transfer.active || m_commit_pending ||
                   inktag_display_completion_active(&m_display_completion)) {
            inktag_reply_status(request.opcode,request.transaction_id,INKTAG_STATUS_BUSY);
        } else if (!bowtz_ota_recovery_enter()) {
            inktag_reply_status(request.opcode,request.transaction_id,INKTAG_STATUS_PERSISTENCE_ERROR);
        } else {
            uint8_t ack[INKTAG_TELINK_HEADER_SIZE]={request.opcode,request.transaction_id,
                                                    INKTAG_STATUS_OK};
            if (!inktag_send_packet(ack,sizeof(ack))) {
                (void)bowtz_ota_recovery_cancel_entry();
                inktag_reply_status(request.opcode,request.transaction_id,INKTAG_STATUS_BUSY);
                break;
            }
            inktag_telink_gallery_quiesce();
            m_display_mode=INKTAG_DISPLAY_MODE_DEVICE_INFO;
            m_recovery_mode_active=1u;
            m_display_auto_refresh_hold=1u;
            m_connect_mode_guard_armed=0u;
            first_draw_pending=0u;
            force_refresh_flag=0u;
            epd_invalidate_reference_frame();
            inktag_ota_ui_recovery_start();
            (void)bowtz_ota_recovery_schedule_reboot();
        }
        break;
    case INKTAG_CMD_DISPLAY_ACTION:
        if (request.payload_length != 1u) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        } else if (m_recovery_mode_active) {
            inktag_reply_status(request.opcode,request.transaction_id,INKTAG_STATUS_UNSUPPORTED);
        } else if (epd_update_state || m_transfer.active || m_commit_pending ||
                   inktag_display_completion_active(&m_display_completion)) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_BUSY);
        } else if (request.payload[0] == INKTAG_DISPLAY_ACTION_REFRESH) {
            if (m_display_mode == INKTAG_DISPLAY_MODE_CLOCK ||
                m_display_mode == INKTAG_DISPLAY_MODE_DEVICE_INFO) {
                if (m_display_mode == INKTAG_DISPLAY_MODE_DEVICE_INFO)
                    m_display_auto_refresh_hold = 0u;
                force_refresh_flag = 1u;
            } else {
                EPD_420_refresh_start();
                epd_update_state = 1u;
            }
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_OK);
        } else if (request.payload[0] == INKTAG_DISPLAY_ACTION_GHOST_CLEAN) {
            /* BOWTZ implements a safe white clear followed by a full refresh.
             * This is not the vendor multi-cycle anti-ghost waveform routine. */
            inktag_gallery_stop();
            m_display_mode = INKTAG_DISPLAY_MODE_CLEAR;
            inktag_arm_display_completion(request.opcode, request.transaction_id, 0u);
            inktag_clear_display();
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_OK);
        } else if (request.payload[0] == INKTAG_DISPLAY_ACTION_SLEEP) {
            EPD_420_sleep();
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_OK);
        } else {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_UNSUPPORTED);
        }
        break;
    case INKTAG_CMD_TRANSFER_BEGIN:
        inktag_transfer_begin(request.opcode, request.transaction_id,
                              request.payload, request.payload_length);
        break;
    case INKTAG_CMD_TRANSFER_WRITE:
        inktag_transfer_write(request.opcode, request.transaction_id,
                              request.payload, request.payload_length);
        break;
    case INKTAG_CMD_TRANSFER_COMMIT:
        inktag_transfer_commit(request.opcode, request.transaction_id,
                               request.payload_length);
        break;
    case INKTAG_CMD_TRANSFER_ABORT:
        if (m_commit_pending) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_BUSY);
        } else if (request.payload_length != 0u || !m_transfer.active ||
            request.transaction_id != m_transfer.transaction_id) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_STATE);
        } else {
            inktag_transfer_abort_internal();
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_OK);
        }
        break;
    case INKTAG_CMD_CANCEL:
        if (request.payload_length != 0u) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        } else if (m_commit_pending || epd_update_state) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_BUSY);
        } else {
            if (m_transfer.active)
                inktag_transfer_abort_internal();
            inktag_gallery_abort_upload();
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_OK);
        }
        break;
    case INKTAG_CMD_GET_TRANSFER_STATUS:
        if (request.payload_length != 0u) inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        else inktag_send_transfer_status(request.opcode, request.transaction_id);
        break;
    case BOWTZ_CMD_SET_BLE_SUFFIX: {
        uint8_t i,valid=1u;
        if(request.payload_length!=6u) valid=0u;
        for(i=0u;i<6u&&valid;++i)
            if(!((request.payload[i]>='0'&&request.payload[i]<='9')||
                 (request.payload[i]>='A'&&request.payload[i]<='F'))) valid=0u;
        if(!valid) inktag_reply_status(request.opcode,request.transaction_id,INKTAG_STATUS_INVALID_REQUEST);
        else if(!bowtz_ble_name_suffix_store(request.payload))
            inktag_reply_status(request.opcode,request.transaction_id,INKTAG_STATUS_PERSISTENCE_ERROR);
        else if(!bowtz_ble_apply_suffix(request.payload))
            inktag_reply_status(request.opcode,request.transaction_id,INKTAG_STATUS_IO_ERROR);
        else inktag_reply(request.opcode,request.transaction_id,INKTAG_STATUS_OK,request.payload,6u);
        break;
    }
    case INKTAG_CMD_GET_IO_CONFIG:
    case INKTAG_CMD_SET_IO_CONFIG: {
        uint8_t response[BOWTZ_BOARD_IO_RESPONSE_SIZE];
        uint16_t response_len=0u;
        uint8_t io_status;
        if (request.opcode==INKTAG_CMD_GET_IO_CONFIG) {
            io_status=bowtz_board_get_io_config(request.payload,request.payload_length,response,&response_len);
        } else if (m_recovery_mode_active) {
            io_status=INKTAG_STATUS_UNSUPPORTED;
        } else if (epd_update_state || m_transfer.active || m_commit_pending ||
                   inktag_gallery_upload_active() || inktag_telink_led_output_active()) {
            io_status=INKTAG_STATUS_BUSY;
        } else {
            const battery_reading_t *power=battery_get_reading();
            if (!(power->valid&BATTERY_READING_VOLTAGE_VALID) || power->voltage_mv<2600u) {
                io_status=INKTAG_STATUS_LOW_POWER;
            } else {
                static const uint8_t selector=BOWTZ_BOARD_IO_PIN_CONFIG;
                io_status=bowtz_board_set_io_config(request.payload,request.payload_length);
                if (io_status==INKTAG_STATUS_OK)
                    io_status=bowtz_board_get_io_config(&selector,1u,response,&response_len);
            }
        }
        inktag_reply(request.opcode,request.transaction_id,(inktag_status_v2_t)io_status,response,response_len);
        break;
    }
    case INKTAG_CMD_GET_INDICATOR_CONFIG: {
        uint8_t indicator[2] = {1u, m_indicator_policy};
        if (request.payload_length != 0u)
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        else
            inktag_reply(request.opcode, request.transaction_id, INKTAG_STATUS_OK,
                         indicator, sizeof(indicator));
        break;
    }
    case INKTAG_CMD_SET_INDICATOR_CONFIG:
        if (request.payload_length != 2u || request.payload[0] != 1u ||
            (request.payload[1] != 0u && request.payload[1] != 1u &&
             request.payload[1] != 3u)) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        } else {
            m_indicator_policy = request.payload[1];
            if (m_indicator_policy == 0u) {
                m_indicator_active = 0u;
                m_indicator_is_on = 0u;
                m_indicator_pulses_remaining = 0u;
                bowtz_rgb_led_all_off();
            }
            inktag_reply(request.opcode, request.transaction_id, INKTAG_STATUS_OK,
                         request.payload, request.payload_length);
        }
        break;
    case INKTAG_CMD_LIST_TESTS: {
        static const uint8_t tests[] = {1u, 1u, INKTAG_TEST_LED_CHANNEL};
        if (request.payload_length != 0u)
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        else
            inktag_reply(request.opcode, request.transaction_id, INKTAG_STATUS_OK,
                         tests, sizeof(tests));
        break;
    }
    case INKTAG_CMD_RUN_TEST:
        if (request.payload_length != 2u ||
            request.payload[0] != INKTAG_TEST_LED_CHANNEL ||
            request.payload[1] > 0x07u) {
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        } else {
            uint8_t mask = request.payload[1];
            m_indicator_active = 0u;
            m_indicator_is_on = 0u;
            m_indicator_pulses_remaining = 0u;
            /* Reclaim the pins after any BLE deep-retention wake. */
            bowtz_rgb_led_init();
            bowtz_rgb_led_set_channels(mask);
            m_led_test_active = mask != 0u;
            m_led_test_deadline = clock_time() + (10u * CLOCK_SYS_CLOCK_1S);
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_OK);
            inktag_send_event(INKTAG_EVENT_COMPLETE, INKTAG_STATUS_OK,
                              request.opcode, request.transaction_id,
                              &request.payload[1], 1u);
        }
        break;
    case INKTAG_CMD_GET_GUI_ASSET_INFO: {
        static const uint8_t no_assets[20] = {
            1u, 1u, 0xFFu, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
            0u, 0u, 0u, 0x40u, 0u, 0u, 0u, 0u, 0u, 0u
        };
        if (request.payload_length != 0u)
            inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_INVALID_REQUEST);
        else
            inktag_reply(request.opcode, request.transaction_id, INKTAG_STATUS_OK,
                         no_assets, sizeof(no_assets));
        break;
    }
    default:
        inktag_reply_status(request.opcode, request.transaction_id, INKTAG_STATUS_UNSUPPORTED);
        break;
    }
}

int inktag_telink_ble_write(void *packet)
{
    rf_packet_att_write_t *request = (rf_packet_att_write_t *)packet;
    uint16_t length;
    uint8_t *payload;

    if (request == 0) return 0;
    if (request->l2capLen < 6u) return 0;
    length = (uint16_t)(request->l2capLen - 3u);
    if (length > sizeof(m_rx_packet)) return 0;
    payload = &request->value;

    /* Reserve a slot for a valid, idempotent HELLO independently of the
     * application RX packet. Keep notification I/O out of ATT dispatch. */
    if (payload[0] == INKTAG_CMD_HELLO && length == INKTAG_TELINK_HEADER_SIZE) {
        inktag_protocol_request_t hello;
        if (inktag_protocol_parse_request(payload, length, &hello) == INKTAG_STATUS_OK) {
            m_hello_received_at = clock_time();
            m_hello_try_at = m_hello_received_at;
            m_hello_transaction = hello.transaction_id;
            return 0;
        }
    }
    /* One command at a time. Do not re-enter the shared TX buffer from the
     * ATT callback while the main loop is still processing the previous one.
     */
    if (m_rx_pending) return 0;
    memcpy(m_rx_packet, payload, length);
    m_rx_length = length;
    m_rx_pending = 1u;
    return 0;
}

uint8_t inktag_telink_led_output_active(void)
{
    return (uint8_t)(m_led_test_active || m_indicator_active);
}

void inktag_telink_ble_connect(void)
{
    /* A disconnect callback can race the next CCC/HELLO handshake. Retire
     * the old session before the first new V1 packet is queued, otherwise
     * inktag_telink_ble_process() may mistake HELLO for the stale RX frame. */
    m_disconnect_pending = 0u;
    m_rx_pending = 0u;
    m_rx_length = 0u;
    m_hello_transaction = 0u;
    inktag_gallery_abort_upload();
    if (m_transfer.active && !m_commit_pending) inktag_transfer_abort_internal();
    if (!m_commit_pending) inktag_display_completion_reset(&m_display_completion);
    my_EPD_BLE_CCC[0] = 0u;
    my_EPD_BLE_CCC[1] = 0u;
    /* E-paper retains its visible pixels without MCU-side redraws. Clear the
     * cold-boot auto-draw request so a quick first BLE connection cannot
     * replace the image that was already on the panel with the clock page.
     */
    m_display_auto_refresh_hold = 1u;
    m_connect_mode_guard_armed = 1u;
    m_connect_mode_guard_deadline = clock_time() + INKTAG_CONNECT_MODE_GUARD_US;
    first_draw_pending = 0u;
    force_refresh_flag = 0u;
}

uint8_t inktag_telink_auto_refresh_held(void)
{
    if (m_transfer.active || m_commit_pending || m_recovery_mode_active ||
        inktag_gallery_upload_active()) return 1u;
    if (m_display_mode == INKTAG_DISPLAY_MODE_CLOCK ||
        m_display_mode == INKTAG_DISPLAY_MODE_CALENDAR)
        return 0u;
    return m_display_auto_refresh_hold;
}

void inktag_telink_ble_disconnect(void)
{
    m_display_auto_refresh_hold = (uint8_t)(m_recovery_mode_active || (
        m_display_mode != INKTAG_DISPLAY_MODE_CLOCK &&
        m_display_mode != INKTAG_DISPLAY_MODE_CALENDAR &&
        m_display_mode != INKTAG_DISPLAY_MODE_DEVICE_INFO));
    m_connect_mode_guard_armed = 0u;
    m_native_page_select_armed = 0u;
    if (m_display_auto_refresh_hold) {
        first_draw_pending = 0u;
        force_refresh_flag = 0u;
    }
    m_led_test_active = 0u;
    m_indicator_active = 0u;
    m_indicator_is_on = 0u;
    m_indicator_pulses_remaining = 0u;
    bowtz_rgb_led_all_off();
    m_disconnect_pending = 1u;
    m_hello_transaction = 0u;
    inktag_display_completion_reset(&m_display_completion);
    my_EPD_BLE_CCC[0] = 0u;
    my_EPD_BLE_CCC[1] = 0u;
}

/* Process directly from the static RX buffer. Keep m_rx_pending asserted
 * until dispatch finishes so a second ATT write cannot overwrite the packet.
 * Together with the static TX buffer above, this removes the two nested
 * 247-byte arrays from the Telink application stack.
 */
static void inktag_process_pending_packet(void)
{
    uint16_t length = m_rx_length;

    if (length > sizeof(m_rx_packet)) {
        m_rx_length = 0u;
        m_rx_pending = 0u;
        return;
    }
    inktag_process_command(m_rx_packet, length);
    m_rx_length = 0u;
    m_rx_pending = 0u;
}

void inktag_telink_ble_process(void)
{
    uint8_t disconnect = m_disconnect_pending;

    if (!disconnect) inktag_process_hello();
    if (m_led_test_active && (int32_t)(clock_time() - m_led_test_deadline) >= 0) {
        m_led_test_active = 0u;
        bowtz_rgb_led_all_off();
    }
    inktag_indicator_process();

    m_disconnect_pending = 0u;
    inktag_finish_commit_if_ready();
    inktag_finish_display_if_ready();
    if (disconnect) {
        m_rx_pending = 0u;
        m_rx_length = 0u;
        inktag_gallery_abort_upload();
        /* Do not issue panel sleep while a commit refresh is in flight. */
        if (!m_commit_pending)
            inktag_transfer_abort_internal();
        return;
    }
    if (!m_rx_pending) return;

    inktag_process_pending_packet();
}

uint8_t inktag_telink_static_display_active(void)
{
    return (uint8_t)(m_recovery_mode_active ||
                     m_display_mode == INKTAG_DISPLAY_MODE_DIRECT_IMAGE ||
                     m_display_mode == INKTAG_DISPLAY_MODE_RESOURCE ||
                     m_display_mode == INKTAG_DISPLAY_MODE_SLIDESHOW ||
                     m_display_mode == INKTAG_DISPLAY_MODE_CLEAR);
}

void inktag_telink_ble_set_recovery_mode(uint8_t active)
{
    m_recovery_mode_active=(uint8_t)(active!=0u);
    if (m_recovery_mode_active) {
        m_display_mode=INKTAG_DISPLAY_MODE_DEVICE_INFO;
        m_display_auto_refresh_hold=1u;
        m_connect_mode_guard_armed=0u;
        first_draw_pending=0u;
        force_refresh_flag=0u;
    }
}

uint8_t inktag_telink_recovery_active(void)
{
    return m_recovery_mode_active;
}

uint8_t inktag_telink_calendar_active(void)
{
    return (uint8_t)(m_display_mode == INKTAG_DISPLAY_MODE_CALENDAR);
}

uint8_t inktag_telink_device_info_active(void)
{
    return (uint8_t)(!m_recovery_mode_active &&
                     m_display_mode == INKTAG_DISPLAY_MODE_DEVICE_INFO);
}

uint8_t inktag_telink_week_start(void)
{
    return m_week_start;
}
