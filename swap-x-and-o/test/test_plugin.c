// A stand-in for the game: the table of actions. test_plugin.exe [native]
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include "../vise.h"
static int bad; static char logs[65536];
#define OK(x) do { int r_ = !!(x); printf("%s %s\n", r_ ? "ok  " : "FAIL", #x); bad += !r_; } while (0)
typedef struct { char label[64]; int kind, v, lo, hi, step; void *fn, *user; char text[64]; } Row; static Row *R;
static Row *row(const char *l) { for (int i = 1; i < 32; i++) if (R[i].kind && strstr(R[i].label, l)) return &R[i]; static Row n; return &n; }
static void press(const char *l, int v) { Row *r = row(l); if (r->fn) ((void (VISE_CALL *)(void *, int32_t))r->fn)(r->user, v); }
static void VISE_CALL log_(void *x, vise_log_level_t l, vise_str_view_t m) { strncat(logs, m.data, m.len); strcat(logs, "\n"); }
static void *mainf, *fib; static vise_script_fn sfn; static void WINAPI fm(void *u) { sfn(u); for (;;) SwitchToFiber(mainf); }
static vise_status_t VISE_CALL reg(void *c, vise_script_fn f, void *u, vise_handle_t *h) { sfn = f; fib = CreateFiber(0, fm, u); memset(h, 1, sizeof *h); return VISE_OK; }
static vise_status_t VISE_CALL unreg(void *c, vise_handle_t h) { return VISE_OK; }
static vise_status_t VISE_CALL wait_(void *c, double ms) { SwitchToFiber(mainf); return VISE_OK; }
static int aim; static vise_status_t VISE_CALL nat(void *c, uint64_t h, vise_native_ctx_v1 *x) { if (h != 0x46F61F889670BA90ull) bad++; x->returns[0] = aim; return VISE_OK; }
static uint8_t B[4 * 144], A[800 * 0x160], M[9][0x60], BTN[2][0x18];
static const uint32_t H[9] = { 0x43DBF61F, 0x308588E6, 0xC7B5340A, 0x156F7119, 0x37933367, 0x22A3B800, 0x65D24C98, 0x8DDDC16E, 0xB28245D7 }; static const uint16_t I[9] = { 597, 95, 577, 536, 563, 626, 137, 19, 67 };
static void w32(void *p, uint32_t v) { memcpy(p, &v, 4); } static void w64(void *p, const void *v) { memcpy(p, &v, 8); }
static void put(uint32_t h, uint16_t i, uint8_t l) { uint8_t *b = B + 144 * ((h >> 7) & 3); for (int k = 0; k < 16; k++) if (b[k] == 0x80) { b[k] = h & 0x7F; memcpy(b + 16 + 8 * k, &h, 4); memcpy(b + 20 + 8 * k, &i, 2); b[22 + 8 * k] = l; return; } bad++; }
static void assign(int i, int o) { uint8_t *a = A + 0x160 * I[i]; w32(a + 0x28, o ? 0x3005 : 0x3006); w64(M[i] + 0x10, BTN[o]); }
static void fill(void)          // laid out as read from the running game
{
    for (int o = 0; o < 2; o++) { w32(BTN[o] + 4, 1); w64(BTN[o] + 8, BTN[o] + 0x10); w32(BTN[o] + 0x10, o ? 0x3005 : 0x3006); }
    for (int i = 0; i < 9; i++) { uint8_t *a = A + 0x160 * I[i]; w32(a, 1); w32(a + 4, 1); w64(a + 8, a + 0x10); w64(a + 0x10, M[i]); w32(a + 0x18, 1); w32(a + 0x1C, 1); w64(a + 0x20, a + 0x28); w32(a + 0x128, H[i]); w32(a + 0x12C, I[i] | 2 << 16); w32(M[i] + 0x18, I[i] | 2 << 16); assign(i, i < 6 ? i % 2 : i == 8); }
}
// what the game does: a press goes through the reader, the picture through the action
static int fires(int i, int o) { uint8_t *b; uint32_t *c; memcpy(&b, M[i] + 0x10, 8); memcpy(&c, b + 8, 8); return *c == (o ? 0x3005 : 0x3006); }
static int icon(int i, int o) { uint32_t c; memcpy(&c, A + 0x160 * I[i] + 0x28, 4); return c == (o ? 0x3005 : 0x3006); }
static int swapped(int from, int to) { for (int i = from; i < to; i++) if (!fires(i, !(i % 2)) || !icon(i, !(i % 2))) return 0; return 1; }
static int normal(int from, int to) { for (int i = from; i < to; i++) if (!fires(i, i % 2) || !icon(i, i % 2)) return 0; return 1; }
#define MAP(s) (fires(7, s) && icon(7, s) && fires(8, !(s)) && icon(8, !(s)))
static void ticks(int n) { while (n--) SwitchToFiber(fib); }
// "vicehook": the plugin is run by ViceHook instead of VISE
static int vh; static int *vh_wrong; static HMODULE (*vh_owner)(void);
static HMODULE menu_dll(vise_host_api_v1 *host)
{
    vh = strstr(GetCommandLineA(), "vicehook") != NULL; if (!vh) return LoadLibraryA("vise-menu.asi");
    HMODULE m = LoadLibraryA("ViceHook.dll"); *(void **)GetProcAddress(m, "sink") = (void *)host->log; host->log = (void *)GetProcAddress(m, "host_log");
    vh_wrong = (int *)GetProcAddress(m, "wrong"); vh_owner = (void *)GetProcAddress(m, "page_owner"); return m;
}
int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0); mainf = ConvertThreadToFiber(NULL); vise_host_api_v1 host = { 0 }; vise_plugin_info_v1 info;
    host.size = sizeof host; host.abi_major = 1; host.abi_minor = 11; host.log = log_; host.register_script = reg; host.unregister_script = unreg; host.script_wait = wait_; host.invoke_native = nat;
    uint8_t *G = VirtualAlloc(NULL, 0x0B06D000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); uint32_t pe = 0x80, st = 0x6AF783D4, sz = strstr(GetCommandLineA(), "native") ? 0x0B3A0000 : 0x0B06D000;
    memcpy(G, "MZ", 2); memcpy(G + 0x3C, &pe, 4); memcpy(G + pe, "PE\0\0", 4); memcpy(G + pe + 8, &st, 4); memcpy(G + pe + 80, &sz, 4);
    fill(); for (int i = 0; i < 4; i++) memset(B + 144 * i, 0x80, 16);
    for (int i = 0; i < 9; i++) put(H[i], I[i], 2);
    uint8_t *T = G + 0xAB77B90; uint32_t n = 4; memcpy(T + 0x30, &n, 4); w64(T + 0x38, B); w64(T + 0x48, A);
    HMODULE menu = menu_dll(&host); R = (Row *)GetProcAddress(menu, "rows"); int *live = (int *)GetProcAddress(menu, "live"); DeleteFileA("SwapXO.ini");
    HMODULE m = LoadLibraryA("SwapXO.asi"); vise_plugin_entry_fn in = (void *)GetProcAddress(m, "vise_plugin_init"); vise_plugin_shutdown_fn down = (void *)GetProcAddress(m, "vise_plugin_shutdown");
    static uint8_t A0[sizeof A], M0[sizeof M], B0[sizeof B]; memcpy(A0, A, sizeof A); memcpy(M0, M, sizeof M); memcpy(B0, B, sizeof B);
    #define SAME (!memcmp(A, A0, sizeof A) && !memcmp(M, M0, sizeof M) && !memcmp(B, B0, sizeof B))
    OK(normal(0, 6)); OK(in(&host, &info) == VISE_OK && strstr(logs, "1.0.0 loaded")); Sleep(500); OK(*live == 3); if (vh) { OK(strstr(logs, "page added to ViceMenu, Plugins")); OK(vh_owner() == m); }
    ticks(3); OK(swapped(0, 6)); OK(fires(6, 0) && icon(6, 0)); OK(MAP(1)); OK(!memcmp(B, B0, sizeof B));   // other actions stay with X
    ticks(300); OK(swapped(0, 6));                                                      // not swapped again and again
    press("Also", 0); ticks(2); OK(swapped(0, 4) && normal(4, 6) && MAP(1)); press("Also", 1); ticks(70); OK(swapped(0, 6));
    fill(); ticks(70); OK(swapped(0, 6));                                               // the game set all its buttons anew
    w32(A + 0x160 * I[0] + 0x28, 0x3006); ticks(70); OK(swapped(0, 6));                 // only a picture
    w64(M[3] + 0x10, BTN[1]); ticks(70); OK(swapped(0, 6));                             // only one button
    press("Swap X", 0); ticks(2); OK(SAME); Sleep(500); OK(GetPrivateProfileIntA("SwapXO", "enabled", -1, ".\\SwapXO.ini") == 0);
    ((void (VISE_CALL *)(void *))row("Reset")->fn)(row("Reset")->user); Sleep(500); ticks(70); OK(swapped(0, 6) && row("Swap X")->v == 1);
    down(&host); OK(SAME); OK(*live == 0);
    FreeLibrary(m); w32(A + 0x160 * I[2] + 0x1C, 2); w32(M[1] + 0x18, 7); memcpy(A0, A, sizeof A); memcpy(M0, M, sizeof M);   // two pairs look different: hands off
    m = LoadLibraryA("SwapXO.asi"); in = (void *)GetProcAddress(m, "vise_plugin_init"); down = (void *)GetProcAddress(m, "vise_plugin_shutdown");
    in(&host, &info); ticks(1500); OK(normal(0, 4) && swapped(4, 6) && MAP(1) && strstr(logs, "game menu: the buttons are not") && strstr(logs, "frontend: the buttons are not")); down(&host); OK(SAME);
    if (vh) OK(!*vh_wrong);
    printf("---\n%s---\n%d failed\n", logs, bad); return bad != 0;
}
