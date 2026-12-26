#pragma once
#include <stdint.h>
#include "app_config.h"
#include "app.h"
#include "ble.h"
#include "cmd_parser.h"
#include "epd.h"
#include "flash.h"
#include "ota.h"
#include "time.h"

/*
 * ===== 引脚映射（BOWTZ 4.2 �?/ HINK-E042A31-A1 / TLSR8359F512ET32�?====
 * 屏幕�?GPIO 模拟 SPI，控制器待实物确认（UC8176 / SSD1680）�? *
 * 以下映射来自实物万用表实测：
 *   �?Pin9  BUSY  -> MCU PIN24 -> PC6
 *   �?Pin10 RES#  -> MCU PIN23 -> PC5
 *   �?Pin11 D/C#  -> MCU PIN22 -> PC4
 *   �?Pin12 CS#   -> MCU PIN14 -> PB4
 *   �?Pin13 SCL   -> MCU PIN6  -> PB1
 *   �?Pin14 SDA   -> MCU PIN4  -> PA1
 * �?Pin15/16/18 = 3.3V，Pin17 = GND，Pin8 BS1 接地�? �?SPI）�? *
 * 注意：PA1 �?SDK 中被 audio_i2s_init() 复用�?AS_DMIC，本工程未启用音频，
 *       若后续启�?I2S/DMIC 需重新分配 SDA�? */
#define EPD_BUSY    GPIO_PC6   /* �?Pin9  BUSY */
#define EPD_RESET   GPIO_PC5   /* �?Pin10 RES# */
#define EPD_DC      GPIO_PC4   /* �?Pin11 D/C# */
#define EPD_CS      GPIO_PB4   /* �?Pin12 CS#  */
#define EPD_CLK     GPIO_PB1   /* �?Pin13 SCL  */
#define EPD_MOSI    GPIO_PA1   /* �?Pin14 SDA  */

/* 本板实测未引出独立屏电源使能脚，屏电源常通；如需电源控制在此补宏 */
/* #define EPD_ENABLE  GPIO_PCx */

#define FW_VERSION_MAJOR 5
#define FW_VERSION_MINOR 3
#define FW_VERSION_PATCH 10
