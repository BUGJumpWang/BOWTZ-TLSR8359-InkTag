#include <stdint.h>
#include "tl_common.h"
#include "main.h"
#include "epd.h"
#include "epd_spi.h"
#include "drivers.h"
#include "stack/ble/ble.h"

/*
 * 4.2-inch 400x300 B/W/R panel, HINK-E042A31-A1.
 *
 * The exact controller IC on this A31 panel has not been independently
 * identified. This sequence follows the public GxEPD2 GDEY042Z98 (SSD1683)
 * 400x300 three-colour driver, which is also used as a separate A31 candidate
 * profile in the public EPD-Tester project. Treat it as a compatibility profile,
 * not as proof that the A31 controller is SSD1683.
 *
 * Framebuffer convention: application bit=1 means an ink pixel.
 * IMPORTANT: SSD1683 RAM planes have DIFFERENT data polarity:
 *   0x24 (B/W RAM): bit 0 = black, bit 1 = white.
 *   0x26 (RED RAM): bit 1 = red,   bit 0 = not red.
 * Therefore only the B/W plane is complemented. The red plane is sent raw.
 * The HINK-E042A31-A1 controller has not yet been independently identified;
 * this profile follows the SSD1683 command map supported by the observed panel
 * behavior. Verify on one spare/bench tag before batch flashing.
 * BUSY is active HIGH on this board (confirmed by the supplied pin table).
 */

RAM uint32_t EPD_420_generation = 0u;

static void epd_wait_idle(uint32_t timeout_ms)
{
    uint32_t t0 = clock_time();
    uint32_t ticks = timeout_ms * CLOCK_16M_SYS_TIMER_CLK_1MS;
    WaitMs(1);
    while (EPD_420_is_busy())
    {
        if (clock_time() - t0 >= ticks)
            return;
    }
    WaitMs(1);
}

uint8_t EPD_420_is_busy(void)
{
    /* This fixed profile is active HIGH, unlike the legacy SPI helper. */
    return (uint8_t)gpio_read(EPD_BUSY);
}

static uint8_t epd_temperature_register(void)
{
    uint8_t i,raw=0u;
    gpio_write(EPD_CS,0);
    EPD_ENABLE_WRITE_CMD();
    EPD_SPI_Write(0x1bu);
    gpio_set_output_en(EPD_MOSI,0);
    gpio_set_input_en(EPD_MOSI,1);
    EPD_ENABLE_WRITE_DATA();
    for (i=0u;i<8u;++i) {
        gpio_write(EPD_CLK,0);
        WaitUs(1);
        gpio_write(EPD_CLK,1);
        raw=(uint8_t)((raw<<1)|(gpio_read(EPD_MOSI)!=0));
    }
    gpio_write(EPD_CS,1);
    WaitUs(1);
    gpio_set_input_en(EPD_MOSI,0);
    gpio_set_output_en(EPD_MOSI,1);
    return raw;
}

int16_t EPD_420_temperature_c(void)
{
    uint8_t i,raw,check,observed_busy;
    int16_t degrees;
    if (!gpio_is_output_en(EPD_CS)) EPD_init();
    if (EPD_420_is_busy()) return EPD_TEMP_UNKNOWN;
    EPD_WriteCmd(0x18u); EPD_WriteData(0x80u);
    EPD_WriteCmd(0x22u); EPD_WriteData(0xb1u);
    EPD_WriteCmd(0x20u);
    observed_busy=EPD_420_is_busy();
    for (i=0u;i<32u;++i) {
        WaitMs(1);
        if (!EPD_420_is_busy()) break;
        observed_busy=1u;
    }
    if (i==32u || !observed_busy) return EPD_TEMP_UNKNOWN;
    raw=epd_temperature_register();
    gpio_setup_up_down_resistor(EPD_MOSI,PM_PIN_PULLDOWN_100K);
    check=epd_temperature_register();
    gpio_setup_up_down_resistor(EPD_MOSI,PM_PIN_PULLUP_1M);
    if (raw!=check) return EPD_TEMP_UNKNOWN;
    degrees=raw<128u?(int16_t)raw:(int16_t)raw-256;
    return degrees>=-25 && degrees<=50 ? degrees : EPD_TEMP_UNKNOWN;
}

