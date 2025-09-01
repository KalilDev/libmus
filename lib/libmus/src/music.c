#include <assert.h>
#include <math.h>
#include <string.h>
#include "music.h"

static const auto log_c1 = 5.0313599619514386f;
static const auto c = 3.0f;

struct note freq_to_note(float freq) {
    auto log_freq = log2f(freq);
    auto octaves_from_c1 = log_freq - log_c1;
    auto math_octave = floorf(octaves_from_c1);
    auto octave = math_octave + 1;

    auto note = (log_freq - log_c1 - math_octave) * 12.0f;
    note += c;
    if (note > 12.0f) {
        note -= 12.0f;
    }
    return NOTE(note, octave);
}
float note_to_freq(const struct note note) {
    auto note_from_c = note.note - c;
    if (note_from_c < 0) {
        note_from_c += 12.0f;
    }
    auto frac_from_c1 = note_from_c / 12.0f;
    return powf(2.0f, (float)note.octave - 1 + log_c1 + frac_from_c1);
}

static const auto last_octave = 8;
// 10%
static const auto safety_margin = 0.05f;
bool is_fft_window_valid(uint32_t sample_rate, uint32_t fft_window_count,
                            const struct note target_note_range[2]) {
    if (target_note_range[0].octave < 0) {
        return false;
    }
    if (target_note_range[0].octave > target_note_range[1].octave) {
        return false;
    }
    if (target_note_range[0].octave == target_note_range[1].octave && (target_note_range[0].note >= target_note_range[1].note)) {
        return false;
    }
    if (target_note_range[1].octave > last_octave) {
        return false;
    }
    auto first_note_freq = note_to_freq(target_note_range[0]);
    auto second_note = target_note_range[0];
    second_note.note += 1.0f;
    if (second_note.note > 12.0f) {
        second_note.octave++;
        second_note.note -= 12.0f;
    }
    auto second_note_freq = note_to_freq(second_note);
    auto last_note_freq = note_to_freq(target_note_range[1]);

    auto bin_resolution = (double)sample_rate / (double)fft_window_count;
    auto safe_resolution = bin_resolution * (1.0f - safety_margin);
    if ((second_note_freq - first_note_freq) < safe_resolution) {
        return false;
    }
    auto usable_bins = fft_window_count / 2;
    auto max_frequency = usable_bins * bin_resolution;
    if (max_frequency < last_note_freq) {
        return false;
    }
    return true;
}
uint32_t note_to_index(struct note note) {
    auto note_from_c = (int32_t)roundf(note.note) - 3;
    auto octave_from_c = note.octave;
    if (note_from_c < 0) {
        note_from_c += 12;
        octave_from_c--;
    }
    return (octave_from_c * 12) + note_from_c;
}

struct note note_from_index(uint32_t index) {
    auto octave_from_c = index / 12;
    auto note_from_c = index % 12;

    auto note = note_from_c + 3;
    auto octave = octave_from_c;
    if (note >= 12) {
        note -= 12;
        octave++;
    }

    return NOTE(note, octave);
}