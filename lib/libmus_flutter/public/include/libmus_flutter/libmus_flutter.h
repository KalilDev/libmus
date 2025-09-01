#pragma once

#include <stddef.h>
#include <stdint.h>

struct libmus_flutter;
struct libmus_fft_sink_flutter;

struct libmus_flutter_note {
    float note;
    uint32_t octave;
};

struct libmus_flutter *libmus_flutter_create(int *argc, char **argv[]);
struct libmus_fft_sink_flutter *libmus_flutter_create_fft_sink(struct libmus_flutter *data, uint32_t sample_rate, uint32_t fft_window_size, float min_frequency, float max_frequency);
const float *libmus_fft_sink_flutter_sample(struct libmus_fft_sink_flutter *);
float *libmus_fft_sink_flutter_sample_begin(struct libmus_fft_sink_flutter *);
float *libmus_fft_sink_flutter_sample_end(struct libmus_fft_sink_flutter *);
void libmus_flutter_destroy_fft_sink(struct libmus_fft_sink_flutter *);
void libmus_flutter_destroy(struct libmus_flutter *);
float libmus_flutter_note_to_freq(struct libmus_flutter_note note);
struct libmus_flutter_note libmus_flutter_freq_to_note(float freq);
bool libmus_flutter_is_fft_window_valid(uint32_t sample_rate, uint32_t fft_window_count, float min_frequency, float max_frequency);
struct libmus_flutter_note libmus_flutter_make_note(float note, uint32_t octave);