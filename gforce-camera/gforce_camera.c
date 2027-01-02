// GForceCamera: the camera gives way when the vehicle brakes, speeds up and turns. A VISE plugin for GTA VI 1.0.2.1.
//
// Once per picture the game makes its main viewport from the camera, with a single call. The target of that call is
// changed: the place is moved for the picture, then put back. The game's own camera never moves, so aiming and the right
// stick stay as they are. Whatever is there already (larp-more-better's field of view) is kept and called in turn.
//
// Where the call is, the layout of the camera's frame, the fix for hair and the hashes come from DriveView by its
// contributors (MIT); the idea and the feel from Menyoo by joeplenty (MIT). See licenses/.
//
// Everything is looked at before it is changed. In another build of the game nothing is done.
#include <windows.h>
#include <psapi.h>
#include <emmintrin.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "vise.h"
#include "vise_menu_ext.h"
#include "vicehook.h"
#include "motion.h"
#include "mods_page.h"

#define VERSION "1.2.1"
#define GAME_STAMP 0x6AF783D4u
#define GAME_SIZE 0x0B06D000u
#define RVA_CALL 0x04A24896ull
#define RVA_HAIR 0x003B073Bull        // vmovdqa xmm8,[rip+..]: hair is placed from the game's own camera
#define RVA_PLACE 0x0A02CF70ull       // .. which is here
#define AT_PLACE 0x30                 // in the camera's frame: x, y, z, and the square of the map they are counted in
// mov rcx,rsi; mov rdx,rdi; mov [rsi+870h],rax; call ....; vmovaps xmm6,[rsp+30h]
static const uint8_t BEFORE[13] = { 0x48, 0x89, 0xF1, 0x48, 0x89, 0xFA, 0x48, 0x89, 0x86, 0x70, 0x08, 0x00, 0x00 };
static const uint8_t AFTER[6] = { 0xC5, 0xF8, 0x28, 0x74, 0x24, 0x30 };
static const uint8_t HAIR[4] = { 0xC5, 0x79, 0x6F, 0x05 };

typedef uint64_t (*fn_view)(void *viewport, uint8_t *frame, uint64_t c, uint64_t d);

static const vise_host_api_v1 *g_host;
static HMODULE g_self;
static uintptr_t g_game;
static fn_view g_next;
static uint8_t *g_stub;                       // jmp [rip+2]; the address it goes to is at +8
static int32_t g_was;                         // the call's distance as it was found
static __m128i *g_shown;                      // the place shown, for hair; NULL: no room for it
static uint8_t g_hair_was[8];
static int g_hair_in;
static volatile LONG g_shown_known, g_inside, g_stop, g_whole, g_tried;
static vise_handle_t g_script;
static HANDLE g_thread;
static wchar_t g_ini[MAX_PATH];

// Settings: written by the worker, taken by the render thread when the number has changed.
static Settings g_set[2];
static volatile LONG g_set_at;
static volatile LONG g_enabled;

// From the script to the render thread: odd while it is being written.
static Pull g_pull;
static volatile LONG g_pull_n;
static volatile DWORD g_pull_time;
static volatile LONG g_state;                 // for the menu: VIEW_*
static volatile LONG g_pictures, g_far;       // for the log; g_far: the farthest move, in tenths of a millimetre

static void say(const char *fmt, ...)
{
    char t[400];
    va_list a;
    va_start(a, fmt);
    int n = snprintf(t, sizeof t, "GForceCamera: ");
    vsnprintf(t + n, sizeof t - n, fmt, a);
    va_end(a);
    if (g_host)
        g_host->log(g_host->ctx, VISE_LOG_INFO, (vise_str_view_t){ t, strlen(t) });
}

static int peek(uintptr_t at, void *to, size_t n)
{
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), (LPCVOID)at, to, n, &got) && got == n;
}

static float seconds(LARGE_INTEGER *last)
{
    static LARGE_INTEGER rate;
    LARGE_INTEGER now;
    if (!rate.QuadPart)
        QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&now);
    float dt = last->QuadPart ? (float)((double)(now.QuadPart - last->QuadPart) / (double)rate.QuadPart) : 0;
    *last = now;
    return dt;
}

// ---- on the game's render thread -------------------------------------------------------------------
static Pull pull_now(void)
{
    Pull p;
    for (int i = 0; i < 100; i++) {
        LONG n = InterlockedCompareExchange(&g_pull_n, 0, 0);
        memcpy(&p, (const void *)&g_pull, sizeof p);
        if (!(n & 1) && InterlockedCompareExchange(&g_pull_n, 0, 0) == n) {
            // scripts stand still in the pause menu and while loading
            if (!g_enabled || g_stop || GetTickCount() - g_pull_time > 500)
                break;
            return p;
        }
        YieldProcessor();
    }
    memset(&p, 0, sizeof p);
    return p;
}

