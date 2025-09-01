#include "libmus/music.h"
#include <sys/time.h>
#include <alloca.h>
#include <stdio.h>
#include <threads.h>
#include <math.h>
#include <string.h>


static const auto log_c1 = 5.0313599619514386f;
static const auto c1 = 32.7032f;
static const auto c = 3.0f;
struct note working_freq_to_note(float freq) {
    auto log_freq = log2f(freq);
    auto octaves_from_c1 = log_freq - log_c1;
    auto math_octave = floorf(octaves_from_c1);
    auto octave = math_octave + 1;

    auto note = (log_freq - log_c1 - math_octave) * 12.0f;
    note += c;
    if (note > 11.0f) {
        note -= 12.0f;
    }
    return NOTE(note, octave);
}
float working_freq_from_note(const struct note note) {
    auto note_from_c = note.note - c;
    if (note_from_c < 0) {
        note_from_c += 12.0f;
    }
    auto frac_from_c1 = note_from_c / 12.0f;
    return powf(2.0f, (float)note.octave - 1 + log_c1 + frac_from_c1);
}


static void test_freq(float freq, float expected_note, uint32_t expected_octave) {
    printf("[TEST] freq: %f, note: %f, octave: %u\n", freq, expected_note, expected_octave);
    auto note = working_freq_to_note(freq);
    if ((fabsf((note.note + 12.0f) - expected_note) < 0.01f) || (fabsf(note.note - expected_note) < 0.01f)) {
        printf("[PASS] ✅ note, actual: %f\n", note.note);
    } else {
        printf("[FAIL] ❌ note, actual: %f, expected: %f\n", note.note, expected_note);
    }
    if (note.octave == expected_octave) {
        printf("[PASS] ✅ octave, actual: %u\n", note.octave);
    } else {
        printf("[FAIL] ❌ octave, actual: %u, expected: %u\n", note.octave, expected_octave);
    }

    auto freq_from_note = working_freq_from_note(note);

    if ((fabsf(freq_from_note - freq) < 0.1f)) {
        printf("[PASS] ✅ freq_from_note, actual: %f\n", freq_from_note);
    } else {
        printf("[FAIL] ❌ freq_from_note, actual: %f, expected: %f\n", freq_from_note, freq);
    }
    printf("\n\n");
}


static const auto d1 = 36.70809598967594f;
static const auto d = 5.0f;

static const auto e1 = 41.20344461410875f;
static const auto e = 7.0f;

static const auto f1 = 43.653528929125486f;
static const auto f = 8.0f;

static const auto g1 = 48.999429497718666f;
static const auto g = 10.0f;

static const auto a1 = 55.0f;
static const auto a = 0.0f;

static const auto b1 = 61.7354126570155f;
static const auto b = 2.0f;

static const auto octave_0 = 0.5f;
static const auto octave_1 = 1.0f;
static const auto octave_2 = 2.0f;
static const auto octave_3 = 4.0f;

static void spread_note_energy(float *notes, struct note note, float magnitude) {
    if (note.note < 0.0f) {
        note.note += 12.0f;
    }
    auto prev_note_i = (int)floorf(note.note);
    if (prev_note_i < 0) {
        prev_note_i = 0;
    }
    auto next_note = prev_note_i + 1;
    auto next_note_i = next_note % NOTE_COUNT;

    // know what? im gonna just lerp, notes are already logaritmic.
    auto next_weight = note.note - (float)prev_note_i;
    auto prev_weight = 1.0f - next_weight;
    notes[prev_note_i] += magnitude * prev_weight;
    notes[next_note_i] += magnitude * next_weight;
}

static const auto last_octave = 8;
// 10%
static const auto safety_margin = 0.05f;
bool ais_fft_window_valid(uint32_t sample_rate, uint32_t fft_window_count,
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
int main(int argc, char **argv) {
    printf("Valid: %s\n", ais_fft_window_valid(44100, 6410, (struct note[2]){NOTE(5, 3), NOTE(5, 4)}) ? "true" : "false");
    return 0;
}