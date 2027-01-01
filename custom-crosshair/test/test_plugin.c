// A stand-in for the game: the HUD tree with its rules, and a picture the plugin draws into. test_plugin.exe [native]
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "../vise.h"
static int bad; static char logs[65536];
#define OK(x) do { int r_ = !!(x); printf("%s %s\n", r_ ? "ok  " : "FAIL", #x); bad += !r_; } while (0)
typedef struct { char label[64]; int kind, v, lo, hi, step; void *fn, *user; char text[64]; } Row; static Row *R;
static Row *row(const char *l) { for (int i = 1; i < 32; i++) if (R[i].kind && !strcmp(R[i].label, l)) return &R[i]; static Row n; return &n; }
static void press(const char *l, int v) { Row *r = row(l); if (r->fn) ((void (VISE_CALL *)(void *, int32_t))r->fn)(r->user, v); else bad++, printf("FAIL no row %s\n", l); }
static void VISE_CALL log_(void *x, vise_log_level_t l, vise_str_view_t m) { strncat(logs, m.data, m.len); strcat(logs, "\n"); }
static void *mainf, *fib; static vise_script_fn sfn; static void WINAPI fm(void *u) { sfn(u); for (;;) SwitchToFiber(mainf); }
static vise_status_t VISE_CALL reg(void *c, vise_script_fn f, void *u, vise_handle_t *h) { sfn = f; fib = CreateFiber(0, fm, u); memset(h, 1, sizeof *h); return VISE_OK; }
static vise_status_t VISE_CALL unreg(void *c, vise_handle_t h) { return VISE_OK; }
static vise_status_t VISE_CALL wait_(void *c, double ms) { SwitchToFiber(mainf); return VISE_OK; }
static vise_hud_fn hfn; static vise_status_t VISE_CALL hud(void *c, vise_hud_fn f, void *u, vise_handle_t *h) { hfn = f; memset(h, 1, sizeof *h); return VISE_OK; }
// the picture
static int W = 1920, H = 1080, calls; static float *pic;
static float cover(float px, float py, float x, float y, float w, float h, float rad)
{   // distance to a rounded rectangle, as a soft edge
    float qx = fabsf(px - x - w / 2) - w / 2 + rad, qy = fabsf(py - y - h / 2) - h / 2 + rad;
    return hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - rad;
}
static void put(int ix, int iy, float r, float g, float b, float a) { float *p = pic + 3 * (iy * W + ix); p[0] += (r - p[0]) * a; p[1] += (g - p[1]) * a; p[2] += (b - p[2]) * a; }
static int square;   // ViceHook: no round corners
static void VISE_CALL rect(void *c, float x, float y, float w, float h, float r, float g, float b, float a, float rad)
{ calls++; if (square && c) rad = 0; for (int j = y - 2; j < y + h + 2; j++) for (int i = x - 2; i < x + w + 2; i++) { float s = .5f - cover(i + .5f, j + .5f, x, y, w, h, rad); put(i, j, r, g, b, a * fminf(1, fmaxf(0, s))); } }
static void VISE_CALL outl(void *c, float x, float y, float w, float h, float r, float g, float b, float a, float rad, float t)
{ calls++; if (square && c) rad = 0; for (int j = y - t - 2; j < y + h + t + 2; j++) for (int i = x - t - 2; i < x + w + t + 2; i++) { float s = .5f + t / 2 - fabsf(cover(i + .5f, j + .5f, x, y, w, h, rad)); put(i, j, r, g, b, a * fminf(1, fmaxf(0, s))); } }
static int draw(void)
{
    vise_draw_api_v1 d = { 0 }; d.size = sizeof d; d.ctx = &d; square = strstr(GetCommandLineA(), "vicehook") != NULL; d.viewport_width = W; d.viewport_height = H; d.draw_rect = rect; d.draw_rect_outline = outl;
    for (int i = 0; i < 3 * W * H; i++) pic[i] = .5f;
    calls = 0; hfn(NULL, &d); return calls;
}
static float at(int x, int y, int c) { return pic[3 * ((H / 2 + y) * W + W / 2 + x) + c]; }
static void crop(FILE *f, int half) { for (int j = -half; j < half; j++) for (int i = -half; i < half; i++) for (int c = 0; c < 3; c++) fputc((int)(at(i, j, c) * 255 + .5f), f); }
// the game
typedef struct { uint32_t target, pad; int *when; } Rule;
typedef struct { uint32_t c, s, d; int32_t id; Rule **rules; uint16_t n; uint8_t p[38]; } Node;
static Node N[125], M36; static Rule X[125][3], Z[6], Y[6]; static Rule *P[125][3], *Q[6], *O[6]; static uint8_t tree[0x20 + 8 * 125]; static int no, yes = 1, aim, menu;
static uint32_t eval(Node *n) { uint32_t s = n->d; for (int i = 0; i < n->n; i++) if (*n->rules[i]->when) { s = n->rules[i]->target; if (s) break; } return n->s = s; }
static void ticks(int n) { while (n--) { for (int i = 0; i < 125; i++) { Node *p = *(Node **)(tree + 0x20 + 8 * i); if (p) eval(p); } SwitchToFiber(fib); } }
// "vicehook": the plugin is run by ViceHook instead of VISE
static int vh; static int *vh_wrong; static HMODULE (*vh_owner)(void);
static HMODULE menu_dll(vise_host_api_v1 *host)
{
    vh = strstr(GetCommandLineA(), "vicehook") != NULL; if (!vh) return LoadLibraryA("vise-menu.asi");
    HMODULE m = LoadLibraryA("ViceHook.dll"); *(void **)GetProcAddress(m, "sink") = (void *)host->log; host->log = (void *)GetProcAddress(m, "host_log");
    vh_wrong = (int *)GetProcAddress(m, "wrong"); vh_owner = (void *)GetProcAddress(m, "page_owner"); return m;
}
static void gradient(float x, float y, float w, float h, uint32_t c, uint32_t to, int across, float rad, float line)
{
    float l = line * H / 2, r = (c >> 24) / 255.f, g = (c >> 16 & 255) / 255.f, b = (c >> 8 & 255) / 255.f, a = (c & 255) / 255.f; if (c != to) bad++;
    if (l > 0) outl(NULL, x * W + l, y * H + l, w * W - 2 * l, h * H - 2 * l, r, g, b, a, rad * H - l, 2 * l); else rect(NULL, x * W, y * H, w * W, h * H, r, g, b, a, rad * H);
}
int main(int argc, char **argv)
{
    int native = strstr(GetCommandLineA(), "native") != NULL; setvbuf(stdout, NULL, _IONBF, 0); mainf = ConvertThreadToFiber(NULL); pic = malloc(12 * 3840 * 2160); DeleteFileA("CustomCrosshair.ini");
    vise_host_api_v1 host = { 0 }; vise_plugin_info_v1 info; host.size = sizeof host; host.abi_major = 1; host.abi_minor = 11; host.log = log_; host.register_script = reg; host.unregister_script = unreg; host.script_wait = wait_; host.register_hud = hud; host.unregister_hud = unreg;
    uint8_t *G = VirtualAlloc(NULL, 0x0B06D000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); uint32_t pe = 0x80, st = 0x6AF783D4, sz = native ? 0x0B3A0000 : 0x0B06D000;
    memcpy(G, "MZ", 2); memcpy(G + 0x3C, &pe, 4); memcpy(G + pe, "PE\0\0", 4); memcpy(G + pe + 8, &st, 4); memcpy(G + pe + 80, &sz, 4);
    void *t = tree; memcpy(G + 0x078AEED0, &t, 8);
    for (int i = 0; i < 125; i++) { N[i].id = i; N[i].d = 8; N[i].n = 3; N[i].rules = P[i]; for (int k = 0; k < 3; k++) { P[i][k] = &X[i][k]; X[i][k].target = 4; X[i][k].when = k == 2 ? &yes : &no; } t = &N[i]; memcpy(tree + 0x20 + 8 * i, &t, 8); }
    // six rules as in the game: a menu hides it, aiming shows it, otherwise hidden
    uint32_t T[6] = { 2, 0, 1, 4, 1, 2 }; int *C[6] = { &menu, &yes, &aim, &no, &no, &yes };
    for (int i = 0; i < 6; i++) { Z[i].target = T[i]; Z[i].when = C[i]; Q[i] = &Z[i]; Y[i] = Z[i]; O[i] = &Y[i]; } N[36].n = 6; N[36].rules = Q;
    HMODULE mm = menu_dll(&host); if (vh) *(void **)GetProcAddress(mm, "grad") = gradient; R = (Row *)GetProcAddress(mm, "rows"); int *live = (int *)GetProcAddress(mm, "live");
    HMODULE m = LoadLibraryA("CustomCrosshair.asi"); vise_plugin_entry_fn in = (void *)GetProcAddress(m, "vise_plugin_init"); vise_plugin_shutdown_fn down = (void *)GetProcAddress(m, "vise_plugin_shutdown");
    Rule Z0[6]; memcpy(Z0, Z, sizeof Z);
    OK(in(&host, &info) == VISE_OK && strstr(logs, "1.0.0 loaded")); Sleep(500); OK(*live == 9); if (vh) { OK(strstr(logs, "page added to ViceMenu, Plugins")); OK(vh_owner() == m); OK(!strcmp((char *)GetProcAddress(mm, "options") + 256, "Cross\nCross + dot\nT\nCircle\nCircle + dot\nDot")); }
    OK(!draw()); ticks(10);
    OK(eval(&N[36]) == 2 && !draw());                                                   // not aiming
    aim = 1; ticks(1); OK((N[36].s & 10) && draw()); OK(at(0, -9, 0) > .99f && at(0, 0, 0) == .5f);
    menu = 1; ticks(1); OK((N[36].s & 10) && !draw()); menu = 0; ticks(1); OK(draw());   // a menu hides ours as well
    Sleep(400); OK(!draw()); ticks(1); OK(draw());                                      // paused: scripts stand still
    aim = 0; ticks(1); OK(!draw()); OK(N[35].s == 4 && N[35].n == 3);
    press("Size", 20); OK(draw()); press("Shape", 5); press("Colour", 6); press("Outline", 0); Sleep(500); draw(); OK(at(0, 0, 0) > .99f && at(0, 0, 1) < .2f && at(8, 0, 0) > .99f && at(12, 0, 0) == .5f); OK(at(8, 8, 0) == .5f);   // a dot, not a square
   
    OK(GetPrivateProfileIntA("CustomCrosshair", "size", -1, ".\\CustomCrosshair.ini") == 20 && GetPrivateProfileIntA("CustomCrosshair", "colour", -1, ".\\CustomCrosshair.ini") == 6);
    press("Size", 9999); Sleep(400); OK(GetPrivateProfileIntA("CustomCrosshair", "size", -1, ".\\CustomCrosshair.ini") == 60);
    Sleep(5000); OK(!draw());                                                           // the preview ends
    Sleep(1100); WritePrivateProfileStringA("CustomCrosshair", "size", "11", ".\\CustomCrosshair.ini"); WritePrivateProfileStringA("CustomCrosshair", "shape", "banana", ".\\CustomCrosshair.ini"); Sleep(700); OK(row("Size")->v == 11 && row("Shape")->v == 0);
    press("Custom Crosshair", 0); ticks(2); OK(!memcmp(Z, Z0, sizeof Z) && N[36].d == 8); aim = 1; ticks(1); OK(N[36].s == 1 && !draw());
    press("Custom Crosshair", 1); ticks(10); OK((N[36].s & 10) && draw());
    M36 = N[36]; M36.d = 8; M36.rules = O; t = &M36; memcpy(tree + 0x20 + 8 * 36, &t, 8); ticks(10); OK((M36.s & 10) && draw());   // the game built its HUD anew
    ((void (VISE_CALL *)(void *))row("Reset Defaults")->fn)(row("Reset Defaults")->user); Sleep(500); OK(row("Size")->v == 8 && row("Outline")->v == 1);
    if (!native) {                                                                      // pictures for the eye
        int S[6][6] = { { 0, 0, 8, 5, 2, 1 }, { 1, 1, 7, 6, 2, 1 }, { 2, 2, 9, 4, 2, 1 }, { 3, 3, 14, 0, 2, 1 }, { 4, 4, 14, 0, 2, 1 }, { 5, 6, 6, 0, 2, 1 } }; const char *L[6] = { "Shape", "Colour", "Size", "Gap", "Thickness", "Outline" };
        for (int big = 0; big < 2; big++) { W = big ? 3840 : 1920; H = big ? 2160 : 1080; FILE *f = fopen(big ? "p2160.raw" : "p1080.raw", "wb"); for (int i = 0; i < 6; i++) { for (int k = 0; k < 6; k++) press(L[k], S[i][k]); ticks(1); draw(); crop(f, big ? 60 : 30); } fclose(f); }
        W = 1920; H = 1080; Sleep(500);
    }
    if (vh) OK(!*vh_wrong);
    down(&host); Rule *o = Y; int back = 1; for (int i = 0; i < 6; i++) back &= o[i].target == Z0[i].target; OK(back && M36.d == 8); OK(*live == 0);
    // a rule shared with another element must stay alone
    P[40][1] = O[2]; logs[0] = 0; FreeLibrary(m); m = LoadLibraryA("CustomCrosshair.asi"); in = (void *)GetProcAddress(m, "vise_plugin_init"); down = (void *)GetProcAddress(m, "vise_plugin_shutdown");
    in(&host, &info); aim = 1; ticks(10); OK(strstr(logs, "not as expected") && Y[2].target == 1 && M36.s == 1); down(&host);
    printf("---\n%s---\n%d failed\n", logs, bad); return bad != 0;
}
