// The arithmetic alone: a made-up car brakes, speeds up, turns, crashes and is moved elsewhere.
#include <stdio.h>
#include "../motion.h"
static int bad;
#define OK(x) do { int r_ = !!(x); printf("%s %s\n", r_ ? "ok  " : "FAIL", #x); bad += !r_; } while (0)
static const Settings S = { 0.18f, 0.12f, 0.08f, 1, 2, 1, 1 };
typedef struct { Meter m; Camera c; float v[3], f[3], t; float mv[2]; } Car;
static void car(Car *k, float speed) { memset(k, 0, sizeof *k); k->f[1] = 1; k->v[1] = speed; }
static float jump, prev;
// along, across: what the car does, m/s2. Physics at 60 a second, pictures at hz.
static void drive(Car *k, const Settings *s, int view, float along, float across, float secs, float hz)
{
    float dt = 1 / hz; int n = (int)(secs * hz + 0.5f);
    for (int i = 0; i < n; i++) {
        float was = floorf(k->t * 60 + 0.001f); k->t += dt; float steps = floorf(k->t * 60 + 0.001f) - was;
        k->v[0] += across * steps / 60; k->v[1] += along * steps / 60;
        Pull p; if (!meter_step(&k->m, k->v, k->f, dt, &p)) p.view = VIEW_NONE; else p.view = view;
        camera_step(&k->c, s, &p, dt, k->mv);
        float d = fabsf(k->mv[1] - prev); prev = k->mv[1]; if (d > jump) jump = d;
    }
}
int main(void)
{
    Car k;
    car(&k, 20); drive(&k, &S, VIEW_FIRST, 0, 0, 2, 60); OK(k.mv[0] == 0 && k.mv[1] == 0);
    drive(&k, &S, VIEW_FIRST, 0.9f, 0.9f, 2, 60); OK(k.mv[0] == 0 && k.mv[1] == 0);          // cruising: still
    float full[3]; const float HZ[3] = { 30, 60, 240 };
    for (int i = 0; i < 3; i++) { car(&k, 40); drive(&k, &S, VIEW_FIRST, 0, 0, 0.5f, HZ[i]); drive(&k, &S, VIEW_FIRST, -10, 0, 0.3f, HZ[i]); float early = k.mv[1]; drive(&k, &S, VIEW_FIRST, -10, 0, 1.2f, HZ[i]); full[i] = k.mv[1]; printf("     braking at %3.0f pictures: %.3f m after 0.3 s, %.3f m held\n", HZ[i], early, full[i]); }
    OK(full[1] > 0.15f && full[1] <= 0.18f && fabsf(full[0] - full[1]) < 0.01f && fabsf(full[2] - full[1]) < 0.01f);   // forward, the same at any rate
    drive(&k, &S, VIEW_FIRST, 0, 0, 1.5f, 240); OK(fabsf(k.mv[1]) < 0.002f);                  // back again
    car(&k, 5); drive(&k, &S, VIEW_FIRST, 7, 0, 1.5f, 60); printf("     speeding up: %.3f m\n", k.mv[1]); OK(k.mv[1] < -0.08f && k.mv[1] >= -0.12f);
    car(&k, 20); drive(&k, &S, VIEW_FIRST, 0, 8, 1, 60); printf("     turning right: %.3f m\n", k.mv[0]); OK(k.mv[0] < -0.05f && k.mv[0] >= -0.08f && fabsf(k.mv[1]) < 0.001f);   // thrown to the left
    car(&k, 20); drive(&k, &S, VIEW_FIRST, 0, -8, 1, 60); OK(k.mv[0] > 0.05f);
    car(&k, -10); drive(&k, &S, VIEW_FIRST, 8, 0, 1, 60); OK(k.mv[1] < -0.05f);               // braking in reverse: thrown back
    car(&k, 40); drive(&k, &S, VIEW_THIRD, -10, 0, 1.5f, 60); OK(fabsf(k.mv[1] - 2 * full[1]) < 0.01f);
    prev = k.mv[1]; jump = 0; drive(&k, &S, VIEW_NONE, -10, 0, 1.5f, 60); printf("     letting go: biggest step %.4f m\n", jump); OK(jump < 0.045f && k.mv[1] == 0);
    Settings off = S; off.in_third = 0; car(&k, 40); drive(&k, &off, VIEW_THIRD, -10, 0, 1, 60); OK(k.mv[1] == 0); drive(&k, &off, VIEW_FIRST, -10, 0, 0.5f, 60); OK(k.mv[1] > 0.1f);
    car(&k, 40); drive(&k, &S, VIEW_FIRST, 0, 0, 0.5f, 60); k.v[1] = 0; prev = 0; jump = 0; drive(&k, &S, VIEW_FIRST, 0, 0, 0.3f, 60); printf("     crash at 144 km/h: biggest step %.4f m\n", jump); OK(jump < 0.03f && k.mv[1] <= 0.1801f);
    car(&k, 60); drive(&k, &S, VIEW_FIRST, 0, 0, 0.5f, 60); k.v[1] = 0; prev = 0; jump = 0; drive(&k, &S, VIEW_FIRST, 0, 0, 0.3f, 60); OK(jump == 0);   // moved elsewhere
    car(&k, 40); drive(&k, &S, VIEW_FIRST, -10, 0, 0.5f, 60); float y = k.v[1]; k.v[1] = NAN; drive(&k, &S, VIEW_FIRST, 0, 0, 0.2f, 60); OK(isfinite(k.mv[1])); k.v[1] = y; drive(&k, &S, VIEW_FIRST, -10, 0, 1, 60); OK(k.mv[1] > 0.12f);
    k.f[1] = 0.01f; k.f[2] = 1; drive(&k, &S, VIEW_FIRST, -10, 0, 1.5f, 60); OK(k.mv[1] == 0);   // on its nose
    Settings slow = S; slow.smooth = 3; car(&k, 40); drive(&k, &S, VIEW_FIRST, -10, 0, 0.3f, 60); float q = k.mv[1]; car(&k, 40); drive(&k, &slow, VIEW_FIRST, -10, 0, 0.3f, 60); OK(k.mv[1] < 0.6f * q);
    Settings strong = { 0.32f, 0.22f, 0.16f, 0.8f, 2, 1, 1 };                                  // Strong, and the farthest the slider goes: never into the seat
    car(&k, 5); drive(&k, &strong, VIEW_FIRST, 9, 0, 2, 60); printf("     strong, speeding up: %.3f m\n", k.mv[1]); OK(k.mv[1] < -0.10f && k.mv[1] >= -0.1201f);
    strong.accel = 0.45f; car(&k, 5); drive(&k, &strong, VIEW_FIRST, 14, 0, 2, 60); OK(k.mv[1] >= -0.1201f);
    strong.accel = 0.22f; car(&k, 5); drive(&k, &strong, VIEW_THIRD, 9, 0, 2, 60); OK(k.mv[1] < -0.40f);   // third person as before
    car(&k, 40); drive(&k, &strong, VIEW_FIRST, -10, 0, 1.5f, 60); printf("     strong, braking: %.3f m\n", k.mv[1]); OK(k.mv[1] > 0.20f && k.mv[1] <= 0.2401f);   // held back a little
    car(&k, 40); drive(&k, &strong, VIEW_THIRD, -10, 0, 1.5f, 60); OK(k.mv[1] > 0.56f);          // third person as before
    printf("%d failed\n", bad); return bad != 0;
}