static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// right, forward and up, each a row of four: is this the frame that is expected?
static int is_frame(const float *m)
{
    const float *r = m, *f = m + 4, *u = m + 8, *p = m + 12;
    return fabsf(dot3(r, r) - 1) < 0.02f && fabsf(dot3(f, f) - 1) < 0.02f && fabsf(dot3(u, u) - 1) < 0.02f &&
           fabsf(dot3(r, f)) < 0.02f && fabsf(dot3(r, u)) < 0.02f && fabsf(dot3(f, u)) < 0.02f && isfinite(p[0] + p[1] + p[2]);
}

static uint64_t view(void *viewport, uint8_t *frame, uint64_t c, uint64_t d)
{
    static Camera camera;
    static LARGE_INTEGER last;
    InterlockedIncrement(&g_inside);
    fn_view next = g_next;
    uint64_t r;
    float m[16], move[2];
    Pull p = pull_now();
    camera_step(&camera, &g_set[g_set_at & 1], &p, seconds(&last), move);
    g_pictures++;
    int moves = 0;
    if (frame) {
        memcpy(m, frame, sizeof m);
        moves = is_frame(m) && (move[0] != 0 || move[1] != 0);
    }
    if (moves) {
        float to[2] = { m[12] + move[0], m[13] + move[1] };
        memcpy(frame + AT_PLACE, to, sizeof to);
        LONG far_ = (LONG)(hypotf(move[0], move[1]) * 10000);
        if (far_ > g_far)
            g_far = far_;
    }
    if (frame && g_shown) {
        _mm_store_si128(g_shown, _mm_loadu_si128((const __m128i *)(frame + AT_PLACE)));
        g_shown_known = 1;
    }
    r = next(viewport, frame, c, d);
    if (moves)
        memcpy(frame + AT_PLACE, &m[12], 8);
    InterlockedDecrement(&g_inside);
    return r;
}

// ---- the call's target -----------------------------------------------------------------------------
static uintptr_t find_game(void)
{
    MEMORY_BASIC_INFORMATION mi;
    uintptr_t at = 0x10000;
    while (at < 0x7FFFFFFF0000ull && VirtualQuery((LPCVOID)at, &mi, sizeof mi) == sizeof mi) {
        uintptr_t base = (uintptr_t)mi.BaseAddress;
        at = base + mi.RegionSize;
        uint8_t h[0x400];
        uint32_t pe, stamp, size;
        if (mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || !peek(base, h, sizeof h) ||
            h[0] != 'M' || h[1] != 'Z')
            continue;
        memcpy(&pe, h + 0x3C, 4);
        if (pe > sizeof h - 84 || memcmp(h + pe, "PE\0\0", 4) != 0)
            continue;
        memcpy(&stamp, h + pe + 8, 4);
        memcpy(&size, h + pe + 24 + 56, 4);
        // Tequila Native maps the game with more behind it, and says so in the header
        if (stamp == GAME_STAMP && size >= GAME_SIZE)
            return base;
    }
    return 0;
}

static uint8_t *near_page(uintptr_t site)
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t g = si.dwAllocationGranularity;
    for (uintptr_t d = g; d < 0x70000000; d += g) {
        for (int up = 1; up >= 0; up--) {
            MEMORY_BASIC_INFORMATION mi;
            uintptr_t a = ((up ? site + d : site - d) / g) * g;
            if (VirtualQuery((void *)a, &mi, sizeof mi) && mi.State == MEM_FREE) {
                uint8_t *p = VirtualAlloc((void *)a, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
                if (p)
                    return p;
            }
        }
    }
    return NULL;
}

