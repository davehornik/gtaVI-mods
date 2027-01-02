// How the vehicle speeds up -> where the camera goes. No Windows, no game: tested on its own.
//
// The idea and the feel (dead zone, critically damped spring) follow the "Vehicle Braking & Accel Camera Shift" of
// joeplenty's Menyoo (MIT). Corners are added here.
#pragma once
#include <math.h>
#include <string.h>

typedef struct {
    float brake, accel, corner;   // the farthest the camera goes, metres
    float smooth;                 // 1 = normal, 2 = twice as slow
    float third;                  // third person: times this
    int in_first, in_third;
} Settings;

// The seat is right behind the eyes: farther back than this, first person looks through the headrest.
#define SEAT 0.12f
// And forward: past this the dashboard comes too close for comfort.
#define DASH 0.24f

enum { VIEW_NONE, VIEW_FIRST, VIEW_THIRD };

// What the script says, once per tick.
typedef struct {
    float along, across;          // the pull, -1..1: + is forward (braking), + is to the right (turning left)
    float ahead[2], right[2];     // where the vehicle points, level with the ground
    int view;
} Pull;

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// ---- script thread: speed -> pull
typedef struct { float v[3], sum[2], time; int have; } Meter;

static void meter_forget(Meter *m) { memset(m, 0, sizeof *m); }

// Small changes are nothing, and past them it grows from zero: the camera never twitches while cruising.
static float beyond(float a, float full)
{
    const float still = 1.2f;
    float x = clampf((fabsf(a) - still) / (full - still), 0, 1);
    return copysignf(x * (1.5f - 0.5f * x * x), a);      // softly into the end
}

// forward: the vehicle's, any slope. 0: nothing sensible can be said now.
static int meter_step(Meter *m, const float vel[3], const float forward[3], float dt, Pull *out)
{
    out->along = out->across = 0;
    float len = sqrtf(forward[0] * forward[0] + forward[1] * forward[1]);
    float sum = vel[0] + vel[1] + vel[2];
    if (!isfinite(sum) || !isfinite(len) || len < 0.3f) {  // standing on its nose, or not a number
        meter_forget(m);
        return 0;
    }
    out->ahead[0] = forward[0] / len;
    out->ahead[1] = forward[1] / len;
    out->right[0] = out->ahead[1];
    out->right[1] = -out->ahead[0];
    if (!(dt > 0) || dt > 0.25f || !m->have) {
        meter_forget(m);
        memcpy(m->v, vel, sizeof m->v);
        m->have = 1;
        m->time = 0.09f;
        return 1;
    }
    float d[2] = { vel[0] - m->v[0], vel[1] - m->v[1] };
    memcpy(m->v, vel, sizeof m->v);
    if (hypotf(d[0], d[1]) > 40) {                         // put somewhere else, not driven there
        m->sum[0] = m->sum[1] = 0;
        return 1;
    }
    // What changed and the time it took are added up over the last tenth of a second. The game's physics do not step with
    // the picture, so the speed may stand still for one tick and change twice as much in the next.
    float keep = expf(-dt / 0.09f), most = 35 * fmaxf(dt, 1 / 30.0f), size = hypotf(d[0], d[1]);
    float cut = size > most ? most / size : 1;         // a crash: hard, not endless
    m->sum[0] = m->sum[0] * keep + d[0] * cut;
    m->sum[1] = m->sum[1] * keep + d[1] * cut;
    m->time = m->time * keep + dt;
    float a[2] = { m->sum[0] / m->time, m->sum[1] / m->time };
    // Whoever sits inside is thrown the other way.
    float along = a[0] * out->ahead[0] + a[1] * out->ahead[1], across = a[0] * out->right[0] + a[1] * out->right[1];
    out->along = -beyond(along, along < 0 ? 11.0f : 9.0f);
    out->across = -beyond(across, 11.0f);
    return 1;
}

// ---- render thread: pull -> place
typedef struct { float at, speed; } Spring;
typedef struct { Spring along, across; float even; int view; float ahead[2], right[2]; } Camera;

// Critically damped, solved exactly: the same at 30 and at 240 pictures per second, and it never overshoots.
static void spring_step(Spring *s, float target, float omega, float dt)
{
    float x = s->at - target, c = s->speed + omega * x, e = expf(-omega * dt);
    s->at = target + (x + c * dt) * e;
    s->speed = (c - omega * (x + c * dt)) * e;
    if (target == 0 && fabsf(s->at) < 0.0005f && fabsf(s->speed) < 0.002f)
        s->at = s->speed = 0;
}

// dt: since the last picture. now: what the script said, view VIEW_NONE to let go. move: metres, east and north.
static void camera_step(Camera *c, const Settings *s, const Pull *now, float dt, float move[2])
{
    move[0] = move[1] = 0;
    // Pictures never come quite evenly. Timed by their average, the movement does not tremble.
    if (dt > 0 && dt < 0.25f)
        c->even = c->even <= 0 ? dt : c->even + (clampf(dt, c->even * 0.5f, c->even * 2) - c->even) * (1 - expf(-dt / 0.25f));
    dt = clampf(c->even, 0, 0.1f);
    float omega = 9.5f / clampf(s->smooth, 0.25f, 4);
    if (now->view != VIEW_NONE) {
        c->view = now->view;               // the last one counts while the camera goes back
        memcpy(c->ahead, now->ahead, sizeof c->ahead);
        memcpy(c->right, now->right, sizeof c->right);
        spring_step(&c->along, now->along, omega, dt);
        spring_step(&c->across, now->across, omega, dt);
    } else {
        spring_step(&c->along, 0, 9.5f, dt);
        spring_step(&c->across, 0, 9.5f, dt);
    }
    if (!isfinite(c->along.at + c->along.speed + c->across.at + c->across.speed))
        memset(&c->along, 0, sizeof c->along), memset(&c->across, 0, sizeof c->across);
    if (c->view == VIEW_NONE || !(c->view == VIEW_FIRST ? s->in_first : s->in_third))
        return;
    float k = c->view == VIEW_THIRD ? s->third : 1;
    int first = c->view == VIEW_FIRST;
    float back = first ? fminf(s->accel, SEAT) : s->accel, front = first ? fminf(s->brake, DASH) : s->brake;
    float along = c->along.at * (c->along.at > 0 ? front : back) * k, across = c->across.at * s->corner * k;
    for (int i = 0; i < 2; i++)
        move[i] = clampf(c->ahead[i] * along + c->right[i] * across, -2, 2);
}
