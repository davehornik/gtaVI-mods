// AFKScreenMenu: the page of afk_screen.luau in VISE's menu. Scripts can only make buttons and switches
// there; the arrows on a value need a plugin. It keeps nothing itself:
//   script -> "afk_screen:settings" {"delay":90,"enabled":1,...}   every 2 s and after a change
//   here   -> "afk_screen:menu" {"ok":1}                            the page is up
//   here   -> "afk_screen:set" {"key":"delay","value":120}          chosen in the menu
#include <windows.h>
#include <psapi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vise.h"
#include "vise_menu_ext.h"

#define VERSION "1.0.3"
#define PAGE "afk_screen"
#define STEP 15                      // seconds
#define N_TIMES 60                   // 0:15 to 15:00; the menu takes 64

enum { TOGGLE, TIMES, ACTION };
static const struct { const char *key; int kind; const char *label, *help; } ROW[] = {
    { "enabled", TOGGLE, "AFK Screen", "Show the screen when nothing was pressed for a while. The game is not paused." },
    { "delay", TIMES, "Wait", "How long nothing must be pressed. Left and right: 15 seconds, hold to go faster." },
    { "cinematic", TOGGLE, "Start With Cinematic Camera", "Also comes up when the game's own idle camera does, if that is sooner." },
    { "preview", ACTION, "Show Now", "Then close the menu and let go of the controller." },
    { "metric", TOGGLE, "Kilometres", "Off: miles." },
    { "potato", TOGGLE, "Potato Mode", "No neon glow: less to draw, for slow computers." },
    { "show_time", TOGGLE, "Show Time Played", "This session, without pauses and time away." },
    { "show_distance", TOGGLE, "Show Distance", "On foot and in vehicles, this session." },
    { "show_speed", TOGGLE, "Show Top Speed", "The fastest you went this session." },
    { "show_money", TOGGLE, "Show Money Made", "What came in, cash and bank. Spending is not taken off." },
    { "show_chase", TOGGLE, "Show Longest Chase", "The longest you were wanted without a break." },
    { "show_wasted", TOGGLE, "Show Times Wasted", "How often you died." },
    { "show_total", TOGGLE, "Show Whole Story", "Two more pages: Jason & Lucia together, and the one you play. From the game's own statistics." },
};
#define N_ROWS ((int)(sizeof ROW / sizeof *ROW))

static const vise_host_api_v1 *g_host;
static vise_handle_t g_sub;
static HMODULE g_menu;
static const vise_menu_ext_v1 *g_ext;
static vise_menu_ext_handle_t g_page, g_row[N_ROWS];
static volatile LONG64 g_touched;    // when a row was last changed by the player

static vise_str_view_t sv(const char *s) { vise_str_view_t v; v.data = s; v.len = strlen(s); return v; }
static void say(const char *s) { g_host->log(g_host->ctx, VISE_LOG_INFO, sv(s)); }

static void tell_script(int row, int value)       // on the menu's thread
{
    char t[96];
    InterlockedExchange64(&g_touched, (LONG64)GetTickCount64());
    snprintf(t, sizeof t, "{\"key\":\"%s\",\"value\":%d}", ROW[row].key, value);
    g_host->emit_event(g_host->ctx, sv("afk_screen:set"), sv(t), VISE_EVENT_EMIT_DEFERRED | VISE_EVENT_EMIT_EXCLUDE_SELF);
}
static void VISE_CALL on_toggle(void *u, int32_t v) { tell_script((int)(intptr_t)u, v != 0); }
static void VISE_CALL on_times(void *u, int32_t i) { tell_script((int)(intptr_t)u, (i + 1) * STEP); }
static void VISE_CALL on_action(void *u) { tell_script((int)(intptr_t)u, 1); }

static int number(const char *json, const char *key, int none)
{
    char k[40];
    snprintf(k, sizeof k, "\"%s\"", key);
    const char *p = strstr(json, k);
    if (!p)
        return none;
    p += strlen(k);
    p += strspn(p, " :");
    return atoi(p);
}
static int times_index(int seconds)
{
    int i = (seconds + STEP / 2) / STEP - 1;
    return i < 0 ? 0 : i >= N_TIMES ? N_TIMES - 1 : i;
}

// vise-menu.asi, or VISE's newest copy of it after a reload (vise-menu.<number>.<process>.asi); held.
static HMODULE hold_menu(void)
{
    static HMODULE all[2048];
    DWORD bytes = 0;
    HMODULE best = NULL, held = NULL;
    long best_n = -1;
    if (!EnumProcessModules(GetCurrentProcess(), all, sizeof all, &bytes))
        return NULL;
    for (DWORD i = 0; i < bytes / sizeof *all && i < 2048; i++) {
        wchar_t name[MAX_PATH];
        if (!GetModuleBaseNameW(GetCurrentProcess(), all[i], name, MAX_PATH) || _wcsnicmp(name, L"vise-menu.", 10) != 0)
            continue;
        long n = wcstol(name + 10, NULL, 10);
        if (n > best_n)
            best_n = n, best = all[i];
    }
    return best && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)best, &held) ? held : NULL;
}

