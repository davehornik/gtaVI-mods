// Loads the built plugin into a made-up game (same addresses, a car that drives) and looks at the pictures it gets.
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "../vise.h"
#include "../vise_menu_ext.h"
static int bad; static char logs[65536];
#define OK(x) do { int r_ = !!(x); printf("%s %s\n", r_ ? "ok  " : "FAIL", #x); bad += !r_; } while (0)
typedef struct { char label[64]; int kind, v, lo, hi, step; void *fn, *user; char text[64]; } Row;
static Row *R; static Row *row(const char *l) { for (int i = 1; i < 32; i++) if (R[i].kind && strstr(R[i].label, l)) return &R[i]; static Row none; return &none; }
static void press(const char *l, int v) { Row *r = row(l); r->v = v; if (r->fn) ((vise_menu_int_fn)r->fn)(r->user, v); }
static void act(const char *l) { Row *r = row(l); if (r->fn) ((vise_menu_action_fn)r->fn)(r->user); }
static uint8_t *G;
#define CALL 0x04A24896
#define HAIRL 0x003B073B
// ---- VISE
static void VISE_CALL log_(void *x, vise_log_level_t l, vise_str_view_t m) { strncat(logs, m.data, m.len); strcat(logs, "\n"); }
static void *mainf, *fib; static vise_script_fn sfn; static int sdone;
static void WINAPI fibmain(void *u) { sfn(u); sdone = 1; for (;;) SwitchToFiber(mainf); }
static vise_status_t VISE_CALL reg(void *c, vise_script_fn f, void *u, vise_handle_t *h) { sfn = f; sdone = 0; fib = CreateFiber(0, fibmain, u); memset(h, 1, sizeof *h); return VISE_OK; }
static vise_status_t VISE_CALL unreg(void *c, vise_handle_t h) { DeleteFiber(fib); fib = NULL; return VISE_OK; }
static vise_status_t VISE_CALL wait_(void *c, double ms) { SwitchToFiber(mainf); return VISE_OK; }
// ---- the car
static float vel[3], fwd[3] = { 0, 1, 0 }; static int in_car, first, aim, pause_, cam = 1, cls = 1, deaf; static uint64_t car[2] = { 7, 8 };
static vise_status_t VISE_CALL native(void *c, uint64_t h, vise_native_ctx_v1 *x)
{
    if (x->size != sizeof *x) return VISE_ERR_INTERNAL;
    uint64_t *r = x->returns; int ent = x->args[0] == car[0] && x->args[1] == car[1], ped = x->args[0] == 5 && x->args[1] == 6;
    switch (h) {
    case 0x6471F11FF69D8A77: r[0] = 5; r[1] = 6; break;
    case 0xE2DA35F466854298: if (!ped) bad++; r[0] = in_car; break;
    case 0xE5D157829F6B52FE: if (!ped) bad++; r[0] = car[0]; r[1] = car[1]; break;
    case 0xD1F0E9882BD42914: r[0] = ent; break;
    case 0xB9A1D69F41F0839E: r[0] = cls; break;
    case 0xA44F6468DBED263F: if (deaf) return VISE_ERR_INTERNAL; memcpy(r, fwd, 12); break;
    case 0x95BE623A0D24F67E: memcpy(r, vel, 12); break;
    case 0x720E1FEEB8C2F549: r[0] = pause_; break;
    case 0xB7CB1BED799F158E: r[0] = cam; break;
    case 0xE391F2AC5DB3E2CB: r[0] = first; break;
    case 0x46F61F889670BA90: r[0] = aim; break;
    case 0x6F9A64F38E2B40A7: case 0xAD6886E212DF34E0: case 0x5729033625EDA6F2: r[0] = 0; break;
    default: bad++; printf("FAIL unknown native %llx\n", h);
    }
    return VISE_OK;
}
// ---- the picture
static uint8_t viewport[0x1000]; static __declspec(align(16)) float frame[32]; static float seen[32]; static int calls, args_ok = 1;
static uint64_t make(void *v, uint8_t *f, uint64_t c, uint64_t d) { calls++; memcpy(seen, f, sizeof seen); if (v != viewport || c != 33 || d != 44) args_ok = 0; return 77; }
static uint64_t other_calls; static uint64_t other(void *v, uint8_t *f, uint64_t c, uint64_t d) { other_calls++; return make(v, f, c, d); }
typedef uint64_t (*pic_t)(void *, void *, uint64_t, uint64_t); static pic_t pic;
static float dx, dy; static int whole = 1, script_off, hair_ok = 1;
static void picture(void)
{
    float keep[32]; memcpy(keep, frame, sizeof keep); calls = 0;
    if (pic(viewport, frame, 33, 44) != 0) {} if (calls != 1 || memcmp(keep, frame, sizeof keep)) whole = 0;
    dx = seen[12] - frame[12]; dy = seen[13] - frame[13];
    float s[32]; memcpy(s, seen, sizeof s); s[12] = frame[12]; s[13] = frame[13]; if (memcmp(s, frame, sizeof s)) whole = 0;      // only x and y differ
    int32_t d; memcpy(&d, G + HAIRL + 4, 4); float *h = (float *)(G + HAIRL + 8 + d);
    if (h != (float *)(G + 0x0A02CF70) && memcmp(h, seen + 12, 16)) hair_ok = 0;
}
static double now_(void) { LARGE_INTEGER a, q; QueryPerformanceFrequency(&q); QueryPerformanceCounter(&a); return (double)a.QuadPart / q.QuadPart; }
static float maxstep;
static void drive(float ax, float ay, double secs)
{
    double t0 = now_(), t = t0, n; float px = dx, py = dy; maxstep = 0;
    while (t - t0 < secs) {
        Sleep(8); n = now_(); vel[0] += ax * (float)(n - t); vel[1] += ay * (float)(n - t); t = n;
        if (!script_off && fib && !sdone) SwitchToFiber(fib);
        picture(); float s = hypotf(dx - px, dy - py); if (s > maxstep) maxstep = s; px = dx; py = dy;
    }
}
static vise_host_api_v1 host; static vise_plugin_info_v1 info; static HMODULE m; static vise_plugin_shutdown_fn down;
static int load(void) { m = LoadLibraryA("GForceCamera.asi"); vise_plugin_entry_fn init = (void *)GetProcAddress(m, "vise_plugin_init"); down = (void *)GetProcAddress(m, "vise_plugin_shutdown"); return init(&host, &info); }
static void unload(void) { down(&host); FreeLibrary(m); }
static LONG CALLBACK crash(EXCEPTION_POINTERS *e)
{
    if (e->ExceptionRecord->ExceptionCode != 0xC0000005) return EXCEPTION_CONTINUE_SEARCH;
    HMODULE h = NULL; char n[MAX_PATH] = "?"; void *a = e->ExceptionRecord->ExceptionAddress; GetModuleHandleExA(6, a, &h); if (h) GetModuleFileNameA(h, n, MAX_PATH);
    printf("CRASH at %s+0x%llx (game+0x%llx), touching %llx\n---log\n%s", n, (uint8_t *)a - (uint8_t *)h, (uint8_t *)a - G, (unsigned long long)e->ExceptionRecord->ExceptionInformation[1], logs);
    uint64_t *sp = (uint64_t *)e->ContextRecord->Rsp; for (int i = 0; i < 60; i++) { h = NULL; if (sp[i] > 0x10000 && GetModuleHandleExA(6, (void *)sp[i], &h) && h) { GetModuleFileNameA(h, n, MAX_PATH); printf("  %s+0x%llx\n", strrchr(n, '\\') + 1, sp[i] - (uint64_t)h); } }
    ExitProcess(3);
}
// "vicehook": the plugin is run by ViceHook instead of VISE
static int vh; static int *vh_wrong; static HMODULE (*vh_owner)(void);
static HMODULE menu_dll(vise_host_api_v1 *host)
{
    vh = strstr(GetCommandLineA(), "vicehook") != NULL; if (!vh) return LoadLibraryA("vise-menu.asi");
    HMODULE m = LoadLibraryA("ViceHook.dll"); *(void **)GetProcAddress(m, "sink") = (void *)host->log; host->log = (void *)GetProcAddress(m, "host_log");
    vh_wrong = (int *)GetProcAddress(m, "wrong"); vh_owner = (void *)GetProcAddress(m, "page_owner"); return m;
}
int main(void)
{
    AddVectoredExceptionHandler(1, crash);
    char ini[MAX_PATH]; GetModuleFileNameA(NULL, ini, MAX_PATH); strcpy(strrchr(ini, '\\') + 1, "GForceCamera.ini"); DeleteFileA(ini);
    setvbuf(stdout, NULL, _IONBF, 0); timeBeginPeriod(1); mainf = ConvertThreadToFiber(NULL);
    host.size = sizeof host; host.abi_major = 1; host.abi_minor = 11; host.log = log_; host.register_script = reg; host.unregister_script = unreg; host.script_wait = wait_; host.invoke_native = native;
    OK(load() == VISE_OK && strstr(logs, "not game build")); unload(); logs[0] = 0;
    G = VirtualAlloc(NULL, 0x0B06D000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); uint32_t pe = 0x80, st = 0x6AF783D4, sz = strstr(GetCommandLineA(), "native") ? 0x0B3A0000 : 0x0B06D000;   // Tequila Native says more
    memcpy(G, "MZ", 2); memcpy(G + 0x3C, &pe, 4); memcpy(G + pe, "PE\0\0", 4); memcpy(G + pe + 8, &st, 4); memcpy(G + pe + 80, &sz, 4);
    static const uint8_t site[] = { 0x48,0x89,0xF1,0x48,0x89,0xFA,0x48,0x89,0x86,0x70,8,0,0, 0xE8,0,0,0,0, 0xC5,0xF8,0x28,0x74,0x24,0x30, 0x48,0x83,0xC4,0x48,0x5F,0x5E,0xC3 };
    static const uint8_t in[] = { 0x56,0x57,0x48,0x83,0xEC,0x48,0xC5,0xF8,0x29,0x74,0x24,0x30,0x48,0x89,0xCE,0x48,0x89,0xD7,0xFF,0x25,0,0,0,0 };
    static const uint8_t j[] = { 0xFF,0x25,0,0,0,0 }; void *t;
    memcpy(G + CALL - 13, site, sizeof site); int32_t d = 0x00874E80 - (CALL + 5); memcpy(G + CALL + 1, &d, 4);
    memcpy(G + 0x1000, in, sizeof in); t = G + CALL - 13; memcpy(G + 0x1000 + sizeof in, &t, 8); memcpy(G + 0x874E80, j, 6); t = make; memcpy(G + 0x874E86, &t, 8);
    static const uint8_t hl[] = { 0xC5,0x79,0x6F,5 }; memcpy(G + HAIRL, hl, 4); d = 0x0A02CF70 - (HAIRL + 8); memcpy(G + HAIRL + 4, &d, 4); memset(G + HAIRL + 8, 0x90, 8);
    pic = (pic_t)(G + 0x1000); frame[0] = frame[5] = frame[10] = 1; frame[12] = 10; frame[13] = 20; frame[14] = 3; frame[15] = 1234; frame[20] = 50;
    uint8_t site0[32], hair0[16]; memcpy(site0, G + CALL - 13, 32); memcpy(hair0, G + HAIRL, 16);

    G[CALL + 6] ^= 1; OK(load() == VISE_OK); SwitchToFiber(fib); OK(sdone && strstr(logs, "not as expected")); G[CALL + 6] ^= 1; OK(!memcmp(site0, G + CALL - 13, 32)); unload(); logs[0] = 0;   // another build's code

    HMODULE menu = menu_dll(&host); R = (Row *)GetProcAddress(menu, "rows"); int *live = (int *)GetProcAddress(menu, "live"), *pages = (int *)GetProcAddress(menu, "pages");
    OK(load() == VISE_OK); drive(0, 0, 0.3); OK(strstr(logs, "camera ready\n") && memcmp(site0, G + CALL - 13, 32) && memcmp(hair0, G + HAIRL, 16)); OK(dx == 0 && dy == 0);
    in_car = first = 1; vel[1] = 40; drive(0, 0, 0.5); OK(dx == 0 && dy == 0);
    drive(0, -10, 1.2); printf("     first person, braking: %+.3f, biggest step %.4f\n", dy, maxstep); OK(dy > 0.15f && dy < 0.181f && fabsf(dx) < 0.003f && maxstep < 0.02f);
    drive(0, 0, 1); OK(fabsf(dy) < 0.004f); drive(0, 7, 1.2); printf("     speeding up: %+.3f\n", dy); OK(dy < -0.08f && dy > -0.121f);
    drive(0, 0, 0.8); drive(-8, 0, 1); printf("     turning left: %+.3f\n", dx); OK(dx > 0.05f && dx < 0.081f);
    vel[0] = 0; vel[1] = 60; drive(0, 0, 0.6); aim = 1; drive(0, -10, 1); OK(dy == 0); aim = 0; cam = 0; drive(0, -10, 0.5); OK(dy == 0); cam = 1;
    first = 0; vel[1] = 40; drive(0, 0, 0.6); drive(0, -10, 1.2); printf("     third person: %+.3f\n", dy); OK(dy > 0.3f && dy < 0.361f);
    script_off = 1; drive(0, 0, 0.3); OK(dy > 0.3f); drive(0, 0, 1.5); OK(dy == 0); script_off = 0;         // the pause menu
    vel[1] = 40; drive(0, 0, 0.5); drive(0, -10, 0.8); deaf = 1; drive(0, -10, 0.1); OK(dy > 0.25f); drive(0, -10, 1.5); OK(dy == 0); deaf = 0;
    cls = 16; car[0] = 9; vel[1] = 40; drive(0, 0, 0.3); drive(0, -10, 0.8); OK(dy == 0); cls = 1; car[0] = 7; OK(strstr(logs, "third person in") && strstr(logs, "first person in")); OK(strstr(logs, "you are aiming") && strstr(logs, "not the one shown"));
    frame[0] = 3; vel[1] = 40; drive(0, 0, 0.3); drive(0, -10, 0.8); OK(dy == 0); frame[0] = 1; frame[13] = 20;                  // not a camera: hands off
    // the menu
    if (vh) { OK(strstr(logs, "settings are in ViceMenu, Plugins")); OK(vh_owner() == m); }
    OK(*pages == 1 && *live == 8 + 3 + 2 && row("Braking")->v == 18 && !strcmp(row("Now")->text, "third person"));
    act("Strong"); drive(0, 0, 0.3); OK(row("Braking")->v == 32 && row("Smoothness")->v == 80); press("In Third", 0); drive(0, 0, 1.6);
    OK(GetPrivateProfileIntA("GForceCamera", "brake_cm", 0, ini) == 32 && GetPrivateProfileIntA("GForceCamera", "third_person", 9, ini) == 0);
    vel[1] = 40; drive(0, 0, 0.3); drive(0, -10, 0.8); OK(dy == 0); first = 1; drive(0, -10, 0.8); printf("     strong: %+.3f\n", dy); OK(dy > 0.20f && dy < 0.241f);
    press("G-Force Camera", 0); { double t0 = now_(); drive(0, -10, 1.6); OK(dy == 0); while (strcmp(row("Now")->text, "turned off") && now_() - t0 < 5) drive(0, 0, 0.05); printf("     the menu says so after %.2f s\n", now_() - t0); OK(now_() - t0 < 3); }
    act("Reset"); drive(0, 0, 0.3); OK(row("Braking")->v == 18 && row("G-Force")->v == 1 && row("In Third")->v == 1);
    WritePrivateProfileStringA("GForceCamera", "brake_cm", "900", ini); drive(0, 0, 2.6); WritePrivateProfileStringA("GForceCamera", "brake_cm", "999", ini); drive(0, 0, 1.4); OK(row("Braking")->v == 45);   // by hand, too much
    vel[1] = 40; drive(0, 0, 0.3); drive(0, -10, 0.5); unload(); OK(!memcmp(site0, G + CALL - 13, 32) && !memcmp(hair0, G + HAIRL, 16) && *live == 0 && *pages == 0); picture(); OK(dy == 0);
    // another mod was there first; and one that comes later and keeps our address
    uint8_t *o = G + 0x2000; memcpy(o, j, 6); t = other; memcpy(o + 6, &t, 8); d = 0x2000 - (CALL + 5); memcpy(G + CALL + 1, &d, 4); logs[0] = 0; DeleteFileA(ini);
    OK(load() == VISE_OK); vel[1] = 40; drive(0, 0, 0.4); other_calls = 0; drive(0, -10, 1); OK(other_calls > 20 && dy > 0.12f && strstr(logs, "after another mod"));
    memcpy(&d, G + CALL + 1, 4); uint8_t *stub = G + CALL + 5 + d; uint8_t *late = G + 0x3000; memcpy(late, j, 6); memcpy(late + 6, &stub, 8); d = 0x3000 - (CALL + 5); memcpy(G + CALL + 1, &d, 4);
    drive(0, -10, 0.3); OK(dy > 0.12f); unload(); picture(); OK(dy == 0 && calls == 1); int32_t e; memcpy(&e, G + CALL + 1, 4); OK(e == d);
    if (vh) OK(!*vh_wrong);
    OK(whole); OK(args_ok); OK(hair_ok);
    printf("---log\n%s---\n%d failed\n", logs, bad); return bad != 0;
}
