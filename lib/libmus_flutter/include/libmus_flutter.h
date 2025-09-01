#pragma once
#include "libmus/libmus.h"
#include "libmus/music.h"
#include "libmus/libmus_sink_fft.h"

enum libmus_flutter_state {
    libmus_flutter_state_ready,
    libmus_flutter_state_busy,
    libmus_flutter_state_not_ready,
    libmus_flutter_state_error,
};

enum libmus_flutter_event {
    libmus_flutter_event_none,
    libmus_flutter_event_make_fft_sink,
};

enum libmus_flutter_event_result {
    libmus_flutter_event_result_pending,
    libmus_flutter_event_result_ok,
    libmus_flutter_event_result_error,
};

struct libmus_flutter {
    struct libmus libmus;
    int *argc;
    char ***argv;
    struct {
        mtx_t lock;
        cnd_t change;
        enum libmus_flutter_state current;
    } state;
    struct {
        struct pw_loop *loop;
        struct spa_source *dispatch;
        enum libmus_flutter_event next;
        void *data;
    } event;
    struct {
        mtx_t lock;
        cnd_t arrived;
        enum libmus_flutter_event_result result;
    } event_res;
    thrd_t libmus_thread;
};
struct libmus_fft_sink_flutter {
    struct libmus_flutter *lib;
    struct libmus_sink_fft sink;
    struct libmus_sink_fft_init init;
    // keep last 200 calls visible
    float samples_ring[NOTE_COUNT * 200];
    uint32_t samples_index;
};

struct libmus_flutter *libmus_flutter_create(int *argc, char **argv[]);
struct libmus_fft_sink_flutter *libmus_flutter_create_fft_sink(struct libmus_flutter *data, uint32_t sample_rate, uint32_t fft_window_size, float min_frequency, float max_frequency);
const float *libmus_fft_sink_flutter_sample(struct libmus_fft_sink_flutter *);
float *libmus_fft_sink_flutter_sample_begin(struct libmus_fft_sink_flutter *);
float *libmus_fft_sink_flutter_sample_end(struct libmus_fft_sink_flutter *);
void libmus_flutter_destroy_fft_sink(struct libmus_fft_sink_flutter *);
void libmus_flutter_destroy(struct libmus_flutter *);
float libmus_flutter_note_to_freq(struct note note);
struct note libmus_flutter_freq_to_note(float freq);
bool libmus_flutter_is_fft_window_valid(uint32_t sample_rate, uint32_t fft_window_count, float min_frequency, float max_frequency);
struct note libmus_flutter_make_note(float note, uint32_t octave);