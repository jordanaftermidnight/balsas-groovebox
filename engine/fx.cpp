// SPDX-License-Identifier: GPL-3.0-or-later
// The shared effects (fx.h). Delay: a line with a tone filter, a DC blocker and a soft limit in its feedback loop.
// Reverb: parallel combs into series all-passes (Schroeder's form, with Freeverb's mono lengths). Chorus: a short
// line read at a moving point. No hardware access.
#include <stdint.h>
#include <cmath>

#include "fx.h"
#include "gb.h"

namespace {

constexpr float kSr = 44100.f;
constexpr float kQuiet = 1e-4f;                       // below this nothing is heard
constexpr float kLongest = 3.f * kSr;
constexpr int kCombs = 8, kPasses = 4;
const int kComb[kCombs] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
const int kPass[kPasses] = {556, 441, 341, 225};

inline bool finite(float x) { return x - x == 0.f; }
inline float flush(float x) { return x < 1e-15f && x > -1e-15f ? 0.f : x; }   // no denormals in a decaying tail
inline float clean(float x) { return !finite(x) ? 0.f : x > 4.f ? 4.f : x < -4.f ? -4.f : x; }
// linear to 0.7, then a knee that never reaches 1
inline float limit(float x) {
    const float a = std::fabs(x);
    if (a <= 0.7f) return x;
    const float e = a - 0.7f, y = 0.7f + 0.3f * (e / (e + 0.3f));
    return x < 0.f ? -y : y;
}
inline int16_t to16(float x) { return static_cast<int16_t>(x * 32767.f); }    // towards zero: tails reach it
inline float from16(int16_t x) { return static_cast<float>(x) * (1.f / 32767.f); }
inline float squared(int v) { const float u = static_cast<float>(v) * (1.f / 127.f); return u * u; }

struct Fx {
    int16_t *delay, *chorus;
    float *comb[kCombs], *pass[kPasses], *reverb;
    int combAt[kCombs], passAt[kPasses];
    float combLp[kCombs];
    uint32_t at, chorusAt, written;                   // written: samples put in the delay line since the last silence
    float seconds, time, target;                      // samples
    float feedback, tone, toneLp, dc, dcIn;
    int toneMode;                                     // -1 low pass, 0 off, 1 high pass
    float delayLevel, roomGain, damp, fromDelay, reverbLevel, chorusHz, chorusDepth, chorusLevel, phase;
    uint32_t quiet;                                   // samples since anything was heard or sent
    bool dirty, reverbOk;
};
Fx fx;

constexpr uint32_t kLongAgo = 0x40000000u;

template <class T> void zero(T *p, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) p[i] = T(0);
}

void quieten() {
    for (int i = 0; i < kCombs; i++) fx.combLp[i] = 0.f;
    fx.toneLp = fx.dc = fx.dcIn = 0.f;
    fx.written = 0;
    fx.quiet = kLongAgo;
    fx.time = fx.target;
    fx.dirty = false;
}

// Positions in the lines are read once a block and checked before use: a second core that reads memory wrong must
// not make the effects write outside theirs.
void runDelay(const float *in, float *echo, int n) {
    uint32_t at = fx.at, written = fx.written;
    if (at >= FX_DELAY_LEN) at = 0;
    if (written > FX_DELAY_LEN) written = 0;                   // read nothing old rather than the wrong thing
    for (int i = 0; i < n; i++) {
        fx.time += (fx.target - fx.time) * 0.00015f;           // about 0.15 s: the pitch bends, as on tape
        float y = 0.f;
        if (fx.time <= static_cast<float>(written)) {          // what was there before a silence is not read
            float pos = static_cast<float>(at) - fx.time;
            if (pos < 0.f) pos += static_cast<float>(FX_DELAY_LEN);
            uint32_t a = static_cast<uint32_t>(pos);
            const float fr = pos - static_cast<float>(a);
            if (a >= FX_DELAY_LEN) a -= FX_DELAY_LEN;
            const uint32_t b = a + 1u >= FX_DELAY_LEN ? 0u : a + 1u;
            const float s0 = from16(fx.delay[a]);
            y = s0 + (from16(fx.delay[b]) - s0) * fr;
        }
        echo[i] = y;
        float back = y;
        if (fx.toneMode) {
            fx.toneLp = flush(fx.toneLp + fx.tone * (back - fx.toneLp));
            back = fx.toneMode < 0 ? fx.toneLp : back - fx.toneLp;
        }
        const float blocked = back - fx.dcIn + 0.9985f * fx.dc;   // about 10 Hz: the loop never settles off centre
        fx.dcIn = back;
        fx.dc = flush(blocked);
        fx.delay[at] = to16(limit(clean(in[i]) + fx.dc * fx.feedback));
        if (++at >= FX_DELAY_LEN) at = 0;
        if (written < FX_DELAY_LEN) written++;
    }
    fx.at = at;
    fx.written = written;
}