static void epd_set_full_window(void)
{
    /* SSD1683/GDEY042Z98 RAM window: x=0..49 bytes, y=0..299 pixels. */
    EPD_WriteCmd(0x11);       /* data entry: X+, Y+ */
    EPD_WriteData(0x03);

    EPD_WriteCmd(0x44);       /* X address range */
    EPD_WriteData(0x00);
    EPD_WriteData((EPD_WIDTH / 8 - 1) & 0xFF);

    EPD_WriteCmd(0x45);       /* Y address range */
    EPD_WriteData(0x00);
    EPD_WriteData(0x00);
    EPD_WriteData((EPD_HEIGHT - 1) & 0xFF);
    EPD_WriteData(((EPD_HEIGHT - 1) >> 8) & 0xFF);

    EPD_WriteCmd(0x4E);       /* X address counter */
    EPD_WriteData(0x00);
    EPD_WriteCmd(0x4F);       /* Y address counter */
    EPD_WriteData(0x00);
    EPD_WriteData(0x00);
}

void EPD_420_init(void)
{
    ++EPD_420_generation;
    EPD_init();

    /* Hardware reset: RESET# is active LOW. */
    gpio_write(EPD_CS, 1);
    gpio_write(EPD_RESET, 1);
    WaitMs(10);
    gpio_write(EPD_RESET, 0);
    WaitMs(10);
    gpio_write(EPD_RESET, 1);
    WaitMs(10);

    EPD_WriteCmd(0x12);       /* software reset */
    epd_wait_idle(5000);

    EPD_WriteCmd(0x01);       /* driver output control: 300 gate lines */
    EPD_WriteData(0x2B);
    EPD_WriteData(0x01);
    EPD_WriteData(0x00);

    EPD_WriteCmd(0x3C);       /* border waveform: GDEY042Z98 reference value */
    EPD_WriteData(0x05);

    EPD_WriteCmd(0x18);       /* use internal temperature sensor */
    EPD_WriteData(0x80);

    epd_set_full_window();
    epd_wait_idle(3000);
}

void EPD_420_write_plane(uint8_t cmd, const uint8_t *buf, int size)
{
    int i;
    if (buf == 0 || size <= 0)
        return;

    /* Re-apply the complete RAM window before each colour plane. */
    epd_set_full_window();
    EPD_WriteCmd(cmd);

    /* Keep CS asserted for the whole data phase.
     * The BOWTZ framebuffer stores 1=ink. Its verified color path
     * complements B/W 0x24 and writes red 0x26 as-is. Do not transfer
     * another driver API bitmap-polarity convention to this framebuffer. */
    gpio_write(EPD_CS, 0);
    EPD_ENABLE_WRITE_DATA();
    for (i = 0; i < size; i++)
    {
        uint8_t value = (cmd == 0x24) ? (uint8_t)(~buf[i]) : buf[i];
        EPD_SPI_Write(value);
    }
    gpio_write(EPD_CS, 1);
}


/* Experimental GDEY042Z98/SSD1683-compatible B/W differential operations.
 * Protocol reference: ZinggJM/GxEPD2, GxEPD2_420c_GDEY042Z98::refresh_bw.
 * 0x26 is PREVIOUS B/W data here, not visible red data. Both buffers MUST
 * agree outside the selected window. No vendor LUT is guessed/uploaded.
 */
void EPD_420_write_bw_previous(const uint8_t *buf)
{
    uint16_t i;
    if (!buf) return;
    epd_set_full_window();
    EPD_WriteCmd(0x26u);
    gpio_write(EPD_CS, 0);
    EPD_ENABLE_WRITE_DATA();
    /* Match the current B/W RAM encoding as well as GxEPD2's previous-frame
     * contract. This application uses ink=1, but 0x24 B/W RAM stores black
     * active-low, so BOTH 0x24 current and 0x26 previous receive ~buf. */
    for (i=0u; i<EPD_PLANE_SIZE; ++i) EPD_SPI_Write((uint8_t)~buf[i]);
    gpio_write(EPD_CS, 1);
}

static void epd_write_bw_window(uint8_t cmd, const uint8_t *buf, uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    uint16_t row,col,end_x,end_y;
    if (!w || !h || (x&7u) || (w&7u) ||
        x>=EPD_WIDTH || y>=EPD_HEIGHT || w>EPD_WIDTH-x || h>EPD_HEIGHT-y) return;
    end_x=(uint16_t)(x+w-1u);end_y=(uint16_t)(y+h-1u);
    EPD_WriteCmd(0x11u);EPD_WriteData(0x03u);
    EPD_WriteCmd(0x44u);EPD_WriteData(x/8u);EPD_WriteData(end_x/8u);
    EPD_WriteCmd(0x45u);EPD_WriteData(y&255u);EPD_WriteData(y>>8);EPD_WriteData(end_y&255u);EPD_WriteData(end_y>>8);
    EPD_WriteCmd(0x4eu);EPD_WriteData(x/8u);
    EPD_WriteCmd(0x4fu);EPD_WriteData(y&255u);EPD_WriteData(y>>8);
    EPD_WriteCmd(cmd);
    gpio_write(EPD_CS,0);EPD_ENABLE_WRITE_DATA();
    for (row=y;row<y+h;++row)
        for (col=x/8u;col<(x+w)/8u;++col)
            EPD_SPI_Write(buf ? (cmd==0x24u?(uint8_t)~buf[row*EPD_LINE_BYTES+col]:
                buf[row*EPD_LINE_BYTES+col]) : (cmd==0x26u?0xffu:0x00u));
    gpio_write(EPD_CS,1);
}

