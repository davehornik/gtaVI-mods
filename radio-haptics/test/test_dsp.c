// The sound part alone: what the deep bass setting does to single notes and to a recording.
#include <stdio.h>
#include <stdlib.h>
#include "../dsp.h"
static int bad;
#define OK(x) do { int r_ = !!(x); printf("%s %s\n", r_ ? "ok  " : "FAIL", #x); bad += !r_; } while (0)
#define N (200 * 6)
static float out[N * FRAME];
static void run(const Settings *s, const float *in) { static Dsp d; memset(&d, 0, sizeof d); for (int i = 0; i < N; i++) dsp_block(&d, s, in + i * FRAME, out + i * FRAME, 1); }
// strength of one frequency in the last seconds
static double at(double hz) { double c = 0, s = 0; int a = N * FRAME / 2, n = N * FRAME - a; for (int i = 0; i < n; i++) { double w = 6.283185307179586 * hz * i / RATE; c += out[a + i] * cos(w); s += out[a + i] * sin(w); } return 2 * sqrt(c * c + s * s) / n; }
static float peak(void) { float p = 0; for (int i = 0; i < N * FRAME; i++) { if (!(fabsf(out[i]) < 9)) return 99; if (fabsf(out[i]) > p) p = fabsf(out[i]); } return p; }
static float in[N * FRAME];
static void tone(double hz, double hz2) { for (int i = 0; i < N * FRAME; i++) in[i] = (float)(0.2 * sin(6.283185307179586 * hz * i / RATE) + (hz2 ? 0.2 * sin(6.283185307179586 * hz2 * i / RATE) : 0)); }
int main(int argc, char **argv)
{
    Settings off = { 1, 1, 30, 110, 0, 0.8f }, on = off; on.floor = 60;
    const double f[] = { 25, 30, 35, 40, 50, 60, 80, 100 };
    for (int i = 0; i < 8; i++) {
        tone(f[i], 0); run(&off, in); double a = at(f[i]); run(&on, in); double b = at(f[i]), c = at(60);
        printf("     %3.0f Hz: off %.3f | floor 60: itself %.3f, at 60 Hz %.3f, peak %.3f\n", f[i], a, b, c, peak());
        if (f[i] <= 40) OK(c > 0.6 * a && b < 0.35 * a);
        if (f[i] >= 80) OK(b > 0.7 * a);
        OK(peak() < 0.6f);
    }
    // a steady note must stay steady: the loudness of 50 ms pieces, the weakest against the strongest
    for (int fl = 50; fl <= 60; fl += 10) { Settings t = on; t.floor = (float)fl; double worst = 1; int wf = 0;
        for (int hz = 25; hz <= 100; hz++) { tone(hz, 0); run(&t, in); double lo = 1e9, hi = 0; for (int i = N / 2; i + 10 < N; i++) { double e = 0; for (int k = 0; k < 2400; k++) e += out[i * FRAME + k] * out[i * FRAME + k]; if (e < lo) lo = e; if (e > hi) hi = e; } double q = sqrt(lo / hi); if (getenv("ALL")) printf("%d:%.2f ", hz, q); if (q < worst) worst = q, wf = hz; }
        printf("     floor %d: least steady note %d Hz, %.2f\n", fl, wf, worst); OK(worst > 0.6); }
    tone(35, 90); run(&on, in); printf("     35 + 90 Hz: 35 %.3f, 60 %.3f, 90 %.3f\n", at(35), at(60), at(90)); OK(at(60) > 2 * at(35) && at(90) > 0.05);
    memset(in, 0, sizeof in); run(&on, in); OK(peak() == 0);
    // turned on and off while playing: no jump, and off is the same as never
    tone(40, 0); static Dsp d; static float was; float jump = 0;
    for (int i = 0; i < N; i++) { dsp_block(&d, i / 100 % 2 ? &on : &off, in + i * FRAME, out, 1); if (i > 20) for (int k = 0; k < FRAME; k++) { float j = fabsf(out[k] - was); if (j > jump) jump = j; was = out[k]; } was = out[FRAME - 1]; }
    printf("     biggest step while switching: %.3f\n", jump); OK(jump < 0.3f);
    if (argc > 1) {   // the recording, and the same with the old code
        FILE *q = fopen(argv[1], "rb"); int n = (int)fread(in, 1024, N, q); fclose(q); for (int i = n; i < N; i++) memset(in + i * FRAME, 0, 1024);
        run(&on, in); printf("     recording, floor 60: peak %.3f\n", peak()); OK(peak() > 0.12f && peak() < 0.6f);
        run(&off, in); unsigned h = 2166136261u; for (size_t i = 0; i < sizeof out; i++) h = (h ^ ((unsigned char *)out)[i]) * 16777619u; printf("     off: %08x\n", h);
    }
    printf("%d failed\n", bad); return bad != 0;
}