void runReverb(const float *in, float *out, int n) {          // adds
    float wet[GB_BLOCK];
    for (int i = 0; i < n; i++) wet[i] = 0.f;
    for (int c = 0; c < kCombs; c++) {
        float *buf = fx.comb[c], lp = fx.combLp[c];
        int at = fx.combAt[c];
        const int len = kComb[c];
        if (static_cast<unsigned>(at) >= static_cast<unsigned>(len)) at = 0;
        for (int i = 0; i < n; i++) {
            const float y = buf[at];
            lp = flush(y + (lp - y) * fx.damp);
            buf[at] = flush(in[i] * 0.03f + lp * fx.roomGain);
            if (++at >= len) at = 0;
            wet[i] += y;
        }
        fx.combAt[c] = at;
        fx.combLp[c] = lp;
    }
    for (int p = 0; p < kPasses; p++) {
        float *buf = fx.pass[p];
        int at = fx.passAt[p];
        const int len = kPass[p];
        if (static_cast<unsigned>(at) >= static_cast<unsigned>(len)) at = 0;
        for (int i = 0; i < n; i++) {
            const float y = buf[at];
            buf[at] = flush(wet[i] + y * 0.5f);
            wet[i] = y - wet[i];
            if (++at >= len) at = 0;
        }
        fx.passAt[p] = at;
    }
    for (int i = 0; i < n; i++) out[i] += limit(wet[i]) * fx.reverbLevel;
}

void runChorus(const float *in, float *out, int n) {          // adds
    uint32_t at = fx.chorusAt & (FX_CHORUS_LEN - 1u);
    for (int i = 0; i < n; i++) {
        fx.chorus[at] = to16(limit(clean(in[i])));
        fx.phase += fx.chorusHz * (1.f / kSr);
        if (fx.phase >= 1.f) fx.phase -= 1.f;
        const float tri = fx.phase < 0.5f ? fx.phase * 2.f : 2.f - fx.phase * 2.f;
        float pos = static_cast<float>(at + FX_CHORUS_LEN) - (441.f + tri * fx.chorusDepth);
        const uint32_t whole = static_cast<uint32_t>(pos);
        const float fr = pos - static_cast<float>(whole);
        const float s0 = from16(fx.chorus[whole & (FX_CHORUS_LEN - 1u)]);
        const float s1 = from16(fx.chorus[(whole + 1u) & (FX_CHORUS_LEN - 1u)]);
        out[i] += (s0 + (s1 - s0) * fr) * fx.chorusLevel;
        at = (at + 1u) & (FX_CHORUS_LEN - 1u);
    }
    fx.chorusAt = at;
}

}  // namespace

extern "C" void gb_fx_set(const uint8_t v[FX_COUNT]) {
    uint8_t c[FX_COUNT];
    for (int i = 0; i < FX_COUNT; i++) c[i] = v[i] > FX_MAX[i] ? FX_MAX[i] : v[i];
    fx.feedback = static_cast<float>(c[FX_FEEDBACK]) * (1.1f / 127.f);
    const int tone = c[FX_TONE];
    fx.toneMode = tone < 64 ? -1 : tone > 64 ? 1 : 0;
    // low pass 12 kHz down to 300 Hz; high pass 40 Hz up to 3 kHz, equal ratios per step
    const float hz = tone < 64 ? 12000.f * std::exp(static_cast<float>(64 - tone) * (-3.68887945f / 64.f))
                               : 40.f * std::exp(static_cast<float>(tone - 64) * (4.31748811f / 63.f));
    fx.tone = 1.f - std::exp(hz * (-6.28318531f / kSr));
    fx.delayLevel = squared(c[FX_DELAY_LEVEL]);
    fx.roomGain = 0.70f + static_cast<float>(c[FX_SIZE]) * (0.28f / 127.f);
    fx.damp = static_cast<float>(c[FX_DAMP]) * (0.8f / 127.f);
    fx.fromDelay = squared(c[FX_FROM_DELAY]);
    fx.reverbLevel = squared(c[FX_REVERB_LEVEL]);
    fx.chorusHz = 0.05f * std::exp(static_cast<float>(c[FX_SPEED]) * (4.60517019f / 127.f));   // 0.05 .. 5 Hz
    fx.chorusDepth = static_cast<float>(c[FX_DEPTH]) * (440.f / 127.f);                       // up to 10 ms
    fx.chorusLevel = squared(c[FX_CHORUS_LEVEL]);
}

