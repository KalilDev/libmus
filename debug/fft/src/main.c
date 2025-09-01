#include "libmus/music.h"
#include "libmus_flutter/libmus_flutter.h"
#include <threads.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <malloc.h>
#include <sys/prctl.h>

struct fft_params {
    double bin_frequency;
    uint32_t fft_window;
    uint32_t usable_bins;
    uint32_t note_at_octave_count;
    uint32_t *note_at_octave_bin_indices;
    uint32_t min_note_i;
    uint32_t max_note_i;
    uint32_t sampling_rate;
    float max_error;
    float latency;
};

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
void fft_params_compute(uint32_t sampling_rate, struct note min_note, struct note max_note, struct fft_params *params, float error_threshold) {
    auto min_note_freq = note_to_freq(min_note);
    auto min_note_i = note_to_index(min_note);

    auto second_note = note_from_index(min_note_i + 1);
    auto second_note_freq = note_to_freq(second_note);

    auto min_resolution = second_note_freq - min_note_freq;

    auto max_note_freq = note_to_freq(max_note);
    auto max_note_i = note_to_index(max_note);\

    auto note_at_octave_count = max_note_i - min_note_i;
    uint32_t note_at_octave_indices[note_at_octave_count];

    uint32_t usable_bins;
    uint32_t window_size;
    float max_error;

    for (auto margin = 1.0f; ; margin *= 1.2f, max_error = 0.0f) {
        auto resolution = min_resolution / margin;
        window_size = (uint32_t) ceilf((float) sampling_rate / resolution);

        usable_bins = window_size / 2;

        if ((uint32_t)ceilf(max_note_freq / resolution) > usable_bins) {
            printf("Useless bin hit\n");
            goto retry;
        }
        for (auto note_i = 0; note_i < note_at_octave_count; note_i++) {
            auto note = note_from_index(min_note_i + note_i);
            auto note_freq = note_to_freq(note);
            auto bin_index = (uint32_t)roundf(note_freq / resolution);
            auto actual_freq = (float)bin_index * resolution;
            note_at_octave_indices[note_i] = bin_index;
            auto error = fabsf(note_freq - actual_freq);
            printf("Note: %f, Octave: %u, Wanted: %f, Actual: %f, Error: %f\n", note.note, note.octave, note_freq, actual_freq, error);

            if (bin_index >= usable_bins) {
                printf("Useless bin hit\n");
                goto retry;
            }
            if (error >= 3.0f) {
                printf("Useless bin hit\n");
                goto retry;
            }
            max_error = MAX(max_error, error);
        }
        break;

        retry:;
        continue;
    }

    params->bin_frequency = (double)sampling_rate / (double)window_size;
    params->fft_window = window_size;
    params->usable_bins = usable_bins;
    params->note_at_octave_count = note_at_octave_count;
    params->note_at_octave_bin_indices = malloc(sizeof(uint32_t) * note_at_octave_count);
    memcpy(params->note_at_octave_bin_indices, note_at_octave_indices, sizeof(uint32_t) * note_at_octave_count);
    params->min_note_i = min_note_i;
    params->max_note_i = max_note_i;
    params->max_error = max_error;
    params->sampling_rate = sampling_rate;
    params->latency = (float)window_size/(float)sampling_rate;
}

void fft_params_destroy(struct fft_params *params) {
    free(params->note_at_octave_bin_indices);
    params->note_at_octave_bin_indices = nullptr;
}

static const char thread_name[16] = "main";
int main(int argc, char **argv) {
    prctl(PR_SET_NAME, thread_name);
    auto min_note = NOTE(5, 3);
    auto min_note_freq = note_to_freq(min_note);
    auto max_note = NOTE(7, 4);
    auto max_note_freq = note_to_freq(max_note);
//    struct fft_params params;
//    uint32_t sampling_rate = 44100;
//    fft_params_compute(sampling_rate, min_note, max_note, &params, 2.0f);
//
//    for (auto i = 0; i < params.note_at_octave_count; i++) {
//        auto bin_i = params.note_at_octave_bin_indices[i];
//        auto note_i = i + params.min_note_i;
//        auto note = note_from_index(note_i);
//        printf("Note: %f, Octave: %u, Bin: %u, Bin frequency: %f, Note freq: %f\n", note.note, note.octave, bin_i, bin_i * params.bin_frequency,
//               note_to_freq(note));
//    }
//    printf("Min: %f, Max: %f\n", min_note_freq, max_note_freq);
    auto lib = libmus_flutter_create(nullptr, nullptr);
    auto sink = libmus_flutter_create_fft_sink(lib, 44100, 1024 * 8, min_note_freq, max_note_freq);

    thrd_sleep(&(const struct timespec) {10, 0}, nullptr);

    libmus_fft_sink_flutter_sample(sink);
    libmus_flutter_destroy_fft_sink(sink);
    libmus_flutter_destroy(lib);
    return 0;
}