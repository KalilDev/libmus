#pragma once
#include "libmus.h"
#include "music.h"

enum fft_thread_state {
    FFT_THREAD_STATE_UNINITIALIZED = -1,
    FFT_THREAD_STATE_RUNNING = 0,
};
enum fft_thread_signal {
    FFT_THREAD_SIGNAL_NONE = 0,
    FFT_THREAD_SIGNAL_DATA_READY = 1,
    FFT_THREAD_SIGNAL_KILL = 2,
};

struct libmus_sink_fft {
    struct libmus_sink sink;
    struct note target_notes[2];
    uint32_t fft_window_size;
    thrd_t thread;
    enum fft_thread_state thread_state;
    enum fft_thread_signal signal;
    mtx_t signal_mutex;
    cnd_t signal_cond;

    struct spa_ringbuffer notes_ring;
    size_t notes_ring_buffer_size;
    // Up to 48 samples of fully available notes
    float notes_ring_buffer[NOTE_COUNT * 48];
};

struct libmus_sink_fft_init {
    uint32_t sample_rate;
    uint32_t fft_window_size;
    struct note target_notes[2];
};

int libmus_make_sink_fft(struct libmus *lib, struct libmus_sink_fft *fft_sink, struct libmus_sink_fft_init init);