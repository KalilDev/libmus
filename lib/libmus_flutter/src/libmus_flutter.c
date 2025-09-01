#include "libmus_flutter.h"
#include <threads.h>
#include <sys/prctl.h>
#define LIBMUS_FLUTTER_DEBUG
static void libmus_flutter_thread_dispatch(void *userdata, uint64_t _) {
    struct libmus_flutter *data = userdata;

    mtx_lock(&data->state.lock);
    while (data->state.current != libmus_flutter_state_busy && data->state.current != libmus_flutter_state_error) {
        cnd_wait(&data->state.change, &data->state.lock);
    }
    if (data->state.current == libmus_flutter_state_error) {
        mtx_unlock(&data->state.lock);
        goto error_state;
    }
    // locked on state busy
    enum libmus_flutter_event_result res;
    switch (data->event.next) {
        case libmus_flutter_event_none:
            goto error;
        case libmus_flutter_event_make_fft_sink:
            struct libmus_fft_sink_flutter *sink = data->event.data;
            if (libmus_make_sink_fft(&sink->lib->libmus, &sink->sink, sink->init) < 0) {
                res = libmus_flutter_event_result_error;
                goto end_handle;
            }
            if (libmus_sink_connect(&sink->sink.sink) < 0) {
                res = libmus_flutter_event_result_error;
                goto end_handle;
            }
            res = libmus_flutter_event_result_ok;
            break;
    }
    end_handle:;

    {
        // locked on state and result
        mtx_lock(&data->event_res.lock);
        data->event_res.result = res;
        cnd_signal(&data->event_res.arrived);
        mtx_unlock(&data->event_res.lock);
    }

    data->state.current = libmus_flutter_state_ready;
    cnd_signal(&data->state.change);
    mtx_unlock(&data->state.lock);
    // not locked on anything

    return;
    error:;
    data->state.current = libmus_flutter_state_ready;
    cnd_signal(&data->state.change);
    mtx_unlock(&data->state.lock);
    error_state:
    {
        mtx_lock(&data->event_res.lock);
        data->event_res.result = libmus_flutter_event_result_error;
        cnd_signal(&data->event_res.arrived);
        mtx_unlock(&data->event_res.lock);
    }
}
static const char thread_name[16] = "libmus_flutter";
static int libmus_flutter_thread_main(void *userdata) {
    prctl(PR_SET_NAME, thread_name);
    struct libmus_flutter *data = userdata;
    int ioerr = 0;

    if ((ioerr = libmus_init(&data->libmus, data->argc, data->argv)) < 0) {
        goto exit_error;
    }
    data->event.loop = pw_main_loop_get_loop(data->libmus.main_loop);
    data->event.dispatch = pw_loop_add_event(data->event.loop, libmus_flutter_thread_dispatch, data);
    {
        mtx_lock(&data->state.lock);
        data->state.current = libmus_flutter_state_ready;
        cnd_signal(&data->state.change);
        mtx_unlock(&data->state.lock);
    }
    if ((ioerr = libmus_run(&data->libmus)) < 0) {
        goto exit_error;
    }
    {
        mtx_lock(&data->state.lock);
        data->state.current = libmus_flutter_state_not_ready;
        cnd_signal(&data->state.change);
        mtx_unlock(&data->state.lock);
    }
    if ((ioerr = libmus_destroy(&data->libmus)) < 0) {
        goto exit_error;
    }
    // TODO: cleanup
    return 0;
    exit_error:;
    {
        mtx_lock(&data->state.lock);
        data->state.current = libmus_flutter_state_error;
        cnd_signal(&data->state.change);
        mtx_unlock(&data->state.lock);
    }
    // TODO: cleanup
    return ioerr;
}


struct libmus_flutter *libmus_flutter_create(int *argc, char **argv[]) {
    struct libmus_flutter *data = malloc(sizeof(struct libmus_flutter));
    data->state.current = libmus_flutter_state_not_ready;
    data->event.next = libmus_flutter_event_none;
    data->event_res.result = libmus_flutter_event_result_pending;
    data->argc = argc;
    data->argv = argv;
    mtx_init(&data->state.lock, mtx_plain);
    cnd_init(&data->state.change);
    mtx_init(&data->event_res.lock, mtx_plain);
    cnd_init(&data->event_res.arrived);
    thrd_create(&data->libmus_thread, libmus_flutter_thread_main, data);

    mtx_lock(&data->state.lock);
    while (data->state.current == libmus_flutter_state_not_ready) {
        cnd_wait(&data->state.change, &data->state.lock);
    }
    if (data->state.current == libmus_flutter_state_error) {
        mtx_unlock(&data->state.lock);
        goto error;
    }
    // locked on state
    mtx_unlock(&data->state.lock);


    return data;
    error:;
    int res;
    thrd_join(data->libmus_thread, &res);
    cnd_destroy(&data->event_res.arrived);
    mtx_destroy(&data->event_res.lock);
    cnd_destroy(&data->state.change);
    mtx_destroy(&data->state.lock);
    return nullptr;
}

struct libmus_fft_sink_flutter *libmus_flutter_create_fft_sink(struct libmus_flutter *data, uint32_t sample_rate, uint32_t fft_window_size, float min_frequency, float max_frequency) {
    struct note target_notes[2] = {freq_to_note(min_frequency), freq_to_note(max_frequency)};
//    if (!is_fft_window_valid(sample_rate, fft_window_size, target_notes)) {
//        return nullptr;
//    }
    struct libmus_fft_sink_flutter *sink = malloc(sizeof(struct libmus_fft_sink_flutter));
    sink->lib = data;
    sink->samples_index = 0;
    sink->init = (struct libmus_sink_fft_init) {
            .sample_rate = sample_rate,
            .fft_window_size = fft_window_size,
    };
    memcpy(sink->init.target_notes, target_notes, sizeof(target_notes));

