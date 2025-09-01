#include <stdio.h>
#include <signal.h>

#include <spa/param/audio/format-utils.h>
#include <spa/utils/ringbuffer.h>

#include <pipewire/pipewire.h>
#include <threads.h>
#include "libmus.h"

/* PipeWire */
/* SPDX-FileCopyrightText: Copyright © 2024 Wim Taymans */
/* SPDX-License-Identifier: MIT */


/* Be notified when the stream param changes. We're only looking at the
 * format changes.
 */
static void stream_worker_on_param_changed(void *userdata, uint32_t id, const struct spa_pod *param) {
    struct libmus_sink *lib_sink = userdata;

    /* NULL means to clear the format */
    if (param == NULL) {
        pw_loop_signal_event(lib_sink->sink_loop, lib_sink->disconnected_event);
        return;
    }
    if (id != SPA_PARAM_Format) {
        return;
    }

    if (spa_format_parse(param, &lib_sink->format.media_type, &lib_sink->format.media_subtype) < 0) {
        pw_loop_signal_event(lib_sink->sink_loop, lib_sink->disconnected_event);
        return;
    }

    /* only accept raw audio */
    if (lib_sink->format.media_type != SPA_MEDIA_TYPE_audio ||
        lib_sink->format.media_subtype != SPA_MEDIA_SUBTYPE_raw) {
        pw_loop_signal_event(lib_sink->sink_loop, lib_sink->disconnected_event);
        return;
    }

    /* call a helper function to parse the format for us. */
    spa_format_audio_raw_parse(param, &lib_sink->format.info.raw);
    pw_loop_signal_event(lib_sink->sink_loop, lib_sink->connected_event);
}

static void stream_worker_on_process(void *userdata) {
    struct libmus_sink *lib_sink = userdata;
    const auto pwa_buffer = pw_stream_dequeue_buffer(lib_sink->stream);
    if (pwa_buffer == NULL) {
        pw_log_warn("out of buffers: %m");
        return;
    }

    const auto buf = pwa_buffer->buffer;
    const float *samples = buf->datas[0].data;
    if (samples == NULL)
        return;
    uint32_t n_samples = buf->datas[0].chunk->size / sizeof(float);
    const auto n_channels = lib_sink->format.info.raw.channels;
    uint32_t mono_frames = n_samples / n_channels;
    uint32_t write_index;
    auto fill_level = spa_ringbuffer_get_write_index(&lib_sink->sample_ring, &write_index);
    // Would overrun
    if (lib_sink->sample_ring_buffer_size - fill_level < n_samples * sizeof(float)) {
        return;
    }

    float single_channel_samples[mono_frames];
    memset(single_channel_samples, 0, sizeof(single_channel_samples));

    float gain = lib_sink->volume / (float)n_channels;
    for (uint32_t ch = 0; ch < n_channels; ch++) {
        for (uint32_t pos = ch, i = 0; pos < n_samples; pos += n_channels, i++) {
            single_channel_samples[i] += samples[pos] * gain;
        }
    }

    spa_ringbuffer_write_data(&lib_sink->sample_ring,
                              lib_sink->sample_ring_buffer,
                              lib_sink->sample_ring_buffer_size,
                              write_index % lib_sink->sample_ring_buffer_size,
                              single_channel_samples,
                              mono_frames * sizeof(float));
    spa_ringbuffer_write_update(&lib_sink->sample_ring,
                                (int32_t)(write_index + mono_frames * sizeof(float)));

    pw_stream_queue_buffer(lib_sink->stream, pwa_buffer);
    pw_loop_signal_event(lib_sink->sink_loop, lib_sink->data_ready_event);
}

static void main_thread_aux_loop_do_signal(void *userdata, int signal) {
    libmus_debug("start");
    struct libmus *lib = userdata;
    pw_loop_signal_event(lib->aux_loop, lib->quit_event);
    libmus_debug("end");
}

static void main_thread_aux_loop_do_quit(void *userdata, unsigned long signal) {
    libmus_debug("start");
    struct libmus *lib = userdata;
    pw_main_loop_quit(lib->main_loop);
    libmus_debug("end");
}

