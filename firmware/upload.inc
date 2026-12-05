// SPDX-License-Identifier: GPL-3.0-or-later
// The user kit over USB (upload.h). Offered each received SysEx BEFORE the updater, which discards what it does not
// know. Writes only while nothing sounds, with the audio muted.
static int up_inside(uint32_t off, uint32_t n) { return FL_IN(off, n, UPLOAD_BASE, UPLOAD_BASE + UPLOAD_ROOM); }
static int up_read(uint32_t off, void *dst, uint32_t n) { return up_inside(off, n) ? ota_fread(off, dst, n) : -1; }
static int up_erase(uint32_t off)
{
    uint32_t took;
    if (!up_inside(off, 0x1000u))
        return -1;
    fm1_wdt_feed();
    return fl_erase4k(off, &took);
}
static int up_prog(uint32_t off, const void *src, uint32_t n) { return up_inside(off, n) ? fl_write(off, src, n) : -1; }
static const flash_io_t up_io = {up_read, up_erase, up_prog};

static void upload_reply(uint8_t cmd, int status)
{
    static uint8_t out[7] = {0xF0, 0x7D, 0x47, 0x42, 0, 0, 0xF7};
    out[4] = cmd & 127u;
    out[5] = (uint8_t)status;
    ota_wire_send(out, sizeof out);
}

static void upload_poll(void)
{
    static upload_t up;
    const uint8_t *p;
    uint32_t n;
    uint8_t cmd;
    int rc;
    if (!ota_frame_get(&p, &n) || n < 4u || p[0] != 0x7Du || p[1] != 0x47u || p[2] != 0x42u)
        return;                                       // not ours: left for ota_service
    cmd = p[3];
    if (!flash_ok) {
        rc = UP_BAD;
    } else if (sound_busy()) {
        rc = UP_BUSY;                                 // the host tries again
    } else {
        if (cmd == UP_BEGIN)
            user_kit_drop();                          // its flash is about to change
        audio_mute();
        rc = upload_frame(&up, p, n, &up_io);
        audio_unmute();
        if (cmd == UP_END && rc == UP_OK) {
            user_kit_add();
            screen_dirty = 1;
        }
    }
    ota_frame_done();
    upload_reply(cmd, rc);
}
