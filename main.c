#include <math.h>
#include <pulse/stream.h>
#include <stdio.h>
#include <assert.h>
#include <complex.h>
#include <stdlib.h>
#include <pthread.h>
#include <pulse/pulseaudio.h>
#include <pulse/error.h>
#include <raylib.h>
#include <string.h>

#define PA_ERROR(expr) do {                                                               \
    int ret = (expr);                                                                     \
    if (ret != 0) {                                                                       \
        fprintf(stderr, __FILE__":%d: "#expr" failed: %s\n", __LINE__, pa_strerror(ret)); \
        exit(1);                                                                          \
    }                                                                                     \
} while(0)

// https://en.wikipedia.org/wiki/Cooley%E2%80%93Tukey_FFT_algorithm#Pseudocode
//
// X0,...,N−1 ← ditfft2(x, N, s):             DFT of (x0, xs, x2s, ..., x(N-1)s):
//     if N = 1 then
//         X0 ← x0                                     trivial size-1 DFT base case
//     else
//         X0,...,N/2−1 ← ditfft2(x, N/2, 2s)             DFT of (x0, x2s, x4s, ..., x(N-2)s)
//         XN/2,...,N−1 ← ditfft2(x+s, N/2, 2s)           DFT of (xs, xs+2s, xs+4s, ..., x(N-1)s)
//         for k = 0 to (N/2)-1 do                      combine DFTs of two halves:
//             p ← Xk
//             q ← exp(−2πi/N k) Xk+N/2
//             Xk ← p + q 
//             Xk+N/2 ← p − q
//         end for
//     end if
void fft(int16_t x[], size_t n, size_t s, complex double out[]) {
    if (n == 1) {
        out[0] = (double)x[0];
    } else {
        fft(x, n/2, 2*s, out);
        fft(x+s, n/2, 2*s, &out[n/2]);
        for (size_t k = 0; k < n/2; ++k) {
            complex double p = out[k];
            complex double q = cexp(-2. * M_PI * I / n * k) * out[k + n/2];
            out[k] = p + q;
            out[k + n/2] = p - q;
        }
    }
}

double amp(complex double d) {
    return logf(fabs(creal(d)));
}

#define BUFSZ (8*1024)

int16_t full_buf[BUFSZ] = {0};
size_t full_buf_end = 0;

void add_buf(const void *data, size_t nbytes) {
    assert(nbytes%sizeof(full_buf[0]) == 0);
    size_t nitems = nbytes/sizeof(full_buf[0]);

    if (full_buf_end + nitems > BUFSZ) {
        size_t n_end = BUFSZ - full_buf_end;
        mempcpy((void *)&full_buf[full_buf_end], data, n_end*sizeof(full_buf[0]));
        nbytes -= n_end*sizeof(full_buf[0]);
        mempcpy((void *)full_buf, &data[n_end*sizeof(full_buf[0])], nbytes);
    } else {
        mempcpy((void *)&full_buf[full_buf_end], data, nbytes);
    }
    full_buf_end += nitems;
    full_buf_end %= BUFSZ;

    // memmove(full_buf, ((void *)&full_buf) + nbytes, (BUFSZ-nitems)*sizeof(full_buf[0]));
    // memcpy(&full_buf[BUFSZ-nitems], data, nbytes);
}

static void source_info_callback(pa_context *c, const pa_source_info *i, int eol, void *userdata) {
    if (eol) return; // End of list.
    printf("Source Name: %s\n", i->name);
}

static void stream_state_callback(pa_stream *s, void *userdata) {
    switch (pa_stream_get_state(s)) {
        case PA_STREAM_READY:
            break;
        case PA_STREAM_FAILED:
        case PA_STREAM_TERMINATED:
            printf("Stream failed or terminated.\n");
            exit(1);
        default:
            break;
    }
}

void stream_read_cb(pa_stream *stream, size_t nbytes, void *userdata) {
    const void *data;
    size_t len;
    PA_ERROR(pa_stream_peek(stream, &data, &len));
    add_buf(data, len);
    PA_ERROR(pa_stream_drop(stream));
}

static void context_state_callback(pa_context *c, void *userdata) {
    switch (pa_context_get_state(c)) {
        case PA_CONTEXT_READY:
            // Request source information when ready
            pa_context_get_source_info_list(c, source_info_callback, NULL);

            pa_sample_spec ss = {
                .format = PA_SAMPLE_S16NE,
                .channels = 1,
                .rate = 44100,
            };
            pa_stream *stream = pa_stream_new(c, "Audio Visualiser", &ss, NULL);
            pa_stream_set_state_callback(stream, stream_state_callback, NULL);
            pa_stream_set_read_callback(stream, stream_read_cb, NULL);

            pa_buffer_attr buf_attr = {
                .maxlength = 1024,
                .fragsize = (uint32_t)-1,
            };
            PA_ERROR(pa_stream_connect_record(stream, NULL, &buf_attr, 0));
            break;
        case PA_CONTEXT_FAILED:
        case PA_CONTEXT_TERMINATED:
            printf("Context failed or terminated.\n");
            exit(1);
        default:
            break;
    }
}

void *pa_thread(void *_unused) {
    int ret;
    pa_mainloop *loop = pa_mainloop_new();
    pa_mainloop_api *api = pa_mainloop_get_api(loop);
    pa_context *context = pa_context_new(api, "SourceListExample");

    PA_ERROR(pa_context_connect(context, NULL, PA_CONTEXT_NOAUTOSPAWN, NULL));
    pa_context_set_state_callback(context, context_state_callback, NULL);


    // Start the main loop
    PA_ERROR(pa_mainloop_run(loop, NULL));

    // Cleanup
    pa_context_unref(context);
    pa_mainloop_free(loop);

    return NULL;
}

int main(void) {
    pthread_t thread;
    pthread_create(&thread, NULL, pa_thread, NULL);

    SetConfigFlags(FLAG_WINDOW_UNDECORATED);
    InitWindow(1024, 600, "pulsevis");
    double max = 0;
    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground(GetColor(0x191919ff));

        complex double out[BUFSZ] = {0};
        fft((int16_t *)full_buf, BUFSZ, 1, out);

        for (size_t i = 0; i < BUFSZ; ++i) {
            double x = amp(out[i]);
            max = fmax(x, max);
        }

        int width = GetRenderWidth();
        int height = GetRenderHeight();
        for (double x = 1; x < width; x *= 1.01) {
            double next = x * 1.01;
            size_t i = (x-1)/(double)width * BUFSZ*.5;
            double a = fmax(amp(out[i]), .1);
            double y = (a / max) * height*.75;
            DrawRectangle((x-1), (double)height/2 - y/2, fmax(ceil(next - x), 1), y, RED);
        }
        EndDrawing();
    }
}
