// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <stdint.h>
#include "adpcm.h"
#include "kit.h"
#include "gb.h"
#include "parts.h"
#include "drums.h"
#include "fx.h"

// Worked by hand from the published IMA step and index tables.
static void adpcm_matches_reference_vectors() {
    static const unsigned in[8] = {7, 7, 7, 7, 15, 0, 8, 4};
    static const int out[8] = {11, 41, 104, 240, -53, -11, -49, 264};
    adpcm_t s = {0, 0};
    for (int i = 0; i < 8; i++) assert(adpcm_step(&s, in[i]) == out[i]);
    adpcm_t t = {0, 0};
    for (int i = 0; i < 2000; i++) adpcm_step(&t, 7);            // saturates, never overflows
    assert(t.pred == 32767 && t.idx == 88);
    for (int i = 0; i < 2000; i++) adpcm_step(&t, 15);
    assert(t.pred == -32768);
    for (int i = 0; i < 2000; i++) adpcm_step(&t, 0);
    assert(t.idx == 0);
}

static uint8_t blob[4096];
static kit_head_t *good_kit() {
    std::memset(blob, 0, sizeof blob);
    kit_head_t *h = reinterpret_cast<kit_head_t *>(blob);
    h->magic = KIT_MAGIC;
    h->bytes = sizeof(kit_head_t) + 8 * 16;
    std::memcpy(h->name, "TEST", 5);
    for (int i = 0; i < KIT_LANES; i++) { h->lane[i].offset = sizeof(kit_head_t) + i * 16; h->lane[i].samples = 32; }
    for (uint32_t i = sizeof(kit_head_t); i < h->bytes; i++) blob[i] = (uint8_t)(i * 7);
    h->crc = kit_crc(h);
    return h;
}
static void kit_check_accepts_a_good_kit() {
    good_kit();
    assert(kit_check(blob, sizeof blob) != nullptr);
    assert(kit_check(blob, reinterpret_cast<kit_head_t *>(blob)->bytes) != nullptr);
}
static void kit_check_rejects() {
    kit_head_t *h = good_kit(); h->magic ^= 1; assert(!kit_check(blob, sizeof blob));
    h = good_kit(); blob[sizeof(kit_head_t) + 3] ^= 1; assert(!kit_check(blob, sizeof blob));
    h = good_kit(); h->lane[2].offset = h->bytes - 4; h->crc = kit_crc(h); assert(!kit_check(blob, sizeof blob));
    h = good_kit(); h->lane[2].offset = 4; h->crc = kit_crc(h); assert(!kit_check(blob, sizeof blob));
    h = good_kit(); h->lane[2].samples = 0xFFFFFFFFu; h->crc = kit_crc(h); assert(!kit_check(blob, sizeof blob));
    h = good_kit(); assert(!kit_check(blob, h->bytes - 1));
    h = good_kit(); h->bytes = 0xFFFFFFF0u; assert(!kit_check(blob, sizeof blob));
    h = good_kit(); h->bytes = 8; assert(!kit_check(blob, sizeof blob));
    std::memset(blob, 0xFF, sizeof blob); assert(!kit_check(blob, sizeof blob));
    std::srand(1);
    for (int n = 0; n < 200; n++) {
        for (size_t i = 0; i < sizeof blob; i++) blob[i] = (uint8_t)std::rand();
        if (n & 1) reinterpret_cast<kit_head_t *>(blob)->magic = KIT_MAGIC;
        assert(!kit_check(blob, sizeof blob));
    }
    assert(!kit_check(blob, 4) && !kit_check(nullptr, 100));
}


