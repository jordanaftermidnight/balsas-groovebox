// SPDX-License-Identifier: MPL-2.0
// The hooks ota.c takes from the application, from felucca-bsp examples/hwtest/hwtest.c.
static uint32_t ota_now_ms(void) { return ms; }
static void ota_idle(void)
{
    fm1_wdt_feed();
    midi_discard();          // audio is stopped: nothing else reads MIDI, and a full queue blocks the update
}
static int ota_in_area(uint32_t off, uint32_t n) { return FL_IN(off, n, OTA_AREA, OTA_AREA + OTA_AREA_LEN); }
static int ota_erase(uint32_t off)
{
    uint32_t took;
    if (!ota_in_area(off, 0x1000u) || (off & 0xFFFu))
        return -8;
    return fl_erase4k(off, &took);
}
static int ota_prog(uint32_t off, const void *p, uint32_t n)
{
    if (!ota_in_area(off, n))
        return -8;
    return fl_write(off, p, n);
}
static int ota_fread(uint32_t off, void *p, uint32_t n)
{
    uint8_t *d = p;
    while (n) {                                 // 256-byte windows with interrupts off
        uint32_t k = n > 256u ? 256u : n, f = irq_save();
        int rc = FL_FAR(fl_read_ram)(off, d, k);
        irq_restore(f);
        if (rc)
            return rc;
        off += k;
        d += k;
        n -= k;
    }
    return 0;
}
static void ota_show(uint32_t step, int32_t code)   // the steps as a bar across the bottom; red on a failure
{
    lcd_rect(0, 190, 240, 24, BLK);
    if (step < 9u)
        lcd_rect(0, 190, step * 26u + 1u, 24, WHT);
    else
        lcd_rect(0, 190, 240, 24, code == 1 ? GRN : RED);
}
static void ota_commit(const uint8_t *parm)
{
    guard_ok(&guard);                           // a reset we chose, not a failed boot
    usb_detach();
    fm1_delay_ms(30);
    fm1_enter_update(parm);
}
