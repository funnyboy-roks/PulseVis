#include <math.h>
#include <stdio.h>
#include <assert.h>
#include <complex.h>
#include <stdlib.h>

#include <pulse/simple.h>
#include <pulse/error.h>

#include <raylib.h>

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
    return logf(creal(d)*creal(d) + cimag(d)*cimag(d));
}

#define BUFSZ 1024
#define BUF_COUNT 8

int16_t full_buf[BUF_COUNT][BUFSZ] = {0};
size_t full_buf_end = 0;

int16_t *get_next_buf(void) {
    int16_t *buf = full_buf[full_buf_end++];
    full_buf_end %= BUF_COUNT;
    return buf;
}

int main(void) {
    pa_simple *s;
    pa_sample_spec ss = {
        .format = PA_SAMPLE_S16NE,
        .channels = 1,
        .rate = 44100,
    };

    s = pa_simple_new(NULL, // Use the default server.
        "PulseVis",         // Our application's name.
        PA_STREAM_RECORD,
        NULL,               // Use the default device.
        "Music",            // Description of our stream.
        &ss,                // Our sample format.
        NULL,               // Use default channel map
        NULL,               // Use default buffering attributes.
        NULL                // Ignore error code.
    );

    int error;

    InitWindow(1024, 600, "pulsevis");
    double max = 0;
    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground(BLACK);

        int16_t *buf = get_next_buf();
        if (pa_simple_read(s, buf, BUFSZ, &error) < 0) {
            fprintf(stderr, __FILE__": pa_simple_read() failed: %s\n", pa_strerror(error));
            exit(1);
        }

        complex double out[BUFSZ*BUF_COUNT] = {0};
        fft((int16_t *)full_buf, BUFSZ*BUF_COUNT, 1, out);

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
