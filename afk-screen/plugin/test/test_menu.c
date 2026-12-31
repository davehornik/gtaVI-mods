#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../vise_menu_ext.h"
static int bad, unsubbed, menus;
static char logs[8192], last[200];
#define OK(x) do { int r_ = !!(x); printf("%s %s\n", r_ ? "ok  " : "FAIL", #x); bad += !r_; } while (0)
typedef struct { char label[64]; int kind, v, n; void *fn, *user; char opt[64][16]; } Row;
static Row *R;
static vise_event_fn settings;
static void VISE_CALL log_(void *x, vise_log_level_t l, vise_str_view_t m) { strncat(logs, m.data, m.len); strcat(logs, "\n"); }
static vise_status_t VISE_CALL subscribe(void *c, vise_str_view_t n, vise_event_fn f, void *u, vise_handle_t *h) { settings = f; h->id = 5; return VISE_OK; }
static vise_status_t VISE_CALL unsubscribe(void *c, vise_handle_t h) { unsubbed = h.id == 5; return VISE_OK; }
static vise_status_t VISE_CALL emit(void *c, vise_str_view_t n, vise_str_view_t p, uint32_t f)
{
    if (strcmp(n.data, "afk_screen:menu") == 0) menus++; else snprintf(last, sizeof last, "%s %.*s", n.data, (int)p.len, p.data);
    return VISE_OK;
}
static Row *row(const char *l) { static Row none; for (int i = 1; i < 32; i++) if (R[i].kind && !strcmp(R[i].label, l)) return &R[i]; return &none; }
static void tell(const char *j) { vise_str_view_t n = { "afk_screen:settings", 19 }, p = { j, strlen(j) }; settings(NULL, n, p); }
static void press(const char *l, int v) { Row *r = row(l); r->v = v; if (r->fn) ((vise_menu_int_fn)r->fn)(r->user, v); }
#define A "{\"delay\":90,\"enabled\":1,\"cinematic\":1,\"metric\":0,\"show_time\":1,\"show_distance\":1,\"show_speed\":1,\"show_money\":1,\"show_wasted\":0}"
#define B "{\"delay\": 300.0, \"enabled\": 0, \"metric\": 1, \"show_time\": 1, \"show_distance\": 1, \"show_speed\": 1}"
int main(void)
{
    vise_host_api_v1 host = { 0 }; host.size = sizeof host; host.abi_major = VISE_ABI_MAJOR; host.abi_minor = VISE_ABI_MINOR;
    host.log = log_; host.subscribe_event = subscribe; host.unsubscribe_event = unsubscribe; host.emit_event = emit;
    vise_plugin_info_v1 info;
    HMODULE m = LoadLibraryA("AFKScreenMenu.asi");
    vise_plugin_entry_fn init = (void *)GetProcAddress(m, "vise_plugin_init"); vise_plugin_shutdown_fn down = (void *)GetProcAddress(m, "vise_plugin_shutdown");
    OK(init(&host, &info) == VISE_OK && settings);
    tell(A); OK(menus == 0);                                             // no menu yet
    HMODULE a = LoadLibraryA("vise-menu.asi"); R = (Row *)GetProcAddress(a, "rows"); int *pa = (int *)GetProcAddress(a, "pages"), *la = (int *)GetProcAddress(a, "live");
    tell(A); OK(*pa == 1 && *la == 12 && menus == 1);
    OK(row("Wait")->n == 60 && row("Wait")->v == 5 && !strcmp(row("Wait")->opt[5], "1 min 30 s"));
    OK(!strcmp(row("Wait")->opt[2], "45 s") && !strcmp(row("Wait")->opt[3], "1 min") && !strcmp(row("Wait")->opt[59], "15 min"));
    OK(row("Kilometres")->v == 0 && row("AFK Screen")->v == 1 && row("Show Money Made")->v == 1 && row("Show Times Wasted")->v == 0);
    press("Wait", 7); OK(!strcmp(last, "afk_screen:set {\"key\":\"delay\",\"value\":120}"));
    tell(A); OK(row("Wait")->v == 7);                                    // an old answer does not undo the press
    Sleep(1100); tell(B); OK(row("Wait")->v == 19 && row("AFK Screen")->v == 0 && row("Kilometres")->v == 1);
    press("Kilometres", 0); OK(!strcmp(last, "afk_screen:set {\"key\":\"metric\",\"value\":0}"));
    ((vise_menu_action_fn)row("Show Now")->fn)(row("Show Now")->user); OK(!strcmp(last, "afk_screen:set {\"key\":\"preview\",\"value\":1}"));
    HMODULE b = LoadLibraryA("vise-menu.3.99.asi"); R = (Row *)GetProcAddress(b, "rows"); int *pb = (int *)GetProcAddress(b, "pages"), *lb = (int *)GetProcAddress(b, "live");
    tell(B); OK(*pb == 1 && *lb == 12 && row("Wait")->v == 19);            // the menu was reloaded
    down(&host); OK(*pb == 0 && *lb == 0 && unsubbed);
    *(int *)GetProcAddress(b, "refuse") = 1; menus = 0; init(&host, &info); tell(A); OK(*pb == 0 && *lb == 0 && menus == 0);   // refused: nothing left behind
    down(&host); FreeLibrary(m); FreeLibrary(b); OK(!GetModuleHandleA("vise-menu.3.99.asi") && !GetModuleHandleA("AFKScreenMenu.asi"));
    printf("---log\n%s---\n%d failed\n", logs, bad); return bad != 0;
}