// ---- the player: a kit made here ----
static uint32_t kit_words[60000];
static uint8_t *kit = reinterpret_cast<uint8_t *>(kit_words);
static uint32_t put_lane(kit_head_t *h, int lane, uint32_t at, const int16_t *x, uint32_t n, uint8_t choke) {
    adpcm_t s = {0, 0};
    h->lane[lane].offset = at; h->lane[lane].samples = n; h->lane[lane].choke = choke;
    for (uint32_t i = 0; i < n; i++) {           // encode by trying every code with the decoder itself
        unsigned best = 0; long err = 1L << 40;
        for (unsigned c = 0; c < 16; c++) { adpcm_t t = s; const long e = std::labs((long)adpcm_step(&t, c) - x[i]); if (e < err) { err = e; best = c; } }
        adpcm_step(&s, best);
        kit[at + i / 2] |= (uint8_t)(best << (4 * (i & 1)));
    }
    return at + ((n + 1) / 2 + 3) / 4 * 4;
}
static void make_kit() {
    static int16_t x[22050];
    std::memset(kit_words, 0, sizeof kit_words);
    kit_head_t *h = reinterpret_cast<kit_head_t *>(kit);
    uint32_t at = sizeof *h;
    for (int lane = 0; lane < KIT_LANES; lane++) {
        const uint32_t n = lane == 0 || lane == 1 || lane >= 6 ? 4410 : 22050;
        const float hz = lane == 4 ? 110.f : 440.f;
        for (uint32_t i = 0; i < n; i++) x[i] = (int16_t)(20000.f * std::sin(6.28318530718f * hz * (float)i / 44100.f));
        at = put_lane(h, lane, at, x, n, lane == 2 || lane == 3 ? 1 : 0);
    }
    h->magic = KIT_MAGIC; h->bytes = at; h->crc = kit_crc(h);
    assert(kit_check(kit, sizeof kit_words));
}
static float out[44100];
static void render(int n) { for (int i = 0; i < n; i += GB_BLOCK) gb_render(out + i, n - i < GB_BLOCK ? n - i : GB_BLOCK); }
static void fresh_drums() { gb_init(); gb_drum_kit(kit); }
static int last_sound(int n) { for (int i = n - 1; i >= 0; i--) if (std::fabs(out[i]) > 1e-3f) return i; return -1; }
static float peak(int n) { float p = 0; for (int i = 0; i < n; i++) p = std::fabs(out[i]) > p ? std::fabs(out[i]) : p; return p; }