static void main_thread_sink_loop_do_quit(void *userdata, uint64_t _) {
    libmus_debug("start");
    struct libmus_sink *lib_sink = userdata;
    if (lib_sink->state == LIBMUS_SINK_STATE_TERMINATED) {
        return;
    }
    if (lib_sink->state == LIBMUS_SINK_STATE_CONNECTED) {
        lib_sink->state = LIBMUS_SINK_STATE_DISCONNECTED;
        if (lib_sink->on_disconnected != nullptr) {
            lib_sink->on_disconnected(lib_sink);
        }
    }
    pw_stream_destroy(lib_sink->stream);
    pw_loop_destroy_source(lib_sink->sink_loop, lib_sink->quit_event);
    lib_sink->state = LIBMUS_SINK_STATE_TERMINATED;
    if (lib_sink->on_terminated != nullptr) {
        libmus_debug("on_terminated callback");
        lib_sink->on_terminated(lib_sink);
    }
    auto lib = lib_sink->lib;
    {
        mtx_lock(&lib->sinks.lock);
        for (auto slot = &lib->sinks.head; *slot != nullptr; slot = &(*slot)->next) {
            if (*slot == &lib_sink->node) {
                *slot = lib_sink->node.next;
                break;
            }
        }
        mtx_unlock(&lib->sinks.lock);
    }
    libmus_debug("end");
}

static void main_thread_sink_loop_do_disconnected(void *userdata, uint64_t _) {
    libmus_debug("start");
    struct libmus_sink *lib_sink = userdata;
    if (lib_sink->state == LIBMUS_SINK_STATE_DISCONNECTED) {
        return;
    }
    lib_sink->state = LIBMUS_SINK_STATE_DISCONNECTED;
    if (lib_sink->on_disconnected != nullptr) {
        libmus_debug("on_disconnected callback");
        lib_sink->on_disconnected(lib_sink);
    }
    libmus_debug("end");
}

static void main_thread_sink_loop_do_data_ready(void *userdata, uint64_t _) {
    libmus_debug("start");
    struct libmus_sink *lib_sink = userdata;
    if (lib_sink->state != LIBMUS_SINK_STATE_CONNECTED) {
        return;
    }
    if (lib_sink->on_data_ready != nullptr) {
        libmus_debug("on_data_ready callback");
        lib_sink->on_data_ready(lib_sink);
    }
    libmus_debug("end");
}

static void main_thread_sink_loop_do_connected(void *userdata, uint64_t _) {
    libmus_debug("start");
    struct libmus_sink *lib_sink = userdata;
    if (lib_sink->state == LIBMUS_SINK_STATE_CONNECTED) {
        return;
    }
    lib_sink->state = LIBMUS_SINK_STATE_CONNECTED;
    if (lib_sink->on_connected != nullptr) {
        libmus_debug("on_connected callback");
        lib_sink->on_connected(lib_sink);
    }
    libmus_debug("end");
}

#define S_ARR_LEN(x) (sizeof(x) / sizeof((x)[0]))

int libmus_init(struct libmus *lib, int *argc, char **argv[]) {
    libmus_debug("start");
    pw_init(argc, argv);

    memset(lib, 0, sizeof(*lib));
    fprintf(stderr, "Init %p at %lu\n", lib, thrd_current());
    mtx_init(&lib->sinks.lock, mtx_plain);
    const auto main_loop = lib->main_loop = pw_main_loop_new(nullptr);
    const auto aux_loop = lib->aux_loop = pw_main_loop_get_loop(main_loop);
    pw_loop_add_signal(aux_loop, SIGINT, main_thread_aux_loop_do_signal, lib);
    pw_loop_add_signal(aux_loop, SIGTERM, main_thread_aux_loop_do_signal, lib);
    lib->quit_event = pw_loop_add_event(aux_loop, main_thread_aux_loop_do_quit, lib);
    libmus_debug("end");
    return 0;
}

int libmus_quit(struct libmus *lib) {
    libmus_debug("signal");
    // TODO: Quit every sink THEN quit myself
    pw_loop_signal_event(lib->aux_loop, lib->quit_event);
    return 0;
}

int libmus_run(struct libmus *lib) {
    libmus_debug("start");
    fprintf(stderr, "Running %p at %lu\n", lib, thrd_current());
    pw_main_loop_run(lib->main_loop);
    libmus_debug("end");
    return 0;
}