// The call's bytes are changed at once: the game may be running this very line.
static int retarget(int32_t from, int32_t to)
{
    uintptr_t at = g_game + RVA_CALL + 1, word = at & ~15ull;
    DWORD old, old2;
    if ((at & 15) > 12 || !VirtualProtect((void *)word, 16, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    unsigned __int128 was, now;
    int32_t is;
    memcpy(&was, (void *)word, 16);
    now = was;
    memcpy(&is, (uint8_t *)&was + (at & 15), 4);
    memcpy((uint8_t *)&now + (at & 15), &to, 4);
    int ok = is == from && __sync_bool_compare_and_swap((unsigned __int128 *)word, was, now);
    VirtualProtect((void *)word, 16, old, &old2);
    FlushInstructionCache(GetCurrentProcess(), (void *)word, 16);
    return ok;
}

static int32_t distance(uintptr_t target) { return (int32_t)(int64_t)(target - (g_game + RVA_CALL + 5)); }

static int hook_in(void)
{
    uint8_t is[24];
    if (!peek(g_game + RVA_CALL - 13, is, 24) || memcmp(is, BEFORE, 13) != 0 || is[13] != 0xE8 || memcmp(is + 18, AFTER, 6) != 0) {
        say("the game's camera code is not as expected: nothing is done");
        return 0;
    }
    memcpy(&g_was, is + 14, 4);
    g_next = (fn_view)(g_game + RVA_CALL + 5 + (int64_t)g_was);
    uint8_t *stub = near_page(g_game + RVA_CALL);
    if (!stub) {
        say("no memory near the game: nothing is done");
        return 0;
    }
    uint8_t *room = near_page(g_game + RVA_HAIR);
    if (room)
        g_shown = (__m128i *)(room + (RVA_PLACE & 0xFF));
    static const uint8_t JMP[8] = { 0xFF, 0x25, 0x02, 0, 0, 0, 0x90, 0x90 };
    uintptr_t to = (uintptr_t)&view;
    DWORD old;
    memcpy(stub, JMP, 8);
    memcpy(stub + 8, &to, 8);
    g_stub = stub;
    // stays writable: the address in it is put back to what was there when the plugin goes
    if (!VirtualProtect(stub, 4096, PAGE_EXECUTE_READWRITE, &old) || !retarget(g_was, distance((uintptr_t)stub))) {
        g_stub = NULL;
        say("the game's camera code could not be changed: nothing is done");
        return 0;
    }
    int64_t own = (int64_t)(uintptr_t)g_next - (int64_t)g_game;
    say("camera ready%s", own == 0x00874E80 ? "" : ", after another mod that was there first");
    return 1;
}

static void hair_write(const uint8_t want[8])
{
    void *at = (void *)(g_game + RVA_HAIR + 5);     // eight aligned bytes
    LONG64 v;
    DWORD old, old2;
    memcpy(&v, want, 8);
    if (!VirtualProtect(at, 8, PAGE_EXECUTE_READWRITE, &old))
        return;
    InterlockedExchange64((volatile LONG64 *)at, v);
    VirtualProtect(at, 8, old, &old2);
    FlushInstructionCache(GetCurrentProcess(), at, 8);
}

// Hair and beards are placed from the game's own camera, and would come loose from the head by as much as the picture
// moves. That line reads the place shown instead. Its new address ends with the same byte as the old one, so what changes
// lies within eight aligned bytes. Only once the place shown is known.
static void hair_in(void)
{
    uint8_t line[13];
    int32_t d;
    uintptr_t after = g_game + RVA_HAIR + 8;
    if (!peek(g_game + RVA_HAIR, line, sizeof line))
        return;
    memcpy(&d, line + 4, 4);
    int64_t to = (int64_t)((uintptr_t)g_shown - after);
    if (memcmp(line, HAIR, 4) != 0 || after + (int64_t)d != g_game + RVA_PLACE || !g_shown || to != (int32_t)to || (uint8_t)to != (uint8_t)d) {
        say("hair is left as it is (another mod there, or no room): it may come loose a little when the camera moves");
        return;
    }
    uint8_t want[8];
    memcpy(g_hair_was, line + 5, 8);
    memcpy(want, line + 5, 8);
    int32_t to32 = (int32_t)to;
    memcpy(want, (uint8_t *)&to32 + 1, 3);
    hair_write(want);
    g_hair_in = 1;
}

static void hook_out(void)
{
    if (g_hair_in)
        hair_write(g_hair_was);
    g_hair_in = 0;
    if (!g_stub)
        return;
    // Another mod may have kept the stub's address: it stays, and leads past this module.
    InterlockedExchange64((volatile LONG64 *)(g_stub + 8), (LONG64)(uintptr_t)g_next);
    retarget(distance((uintptr_t)g_stub), g_was);
    Sleep(60);
    for (int i = 0; i < 100 && g_inside; i++)
        Sleep(10);
    Sleep(20);
    g_stub = NULL;
}

// ---- the script: what the vehicle does ---------------------------------------------------------------
typedef struct { uint64_t hash; const char *name; int said; } Native;
static Native
    nPlayer = { 0x6471F11FF69D8A77, "PLAYER_PED_ID", 0 }, nInside = { 0xE2DA35F466854298, "IS_PED_IN_ANY_VEHICLE", 0 },
    nVehicle = { 0xE5D157829F6B52FE, "GET_VEHICLE_PED_IS_USING", 0 }, nExists = { 0xD1F0E9882BD42914, "DOES_ENTITY_EXIST", 0 },
    nClass = { 0xB9A1D69F41F0839E, "GET_VEHICLE_CLASS", 0 }, nForward = { 0xA44F6468DBED263F, "GET_ENTITY_FORWARD_VECTOR", 0 },
    nVelocity = { 0x95BE623A0D24F67E, "GET_ENTITY_SPEED_VECTOR", 0 }, nPause = { 0x720E1FEEB8C2F549, "_GET_PAUSE_STATE_FLAGS", 0 },
    nLoading = { 0x6F9A64F38E2B40A7, "GET_IS_LOADING_SCREEN_ACTIVE", 0 }, nSwitch = { 0xAD6886E212DF34E0, "IS_PLAYER_SWITCH_IN_PROGRESS", 0 },
    nCutscene = { 0x5729033625EDA6F2, "_IS_CUTSCENE_PLAYING", 0 }, nCamera = { 0xB7CB1BED799F158E, "IS_GAMEPLAY_CAM_RENDERING", 0 },
    nFirst = { 0xE391F2AC5DB3E2CB, "IS_FIRST_PERSON_CAMERA_ACTIVE", 0 }, nAim = { 0x46F61F889670BA90, "IS_AIM_CAM_ACTIVE", 0 };

static int call(Native *n, const uint64_t *args, int count, uint64_t r[4])
{
    vise_native_ctx_v1 c;
    memset(&c, 0, sizeof c);
    c.size = sizeof c;
    c.arg_count = (uint32_t)count;
    if (args)
        memcpy(c.args, args, (size_t)count * 8);
    int ok = g_host->invoke_native(g_host->ctx, n->hash, &c) == VISE_OK;
    memcpy(r, c.returns, 32);
    if (!ok && !n->said) {
        n->said = 1;
        say("the game's %s does not answer", n->name);
    }
    return ok;
}

// entity: two cells, or NULL. Then so many empty ones.
static int yes(Native *n, const uint64_t *entity, int blanks)
{
    uint64_t a[8] = { 0 }, r[4];
    if (entity)
        a[0] = entity[0], a[1] = entity[1];
    return call(n, a, (entity ? 2 : 0) + blanks, r) && (r[0] & 0xFF);
}

static int vec(Native *n, const uint64_t *entity, int blanks, float v[3])
{
    uint64_t a[4] = { entity[0], entity[1], 0, 0 }, r[4];
    if (!call(n, a, 2 + blanks, r))
        return 0;
    memcpy(v, r, 12);
    return 1;
}

// For the log: why the picture stays still in a vehicle, each reason once.
static void still(int which, const char *why)
{
    static int said;
    if (said & (1 << which))
        return;
    said |= 1 << which;
    say("in a vehicle, but the picture is left alone: %s (first person: %s)", why, yes(&nFirst, NULL, 3) ? "yes" : "no");
}

static Pull look(float dt, float *speed)
{
    static Meter meter;
    static uint64_t last[2];
    static int flies;
    Pull p;
    uint64_t r[4], car[2];
    memset(&p, 0, sizeof p);
    *speed = 0;
    if (yes(&nPause, NULL, 0) || yes(&nLoading, NULL, 0) || yes(&nSwitch, NULL, 0) || yes(&nCutscene, NULL, 0) || !call(&nPlayer, NULL, 0, r) ||
        !(r[0] | r[1]) || !yes(&nInside, r, 3))
        goto none;
    r[2] = 0;
    if (!call(&nVehicle, (uint64_t[3]){ r[0], r[1], 0 }, 3, r) || !(r[0] | r[1]) || !yes(&nExists, r, 0))
        goto none;
    memcpy(car, r, sizeof car);
    if (car[0] != last[0] || car[1] != last[1]) {
        memcpy(last, car, sizeof car);
        meter_forget(&meter);
        flies = call(&nClass, car, 2, r) && ((int)r[0] == 15 || (int)r[0] == 16);     // helicopters and planes: left alone
    }
    float f[3], v[3];
    if (flies || !vec(&nForward, car, 0, f) || !vec(&nVelocity, car, 1, v) || !meter_step(&meter, v, f, dt, &p))
        return p;
    *speed = dot3(f, v) * 3.6f;
    // Aiming needs the picture where the game has it; film cameras are not the player's.
    if (yes(&nAim, NULL, 0)) {
        still(0, "the game says you are aiming");
        return p;
    }
    if (!yes(&nCamera, NULL, 0) && !nCamera.said) {
        still(1, "the game's own camera is not the one shown");
        return p;
    }
    p.view = yes(&nFirst, NULL, 3) ? VIEW_FIRST : VIEW_THIRD;
    return p;
none:
    meter_forget(&meter);
    last[0] = last[1] = 0;
    return p;
}

static void VISE_CALL script(void *unused)
{
    (void)unused;
    LARGE_INTEGER last = { 0 };
    Pull held = { 0 };
    float gap = 1;
    int hair = 0, lines = 0, view_was = VIEW_NONE;
    DWORD told = 0;
    int ok = hook_in();
    g_tried = 1;
    if (!ok) {                                     // here and not at the start: mods that want the call unchanged were first
        while (g_mp.s && !g_stop && g_host->script_wait(g_host->ctx, 0) == VISE_OK && !g_stop)
            mods_page_script();                    // an update may be what it needs
        return;
    }
    while (!g_stop) {
        if (g_host->script_wait(g_host->ctx, 0) != VISE_OK || g_stop)
            break;
        mods_page_script();
        float dt = seconds(&last), speed;
        Pull p = look(dt, &speed);
        // A question may go unanswered for a moment; that is not getting out of the car.
        gap = p.view != VIEW_NONE ? 0 : gap + dt;
        if (p.view != VIEW_NONE)
            held = p;
        else if (gap < 0.15f)
            p = held;
        InterlockedIncrement(&g_pull_n);
        g_pull = p;
        g_pull_time = GetTickCount();
        InterlockedIncrement(&g_pull_n);
        g_state = p.view;
        if (!hair && g_shown_known)
            hair = 1, hair_in();
        if (p.view != view_was && p.view != VIEW_NONE && lines < 20)
            lines++, say("%s person in a vehicle", p.view == VIEW_FIRST ? "first" : "third");
        if (p.view != VIEW_NONE)
            view_was = p.view;
        // for the log, so that a report says what the camera did: a line at most every five seconds, while something happens
        if (g_enabled && fabsf(p.along) + fabsf(p.across) > 0.4f && GetTickCount() - told > 5000 && lines < 20) {
            told = GetTickCount();
            lines++;
            say("%.0f km/h, pull ahead %+.2f, to the right %+.2f; farthest move so far %.1f cm, pictures %ld", speed, p.along, p.across,
                g_far / 100.0, g_pictures);
        }
    }
}

// ---- settings ----------------------------------------------------------------------------------------
static const char DEFAULT_INI[] =
    "; GForceCamera - kamera cukne pri brzdeni, rozjezdu a v zatackach / the camera gives way when braking, speeding up, turning\r\n"
    "; Zmeny se nactou za behu, staci soubor ulozit. / Changes are read while the game runs.\r\n"
    "[GForceCamera]\r\n"
    "; 1 = zapnuto / on, 0 = vypnuto / off\r\n"
    "enabled = 1\r\n"
    "; nejvetsi posun v cm / the farthest move in cm: 0 - 45\r\n"
    "brake_cm = 18\r\n"
    "accel_cm = 12\r\n"
    "corner_cm = 8\r\n"
    "; plynulost v procentech / smoothness in percent: 30 (rychle / quick) - 300 (pomalu / slow)\r\n"
    "smooth = 100\r\n"
    "; z prvni a z treti osoby / in first and in third person\r\n"
    "first_person = 1\r\n"
    "third_person = 1\r\n"
    "; ve treti osobe tolikrat vic, v procentech / in third person this much more, in percent: 0 - 400\r\n"
    "third_strength = 200\r\n";

enum { ENABLED, BRAKE, SPEEDUP, CORNER, SMOOTH, FIRST, THIRD, THIRD_K, N_SET };
static const struct { const wchar_t *key; int def, lo, hi, step; const char *label, *help; } SET[N_SET] = {
    { L"enabled", 1, 0, 1, 1, "G-Force Camera", "The camera gives way when you brake, speed up and turn. Saved to GForceCamera.ini." },
    { L"brake_cm", 18, 0, 45, 1, "Braking (cm)", "How far you are thrown forward under hard braking. In first person never more than 24." },
    { L"accel_cm", 12, 0, 45, 1, "Acceleration (cm)", "How far you are pressed back at full throttle. In first person never more than 12: the seat is behind you." },
    { L"corner_cm", 8, 0, 45, 1, "Corners (cm)", "How far you are thrown to the outside of a corner." },
    { L"smooth", 100, 30, 300, 10, "Smoothness (%)", "Lower: quicker. Higher: slower and softer." },
    { L"first_person", 1, 0, 1, 1, "In First Person", "Move the camera in first person." },
    { L"third_person", 1, 0, 1, 1, "In Third Person", "Move the camera in third person." },
    { L"third_strength", 200, 0, 400, 25, "Third Person Strength (%)", "The camera is farther away there, so the same move is harder to see." },
};
#define IS_TOGGLE(i) ((i) == ENABLED || (i) == FIRST || (i) == THIRD)
// brake, accel, corner, smooth
#define N_PRE 3
static const struct { const char *label, *help; int v[4]; } PRE[N_PRE] = {
    { "Preset: Gentle", "10 / 7 / 4 cm, softer.", { 10, 7, 4, 130 } },
    { "Preset: Realistic", "18 / 12 / 8 cm.", { 18, 12, 8, 100 } },
    { "Preset: Strong", "32 / 22 / 16 cm, quicker.", { 32, 22, 16, 80 } },
};
static volatile LONG g_val[N_SET];
static volatile LONG g_show;                   // changed on the other page
static volatile LONG g_dirty, g_reset, g_preset;   // changed in the menu, not applied yet; put all back; 1 + which
static FILETIME g_seen;

static void apply(void)
{
    Settings s;
    s.brake = g_val[BRAKE] / 100.0f;
    s.accel = g_val[SPEEDUP] / 100.0f;
    s.corner = g_val[CORNER] / 100.0f;
    s.smooth = g_val[SMOOTH] / 100.0f;
    s.third = g_val[THIRD_K] / 100.0f;
    s.in_first = g_val[FIRST];
    s.in_third = g_val[THIRD];
    LONG at = g_set_at + 1;
    g_set[at & 1] = s;
    InterlockedExchange(&g_set_at, at);
    g_enabled = g_val[ENABLED];
}

static void tell_settings(void)
{
    say("%s, braking %ld cm, acceleration %ld, corners %ld, smoothness %ld%%, first person %s, third person %s %ld%%", g_val[ENABLED] ? "on" : "off",
        g_val[BRAKE], g_val[SPEEDUP], g_val[CORNER], g_val[SMOOTH], g_val[FIRST] ? "on" : "off", g_val[THIRD] ? "on" : "off", g_val[THIRD_K]);
}

static int stamp(FILETIME *t)
{
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW(g_ini, GetFileExInfoStandard, &fa))
        return 0;
    *t = fa.ftLastWriteTime;
    return 1;
}

// 1: the file was read (it is new, or was changed by hand)
static int read_settings(int first)
{
    FILETIME t = { 0, 0 };
    if (!stamp(&t)) {
        if (!first)
            return 0;
        HANDLE f = CreateFileW(g_ini, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
        DWORD n;
        if (f != INVALID_HANDLE_VALUE) {
            WriteFile(f, DEFAULT_INI, sizeof DEFAULT_INI - 1, &n, NULL);
            CloseHandle(f);
        }
        stamp(&t);
    } else if (!first && CompareFileTime(&t, &g_seen) == 0) {
        return 0;
    }
    g_seen = t;
    for (int i = 0; i < N_SET; i++) {
        int v = (int)GetPrivateProfileIntW(L"GForceCamera", SET[i].key, SET[i].def, g_ini);
        g_val[i] = v < SET[i].lo ? SET[i].lo : v > SET[i].hi ? SET[i].hi : v;
    }
    apply();
    tell_settings();
    return 1;
}

static void save_settings(void)
{
    int ok = 1;
    for (int i = 0; i < N_SET; i++) {
        wchar_t v[16];
        _snwprintf(v, 16, L" %ld", g_val[i]);
        ok &= WritePrivateProfileStringW(L"GForceCamera", SET[i].key, v, g_ini) != 0;
    }
    stamp(&g_seen);
    if (!ok)
        say("the settings could not be saved (error %lu)", GetLastError());
    tell_settings();
}

// ---- the page in VISE's menu -----------------------------------------------------------------------
#define PAGE "gforce_camera"
static HMODULE g_menu;                        // the vise-menu the page is in
static const vise_menu_ext_v1 *g_ext;
static vise_menu_ext_handle_t g_page, g_row[N_SET], g_more[N_PRE + 2];

static void VISE_CALL on_value(void *which, int32_t v)   // on the menu's thread: only note it
{
    int i = (int)(intptr_t)which;
    g_val[i] = v < SET[i].lo ? SET[i].lo : v > SET[i].hi ? SET[i].hi : v;
    InterlockedExchange(&g_dirty, 1);
}
static void VISE_CALL on_preset(void *which) { InterlockedExchange(&g_preset, 1 + (LONG)(intptr_t)which); }
static void VISE_CALL on_reset(void *u) { (void)u; InterlockedExchange(&g_reset, 1); }

// vise-menu.asi, or after a reload VISE's newest copy of it, vise-menu.<number>.<process>.asi. The
// module is held while it is used here; the caller lets it go.
static HMODULE hold_menu(void)
{
    static HMODULE all[2048];
    DWORD bytes = 0;
    HMODULE best = NULL;
    long best_n = -1;
    HMODULE vh = vicehook(g_host);
    if (vh) return vh;
    if (!EnumProcessModules(GetCurrentProcess(), all, sizeof all, &bytes))
        return NULL;
    for (DWORD i = 0; i < bytes / sizeof *all && i < 2048; i++) {
        wchar_t name[MAX_PATH];
        if (!GetModuleBaseNameW(GetCurrentProcess(), all[i], name, MAX_PATH) || _wcsnicmp(name, L"vise-menu.", 10) != 0)
            continue;
        long n = wcstol(name + 10, NULL, 10);    // "asi": 0
        if (n > best_n)
            best_n = n, best = all[i];
    }
    HMODULE held = NULL;
    return best && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)best, &held) ? held : NULL;
}

