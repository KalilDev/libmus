#include "libmus/music.h"
#include "libmus_flutter/libmus_flutter.h"
#include <sys/time.h>
#include <alloca.h>
#include <stdio.h>
#include <threads.h>


// static const struct note drop_d_bass_notes[2] = NOTE_RANGE(NOTE(6.0f, 3), NOTE(7.0f, 4));

// unsigned long delta_ms(struct timeval t1, struct timeval t2) {
//     time_t sec = t2.tv_sec - t1.tv_sec;
//     suseconds_t usec = t2.tv_usec - t1.tv_usec;

//     if (usec < 0) {
//         usec += 1000000;
//         sec -= 1;
//     }

//     return (unsigned long)(sec * 1000UL + usec / 1000UL);
// }

int main(int argc, char **argv) {
    // auto lib = libmus_flutter_create(&argc, &argv);
    // auto fft = libmus_flutter_create_fft_sink(
    //         lib,
    //         44100,
    //         22050,
    //         drop_d_bass_notes[0].note,
    //         drop_d_bass_notes[0].octave,
    //         drop_d_bass_notes[1].note,
    //         drop_d_bass_notes[1].octave
    // );
    // auto samples_begin = libmus_fft_sink_flutter_sample_begin(fft);
    // auto samples_end = libmus_fft_sink_flutter_sample_end(fft);
    // auto available = libmus_fft_sink_flutter_get_notes(fft);
    // auto notes = available.notes;
    // auto note_count = available.count;
    // const float *prev_sample = nullptr;

    // struct timeval tv_last;
    // gettimeofday(&tv_last, NULL);
    // printf("Starting\nNow!\n");
    // while (true) {
    //     auto curr_sample = libmus_fft_sink_flutter_sample(fft);
    //     if (curr_sample == prev_sample || curr_sample == nullptr) {
    //         thrd_sleep(&(const struct timespec) {.tv_sec = 0, .tv_nsec = 1000000}, nullptr);
    //         continue;
    //     }
    //     struct timeval tv_curr;
    //     gettimeofday(&tv_curr, NULL);
    //     printf("\033[H"
    //             "\033[2J"
    //            "\r");

    //     printf("Samples took %ldms\n[", delta_ms(tv_last, tv_curr));
    //     for (auto i = 0; i < note_count / 4; i++) {
    //         printf("%s(%.2f, %.1f)", i == 0 ? "" : ", ", notes[i * 4], curr_sample[i * 4]);
    //     }
    //     printf("]\n");
    //     fflush(stdout);
    //     prev_sample = curr_sample;
    //     tv_last = tv_curr;
    // }

    // exit:;
    // libmus_flutter_destroy_fft_sink(fft);
    // libmus_flutter_destroy(lib);
    return 0;
}