static void hit_plays_the_sample_and_ends() {
    fresh_drums(); render(4410); assert(peak(4410) == 0.f);
    gb_drum_hit(0, 127); assert(gb_drum_active() == 1 && gb_active() == 1);
    render(22050);
    const int end = last_sound(22050);
    assert(peak(4410) > 0.05f && end > 4200 && end < 4700);
    assert(gb_drum_active() == 0 && gb_active() == 0);
}
static void tune_changes_length() {
    fresh_drums(); gb_drum_lane(2, 100, 127, 127); gb_drum_hit(2, 127); render(44100);
    const int up = last_sound(44100);
    assert(up > 22050 / 2 * 98 / 100 && up < 22050 / 2 * 103 / 100);
    fresh_drums(); gb_drum_lane(0, 100, 0, 127); gb_drum_hit(0, 127); render(44100);
    assert(last_sound(44100) > 8600);              // an octave down: twice as long
}
static void decay_shortens() {
    fresh_drums(); gb_drum_lane(2, 100, 64, 30); gb_drum_hit(2, 127); render(44100);
    assert(last_sound(44100) > 100 && last_sound(44100) < 11025);
}
static void level_and_velocity_scale() {
    fresh_drums(); gb_drum_hit(0, 127); render(4410); const float full = peak(4410);
    fresh_drums(); gb_drum_lane(0, 50, 64, 127); gb_drum_hit(0, 127); render(4410); const float low = peak(4410);
    fresh_drums(); gb_drum_hit(0, 20); render(4410); const float soft = peak(4410);
    fresh_drums(); gb_drum_lane(0, 0, 64, 127); gb_drum_hit(0, 127); render(4410);
    assert(full > 2.f * low && full > 2.f * soft && soft > 0.f && peak(4410) == 0.f);
}
static float max_step(int n, float *lastv) {
    float m = 0;
    for (int i = 0; i < n; i++) { const float d = std::fabs(out[i] - *lastv); m = d > m ? d : m; *lastv = out[i]; }
    return m;
}
static void same_lane_restarts_without_click() {
    fresh_drums(); gb_drum_hit(4, 127); render(4416);
    const float amplitude = peak(4416);
    render(80); float lv = out[79];                 // near the top of a cycle: a hard cut would jump by almost all of it
    assert(std::fabs(lv) > 0.7f * amplitude);
    gb_drum_hit(4, 127); render(4416);
    assert(max_step(4416, &lv) <= 0.15f * amplitude);   // faded over about a millisecond instead
    assert(gb_drum_active() == 1);
}
static void choke_group_stops_the_other() {
    fresh_drums(); gb_drum_hit(3, 127); render(441); gb_drum_hit(2, 127);
    assert(gb_drum_active() == 1);
    gb_drum_hit(4, 127); assert(gb_drum_active() == 2);      // no group: left alone
}
static void no_kit_is_silent() {
    gb_init(); gb_drum_hit(0, 127); render(4410); assert(peak(4410) == 0.f && gb_drum_active() == 0);
    fresh_drums(); gb_drum_hit(2, 127); render(441); gb_drum_kit(nullptr); render(4410);
    assert(gb_drum_active() == 0 && last_sound(4410) < 200);
}
static void bad_lane_ignored() {
    fresh_drums(); gb_drum_hit(-1, 127); gb_drum_hit(8, 127); gb_drum_hit(0, 0); gb_drum_lane(9, 100, 64, 127); gb_drum_lane(-1, 1, 1, 1);
    render(4410); assert(peak(4410) == 0.f);
}
static void eight_lanes_plus_six_voices_bounded() {
    fresh_drums();
    for (int l = 0; l < 8; l++) gb_drum_lane(l, 127, 64, 127);
    for (int i = 0; i < 6; i++) gb_voice_on(i, 40 + i * 5, 127);
    for (int l = 0; l < 8; l++) if (l != 2) gb_drum_hit(l, 127);   // 2 would choke 3
    assert(gb_active() == 13);
    render(4410);
    for (int i = 0; i < 4410; i++) assert(std::isfinite(out[i]) && std::fabs(out[i]) <= 1.f);
}
static void stop_oldest_takes_the_first_hit() {
    fresh_drums(); gb_drum_stop_oldest();            // nothing to stop: fine
    gb_drum_hit(5, 127); render(32); gb_drum_hit(0, 127);
    gb_drum_stop_oldest(); assert(gb_drum_active() == 1);
    render(11025); assert(gb_drum_active() == 0);    // what was left was the short one
}
static void panic_stops_drums() {
    fresh_drums(); gb_drum_hit(5, 127); gb_panic(); assert(gb_drum_active() == 0);
}
// ---- sweep, filter, drive, crunch; lanes 0 (440 Hz, 0.1 s) and 2 (440 Hz, 0.5 s), lane 4 (110 Hz) ----
static float render_hit(int lane, int sweep, int filter, int drive, int crunch, int n) {
    fresh_drums(); gb_drum_shape(lane, sweep, filter, drive, crunch); gb_drum_hit(lane, 127); render(n); return peak(n);
}
static int ups(int from, int to) { int u = 0; for (int i = from + 1; i < to; i++) u += out[i - 1] < 0.f && out[i] >= 0.f; return u; }
static float rms(int from, int to) { double s = 0; for (int i = from; i < to; i++) s += out[i] * out[i]; return (float)std::sqrt(s / (to - from)); }
static float plain[44100];
static void neutral_settings_change_nothing() {
    fresh_drums(); gb_drum_hit(2, 127); render(8192); std::memcpy(plain, out, sizeof(float) * 8192);
    render_hit(2, 64, 64, 0, 0, 8192);
    for (int i = 0; i < 8192; i++) assert(out[i] == plain[i]);
}
static void sweep_starts_away_from_the_tune_and_comes_back() {
    render_hit(2, 64, 64, 0, 0, 22050); const int early = ups(0, 441), late = ups(11025, 15435);
    render_hit(2, 127, 64, 0, 0, 22050);                     // from above, falling
    assert(ups(0, 441) >= 2 * early && std::abs(ups(11025, 15435) - late) <= 2);
    render_hit(2, 0, 64, 0, 0, 22050);                       // from below, rising
    assert(ups(0, 441) <= early / 2 && std::abs(ups(11025, 15435) - late) <= 2);
}
static void filter_left_darkens_and_right_thins() {
    render_hit(2, 64, 64, 0, 0, 8192); const float high = rms(1000, 8000);
    render_hit(4, 64, 64, 0, 0, 8192); const float low = rms(1000, 8000);
    render_hit(2, 64, 0, 0, 0, 8192); assert(rms(1000, 8000) < 0.6f * high);      // 440 Hz through a 200 Hz low pass
    render_hit(4, 64, 127, 0, 0, 8192); assert(rms(1000, 8000) < 0.2f * low);     // 110 Hz through a 4 kHz high pass
    render_hit(2, 64, 127, 0, 0, 8192); assert(rms(1000, 8000) < 0.3f * high);
}
static void drive_thickens_without_raising_the_peak() {
    const float p0 = render_hit(2, 64, 64, 0, 0, 8192), r0 = rms(1000, 8000);
    const float p1 = render_hit(2, 64, 64, 127, 0, 8192), r1 = rms(1000, 8000);
    assert(r1 > 1.15f * r0 && p1 <= 1.15f * p0 / (20000.f / 32768.f));     // never above a full-scale sample
}
static void crunch_holds_and_coarsens() {
    render_hit(2, 64, 64, 0, 0, 4096); int same0 = 0; for (int i = 1001; i < 4000; i++) same0 += out[i] == out[i - 1];
    render_hit(2, 64, 64, 0, 127, 4096); int same1 = 0; for (int i = 1001; i < 4000; i++) same1 += out[i] == out[i - 1];
    assert(same1 > same0 + 1500);
}
static void shaped_extremes_stay_bounded() {
    for (int s : {0, 127, -50, 999})
        for (int f : {0, 127})
            for (int d : {0, 127}) {
                fresh_drums();
                for (int l = 0; l < 8; l++) { gb_drum_lane(l, 127, 127, 127); gb_drum_shape(l, s, f, d, d); }
                for (int l = 0; l < 8; l++) gb_drum_hit(l, 127);
                render(22050);
                for (int i = 0; i < 22050; i++) assert(std::isfinite(out[i]) && std::fabs(out[i]) <= 1.f);
            }
    gb_drum_shape(-1, 1, 1, 1, 1); gb_drum_shape(8, 1, 1, 1, 1);
}
// the whole knob is usable: at its lowest a hit is still heard as a short sound, and the range keeps opening up
static void decay_is_audible_over_the_whole_knob() {
    int len[4], i = 0;
    for (int d : {0, 30, 60, 90}) {
        fresh_drums(); gb_drum_lane(2, 100, 64, d); gb_drum_hit(2, 127); render(22050);
        int last = -1;
        for (int n = 0; n < 22050; n++) if (std::fabs(out[n]) > 0.01f) last = n;     // within about 26 dB of full
        len[i++] = last;
    }
    assert(len[0] > 600 && len[0] < 2200);                       // 14 to 50 ms
    assert(len[1] > len[0] * 3 / 2 && len[2] > len[1] * 3 / 2 && len[3] > len[2] * 5 / 4);
}
static unsigned char fx_mem[FX_MEM_BYTES] __attribute__((aligned(4)));
static void drums_with_effects() {
    fresh_drums();
    std::memset(fx_mem, 0, sizeof fx_mem);
    gb_fx_memory(fx_mem);
    uint8_t v[FX_COUNT];
    std::memcpy(v, FX_DEFAULT, FX_COUNT);
    v[FX_FEEDBACK] = 0;
    gb_fx_set(v);
    gb_fx_delay_seconds(0.5f);
}
static void lane_send_echoes_only_that_lane() {
    static float both[44100];
    for (int which = 3; which >= 1; which--) {                    // 1 lane 0, 2 lane 1
        drums_with_effects();
        gb_drum_send(0, 127);
        if (which & 1) gb_drum_hit(0, 127);
        if (which & 2) gb_drum_hit(1, 127);
        render(44100);
        if (which == 3) std::memcpy(both, out, sizeof out);
        float heard = 0.f;
        for (int i = 22100; i < 26000; i++) {
            heard = std::fabs(out[i]) > heard ? std::fabs(out[i]) : heard;
            if (which == 1) assert(std::fabs(out[i] - both[i]) < 1e-3f);
        }
        assert(which == 2 ? heard < 1e-3f : heard > 0.02f);
    }
}
static void drum_reverb_and_chorus_sends_work() {
    drums_with_effects();
    gb_drum_hit(0, 127); render(44100);
    static float dry[44100];
    std::memcpy(dry, out, sizeof out);
    drums_with_effects();
    gb_drum_fx(127, 0);
    gb_drum_hit(0, 127); render(44100);
    float tail = 0.f;
    for (int i = 8000; i < 12000; i++) tail = std::fabs(out[i]) > tail ? std::fabs(out[i]) : tail;
    assert(tail > 0.005f);
    drums_with_effects();
    gb_drum_fx(0, 127);
    gb_drum_hit(0, 127); render(44100);
    float differs = 0.f;
    for (int i = 1000; i < 4000; i++) differs += std::fabs(out[i] - dry[i]);
    assert(differs > 5.f);
}

