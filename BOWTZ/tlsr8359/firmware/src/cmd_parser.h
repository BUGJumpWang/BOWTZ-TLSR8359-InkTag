#pragma once
#include <stdint.h>

/*
 * 私有命令通道
 *   RxTx 服务     : 0x1f10 / 0x1f1f （write + notify）
 *   EPD_BLE 服务  : 13187b10-... （write，兼容保资 App 的写入通道）
 * 帧格式： [cmd][payload...]
 */
#define CMD_SET_TIME      0x01  /* + uint32 unix_time (LE) */
#define CMD_REFRESH       0x02  /* 立即刷新一屏 */
#define CMD_FW_VERSION    0x03  /* 通知回 [maj][min][patch][间隔分钟低字节] */
#define CMD_SET_INTERVAL  0x04  /* + uint16 刷新间隔（分钟）*/
#define CMD_SAVE_REBOOT   0x05  /* 保存时间并重启 */

extern uint8_t force_refresh_flag;

void cmd_parser(void *p);
int ble_custom_write(void *p);
