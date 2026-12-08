// SPDX-License-Identifier: GPL-3.0-or-later
// Eight drum lanes playing ADPCM from a kit (kit.h). gb_render mixes them with the voices.
#ifndef GB_DRUMS_H
#define GB_DRUMS_H
#ifdef __cplusplus
extern "C" {
#endif

void gb_drum_kit(const void *kit);               // a kit kit_check accepted, or NULL: silence. Stops what plays.
void gb_drum_lane_source(int lane, const void *kit, int src_lane);   // lane plays lane src_lane of that kit (NULL: silent); the custom kit
void gb_drum_hit(int lane, int velocity);        // 0..7, velocity 1..127
void gb_drum_lane(int lane, int level, int tune, int decay);   // 0..127: level 100 as sampled, tune 64 as sampled
                                                               // (about +-12 semitones), decay 127 the whole sample
void gb_drum_shape(int lane, int sweep, int filter, int drive, int crunch);   // 0..127
        // sweep, filter: 64 off. Sweep above 64 starts high and falls, below starts low and rises (more: further and
        // longer). Filter below 64 darkens (low pass), above thins (high pass). drive, crunch: 0 off.
void gb_drum_send(int lane, int send);                        // 0..127: how much of the lane goes to the delay
void gb_drum_fx(int reverb, int chorus);                      // 0..127: how much of the whole drum mix
void gb_drum_stop_oldest(void);                  // overload
void gb_drum_stop_all(void);                     // at once
int gb_drum_active(void);

// for gb.cpp
void gb_drums_reset(void);                       // default lane settings, no kit
void gb_drums_render(float *out, float *to_delay, int n);     // adds; to_delay (may be 0): the lanes' sends
int gb_drums_sending(void);                      // a lane has a send above 0

#ifdef __cplusplus
}
#endif
#endif