    mtx_lock(&data->state.lock);
    while (data->state.current != libmus_flutter_state_ready && data->state.current != libmus_flutter_state_error) {
        cnd_wait(&data->state.change, &data->state.lock);
    }
    if (data->state.current == libmus_flutter_state_error) {
        mtx_unlock(&data->state.lock);
        goto error;
    }
    // locked on state ready
    data->event.next = libmus_flutter_event_make_fft_sink;
    data->event.data = sink;
    data->state.current = libmus_flutter_state_busy;

    // locked on state ready and on res
    mtx_lock(&data->event_res.lock);
    pw_loop_signal_event(data->event.loop, data->event.dispatch);

    cnd_signal(&data->state.change);
    mtx_unlock(&data->state.lock);
    // locked on res
    while (data->event_res.result == libmus_flutter_event_result_pending) {
        cnd_wait(&data->event_res.arrived, &data->event_res.lock);
    }
    // locked on res, result arrived!
    auto res = data->event_res.result;
    data->event_res.result = libmus_flutter_event_result_pending;
    cnd_signal(&data->event_res.arrived);
    mtx_unlock(&data->event_res.lock);
    // not locked on anything
    switch (res) {
        case libmus_flutter_event_result_ok:
            return sink;
        case libmus_flutter_event_result_error:
            goto error;
        case libmus_flutter_event_result_pending:
            spa_assert(false);
            break;
    }
    error:;
    free(sink);
    return nullptr;
}

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

#undef LIBMUS_FLUTTER_DEBUG

const float *libmus_fft_sink_flutter_sample(struct libmus_fft_sink_flutter *data) {
    uint32_t read_index;
    auto available_bytes = MAX(spa_ringbuffer_get_read_index(&data->sink.notes_ring, &read_index), 0);
    auto available_notes = available_bytes / sizeof(float);
    if (available_notes < NOTE_COUNT) {
        return nullptr;
    }
    float temp[available_notes];
    spa_ringbuffer_read_data(&data->sink.notes_ring, &data->sink.notes_ring_buffer, data->sink.notes_ring_buffer_size,
                             read_index % data->sink.notes_ring_buffer_size, temp, available_notes * sizeof(float));
    spa_ringbuffer_read_update(&data->sink.notes_ring, (int32_t) (read_index + available_notes * sizeof(float)));
#ifdef LIBMUS_FLUTTER_DEBUG
    printf("available notes: %lu mags: [", available_notes);
    for (auto i = 0; i < available_notes; i++) {
        printf("%f", temp[i]);
        if (i != available_notes - 1) {
            printf(", ");
        }
    }
    printf("]\n");
#endif

    auto idx = data->samples_index++;
    auto sample_target = data->samples_ring + idx;
    if (sample_target + NOTE_COUNT > libmus_fft_sink_flutter_sample_end(data)) {
        idx = data->samples_index = 0;
        sample_target = libmus_fft_sink_flutter_sample_begin(data);
    }
    // my code
    if (available_notes > NOTE_COUNT) {
        memset(sample_target, 0, NOTE_COUNT * sizeof(float));
        // accumulate
        auto taken_samples = (float) available_notes / (float) NOTE_COUNT;
        for (uint32_t i = 0; i < available_notes; i++) {
            auto note_i = i % NOTE_COUNT;
            sample_target[note_i] += temp[i] / taken_samples;
        }
    } else {
        memcpy(sample_target, temp, NOTE_COUNT * sizeof(float));
    }
#ifdef LIBMUS_FLUTTER_DEBUG
    printf("[");
    for (auto i = 0; i < 12; i++) {
        printf("{\"note\": %u, \"mag\": %f}", i, sample_target[i]);
        if (i != 12 - 1) {
            printf(", ");
        }
    }
    printf("]\n");
#endif
    return sample_target;
}

float *libmus_fft_sink_flutter_sample_begin(struct libmus_fft_sink_flutter *data) {
    return data->samples_ring;
}

float *libmus_fft_sink_flutter_sample_end(struct libmus_fft_sink_flutter *data) {
    auto max_samples = sizeof(data->samples_ring) / sizeof(float);
    auto max_aligned = max_samples - (max_samples % NOTE_COUNT);
    return data->samples_ring + max_aligned;
}

void libmus_flutter_destroy_fft_sink(struct libmus_fft_sink_flutter *data) {
    libmus_sink_quit((struct libmus_sink *) &data->sink);
    // leak some idgaf, will never be called anyway, fucking clion who lost 200 lines of concurrent code
    // TODO: cleanup
}

void libmus_flutter_destroy(struct libmus_flutter *data) {
    libmus_quit(&data->libmus);
    int res;
    thrd_join(data->libmus_thread, &res);
    // leak some idgaf, will never be called anyway, fucking clion who lost 200 lines of concurrent code
    // TODO: cleanup
}
float libmus_flutter_note_to_freq(struct note note) {
    return note_to_freq(note);
}
struct note libmus_flutter_freq_to_note(float freq) {
    return freq_to_note(freq);
}
bool libmus_flutter_is_fft_window_valid(uint32_t sample_rate, uint32_t fft_window_count, float min_freq, float max_freq) {
    struct note notes[2] = {freq_to_note(min_freq), freq_to_note(max_freq)};
    printf("Cheging for %uhz, %u window, %f%u-%f%u\n", sample_rate, fft_window_count, notes[0].note, notes[0].octave, notes[1].note, notes[1].octave);
    return is_fft_window_valid(sample_rate, fft_window_count, notes);
}
struct note libmus_flutter_make_note(float note, uint32_t octave) {
    return NOTE(note, octave);
}