static void remove_page(void)
{
    for (int i = 0; i < N_ROWS; i++)
        if (g_row[i])
            g_ext->unregister_item(g_row[i]);
    if (g_page)
        g_ext->unregister_submenu(g_page);
    memset(g_row, 0, sizeof g_row);
    g_page = 0;
    g_ext = NULL;
}

static void add_page(HMODULE m, const char *json)
{
    typedef const vise_menu_ext_v1 *(VISE_CALL * get_fn)(void);
    get_fn get = (get_fn)(void *)GetProcAddress(m, "vise_menu_get_ext_v1");
    const vise_menu_ext_v1 *e = get ? get() : NULL;
    static char text[N_TIMES][16];
    const char *times[N_TIMES];
    g_menu = m;                      // tried once for each vise-menu
    g_ext = NULL;
    memset(g_row, 0, sizeof g_row);
    g_page = 0;
    if (!e || e->abi_major != VISE_MENU_EXT_ABI_MAJOR || e->size < offsetof(vise_menu_ext_v1, run_row)) {
        say("AFKScreenMenu: this vise-menu is too old (VISE 1.2 is needed): the script keeps its own page");
        return;
    }
    for (int i = 0; i < N_TIMES; i++) {
        int s = (i + 1) * STEP;
        if (s < 60)
            snprintf(text[i], sizeof text[i], "%d s", s);
        else if (s % 60)
            snprintf(text[i], sizeof text[i], "%d min %d s", s / 60, s % 60);
        else
            snprintf(text[i], sizeof text[i], "%d min", s / 60);
        times[i] = text[i];
    }
    g_ext = e;
    int ok = e->register_submenu(PAGE, "AFK Screen", "Your session on the screen while you are away.", &g_page) == VISE_OK;
    for (int i = 0; ok && i < N_ROWS; i++) {
        void *u = (void *)(intptr_t)i;
        int v = number(json, ROW[i].key, 0);
        ok = (ROW[i].kind == TOGGLE ? e->register_toggle(PAGE, ROW[i].label, ROW[i].help, v, on_toggle, u, &g_row[i])
              : ROW[i].kind == TIMES ? e->register_list(PAGE, ROW[i].label, ROW[i].help, times, N_TIMES, times_index(v), on_times, u, &g_row[i])
                                     : e->register_action(PAGE, ROW[i].label, ROW[i].help, on_action, u, &g_row[i])) == VISE_OK;
    }
    if (!ok)
        remove_page();
    say(ok ? "AFKScreenMenu: the page is in VISE's menu" : "AFKScreenMenu: VISE's menu refused the page: the script keeps its own");
}

static void VISE_CALL on_settings(void *u, vise_str_view_t name, vise_str_view_t payload)   // script tick thread
{
    (void)u, (void)name;
    char json[512];
    if (payload.len == 0 || payload.len >= sizeof json)
        return;
    memcpy(json, payload.data, payload.len);
    json[payload.len] = 0;
    HMODULE m = hold_menu();
    if (m != g_menu) {
        g_menu = NULL;               // gone, and the page with it
        g_ext = NULL;
        if (m)
            add_page(m, json);
    } else if (g_ext && (LONG64)GetTickCount64() - g_touched > 1000) {   // not while the player is at it
        for (int i = 0; i < N_ROWS; i++) {
            int v = number(json, ROW[i].key, 0);
            if (ROW[i].kind == TOGGLE)
                g_ext->set_toggle_state(g_row[i], v);
            else if (ROW[i].kind == TIMES)
                g_ext->set_list_index(g_row[i], times_index(v));
        }
    }
    if (g_ext)
        g_host->emit_event(g_host->ctx, sv("afk_screen:menu"), sv("{\"ok\":1}"), VISE_EVENT_EMIT_DEFERRED | VISE_EVENT_EMIT_EXCLUDE_SELF);
    if (m)
        FreeLibrary(m);
}

VISE_PLUGIN_ENTRY(const vise_host_api_v1 *host, vise_plugin_info_v1 *info)
{
    if (!host || !info || host->abi_major != VISE_ABI_MAJOR || host->size < offsetof(vise_host_api_v1, emit_event) + sizeof host->emit_event)
        return VISE_ERR_ABI_MISMATCH;
    g_host = host;
    vise_status_t s = host->subscribe_event(host->ctx, sv("afk_screen:settings"), on_settings, NULL, &g_sub);
    if (s != VISE_OK)
        return s;
    say("AFKScreenMenu: " VERSION " ready");
    *info = (vise_plugin_info_v1){ sizeof *info, VISE_ABI_MAJOR, host->abi_minor < VISE_ABI_MINOR ? host->abi_minor : VISE_ABI_MINOR,
                                   { "AFKScreenMenu", 13 }, { VERSION, sizeof VERSION - 1 }, { "davehornik", 10 } };
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1 *host)
{
    if (g_sub.id)
        host->unsubscribe_event(host->ctx, g_sub);
    memset(&g_sub, 0, sizeof g_sub);
    HMODULE m = hold_menu();
    if (m && m == g_menu && g_ext)
        remove_page();
    if (m)
        FreeLibrary(m);
    g_menu = NULL;
    g_ext = NULL;
}
