
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#include <sys/types.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
//
//#define NOTE_COUNT 12
//#define NOTE_COUNT_WITH_QUARTERS (NOTE_COUNT * 4)
//struct note {
//    float note;
//    uint32_t octave;
//};
//#define NOTE(note_, octave_) ((const struct note){(note_), (octave_)})
//#define NOTE_RANGE(min_note_inclusive, max_note_inclusive) ((const struct note[2]){min_note_inclusive, max_note_inclusive})
//
//// Convert chromatic note value to frequency
//float note_to_freq(const struct note note);
//struct note freq_to_note(float freq);
//
//// Define note range - covering typical musical range
//static const float quarter_step = 0.25f;
//static const size_t octaves = 8;
//#define MIN(a, b) ((a) < (b) ? (a) : (b))
//#define MAX(a, b) ((a) > (b) ? (a) : (b))
//static const float semitone_required_resolution[4] = {1.0f, quarter_step, quarter_step * 2, quarter_step};
//
///// Convert note → frequency
//float note_to_freq(const struct note n) {
//    // Convert from 1-indexed octave to 0-based
//    int octave0 = (int)n.octave - 1;
//    // Semitones relative to A4
//    float semitones_from_a4 = n.note + ((octave0 - 4) * 12);
//    return 440.0f * powf(2.0f, semitones_from_a4 / 12.0f);
//}
//
///// Convert frequency → note
//struct note freq_to_note(float freq) {
//    // Semitones relative to A4
//    float semitones_from_a4 = 12.0f * log2f(freq / 440.0f);
//
//    // Determine octave in 0-based form
//    int octave0 = (int)floorf((semitones_from_a4 / 12.0f) + 4.0f);
//
//    // Note value in [0, 12)
//    float note_val = fmodf(semitones_from_a4 - ((((float)octave0) - 4) * 12), 12.0f);
//    if (note_val < 0) {
//        note_val += 12.0f;
//        octave0--;
//    }
//
//    // Convert octave back to 1-indexed
//    return NOTE(note_val, (uint32_t)(octave0 + 1));
//}
//
//int main(int argc, const char *const*argv) {
//    printf("E1 freq: %f\n", note_to_freq(NOTE(7.0f, 1)));
//    printf("E4 freq: %f\n", note_to_freq(NOTE(7.0f, 4)));
//
//    auto a = freq_to_note(441.0f);
//    printf("freq %f note: %f octave: %u\n", 441.0f, a.note, a.octave);
//    auto b = freq_to_note(220.0f);
//    printf("freq %f note: %f octave: %u\n", 220.0f, b.note, b.octave);
//    auto c = freq_to_note(41.0f);
//    printf("freq %f note: %f octave: %u\n", 41.0f, c.note, c.octave);
//    auto d = freq_to_note(329.0f);
//    printf("freq %f note: %f octave: %u\n", 329.0f, d.note, d.octave);
//    return 0;
//}