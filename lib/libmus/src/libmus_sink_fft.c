#include <stddef.h>
#include <stdint.h>
#include <spa/utils/ringbuffer.h>
#include <math.h>
#include "music.h"
#include "libmus.h"
#include <threads.h>
#include <fftw3.h>
#include <malloc.h>
#include <string.h>
#include <libmus_sink_fft.h>
#include <stdio.h>
#include <sys/prctl.h>

#undef DEBUG_FFT
#define HANN_WINDOW
#undef WHOLE_WINDOW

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

struct sliding_buffer {
    float *buffer;
    uint32_t cap;
    uint32_t size;
};
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))




int32_t sliding_buffer_read_spa_ring(struct sliding_buffer* slide, const void *spa_buffer, uint32_t spa_size, struct spa_ringbuffer *spa_ring) {
    uint32_t read_index;
    uint32_t available_ring_bytes = abs(spa_ringbuffer_get_read_index(spa_ring, &read_index));
    uint32_t available_floats = available_ring_bytes / sizeof(float);
    if (available_floats == 0) {
        return 0;
    }
    auto to_read = MIN(available_floats, slide->cap);

    {
        auto overrun_samples = available_floats - to_read;
        if (overrun_samples != 0) {
            read_index += overrun_samples * sizeof(float);
        }
    }
    {
        auto slide_count = (slide->size > to_read) ? (slide->size - to_read) : 0;
        if (slide_count > 0) {
            memmove(slide->buffer, slide->buffer + to_read, slide_count * sizeof(float));
        }
        libmus_debug("slide: %d\n", slide_count);
    }

    auto new_size = MIN(to_read + slide->size, slide->cap);
    auto insertion_start = slide->buffer + (new_size - to_read);

    spa_ringbuffer_read_data(spa_ring, spa_buffer, spa_size, read_index % spa_size,
                             insertion_start, (to_read * sizeof(float)));
    spa_ringbuffer_read_update(spa_ring, (int32_t) (read_index + (to_read * sizeof(float))));

    if (new_size != slide->size) {
        slide->size = new_size;
        auto slide_read = (int32_t)(new_size == slide->cap ? slide->cap : -1);
        libmus_debug("res: %d\n", slide_read);
        return slide_read;
    }
    libmus_debug("res: %d\n", to_read);
    return (int32_t) to_read;
}


struct fft_thread_data {
    struct libmus_sink_fft *fft_sink;
    fftwf_plan plan;
    fftwf_complex *fft_out;
    struct sliding_buffer raw_input;
    float *fft_window;
#ifdef HANN_WINDOW
    float *fft_hann_coeff;
#endif
    struct fft_params params;

#ifdef DEBUG_FFT
    FILE *debug_jd_json;
#endif
#ifdef WHOLE_WINDOW
    size_t new_samples
#endif
};