extern "C" void gb_fx_delay_seconds(float s) {
    s = !(s > 0.001f) ? 0.001f : s > 3.f ? 3.f : s;
    fx.seconds = s;
    fx.target = s * kSr > kLongest ? kLongest : s * kSr;
    if (!gb_fx_ringing()) fx.time = fx.target;
}

extern "C" void gb_fx_reset(void) {
    fx = Fx{};
    fx.reverbOk = true;
    fx.quiet = kLongAgo;
    gb_fx_set(FX_DEFAULT);
    gb_fx_delay_seconds(0.375f);
}

extern "C" void gb_fx_memory(void *mem) {
    if (!mem) {
        fx.delay = nullptr;
        return;
    }
    float *f = static_cast<float *>(mem);
    fx.reverb = f;
    for (int i = 0; i < kCombs; i++) { fx.comb[i] = f; f += kComb[i]; fx.combAt[i] = 0; }
    for (int i = 0; i < kPasses; i++) { fx.pass[i] = f; f += kPass[i]; fx.passAt[i] = 0; }
    fx.delay = reinterpret_cast<int16_t *>(f);
    fx.chorus = fx.delay + FX_DELAY_LEN;
    fx.at = fx.chorusAt = 0;
    quieten();
}

extern "C" void gb_fx_process(const float *delay_in, const float *reverb_in, const float *chorus_in, float *out, int n) {
    if (!fx.delay || n <= 0) return;
    if (n > GB_BLOCK) n = GB_BLOCK;
    float echo[GB_BLOCK], toReverb[GB_BLOCK], wet[GB_BLOCK], heard = 0.f;
    for (int i = 0; i < n; i++) {                              // out may be one of the inputs' sums: read them first
        const float a = std::fabs(clean(delay_in[i])), b = std::fabs(clean(reverb_in[i])), c = std::fabs(clean(chorus_in[i]));
        heard = a > heard ? a : heard;
        heard = b > heard ? b : heard;
        heard = c > heard ? c : heard;
        toReverb[i] = clean(reverb_in[i]);
    }
    runDelay(delay_in, echo, n);
    for (int i = 0; i < n; i++) {
        wet[i] = echo[i] * fx.delayLevel;
        toReverb[i] += echo[i] * fx.fromDelay;
    }
    if (fx.reverbOk) runReverb(toReverb, wet, n);
    runChorus(chorus_in, wet, n);
    for (int i = 0; i < n; i++) {
        const float a = std::fabs(wet[i]);
        heard = a > heard ? a : heard;
        out[i] += wet[i];
    }
    fx.dirty = true;
    if (heard > kQuiet) fx.quiet = 0;
    else if (fx.quiet < kLongAgo) fx.quiet += static_cast<uint32_t>(n);
}

extern "C" int gb_fx_ringing(void) {
    if (!fx.delay) return 0;
    const float longer = fx.time > fx.target ? fx.time : fx.target;
    return fx.quiet < static_cast<uint32_t>(longer) + 4410u;
}

// The long delay line is not cleared (too much for one block): nothing written before now is read again. The reverb's
// and the chorus's lines are short enough to clear.
extern "C" void gb_fx_silence(void) {
    if (!fx.delay || !fx.dirty) return;
    zero(fx.reverb, FX_REVERB_LEN);
    zero(fx.chorus, FX_CHORUS_LEN);
    quieten();
}

extern "C" void gb_fx_reverb_allow(int yes) {
    if (fx.reverbOk == (yes != 0)) return;
    fx.reverbOk = yes != 0;
    if (fx.delay) {                                            // no stale tail later
        zero(fx.reverb, FX_REVERB_LEN);
        for (int i = 0; i < kCombs; i++) fx.combLp[i] = 0.f;
    }
}

#ifdef GB_TEST
extern "C" void gb_fx_test_positions(uint32_t value) {
    for (int i = 0; i < kCombs; i++) fx.combAt[i] = static_cast<int>(value);
    for (int i = 0; i < kPasses; i++) fx.passAt[i] = static_cast<int>(value);
    fx.at = fx.chorusAt = fx.written = value;
}
extern "C" int gb_fx_test_nonzero(void) {
    int n = 0;
    if (!fx.delay) return 0;
    for (uint32_t i = 0; i < FX_REVERB_LEN; i++) n += fx.reverb[i] != 0.f;
    for (uint32_t i = 0; i < FX_DELAY_LEN; i++) n += fx.delay[i] != 0;
    for (uint32_t i = 0; i < FX_CHORUS_LEN; i++) n += fx.chorus[i] != 0;
    for (int i = 0; i < kCombs; i++) n += fx.combLp[i] != 0.f;
    return n + (fx.toneLp != 0.f) + (fx.dc != 0.f);
}
#endif
