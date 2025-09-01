#pragma once
#include <stdint.h>
#include <sys/types.h>

#define NOTE_COUNT 12

struct note {
    float note;
    uint32_t octave;
};
#define NOTE(note_, octave_) ((const struct note){(note_), (octave_)})
#define NOTE_RANGE(min_note_inclusive, max_note_inclusive) ((const struct note[2]){min_note_inclusive, max_note_inclusive})

// Convert chromatic note value to frequency
float note_to_freq(struct note note);
struct note freq_to_note(float freq);

bool is_fft_window_valid(uint32_t sample_rate, uint32_t fft_window_count,
                                              const struct note target_note_range[2]);


uint32_t note_to_index(struct note note);
struct note note_from_index(uint32_t index);