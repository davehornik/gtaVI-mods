// The sound of the radio -> what the hands should feel. No Windows, no game: tested on its own.
#pragma once
#include <math.h>
#include <string.h>
#define FRAME 256
#define RATE 48000.0f

typedef struct {
    float strength;   // 0..2, 1 = normal
    float punch;      // 0 = follows the bass evenly .. 2 = only the hits
    float low, high;  // the band, Hz
    float floor;      // Hz: what is deeper is felt at this frequency; 0 = off, the bass as it is
    float duck;       // 0 = never steps back .. 1 = fully, when the game itself shakes the pad
} Settings;

typedef struct {
    float hp, lp1, lp2, hp_in;
    float fast, slow;     // the level now, and the loudest level of the last seconds
    float gate, ducked;   // smoothed on/off, smoothed stepping back
    double lo[4][2], hi[4][2], phase;   // the split at the floor, and the tone that stands in for the deep part
    float deep, was, since, wave, real;   // how loud the deep part is, the length of its wave in samples, 1 = it is at the floor already
} Dsp;

#define PEAK 0.25f        // the usual hit at strength 1, before the player's own haptics gain
#define CEIL 0.60f
#define QUIET 0.0006f     // bass below this is no music

// Four second order filters in a row: a 48 dB/octave split (Linkwitz-Riley) whose halves add up again.
typedef struct { double b0[2], b1[2], a1[2], a2[2]; } Split;
static Split split_at(float hz, int high)
{
    static const double Q[2] = { 0.541196100146197, 1.306562964876377 };
    Split f;
    double w = 6.283185307179586 * hz / RATE, c = cos(w), k = high ? 1 + c : 1 - c;
    for (int i = 0; i < 2; i++) {
        double q = sin(w) / (2 * Q[i]), a0 = 1 + q;
        f.b0[i] = k / 2 / a0;
        f.b1[i] = (high ? -k : k) / a0;
        f.a1[i] = -2 * c / a0;
        f.a2[i] = (1 - q) / a0;
    }
    return f;
}
static double split(const Split *f, double z[4][2], double x)
{
    for (int i = 0; i < 4; i++) {
        int j = i & 1;
        double y = f->b0[j] * x + z[i][0];
        z[i][0] = f->b1[j] * x - f->a1[j] * y + z[i][1];
        z[i][1] = f->b0[j] * x - f->a2[j] * y;
        x = y;
    }
    return x;
}

static float coef(float seconds) { return 1.0f - expf(-1.0f / (seconds * RATE)); }

// One block of the radio (mono) into one block for the pad.
static void dsp_block(Dsp *d, const Settings *s, const float *in, float *out, int on)
{
    const float kl = 1.0f - expf(-6.2831853f * s->high / RATE), kh = 1.0f - expf(-6.2831853f * s->low / RATE);
    const float fa = coef(0.003f), fr = coef(0.070f), sa = coef(0.030f), sr = coef(4.0f), g = coef(0.040f), ra = coef(0.020f);
    const int lift = s->floor > 0;
    Split below, above;
    const double turn = 6.283185307179586 * s->floor / RATE;
    if (lift) {
        below = split_at(s->floor, 0);
        above = split_at(s->floor, 1);
    } else if (d->phase != 0) {   // turned off: start clean the next time
        memset(d->lo, 0, sizeof d->lo);
        memset(d->hi, 0, sizeof d->hi);
        d->phase = d->deep = d->was = d->since = d->wave = d->real = 0;
    }
    for (int i = 0; i < FRAME; i++) {
        float x = in[i];
        if (!(x > -8.0f && x < 8.0f))   // NaN too
            x = 0;
        d->lp1 += kl * (x - d->lp1);
        d->lp2 += kl * (d->lp1 - d->lp2);
        d->hp += kh * (d->lp2 - d->hp);
        float b = d->lp2 - d->hp;
        if (lift) {   // the pad is weak at the deepest notes: keep their loudness, move them up to the floor
            float deep = (float)split(&below, d->lo, b), al = fabsf(deep);
            d->deep += (al > d->deep ? fa : fr) * (al - d->deep);
            d->since += 1;
            if (d->was <= 0 && deep > 0) {   // a wave begins
                d->wave = d->since;
                d->since = 0;
            }
            d->was = deep;
            // A note just under the floor stays itself: two tones so close would beat against each other.
            float pitch = d->wave > 0 ? RATE / d->wave / s->floor : 0;
            pitch = pitch > (d->real > 0.5f ? 0.80f : 0.84f) ? 1.0f : 0.0f;   // one or the other, never half of each
            d->real += ra * (pitch - d->real);
            d->phase += turn;
            if (d->phase > 6.283185307179586) d->phase -= 6.283185307179586;
            b = (float)split(&above, d->hi, b) + d->real * deep + (1 - d->real) * d->deep * (float)sin(d->phase);
        }
        float a = fabsf(b);
        d->fast += (a > d->fast ? fa : fr) * (a - d->fast);
        d->slow += (d->fast > d->slow ? sa : sr) * (d->fast - d->slow);
        d->gate += g * ((on ? 1.0f : 0.0f) - d->gate);
        float y = 0;
        if (d->slow > QUIET) {
            float rel = d->fast / d->slow;
            if (rel > 1) rel = 1;
            y = b / d->slow * powf(rel, s->punch) * PEAK * s->strength * d->gate;
            float lim = CEIL * tanhf(y / CEIL);
            y = lim;
        }
        out[i] = y;
    }
    if (d->fast < 1e-12f) d->fast = 0;
    if (d->slow < 1e-12f) d->slow = 0;
    if (d->deep < 1e-12f) d->deep = 0;
}

// Adds the block to what the game has for the pad; steps back while the game's own is strong.
static void dsp_mix(Dsp *d, const Settings *s, const float *block, float *left, float *right)
{
    float p = 0;
    for (int i = 0; i < FRAME; i++) {
        float a = fabsf(left[i]), b = fabsf(right[i]);
        if (a > p && a < 100) p = a;
        if (b > p && b < 100) p = b;
    }
    float r = p / 0.05f, want = s->duck * (r * r / (1 + r * r)), from = d->ducked;
    d->ducked += (want > from ? 0.7f : 0.02f) * (want - from);   // at once, and back in about 0.3 s
    for (int i = 0; i < FRAME; i++) {
        float k = 1.0f - (from + (d->ducked - from) * (float)(i + 1) / FRAME);
        left[i] += block[i] * k;
        if (right != left)
            right[i] += block[i] * k;
    }
}