static void menu_show(void)
{
    if (!g_ext)
        return;
    for (int i = 0; i < N_SET; i++) {
        if (IS_TOGGLE(i))
            g_ext->set_toggle_state(g_row[i], g_val[i]);
        else
            g_ext->set_int(g_row[i], g_val[i]);
    }
}

static void menu_in(HMODULE m)
{
    const vise_menu_ext_v1 *e = menu_table(m);
    g_menu = m;                                  // asked once, also when it is too old
    g_ext = NULL;
    if (!e || e->abi_major != VISE_MENU_EXT_ABI_MAJOR || e->size < offsetof(vise_menu_ext_v1, run_row)) {
        say("this vise-menu has no number rows (VISE 1.2 is needed): settings in GForceCamera.ini only");
        return;
    }
    if (e->register_submenu(PAGE, "G-Force Camera", "The camera gives way when you brake, speed up and turn.", &g_page) != VISE_OK) {
        say("the page in %s was refused: settings in GForceCamera.ini only", MENU_NAME);
        return;
    }
    int ok = 1;
    for (int i = 0; i < N_SET; i++) {
        if (IS_TOGGLE(i))
            ok &= e->register_toggle(PAGE, SET[i].label, SET[i].help, g_val[i], on_value, (void *)(intptr_t)i, &g_row[i]) == VISE_OK;
        else
            ok &= e->register_int(PAGE, SET[i].label, SET[i].help, g_val[i], SET[i].lo, SET[i].hi, SET[i].step, on_value,
                                  (void *)(intptr_t)i, &g_row[i]) == VISE_OK;
    }
    for (int i = 0; i < N_PRE; i++)
        ok &= e->register_action(PAGE, PRE[i].label, PRE[i].help, on_preset, (void *)(intptr_t)i, &g_more[2 + i]) == VISE_OK;
    ok &= e->register_action(PAGE, "Reset Defaults", "Put all of these back to normal.", on_reset, NULL, &g_more[0]) == VISE_OK;
    ok &= e->register_info(PAGE, "Now", "not in a vehicle", &g_more[1]) == VISE_OK;
    g_ext = e;
    say(ok ? "settings are in %s" : "some rows were refused by %s", MENU_NAME);
}