int libmus_make_sink(struct libmus *lib, struct libmus_sink *lib_sink, const libmus_sink_init init) {
    libmus_debug("start");
    spa_assert(init.sink_name != nullptr);
    memset(lib_sink, 0, sizeof(*lib_sink));
    lib_sink->lib = lib;
    const auto main_loop = lib->main_loop;
    const auto sink_loop = lib_sink->sink_loop = pw_main_loop_get_loop(main_loop);
    const auto ring = &lib_sink->sample_ring;
    lib_sink->stream_events = (struct pw_stream_events) {
            PW_VERSION_STREAM_EVENTS,
            .process = stream_worker_on_process,
            .param_changed = stream_worker_on_param_changed,
    };
    lib_sink->quit_event = pw_loop_add_event(sink_loop, main_thread_sink_loop_do_quit, lib_sink);
    lib_sink->disconnected_event = pw_loop_add_event(sink_loop, main_thread_sink_loop_do_disconnected, lib_sink);
    lib_sink->data_ready_event = pw_loop_add_event(sink_loop, main_thread_sink_loop_do_data_ready, lib_sink);
    lib_sink->connected_event = pw_loop_add_event(sink_loop, main_thread_sink_loop_do_connected, lib_sink);
    lib_sink->on_disconnected = init.on_disconnected;
    lib_sink->on_connected = init.on_connected;
    lib_sink->on_data_ready = init.on_data_ready;
    lib_sink->on_terminated = init.on_terminated;
    lib_sink->channels = init.channels;
    lib_sink->sampling_rate = init.sampling_rate;
    lib_sink->volume = init.volume;
    lib_sink->sample_ring_buffer_size = init.samples_ring_buffer_size;
    lib_sink->sample_ring_buffer = init.samples_ring_buffer;
    spa_ringbuffer_init(ring);

    const auto props = pw_properties_new(
            PW_KEY_MEDIA_TYPE, "Audio",
            PW_KEY_MEDIA_CATEGORY, "Capture",
            PW_KEY_MEDIA_ROLE, "Music",
            PW_KEY_STREAM_CAPTURE_SINK, "true",
            NULL);
    if (init.target != nullptr) {
        /* Set stream target if given */
        pw_properties_set(props, PW_KEY_TARGET_OBJECT, init.target);
    }
    /* uncomment if you want to capture from the sink monitor ports */
    // pw_properties_set(props, PW_KEY_STREAM_CAPTURE_SINK, "true");
    lib_sink->stream = pw_stream_new_simple(
            sink_loop,
            init.sink_name,
            props,
            &lib_sink->stream_events,
            lib_sink);
    fprintf(stderr, "Made %p at %lu\n", lib_sink->stream, thrd_current());
    fflush(stderr);
    {
        mtx_lock(&lib->sinks.lock);
        auto old_head = lib->sinks.head;
        lib_sink->node.next = old_head;
        lib->sinks.head = &lib_sink->node;
        mtx_unlock(&lib->sinks.lock);
    }
    libmus_debug("end");
    return 0;
}

const struct spa_pod *stream_connect_params[1];
static int8_t stream_connect_params_buffer[1024];

int libmus_sink_connect(struct libmus_sink *lib_sink) {
    libmus_debug("start");
    uint8_t buffer[4096];
    // Stream parameters
    auto builder = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
    const struct spa_pod *pod = spa_format_audio_raw_build(&builder, SPA_PARAM_EnumFormat,
                                            &SPA_AUDIO_INFO_RAW_INIT(
                                                    .format = SPA_AUDIO_FORMAT_F32,
                                                    .channels =  lib_sink->channels,
                                                    .rate =  lib_sink->sampling_rate ));

    fprintf(stderr, "Connecting to %p at thread %ld\n", lib_sink->stream, thrd_current());
    fflush(stderr);
    /* Now connect this stream. We ask that our process function is
     * called in a realtime thread. */
    if (pw_stream_connect(lib_sink->stream,
                      PW_DIRECTION_INPUT,
                      PW_ID_ANY,
                      PW_STREAM_FLAG_AUTOCONNECT |
                      PW_STREAM_FLAG_MAP_BUFFERS |
                      PW_STREAM_FLAG_RT_PROCESS,
                      &pod, 1) < 0) {
        libmus_debug("end error");
        return -1;
    }
    libmus_debug("end");
    return 0;
}


int libmus_sink_quit(struct libmus_sink *lib_sink) {
    libmus_debug("signal");
    pw_loop_signal_event(lib_sink->sink_loop, lib_sink->quit_event);
    return 0;
}

int libmus_destroy(struct libmus *lib) {
    libmus_debug("start");
    pw_main_loop_destroy(lib->main_loop);
    pw_deinit();
    libmus_debug("end");
    return 0;
}
