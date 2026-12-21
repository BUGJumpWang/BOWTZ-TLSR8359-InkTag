#include <stdint.h>
#include "tl_common.h"
#include "main.h"
#include "drivers.h"
#include "stack/ble/ble.h"
#include "cmd_parser.h"
#include "ble.h"
#include "epd.h"
#include "flash.h"
#include "time.h"

RAM uint8_t force_refresh_flag = 0;

static void send_notify(uint8_t *data, uint8_t len)
{
    bls_att_pushNotifyData(RxTx_CMD_OUT_DP_H, data, len);
}

void cmd_parser(void *p)
{
    rf_packet_att_write_t *req = (rf_packet_att_write_t *)p;
    uint8_t *payload = &req->value;
    uint8_t len = (uint8_t)(req->l2capLen - 3);

    if (len < 1)
        return;

    switch (payload[0])
    {
    case CMD_SET_TIME:
        if (len >= 5)
        {
            uint32_t t = (uint32_t)payload[1] | ((uint32_t)payload[2] << 8) |
                         ((uint32_t)payload[3] << 16) | ((uint32_t)payload[4] << 24);
            set_time(t);
            settings.unix_time = t;
            save_settings_to_flash();
            force_refresh_flag = 1;
        }
        break;

    case CMD_REFRESH:
        force_refresh_flag = 1;
        break;

    case CMD_FW_VERSION:
    {
        uint8_t v[4];
        v[0] = FW_VERSION_MAJOR;
        v[1] = FW_VERSION_MINOR;
        v[2] = FW_VERSION_PATCH;
        v[3] = (uint8_t)(settings.refresh_minutes & 0xFF);
        send_notify(v, 4);
    }
    break;

    case CMD_SET_INTERVAL:
        if (len >= 3)
        {
            uint16_t minutes = (uint16_t)payload[1] | ((uint16_t)payload[2] << 8);
            if (minutes == 0)
                minutes = 1;
            settings.refresh_minutes = minutes;
            save_settings_to_flash();
        }
        break;

    case CMD_SAVE_REBOOT:
        settings.unix_time = get_time();
        save_settings_to_flash();
        irq_disable();
        REG_ADDR8(0x6f) = 0x20;
        while (1)
        {
        }
        break;

    default:
        break;
    }
}

int ble_custom_write(void *p)
{
    cmd_parser(p);
    return 0;
}