static void fft_params_compute(uint32_t sampling_rate, struct note min_note, struct note max_note, struct fft_params *params, float error_threshold) {
    auto min_note_freq = note_to_freq(min_note);
    auto min_note_i = note_to_index(min_note);

    auto second_note = note_from_index(min_note_i + 1);
    auto second_note_freq = note_to_freq(second_note);

    auto min_resolution = second_note_freq - min_note_freq;

    auto max_note_freq = note_to_freq(max_note);
    auto max_note_i = note_to_index(max_note);

    auto note_at_octave_count = max_note_i - min_note_i;
    uint32_t note_at_octave_indices[note_at_octave_count * 2];

    uint32_t usable_bins;
    uint32_t window_size;
    float max_error;

    for (auto margin = 1.0f; ; margin *= 1.2f, max_error = 0.0f) {
        auto resolution = min_resolution / margin;
        window_size = (uint32_t) ceilf((float) sampling_rate / resolution);

        usable_bins = window_size / 2;

        if ((uint32_t)ceilf(max_note_freq / resolution) > usable_bins) {
#ifdef DEBUG_FFT
            printf("Useless bin hit\n");
#endif
            goto retry;
        }
        for (auto note_i = 0; note_i < note_at_octave_count; note_i++) {
            auto note = note_from_index(min_note_i + note_i);
            auto note_freq = note_to_freq(note);
            auto low_bin_index = (uint32_t)floorf(note_freq / resolution);
            auto high_bin_index = (uint32_t)ceilf(note_freq / resolution);
            auto low_actual_freq = (float)low_bin_index * resolution;
            auto high_actual_freq = (float)high_bin_index * resolution;
            note_at_octave_indices[note_i * 2] = low_bin_index;
            note_at_octave_indices[note_i * 2 + 1] = high_bin_index;
            auto error = MAX(fabsf(note_freq - low_actual_freq), fabsf(note_freq - high_actual_freq));

#ifdef DEBUG_FFT
            printf("Note: %f, Octave: %u, Wanted: %f, Actual[low]: %f, Actual[high]: %f, Error: %f\n", note.note, note.octave, note_freq, low_actual_freq, high_actual_freq, error);
#endif

            if (low_bin_index >= usable_bins) {
#ifdef DEBUG_FFT
                printf("Useless bin hit\n");
#endif
                goto retry;
            }
            if (error >= 3.0f) {
#ifdef DEBUG_FFT
                printf("Too high error bins hit\n");
#endif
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
    params->note_at_octave_bin_indices = malloc(sizeof(uint32_t) * note_at_octave_count * 2);
    memcpy(params->note_at_octave_bin_indices, note_at_octave_indices, sizeof(uint32_t) * note_at_octave_count * 2);
    params->min_note_i = min_note_i;
    params->max_note_i = max_note_i;
    params->max_error = max_error;
    params->sampling_rate = sampling_rate;
    params->latency = (float)window_size/(float)sampling_rate;
}

static void fft_params_destroy(struct fft_params *params) {
    free(params->note_at_octave_bin_indices);
    params->note_at_octave_bin_indices = nullptr;
}
static ssize_t fft_thread_init(struct fft_thread_data *thread_data, struct libmus_sink_fft *fft_sink) {
    thread_data->fft_sink = fft_sink;
    fft_params_compute(fft_sink->sink.sampling_rate, fft_sink->target_notes[0], fft_sink->target_notes[1], &thread_data->params, 3.0f);
    thread_data->raw_input.size = 0;
    thread_data->raw_input.cap = thread_data->params.fft_window;
    thread_data->raw_input.buffer = fftwf_malloc(thread_data->params.fft_window * sizeof(float));;
    if (!thread_data->raw_input.buffer) {
        return -1;
    }
#ifdef HANN_WINDOW
    thread_data->fft_hann_coeff = fftwf_malloc(thread_data->params.fft_window * sizeof(float));;
    if (!thread_data->fft_hann_coeff) {
        fftwf_free(thread_data->raw_input.buffer);
        return -1;
    }
#endif
    thread_data->fft_window = fftwf_malloc(thread_data->params.fft_window * sizeof(float));;
    if (!thread_data->fft_window) {
        fftwf_free(thread_data->raw_input.buffer);
#ifdef HANN_WINDOW
        fftwf_free(thread_data->fft_hann_coeff);
#endif
        return -1;
    }
#ifdef WHOLE_WINDOW
    thread_data->new_samples = 0;
#endif
    thread_data->fft_out = fftwf_malloc(sizeof(fftwf_complex) * (thread_data->params.usable_bins + 1));
    if (!thread_data->fft_out) {
#ifdef HANN_WINDOW
        fftwf_free(thread_data->fft_hann_coeff);
#endif
        fftwf_free(thread_data->raw_input.buffer);
        fftwf_free(thread_data->fft_window);
        return -1;
    }
#ifdef DEBUG_FFT
    thread_data->debug_jd_json = fopen("fft_samples.jsond", "w");
#endif
    thread_data->plan = fftwf_plan_dft_r2c_1d(
            (int)thread_data->params.fft_window,
            thread_data->fft_window,
            thread_data->fft_out,
            FFTW_MEASURE
    );
#ifdef HANN_WINDOW
    for (auto i = 0; i < thread_data->params.fft_window; i++) {
        thread_data->fft_hann_coeff[i] = 0.5f * (1.0f - cosf(2.0f * M_PI * i / (float)(thread_data->params.fft_window - 1)));
    }
#endif
    if (!thread_data->plan) {
#ifdef HANN_WINDOW
        fftwf_free(thread_data->fft_hann_coeff);
#endif
        fftwf_free(thread_data->raw_input.buffer);
        fftwf_free(thread_data->fft_window);
        fftwf_free(thread_data->fft_out);
        return -1;
    }
    return 0;
}

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

//
//static ssize_t fft_window_slide(float *fft_window, size_t *fft_window_size, size_t fft_window_cap, struct spa_ringbuffer *samples_ring, const float *samples_buffer, uint32_t samples_buffer_size) {
//    auto curr_window_size = *fft_window_size;
//    uint32_t read_index;
//    auto available_ring_bytes = spa_ringbuffer_get_read_index(samples_ring, &read_index);
//    auto available_bytes = (available_ring_bytes < 0 ? (uint32_t)-available_ring_bytes : (uint32_t)available_ring_bytes) % samples_buffer_size;
//    auto available_samples = available_bytes / sizeof(float);
//    if (available_samples == 0) {
//        return 0;
//    }
//    auto wanted_samples = MIN(fft_window_cap, available_samples);
//    auto overrun_samples = available_samples - wanted_samples;
//    if (wanted_samples != available_samples) {
//        read_index = read_index + (overrun_samples * sizeof(float));
//    }
//
//    auto slide_samples = curr_window_size >= fft_window_cap ? (curr_window_size - wanted_samples) : 0;
//    if (slide_samples != 0) {
//        memmove(fft_window, fft_window + (curr_window_size - slide_samples), slide_samples * sizeof(float));
//    }
//
//    auto new_window_size = MIN(curr_window_size + wanted_samples, fft_window_cap);
//    auto insertion_start = fft_window + (new_window_size - wanted_samples);
//    auto insertion_end = fft_window + new_window_size;
//
//    spa_ringbuffer_read_data(samples_ring, samples_buffer, samples_buffer_size, read_index % samples_buffer_size,
//                             insertion_start, wanted_samples * sizeof(float));
//    spa_ringbuffer_read_update(samples_ring, (int32_t) (read_index + wanted_samples * sizeof(float)));
//
//    if (curr_window_size != new_window_size) {
//        *fft_window_size = new_window_size;
//        return (ssize_t) (new_window_size == fft_window_cap ? fft_window_cap : -1);
//    }
//    return (ssize_t) wanted_samples;
//}

//static void spread_note_energy(float *notes, struct note note, float magnitude) {
//    if (note.note < 0.0f) {
//        note.note += 12.0f;
//    }
//    auto prev_note_i = (int)floorf(note.note);
//    if (prev_note_i < 0) {
//        prev_note_i = 0;
//    }
//    auto next_note = prev_note_i + 1;
//    auto next_note_i = next_note % NOTE_COUNT;
//
//    // know what? im gonna just lerp, notes are already logaritmic.
//    auto next_weight = note.note - (float)prev_note_i;
//    auto prev_weight = 1.0f - next_weight;
//    notes[prev_note_i] += magnitude * prev_weight;
//    notes[next_note_i] += magnitude * next_weight;
//}


static void fft_thread_data_destroy(struct fft_thread_data *thread_data) {
    fftwf_destroy_plan(thread_data->plan);
    fftwf_free(thread_data->fft_out);
    fftwf_free(thread_data->raw_input.buffer);
    fftwf_free(thread_data->fft_window);
#ifdef HANN_WINDOW
    fftwf_free(thread_data->fft_hann_coeff);
#endif
    fft_params_destroy(&thread_data->params);
#ifdef DEBUG_FFT
    fclose(thread_data->debug_jd_json);
#endif
}

static void fft_thread_process_data(struct fft_thread_data *thread_data) {
//    auto slide_result = fft_window_slide(thread_data->fft_window, &thread_data->fft_window_size, thread_data->params.fft_window, &thread_data->fft_sink->sink.sample_ring, thread_data->fft_sink->sink.sample_ring_buffer, thread_data->fft_sink->sink.sample_ring_buffer_size);
    auto slide_result = sliding_buffer_read_spa_ring(&thread_data->raw_input, thread_data->fft_sink->sink.sample_ring_buffer, thread_data->fft_sink->sink.sample_ring_buffer_size, &thread_data->fft_sink->sink.sample_ring);
    if (slide_result < 0) {
        // Not enough samples yet
        return;
    }
    if (slide_result == 0) {
        // No new samples read
        return;
    }

#ifdef WHOLE_WINDOW
    thread_data->new_samples += slide_result;
    if (thread_data->new_samples < thread_data->params.fft_window / 3) {
        return;
    }
    thread_data->new_samples = 0;
#endif

#ifdef HANN_WINDOW
    for (auto i = 0; i < thread_data->params.fft_window; i++) {
        thread_data->fft_window[i] = thread_data->raw_input.buffer[i] * thread_data->fft_hann_coeff[i];
    }
#else
    memcpy(thread_data->fft_window, thread_data->raw_input.buffer, thread_data->params.fft_window * sizeof(float));;
#endif

    // Lets go!
    fftwf_execute(thread_data->plan);
    auto fft_out = thread_data->fft_out;
    float notes[NOTE_COUNT];
    memset(notes, 0, sizeof(notes));

#ifdef DEBUG_FFT
    auto bin_freq = thread_data->params.bin_frequency;
    fprintf(thread_data->debug_jd_json, "{");
    fprintf(thread_data->debug_jd_json, "\"slide_count\": %u,", slide_result);
    fprintf(thread_data->debug_jd_json, "\"bin_frequency\": %lf,", bin_freq);

    fprintf(thread_data->debug_jd_json, "\"samples\": [");
#endif
    for (uint32_t i = 0; i < thread_data->params.note_at_octave_count; i++) {
        auto note_i = thread_data->params.min_note_i + i;
        auto low_bin_i = thread_data->params.note_at_octave_bin_indices[i * 2];
        auto high_bin_i = thread_data->params.note_at_octave_bin_indices[i * 2 + 1];
        auto note = note_from_index(note_i);
        auto note_freq = note_to_freq(note);
        // TODO: distance
        auto low_fft_res = fft_out[low_bin_i];
        auto low_magnitude = hypotf(low_fft_res[0], low_fft_res[1]);
        float low_freq = (float)low_bin_i * (float)thread_data->params.bin_frequency;
        auto high_fft_res = fft_out[high_bin_i];
        auto high_magnitude = hypotf(high_fft_res[0], high_fft_res[1]);
        float high_freq = (float)high_bin_i * (float)thread_data->params.bin_frequency;

        float low_dist = note_freq - low_freq;
        float high_dist = high_freq - note_freq;
        float delta = low_dist + high_dist;

        float total_mag = 0.0f;
        if (fabsf(delta) < 1e-6f) {
            total_mag = low_magnitude;
        } else {
            total_mag += low_magnitude  * (high_dist / delta);
            total_mag += high_magnitude * (low_dist / delta);
        }
        notes[(uint32_t) note.note] = total_mag;

#ifdef DEBUG_FFT
        fprintf(thread_data->debug_jd_json, "{\"note\": %f, \"octave\": %u, \"low_mag\": %f, \"high_mag\": %f, \"mag\": %f}", note.note, note.octave, low_magnitude, high_magnitude, total_mag);
        if (i != thread_data->params.note_at_octave_count - 1) {
            fprintf(thread_data->debug_jd_json, ",");
        }
#endif
    }
#ifdef DEBUG_FFT
    fprintf(thread_data->debug_jd_json, "]}\n");
#endif
    // Now we write the results so consumers can have it!
    uint32_t write_index;
    auto fill_level = spa_ringbuffer_get_write_index(&thread_data->fft_sink->notes_ring, &write_index);
    // Would overrun
    // if (thread_data->fft_sink->notes_ring_buffer_size - fill_level < sizeof(notes)) {
    //     printf("[");
    //     for (auto i = 0; i < 12; i++) {
    //         printf("{\"note\": %u, \"mag\": %f}", i, notes[i]);
    //         if (i != 12 - 1) {
    //             printf(", ");
    //         }
    //     }
    //     printf("]\n");
    //     return;
    // }
    spa_ringbuffer_write_data(&thread_data->fft_sink->notes_ring, thread_data->fft_sink->notes_ring_buffer, thread_data->fft_sink->notes_ring_buffer_size,
                              write_index % thread_data->fft_sink->notes_ring_buffer_size,
                              notes, sizeof(notes));
    spa_ringbuffer_write_update(&thread_data->fft_sink->notes_ring, (int32_t)(write_index + sizeof(notes)));
    // printf("[");
    // for (auto i = 0; i < 12; i++) {
    //     printf("{\"note\": %u, \"mag\": %f}", i, notes[i]);
    //     if (i != 12 - 1) {
    //         printf(", ");
    //     }
    // }
    // printf("]\n");
}
static const char fft_thread_name[16] = "libmus_sink_fft";
static int fft_thread_main(void *userdata) {
    prctl(PR_SET_NAME, fft_thread_name);
    libmus_debug("start");
    struct libmus_sink_fft *fft_sink = userdata;
    struct fft_thread_data thread_data;
    fft_thread_init(&thread_data, fft_sink);
    while (true) {
        mtx_lock(&fft_sink->signal_mutex);
        while (fft_sink->signal == FFT_THREAD_SIGNAL_NONE) {
            libmus_debug("gonna wait");
            cnd_wait(&fft_sink->signal_cond, &fft_sink->signal_mutex);
        }
        auto next_signal = fft_sink->signal;
        fft_sink->signal = FFT_THREAD_SIGNAL_NONE;
        mtx_unlock(&fft_sink->signal_mutex);
        switch (next_signal) {
            case FFT_THREAD_SIGNAL_NONE:
                libmus_debug("none signal");
                break;
            case FFT_THREAD_SIGNAL_DATA_READY:
                libmus_debug("data signal");
                fft_thread_process_data(&thread_data);
                break;
            case FFT_THREAD_SIGNAL_KILL:
                libmus_debug("kill signal");
                fft_thread_data_destroy(&thread_data);
                return 0;
        }
    }
    libmus_debug("end");
    return 0;
}

static void libmus_sink_fft_connected(struct libmus_sink_fft *fft_sink) {
    spa_assert(fft_sink->thread_state == FFT_THREAD_STATE_UNINITIALIZED);
    fft_sink->signal = FFT_THREAD_SIGNAL_NONE;
    thrd_create(&fft_sink->thread, fft_thread_main, fft_sink);
    fft_sink->thread_state = FFT_THREAD_STATE_RUNNING;

}
static void libmus_sink_fft_data_ready(struct libmus_sink_fft *fft_sink) {
    spa_assert(fft_sink->thread_state == FFT_THREAD_STATE_RUNNING);
//    {
//        mtx_lock(&fft_sink->signal_mutex);
//        while (fft_sink->signal != FFT_THREAD_DATA_STATE_KILL && fft_sink->signal != FFT_THREAD_DATA_STATE_DATA) {
//            fft_sink->signal = FFT_THREAD_DATA_STATE_DATA;
//            cnd_signal(&fft_sink->signal_cond);
//        }
//        mtx_unlock(&fft_sink->signal_mutex);
//    }
    {
        libmus_debug("gonna signal fft thread");
        mtx_lock(&fft_sink->signal_mutex);
        if (fft_sink->signal != FFT_THREAD_SIGNAL_KILL) {
            fft_sink->signal = FFT_THREAD_SIGNAL_DATA_READY;
            cnd_signal(&fft_sink->signal_cond);
        }
        mtx_unlock(&fft_sink->signal_mutex);
        libmus_debug("signaled fft thread");
    }
}
static void libmus_sink_fft_disconnected(struct libmus_sink_fft *fft_sink) {
    spa_assert(fft_sink->thread_state == FFT_THREAD_STATE_RUNNING);
    {
        mtx_lock(&fft_sink->signal_mutex);
        fft_sink->signal = FFT_THREAD_SIGNAL_KILL;
        cnd_signal(&fft_sink->signal_cond);
        mtx_unlock(&fft_sink->signal_mutex);
    }
    thrd_join(fft_sink->thread, nullptr);
    fft_sink->thread_state = FFT_THREAD_STATE_UNINITIALIZED;
}

static void libmus_sink_fft_terminated(struct libmus_sink_fft *fft_sink) {
    if (fft_sink->thread_state != FFT_THREAD_STATE_RUNNING) {
        return;
    }
    {
        mtx_lock(&fft_sink->signal_mutex);
        fft_sink->signal = FFT_THREAD_SIGNAL_KILL;
        cnd_signal(&fft_sink->signal_cond);
        mtx_unlock(&fft_sink->signal_mutex);
    }
    thrd_join(fft_sink->thread, nullptr);
    free(fft_sink->sink.sample_ring_buffer);
    fft_sink->thread_state = FFT_THREAD_STATE_UNINITIALIZED;
    mtx_destroy(&fft_sink->signal_mutex);
    cnd_destroy(&fft_sink->signal_cond);
}

int libmus_make_sink_fft(struct libmus *lib, struct libmus_sink_fft *fft_sink, struct libmus_sink_fft_init init) {
    memset(fft_sink, 0, sizeof(*fft_sink));
    int ioerr = 0;
//    if (!is_fft_window_valid(init.sample_rate, init.fft_window_size,
//                                                       init.target_notes)) {
//        return ioerr;
//    }
    libmus_make_sink(lib, &fft_sink->sink, (const struct libmus_sink_init) {
        .sink_name = "libmus_sink_fft",
        .target = nullptr,
        .channels = 2,
        .sampling_rate = init.sample_rate,
        .on_connected = (void (*)(struct libmus_sink *)) libmus_sink_fft_connected,
        .on_data_ready = (void (*)(struct libmus_sink *)) libmus_sink_fft_data_ready,
        .on_disconnected = (void (*)(struct libmus_sink *)) libmus_sink_fft_disconnected,
        .on_terminated = (void (*)(struct libmus_sink *)) libmus_sink_fft_terminated,
        .volume = 1.0f,
        .samples_ring_buffer = malloc(init.sample_rate * sizeof(float) * 4),
        .samples_ring_buffer_size = init.sample_rate * sizeof(float) * 4
    });
    fft_sink->notes_ring_buffer_size = sizeof(fft_sink->notes_ring_buffer);
    fft_sink->fft_window_size = init.fft_window_size;
    memcpy(&fft_sink->target_notes, &init.target_notes, sizeof(init.target_notes));
    spa_ringbuffer_init(&fft_sink->notes_ring);
    memset(fft_sink->notes_ring_buffer, 0, sizeof(fft_sink->notes_ring_buffer));

    mtx_init(&fft_sink->signal_mutex, mtx_plain);
    cnd_init(&fft_sink->signal_cond);
    fft_sink->thread_state = FFT_THREAD_STATE_UNINITIALIZED;
    fft_sink->signal = FFT_THREAD_SIGNAL_NONE;
    fprintf(stderr, "Made fft %p\n", fft_sink->sink.stream);
    fflush(stderr);

    return 0;
}