static void menu_out(void)
{
    HMODULE m = hold_menu();
    if (m && m == g_menu && g_ext) {
        for (int i = 0; i < N_SET; i++)
            g_ext->unregister_item(g_row[i]);
        for (int i = 0; i < N_PRE + 2; i++)
            g_ext->unregister_item(g_more[i]);
        g_ext->unregister_submenu(g_page);
    }
    g_ext = NULL;
    g_menu = NULL;
    if (m)
        FreeLibrary(m);
}

static DWORD WINAPI worker(LPVOID unused)
{
    (void)unused;
    LONG told = -1;
    int unsaved = 0;                             // tenths of a second since the last change in the menu
    for (int n = 0; !g_stop; n++) {
        int fresh = 0;
        if (InterlockedExchange(&g_reset, 0)) {
            for (int i = 0; i < N_SET; i++)
                g_val[i] = SET[i].def;
            g_dirty = 1;
            fresh = 1;
        }
        LONG pre = InterlockedExchange(&g_preset, 0);
        if (pre) {
            for (int i = 0; i < 4; i++)
                g_val[BRAKE + i] = PRE[pre - 1].v[i];
            g_dirty = 1;
            fresh = 1;
        }
        fresh |= InterlockedExchange(&g_show, 0) != 0;
        if (InterlockedExchange(&g_dirty, 0)) {
            apply();                             // felt at once, saved when the player is done
            unsaved = 1;
        } else if (unsaved && ++unsaved > 10) {
            unsaved = 0;
            save_settings();
        }
        if (n % 10 == 0 && !unsaved)
            fresh |= read_settings(0);
        LONG now = !g_tried ? 7 : !g_stub ? 9 : !g_val[ENABLED] ? 8 : g_state;
        if (n % 10 == 5 || fresh) {
            HMODULE m = hold_menu();
            if (m != g_menu) {
                g_menu = NULL;                   // gone, and our page with it
                g_ext = NULL;
                told = -1;
                if (m)
                    menu_in(m);
            }
            if (g_ext && fresh)
                menu_show();
            if (g_ext && told != now)
                g_ext->set_info_text(g_more[1], now == 7 ? "waiting for the game" : now == 9 ? "not working, see VISE's log" : now == 8 ? "turned off" :
                                        now == VIEW_FIRST ? "first person" : now == VIEW_THIRD ? "third person" : "not in a vehicle");
            told = now;
            if (m)
                FreeLibrary(m);
        }
        if (n % 3 == 0)
            mods_page_tick();
        Sleep(100);
    }
    menu_out();                                  // no more changes from there
    if (InterlockedExchange(&g_dirty, 0) || unsaved)
        save_settings();
    return 0;
}