void EPD_420_write_bw_window(const uint8_t *buf, uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    if (buf) epd_write_bw_window(0x24u,buf,x,y,w,h);
}

void EPD_420_write_red_sentinel_window(uint16_t x,uint16_t y,uint16_t w,uint16_t h)
{
    epd_write_bw_window(0x26u,0,x,y,w,h);
}

uint8_t EPD_420_refresh_bw_start(void)
{
    /* Window/counters were set by EPD_420_write_bw_window(). */
    EPD_WriteCmd(0x22u);
    EPD_WriteData(0xdcu);
    EPD_WriteCmd(0x20u);
    /* A controller that accepts the differential sequence asserts BUSY.
     * If it does not, the caller can immediately fall back to a visible full
     * refresh instead of silently leaving the previous frame on the panel. */
    WaitMs(2);
    return EPD_420_is_busy();
}

#if BOWTZ_CLOCK_PARTIAL_REFRESH
/* Start the WZBZ v1.1 fast clock waveform after caller loads current RAM. */
void EPD_420_clock_partial_start(void)
{
    static const uint8_t phase[4][7] = {
        {0x00,0x00,0x00,0x00,0x00,0x00,0x00},
        {0x00,0xbf,0x00,0xff,0x00,0x00,0x00},
        {0x01,0xbf,0x00,0x00,0x00,0x02,0x00},
        {0x01,0x5f,0x00,0x00,0x00,0x05,0x00},
    };
    uint8_t row,col;
    EPD_WriteCmd(0x74u); EPD_WriteData(0x54u);
    EPD_WriteCmd(0x7eu); EPD_WriteData(0x3bu);
    EPD_WriteCmd(0x01u); EPD_WriteData(0x2bu); EPD_WriteData(0x01u); EPD_WriteData(0x00u);
    EPD_WriteCmd(0x3cu); EPD_WriteData(0x01u);
    EPD_WriteCmd(0x18u); EPD_WriteData(0x80u);
    /* WZBZ v1.1 fast clock profile. */
    EPD_WriteCmd(0x21u); EPD_WriteData(0x80u); EPD_WriteData(0x00u);
    EPD_WriteCmd(0x32u);
    for(row=0u;row<4u;++row) {
        for(col=0u;col<7u;++col) EPD_WriteData(phase[row][col]);
        for(col=0u;col<49u;++col) EPD_WriteData(0u);
    }
    EPD_WriteData(0x04u); EPD_WriteData(0x00u); EPD_WriteData(0x00u);
    EPD_WriteCmd(0x3fu); EPD_WriteData(0x22u);
    EPD_WriteCmd(0x03u); EPD_WriteData(0x17u);
    EPD_WriteCmd(0x04u); EPD_WriteData(0x41u); EPD_WriteData(0x94u); EPD_WriteData(0x32u);
    EPD_WriteCmd(0x2cu); EPD_WriteData(0x36u);
    EPD_WriteCmd(0x22u); EPD_WriteData(0xc7u);
    EPD_WriteCmd(0x20u);
}

void EPD_420_clock_partial_finish(void)
{
    EPD_WriteCmd(0x22u); EPD_WriteData(0x83u);
    EPD_WriteCmd(0x20u);
    WaitMs(20u);
    EPD_WriteCmd(0x02u);
    epd_wait_idle(200u);
}
#endif

void EPD_420_refresh_start(void)
{
    EPD_WriteCmd(0x22);
    EPD_WriteData(0xF7);
    EPD_WriteCmd(0x20);
}

void EPD_420_refresh(void)
{
    EPD_420_refresh_start();
    epd_wait_idle(30000);
}

void EPD_420_sleep(void)
{
    /* Power-off only; do not deep-sleep the controller. This matches the
     * GDEY042Z98 reference driver's powerOff() and permits the next full
     * refresh to start from a known state after an MCU wake.
     */
    EPD_WriteCmd(0x22);
    EPD_WriteData(0xC3);
    EPD_WriteCmd(0x20);
    epd_wait_idle(3000);
    gpio_write(EPD_CS, 1);
}