// a lane can play another lane's sound, of this kit or of another one (the custom kit)
static void a_lane_can_take_its_sound_from_another_lane_or_kit() {
    static uint32_t other_words[sizeof kit_words / sizeof kit_words[0]];
    std::memcpy(other_words, kit_words, sizeof other_words);
    const kit_head_t *oh = reinterpret_cast<const kit_head_t *>(other_words);
    uint8_t *od = reinterpret_cast<uint8_t *>(other_words);
    std::memset(od + oh->lane[5].offset, 0x77, (oh->lane[5].samples + 1) / 2);        // the other kit's tom: a different sound
    fresh_drums();
    gb_drum_hit(0, 127); render(22050);
    const int own_end = last_sound(22050);                                           // lane 0 as the kit has it: short
    assert(own_end > 4200 && own_end < 4700);
    fresh_drums();
    gb_drum_lane_source(0, kit, 4);                                                  // lane 0 now plays lane 4's long tone
    gb_drum_hit(0, 127); render(22050);
    assert(last_sound(22050) > 20000);
    gb_drum_hit(1, 127); render(22050);                                              // the other lanes are as they were
    assert(last_sound(22050) > 4200 && last_sound(22050) < 4700);
    fresh_drums();
    gb_drum_hit(5, 127); render(4410);
    const float own = peak(4410);
    fresh_drums();
    gb_drum_lane_source(5, other_words, 5);                                          // from the other kit's data
    gb_drum_hit(5, 127); render(4410);
    assert(own > 0.05f && peak(4410) != own);                                        // not the same samples
    fresh_drums();
    gb_drum_lane_source(3, nullptr, 0);                                              // no source: silent, no crash
    gb_drum_hit(3, 127); render(4410);
    assert(peak(4410) == 0.f && gb_drum_active() == 0);
    gb_drum_lane_source(9, kit, 0); gb_drum_lane_source(0, kit, 9);                  // out of range: ignored
    fresh_drums();                                                                    // a whole kit again puts every lane back
    gb_drum_lane_source(0, kit, 4); gb_drum_kit(kit);
    gb_drum_hit(0, 127); render(22050);
    assert(last_sound(22050) < 4700);
    fresh_drums();                                                                    // choke follows the sound that plays
    gb_drum_lane_source(0, kit, 3);                                                   // lane 0 plays the open hat (choke group 1)
    gb_drum_hit(2, 127); render(500); gb_drum_hit(0, 127);
    assert(gb_drum_active() == 1);                                                    // the closed hat's group: it was cut
}
int main() {
    make_kit();
    a_lane_can_take_its_sound_from_another_lane_or_kit();
    lane_send_echoes_only_that_lane();
    drum_reverb_and_chorus_sends_work();
    decay_is_audible_over_the_whole_knob();
    neutral_settings_change_nothing();
    sweep_starts_away_from_the_tune_and_comes_back();
    filter_left_darkens_and_right_thins();
    drive_thickens_without_raising_the_peak();
    crunch_holds_and_coarsens();
    shaped_extremes_stay_bounded();
    adpcm_matches_reference_vectors();
    kit_check_accepts_a_good_kit();
    kit_check_rejects();
    hit_plays_the_sample_and_ends();
    tune_changes_length();
    decay_shortens();
    level_and_velocity_scale();
    same_lane_restarts_without_click();
    choke_group_stops_the_other();
    no_kit_is_silent();
    bad_lane_ignored();
    eight_lanes_plus_six_voices_bounded();
    stop_oldest_takes_the_first_hit();
    panic_stops_drums();
    std::puts("drums: ok");
    return 0;
}
