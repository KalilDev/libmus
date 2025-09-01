#pragma once

#include <spa/param/audio/format-utils.h>
#include <spa/utils/ringbuffer.h>

#include <pipewire/pipewire.h>
#include <threads.h>
#include <stdatomic.h>

#undef LIBMUS_DEBUG

#ifdef LIBMUS_DEBUG

#define libmus_debug(...) \
    do {                        \
        fprintf(stderr, "libmus_debug [%s:%u] (%s): ", __FILE__, __LINE__, __func__); \
        fprintf(stderr, __VA_ARGS__); \
        fprintf(stderr, "\n");      \
        fflush(stderr);           \
    } while (0)
#else
#define libmus_debug(...) (void)(0)
#endif

struct libmus_sink_list {
    struct libmus_sink_intrusive_list *head;
    mtx_t lock;
};
struct libmus_sink_intrusive_list {
    struct libmus_sink_intrusive_list *next;
    struct libmus_sink_list *list;
};

struct libmus {
    struct libmus_sink_list sinks;
    struct pw_main_loop *main_loop;
    struct pw_loop *aux_loop;
    struct spa_source *quit_event;
};

enum libmus_sink_state {
    LIBMUS_SINK_STATE_UNINITIALIZED = -1,
    LIBMUS_SINK_STATE_DISCONNECTED = 0,
    LIBMUS_SINK_STATE_CONNECTED = 1,
    LIBMUS_SINK_STATE_TERMINATED = 2,
};

struct libmus_sink {
    union {
        struct libmus_sink_intrusive_list node;
        struct {
            struct libmus_sink_intrusive_list *_;
            struct libmus *lib;
        };
    };

    struct pw_loop *sink_loop;
    struct pw_stream *stream;

    struct spa_audio_info format;
    struct pw_stream_events stream_events;
    struct spa_source *quit_event;

    struct spa_source *connected_event;
    struct spa_source *data_ready_event;
    struct spa_source *disconnected_event;

    void (*on_connected)(struct libmus_sink *lib_sink);
    void (*on_data_ready)(struct libmus_sink *lib_sink);
    void (*on_terminated)(struct libmus_sink *lib_sink);
    void (*on_disconnected)(struct libmus_sink *lib_sink);

    enum libmus_sink_state state;

    float volume;
    uint32_t channels;
    uint32_t sampling_rate;

    struct spa_ringbuffer sample_ring;
    size_t sample_ring_buffer_size;
    float *sample_ring_buffer;
};
typedef struct libmus_sink_init {
    const char *sink_name;
    const char *target;
    uint32_t channels;
    uint32_t sampling_rate;
    float volume;

    float *samples_ring_buffer;
    size_t samples_ring_buffer_size;

    void (*on_connected)(struct libmus_sink *lib_sink);
    void (*on_data_ready)(struct libmus_sink *lib_sink);
    void (*on_terminated)(struct libmus_sink *lib_sink);
    void (*on_disconnected)(struct libmus_sink *lib_sink);
} libmus_sink_init;

int libmus_init(struct libmus *lib, int *argc, char **argv[]);
int libmus_quit(struct libmus *lib);
int libmus_run(struct libmus *lib);
int libmus_destroy(struct libmus *lib);

int libmus_make_sink(struct libmus *lib, struct libmus_sink *lib_sink, libmus_sink_init init);
int libmus_sink_connect(struct libmus_sink *lib_sink);

int libmus_sink_quit(struct libmus_sink *lib_sink);