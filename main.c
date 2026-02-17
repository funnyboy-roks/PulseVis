#include <math.h>
#include <stdio.h>
#include <assert.h>
#include <complex.h>
#include <stdlib.h>

#include <raylib.h>

#include <pulse/simple.h>
#include <pulse/error.h>


#define BUFSZ 1024

// calculate the reverse number of each integer n against the maximum number N
int reverse(int N, int n) {
    int p = 0;
    for (int j = 1; j <= log2(N); j++) {
        if (n & (1 << (int)(log2(N) - j)))
            p |= 1 << (j - 1);
    }
    return p;
}

// arrange the vector elements by ordering them by reverse order
void sort(complex double f1[], int N) {
    complex double f2[BUFSZ];
    for(int i = 0; i < N; i++) f2[i] = f1[reverse(N, i)];
    for(int j = 0; j < N; j++) f1[j] = f2[j];
}

complex double polar(double r, double theta) {
    return r * cos(theta) + r * sin(theta) * I;
}

void transform(complex double f[], int N) {
    sort(f, N);
    complex double W[N / 2];
    W[1] = polar(1., -2. * M_PI / N);
    W[0] = 1;
    for (int i = 2; i < N / 2; i++)
        W[i] = pow(W[1], i);
    int n = 1;
    int a = N / 2;
    for (int j = 0; j < log2(N); j++) {
        for (int i = 0; i < N; i++) {
            if(!(i & n)) {
                /*ad ogni step di raddoppiamento di n, vengono utilizzati gli indici */
                /*'i' presi alternativamente a gruppetti di n, una volta si e una no.*/
                complex double temp = f[i];
                complex double Temp = W[(i * a) % (n * a)] * f[i + n];
                f[i] = temp + Temp;
                f[i + n] = temp - Temp;
            }
        }
        n *= 2;
        a = a / 2;
    }
}

void FFT(complex double f[], int N, double d) {
    transform(f, N);
    for(int i = 0; i < N; i++)
        f[i] *= d; // multiply the vector by step so as to have the actual transformed vector
}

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
void fft(int16_t x[], size_t n, size_t s, int16_t out[]) {
    if (n == 1) {
        out[0] = x[0];
    } else {
        fft(x, n/2, 2*s, out);
        fft(x+s, n/2, 2*s, &out[n/2]);
        for (size_t k = 0; k < n/2; ++k) {
            int16_t p = out[k];
            int16_t q = (int16_t)(cexp(-2 * M_PI * I / (n * k)) * (double)out[k + n/2]);
            out[k] = p + q;
            out[k + n/2] = p - q;
        }
    }
}

int main(void) {
    printf("Hello, World!\n");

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

    int16_t buf[BUFSZ];
    int error;

    InitWindow(1024, 600, "pulsevis");
    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground(BLACK);

        if (pa_simple_read(s, buf, sizeof(buf), &error) < 0) {
            fprintf(stderr, __FILE__": pa_simple_read() failed: %s\n", pa_strerror(error));
            exit(1);
        }

        // for (size_t i = 0; i < BUFSZ; ++i) {
        //     buf[i] = (int16_t)(500*sin((double)i / (double)BUFSZ * 2*M_PI) * 10000);
        // }

        // complex double buf2[BUFSZ];

        // for (size_t i = 0; i < BUFSZ; ++i) {
        //     buf2[i] = buf[i];
        // }

        int16_t out[BUFSZ];
        fft(buf, BUFSZ, 1, out);

        int16_t max = -INFINITY;
        int16_t min = INFINITY;
        for (size_t i = 0; i < BUFSZ; ++i) {
            int16_t x = abs(out[i]);
            max = max > x ? max : x;
            min = min < x ? min : x;
        }

        for (size_t i = 0; i < BUFSZ; ++i) {
            double x = abs(out[i]);
            double y = ((x - min) / (max - min)) * 200;
            DrawRectangle(i, 300 - y/2, 1, y, RED);
        }
        EndDrawing();
    }
}