// ---- the tab in the pause menu -----------------------------------------------------------------------
// The switch, which of the presets the numbers are, then the rest of SET.
static const char *const FEEL[N_PRE + 1] = { "Custom", "Gentle", "Realistic", "Strong" };
static void tab_row(int i, mp_row *r)
{
    if (i == 1) {
        *r = (mp_row){ MP_CHOICE, "Feel", "Sets the four sliders below. Custom: they are your own.", NULL, FEEL, 0, N_PRE, 1, 2 };
        return;
    }
    i -= i > 1;
    *r = (mp_row){ IS_TOGGLE(i) ? MP_TOGGLE : MP_SLIDER, SET[i].label, SET[i].help, i == ENABLED ? "General" : i == BRAKE ? "Movement" : i == FIRST ? "Views" : NULL,
                   NULL, SET[i].lo, SET[i].hi, SET[i].step, SET[i].def };
}
static int tab_get(int i)
{
    if (i != 1)
        return g_val[i - (i > 1)];
    for (int p = 0; p < N_PRE; p++) {
        int same = 1;
        for (int k = 0; k < 4; k++)
            same &= g_val[BRAKE + k] == PRE[p].v[k];
        if (same)
            return p + 1;
    }
    return 0;
}
static void tab_set(int i, int v)
{
    if (i == 1) {
        for (int k = 0; k < 4 && v > 0 && v <= N_PRE; k++)
            g_val[BRAKE + k] = PRE[v - 1].v[k];
    } else {
        i -= i > 1;
        g_val[i] = v < SET[i].lo ? SET[i].lo : v > SET[i].hi ? SET[i].hi : v;
    }
    InterlockedExchange(&g_show, 1);
    InterlockedExchange(&g_dirty, 1);
}
static const mp_mod TAB = { .size = sizeof TAB, .version = MP_VERSION, .title = "G-Force", .order = 20, .rows = N_SET + 1, .row = tab_row, .get = tab_get, .set = tab_set,
                            .name = "G-Force Camera", .key = "gforce-camera", .ver = VERSION, .ini = g_ini };

