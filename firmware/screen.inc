// SPDX-License-Identifier: MPL-2.0
// From felucca-bsp examples/hwtest/hwtest.c: ST7789 240x240, RGB565 sent high byte first.
#define C(x) ((uint16_t)((((x) >> 8) | ((x) << 8)) & 0xFFFFu))
enum { RED = 0xF800, GRN = 0x07E0, WHT = 0xFFFF, BLK = 0, PURPLE = 0x7AD7, GREY = 0x39C7 };
static uint16_t row_px[240];

static void lcd_cmd(uint8_t c, const uint8_t *d, uint32_t n)
{
    static uint8_t buf[4];
    uint32_t i;
    fm1_lcd_send_cmd(c);
    fm1_lcd_wait();
    fm1_lcd_deselect();
    if (!n)
        return;
    for (i = 0; i < n; i++)
        buf[i] = d[i];
    fm1_lcd_send_data(buf, n);
    fm1_lcd_wait();
    fm1_lcd_deselect();
}

static void lcd_init(void)
{
    static const uint8_t colmod = 0x55, madctl = 0x00;
    fm1_lcd_hw_init();
    fm1_delay_ms(50);
    lcd_cmd(0x01, 0, 0);                        // SWRESET
    fm1_delay_ms(150);
    lcd_cmd(0x11, 0, 0);                        // SLPOUT
    fm1_delay_ms(120);
    lcd_cmd(0x3A, &colmod, 1);                  // RGB565
    lcd_cmd(0x36, &madctl, 1);                  // top-left origin, RGB
    lcd_cmd(0x21, 0, 0);                        // INVON: this panel is IPS
    lcd_cmd(0x13, 0, 0);                        // NORON
    lcd_cmd(0x29, 0, 0);                        // DISPON
    fm1_lcd_baud(4);
}

static void lcd_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t rgb)
{
    uint8_t a[4];
    uint32_t i;
    for (i = 0; i < w; i++)
        row_px[i] = C(rgb);
    a[0] = 0; a[1] = (uint8_t)x; a[2] = 0; a[3] = (uint8_t)(x + w - 1u);
    lcd_cmd(0x2A, a, 4);
    a[1] = (uint8_t)y; a[3] = (uint8_t)(y + h - 1u);
    lcd_cmd(0x2B, a, 4);
    lcd_cmd(0x2C, 0, 0);
    for (i = 0; i < h; i++) {
        fm1_lcd_send_data(row_px, w * 2u);
        fm1_lcd_wait();
        fm1_lcd_deselect();
    }
}

// a small block of pixels (a character); px is in the screen's colours, not yet byte-swapped
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    static uint16_t buf[192];                       // 12 x 16; static: sent by DMA
    uint8_t a[4];
    uint32_t i;
    if (w * h > 192u)
        return;
    for (i = 0; i < w * h; i++)
        buf[i] = C(px[i]);
    a[0] = 0; a[1] = (uint8_t)x; a[2] = 0; a[3] = (uint8_t)(x + w - 1u);
    lcd_cmd(0x2A, a, 4);
    a[1] = (uint8_t)y; a[3] = (uint8_t)(y + h - 1u);
    lcd_cmd(0x2B, a, 4);
    lcd_cmd(0x2C, 0, 0);
    fm1_lcd_send_data(buf, w * h * 2u);
    fm1_lcd_wait();
    fm1_lcd_deselect();
}

static void draw_countdown(uint32_t seconds)    // 0 clears
{
    uint32_t i;
    for (i = 0; i < 3u; i++)
        lcd_rect(48u + i * 56u, 104, 32, 32, i < seconds ? WHT : PURPLE);
}
