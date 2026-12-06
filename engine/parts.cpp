// SPDX-License-Identifier: GPL-3.0-or-later
// Note allocation. Mono parts: last note wins, with a stack of held keys and legato. Poly: the same note reuses
// its voice, else a free voice, else the oldest released one, else the oldest held that is not the lowest.
#include <stdint.h>
#include "parts.h"
#include "drums.h"

namespace {

constexpr int kStack = 16;
constexpr int kPoly = 4;
constexpr int kPolyFirst = 2;

struct Mono {
    uint8_t note[kStack];                    // held keys, oldest first
    uint8_t n;
    bool pedal, held_by_pedal, gated;
};
struct Slot {
    int note;
    uint32_t age;
    bool key, pedal;                         // key still down; released but the pedal holds it
};

Mono mono[GB_PARTS];                         // every part but 2 is one voice; 2 too while it plays as one

Slot slot[kPoly];
bool polyPedal;
uint32_t clock_;
bool polyMono;                               // a setting: a reset or panic keeps it

bool isMono(int part) { return part != 2 || polyMono; }
int voiceOf(int part) { return part <= 2 ? part : part + 3; }   // parts 3 and 4: voices 6 and 7

void monoRemove(Mono &m, int note) {
    int w = 0;
    for (int r = 0; r < m.n; r++)
        if (m.note[r] != note) m.note[w++] = m.note[r];
    m.n = static_cast<uint8_t>(w);
}

void monoOn(int part, int note, int velocity) {
    Mono &m = mono[part];
    monoRemove(m, note);
    if (m.n == kStack) monoRemove(m, m.note[0]);
    m.note[m.n++] = static_cast<uint8_t>(note);
    if (m.gated && gb_voice_active(voiceOf(part)))
        gb_voice_glide(voiceOf(part), note);          // legato: another note is still held
    else
        gb_voice_on(voiceOf(part), note, velocity);
    m.gated = true;
    m.held_by_pedal = false;
}

void monoOff(int part, int note) {
    Mono &m = mono[part];
    bool held = false;
    for (int i = 0; i < m.n; i++) held |= m.note[i] == note;
    if (!held) return;
    const bool sounding = m.note[m.n - 1] == note;
    monoRemove(m, note);
    if (m.n) {
        if (sounding) gb_voice_glide(voiceOf(part), m.note[m.n - 1]);
    } else if (m.pedal) {
        m.held_by_pedal = true;
    } else {
        gb_voice_off(voiceOf(part));
        m.gated = false;
    }
}

bool slotFree(int i) { return !gb_voice_active(kPolyFirst + i); }

// the slot to give up: the oldest released, else the oldest held that is not the lowest held note
int victim() {
    int best = -1;
    for (int i = 0; i < kPoly; i++)
        if (!slot[i].key && !slot[i].pedal && (best < 0 || slot[i].age < slot[best].age)) best = i;
    if (best >= 0) return best;
    int lowest = 0;
    for (int i = 1; i < kPoly; i++)
        if (slot[i].note < slot[lowest].note) lowest = i;
    for (int i = 0; i < kPoly; i++)
        if (i != lowest && (best < 0 || slot[i].age < slot[best].age)) best = i;
    return best;
}

void polyOn(int note, int velocity) {
    int s = -1;
    for (int i = 0; i < kPoly && s < 0; i++)
        if (slot[i].note == note && !slotFree(i)) s = i;
    for (int i = 0; i < kPoly && s < 0; i++)
        if (slotFree(i)) s = i;
    const bool taken = s < 0;
    if (taken) s = victim();
    slot[s] = Slot{note, ++clock_, true, false};
    if (taken)
        gb_voice_steal(kPolyFirst + s, note, velocity);
    else
        gb_voice_on(kPolyFirst + s, note, velocity);
}

void polyOff(int note) {
    for (int i = 0; i < kPoly; i++) {
        if (slot[i].note != note || !slot[i].key) continue;
        slot[i].key = false;
        if (polyPedal)
            slot[i].pedal = true;
        else
            gb_voice_off(kPolyFirst + i);
    }
}

}  // namespace

extern "C" void gb_parts_reset(void) {
    for (Mono &m : mono) m = Mono();
    for (Slot &s : slot) s = Slot{-1, 0, false, false};
    polyPedal = false;
    clock_ = 0;
}

extern "C" void gb_part_note_on(int part, int note, int velocity) {
    if (part < 0 || part >= GB_PARTS || note < 0 || note > 127) return;
    if (velocity <= 0) {
        gb_part_note_off(part, note);
        return;
    }
    if (isMono(part))
        monoOn(part, note, velocity);
    else
        polyOn(note, velocity);
}

extern "C" void gb_part_note_off(int part, int note) {
    if (part < 0 || part >= GB_PARTS) return;
    if (isMono(part))
        monoOff(part, note);
    else
        polyOff(note);
}

extern "C" void gb_part_sustain(int part, int down) {
    if (part < 0 || part >= GB_PARTS) return;
    if (isMono(part)) {
        Mono &m = mono[part];
        m.pedal = down != 0;
        if (!down && m.held_by_pedal && !m.n) {
            gb_voice_off(voiceOf(part));
            m.gated = false;
        }
        if (!down) m.held_by_pedal = false;
        return;
    }
    polyPedal = down != 0;
    if (down) return;
    for (int i = 0; i < kPoly; i++) {
        if (!slot[i].pedal) continue;
        slot[i].pedal = false;
        gb_voice_off(kPolyFirst + i);
    }
}

extern "C" void gb_part_bend(int part, float semitones) { gb_bend(part, semitones); }
extern "C" void gb_part_wheel(int part, float position) { gb_wheel(part, position); }

extern "C" void gb_part_all_off(int part) {
    if (part < 0 || part >= GB_PARTS) return;
    if (isMono(part)) {
        mono[part] = Mono();
        gb_voice_off(voiceOf(part));
        return;
    }
    polyPedal = false;
    for (int i = 0; i < kPoly; i++) {
        slot[i].key = slot[i].pedal = false;
        gb_voice_off(kPolyFirst + i);
    }
}

extern "C" void gb_part_kill(int part) {
    if (part < 0 || part >= GB_PARTS) return;
    if (isMono(part)) {
        mono[part] = Mono();
        gb_kill(voiceOf(part));
        return;
    }
    polyPedal = false;
    for (int i = 0; i < kPoly; i++) {
        slot[i] = Slot{-1, 0, false, false};
        gb_kill(kPolyFirst + i);
    }
}

extern "C" void gb_panic(void) {
    for (int v = 0; v < GB_VOICES; v++) gb_kill(v);
    gb_drum_stop_all();
    gb_parts_reset();
    for (int p = 0; p < GB_PARTS; p++) {
        gb_bend(p, 0.f);
        gb_wheel(p, 0.f);
    }
}

extern "C" void gb_parts_mode(int part, int on) {
    if (part != 2 || polyMono == (on != 0)) return;
    gb_part_all_off(part);
    mono[2] = Mono();
    for (Slot &s : slot) s = Slot{-1, 0, false, false};
    polyPedal = false;
    polyMono = on != 0;
}

extern "C" int gb_part_voice(int part) { return part >= 0 && part < GB_PARTS ? voiceOf(part) : -1; }