// ---- VISE ------------------------------------------------------------------------------------------
VISE_PLUGIN_ENTRY(const vise_host_api_v1 *host, vise_plugin_info_v1 *info)
{
    if (!host || !info || host->abi_major != VISE_ABI_MAJOR || host->size < offsetof(vise_host_api_v1, register_hud))
        return VISE_ERR_ABI_MISMATCH;
    if (InterlockedExchange(&g_whole, 1))
        return VISE_ERR_ALREADY_REGISTERED;
    g_host = host;
    // beside VISE's plugins, also when this module runs from VISE's copy of it
    wchar_t exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(g_self, exe, MAX_PATH);
    if (!n || n >= MAX_PATH - 20)
        return VISE_ERR_INTERNAL;
    wchar_t *hot = wcsstr(exe, L"\\.vise-hot"), *cut = hot ? hot : wcsrchr(exe, L'\\');
    *cut = 0;
    _snwprintf(g_ini, MAX_PATH, L"%ls\\GForceCamera.ini", exe);
    read_settings(1);
    g_game = find_game();
    if (!g_game)
        say("this is not game build 1.0.2.1: nothing is done");
    else if (host->register_script(host->ctx, script, NULL, &g_script) != VISE_OK)
        say("VISE did not take the script: nothing is done");
    else {
        mods_page_join(host, &TAB);
        g_thread = CreateThread(NULL, 0, worker, NULL, 0, NULL);
        say(VERSION " loaded");
    }
    *info = (vise_plugin_info_v1){ sizeof *info, VISE_ABI_MAJOR, host->abi_minor < VISE_ABI_MINOR ? host->abi_minor : VISE_ABI_MINOR,
                                   { "GForceCamera", 12 }, { VERSION, sizeof VERSION - 1 }, { "davehornik", 10 } };
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1 *host)
{
    g_stop = 1;
    if (host && vise_handle_valid(g_script))
        host->unregister_script(host->ctx, g_script);
    if (g_thread) {
        WaitForSingleObject(g_thread, 3000);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    mods_page_leave();
    hook_out();
    say("stopped");
    g_host = NULL;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID r)
{
    (void)r;
    if (why == DLL_PROCESS_ATTACH) {
        g_self = self;
        DisableThreadLibraryCalls(self);
    }
    return TRUE;
}
