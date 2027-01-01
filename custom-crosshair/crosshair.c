// Custom Crosshair: hides the game's crosshair and draws your own exactly when the game would show it.
// Only the game's data is changed (the rules of HUD element 36), and it is put back when the mod is off.
// The HUD tree was described by the VISE project (docs/re-deep/hud-visibility-tree, MIT).
#include <windows.h>
#include <psapi.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "vise.h"
#include "vise_menu_ext.h"
#include "vicehook.h"
#include "mods_page.h"

#define NAME "CustomCrosshair"
#define VERSION "1.0.0"
#define PAGE "custom_crosshair"
#define GAME_STAMP 0x6AF783D4u                  // game build 1.0.2.1
#define GAME_SIZE 0x0B06D000u                   // some launchers map it larger
#define RVA_TREE 0x078AEED0ull                  // -> tree; pointers to elements 0..124 from +20h
#define NODES 125
#define CROSSHAIR 36
#define MAX_RULES 16
typedef struct { uint32_t target, pad; void *when; } Rule;
typedef struct { uint32_t committed, state, def; int32_t id; Rule **rules; uint16_t count; uint8_t pad[38]; } Node;
// An element's states: 1 and 4 are shown, 2 and 8 are hidden. While the mod is on, every "shown" becomes 8 and every
// "hidden" becomes 2: the game hides its crosshair either way, and 8 still tells that it wanted to show it.
#define HIDDEN 2u
#define WANTED 8u

static const vise_host_api_v1 *g_host;
static uintptr_t g_game;
static vise_handle_t g_script, g_hud;
static HANDLE g_thread;
static wchar_t g_ini[MAX_PATH];
static volatile LONG g_stop, g_ready;           // g_ready: the element is ours and the game has gone over it since
static volatile DWORD g_tick, g_preview;        // the last script tick (scripts stand still in the pause menu); preview until

static void say(const char *fmt, ...)
{
    char t[500]; va_list a; va_start(a, fmt);
    int n = snprintf(t, sizeof t, NAME ": ");
    vsnprintf(t + n, sizeof t - n, fmt, a); va_end(a);
    if (g_host) g_host->log(g_host->ctx, VISE_LOG_INFO, (vise_str_view_t){ t, strlen(t) });
}
static int peek(uintptr_t at, void *to, size_t n)
{
    SIZE_T got = 0;
    return at > 0xFFFF && ReadProcessMemory(GetCurrentProcess(), (LPCVOID)at, to, n, &got) && got == n;
}
static int poke(uint32_t *at, uint32_t v)
{
    SIZE_T got = 0;
    return WriteProcessMemory(GetCurrentProcess(), at, &v, 4, &got) && got == 4;
}
static uintptr_t find_game(void)
{
    MEMORY_BASIC_INFORMATION mi; uintptr_t at = 0x10000;
    while (at < 0x7FFFFFFF0000ull && VirtualQuery((LPCVOID)at, &mi, sizeof mi) == sizeof mi) {
        uintptr_t base = (uintptr_t)mi.BaseAddress; at = base + mi.RegionSize;
        uint8_t h[0x400]; uint32_t pe, stamp, size;
        if (mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || !peek(base, h, sizeof h) || h[0] != 'M' || h[1] != 'Z') continue;
        memcpy(&pe, h + 0x3C, 4);
        if (pe > sizeof h - 84 || memcmp(h + pe, "PE\0\0", 4) != 0) continue;
        memcpy(&stamp, h + pe + 8, 4); memcpy(&size, h + pe + 80, 4);
        if (stamp == GAME_STAMP && size >= GAME_SIZE) return base;
    }
    return 0;
}

// ---- settings
enum { ON, SHAPE, COLOUR, LENGTH, GAP, THICK, OUTLINE, OPACITY, N_SET };
enum { CROSS, CROSS_DOT, T_SHAPE, CIRCLE, CIRCLE_DOT, DOT, N_SHAPE };
static const char *const SHAPES[N_SHAPE] = { "Cross", "Cross + dot", "T", "Circle", "Circle + dot", "Dot" };
#define N_COLOUR 8
static const char *const COLOURS[N_COLOUR] = { "White", "Green", "Cyan", "Vice Pink", "Yellow", "Orange", "Red", "Black" };
static const float RGB[N_COLOUR][3] = { { 1, 1, 1 }, { .22f, 1, .28f }, { .15f, .95f, 1 }, { 1, .30f, .68f }, { 1, .92f, .20f }, { 1, .55f, .10f }, { 1, .18f, .18f }, { 0, 0, 0 } };
static const struct { const wchar_t *key; int def, lo, hi, step; const char *label, *help; const char *const *names; } SET[N_SET] = {
    { L"enabled", 1, 0, 1, 1, "Custom Crosshair", "Your own crosshair instead of the game's. Saved to CustomCrosshair.ini.", NULL },
    { L"shape", CROSS, 0, N_SHAPE - 1, 1, "Shape", "What the crosshair looks like.", SHAPES },
    { L"colour", 0, 0, N_COLOUR - 1, 1, "Colour", "The colour of the crosshair.", COLOURS },
    { L"size", 8, 2, 60, 1, "Size", "Length of the lines, or how large the circle or the dot is.", NULL },
    { L"gap", 5, 0, 40, 1, "Gap", "Free space in the middle of the cross.", NULL },
    { L"thickness", 2, 1, 12, 1, "Thickness", "How thick the lines are.", NULL },
    { L"outline", 1, 0, 4, 1, "Outline", "Dark edge, so you see it on a bright background. 0: none.", NULL },
    { L"opacity", 100, 10, 100, 5, "Opacity", "How solid the crosshair is, in percent.", NULL },
};
static volatile LONG g_val[N_SET], g_dirty, g_reset, g_show;   // g_show: changed on the other page
static FILETIME g_seen;
static void show_for(DWORD ms) { DWORD t = GetTickCount() + ms; g_preview = t ? t : 1; }
static int stamp_of(FILETIME *t)
{
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(g_ini, GetFileExInfoStandard, &a)) return 0;
    *t = a.ftLastWriteTime; return 1;
}
static int read_settings(int first)             // 1: the file is new or changed and was read
{
    FILETIME t = { 0, 0 };
    if (!stamp_of(&t)) { if (!first) return 0; }
    else if (!first && !CompareFileTime(&t, &g_seen)) return 0;
    g_seen = t;
    for (int i = 0; i < N_SET; i++) {
        int v = (int)GetPrivateProfileIntW(L"CustomCrosshair", SET[i].key, SET[i].def, g_ini);
        g_val[i] = v < SET[i].lo ? SET[i].lo : v > SET[i].hi ? SET[i].hi : v;
    }
    return 1;
}
static void save_settings(void)
{
    int ok = 1; wchar_t v[16];
    for (int i = 0; i < N_SET; i++) {
        _snwprintf(v, 16, L"%ld", g_val[i]);
        ok &= WritePrivateProfileStringW(L"CustomCrosshair", SET[i].key, v, g_ini) != 0;
    }
    WritePrivateProfileStringW(NULL, NULL, NULL, g_ini); stamp_of(&g_seen);
    if (!ok) say("CustomCrosshair.ini could not be written: the settings last until the game is closed");
}

// ---- the game's crosshair
static Node *g_node; static Rule *g_rule[MAX_RULES]; static uint32_t g_was[MAX_RULES], g_def; static int g_count;
static Node *node(int id)
{
    uintptr_t tree; Node *n, c;
    if (!peek(g_game + RVA_TREE, &tree, 8) || !peek(tree + 0x20 + 8 * (uintptr_t)id, &n, 8) || !peek((uintptr_t)n, &c, sizeof c)) return NULL;
    return c.id == id ? n : NULL;
}
static uint32_t turned(uint32_t s) { return s & (2 | 8) ? HIDDEN : WANTED; }
static int still_ours(void)
{
    Node c; Rule *r[MAX_RULES], x;
    if (!g_node || node(CROSSHAIR) != g_node || !peek((uintptr_t)g_node, &c, sizeof c) || c.count != g_count || c.def != turned(g_def) || !peek((uintptr_t)c.rules, r, 8 * (size_t)g_count)) return 0;
    for (int i = 0; i < g_count; i++)
        if (r[i] != g_rule[i] || !peek((uintptr_t)r[i], &x, sizeof x) || x.target != (g_was[i] ? turned(g_was[i]) : 0)) return 0;
    return 1;
}
static void give_back(void)
{
    g_ready = 0;
    if (still_ours()) {
        for (int i = 0; i < g_count; i++) poke(&g_rule[i]->target, g_was[i]);
        poke(&g_node->def, g_def); say("the game's crosshair is back");
    }
    g_node = NULL;
}
static int take(void)                           // 1: taken; 0: not there yet; -1: not what was expected
{
    Node *n = node(CROSSHAIR), c; Rule x;
    if (!n || !peek((uintptr_t)n, &c, sizeof c)) return 0;
    if (!c.count || c.count > MAX_RULES || c.def > 8 || !peek((uintptr_t)c.rules, g_rule, 8 * (size_t)c.count)) return -1;
    for (int i = 0; i < c.count; i++) {
        if (!peek((uintptr_t)g_rule[i], &x, sizeof x) || x.target > 8) return -1;
        g_was[i] = x.target;
        for (int k = 0; k < i; k++) if (g_rule[k] == g_rule[i]) return -1;
    }
    for (int id = 0; id < NODES; id++) {        // a rule shared with another element would change that one too
        Node *o = id == CROSSHAIR ? NULL : node(id), d; Rule *r[64];
        if (!o || !peek((uintptr_t)o, &d, sizeof d) || !d.count || d.count > 64 || !peek((uintptr_t)d.rules, r, 8 * (size_t)d.count)) continue;
        for (int i = 0; i < d.count; i++) for (int k = 0; k < c.count; k++) if (r[i] == g_rule[k]) return -1;
    }
    g_node = n; g_count = c.count; g_def = c.def;
    char t[200] = ""; int len = 0, ok = 1;
    for (int i = 0; i < g_count; i++) len += snprintf(t + len, sizeof t - len, " %u", g_was[i]);
    for (int i = 0; i < g_count; i++) if (g_was[i]) ok &= poke(&g_rule[i]->target, turned(g_was[i]));
    ok &= poke(&n->def, turned(g_def));
    if (!ok) {
        for (int i = 0; i < g_count; i++) poke(&g_rule[i]->target, g_was[i]);
        poke(&n->def, g_def); g_node = NULL; return -1;
    }
    say("the game's crosshair is hidden (rules%s, default %u)", t, g_def);
    return 1;
}
static void VISE_CALL script(void *u)
{
    (void)u; int refused = 0, age = 0;
    while (!g_stop && g_host->script_wait(g_host->ctx, 0) == VISE_OK && !g_stop) {
        mods_page_script();
        g_tick = GetTickCount();
        if (!g_val[ON]) { if (g_node) give_back(); refused = 0; continue; }
        if (refused) continue;
        if (still_ours()) { if (age < 5 && ++age == 5) g_ready = 1; continue; }   // before that the state is the old one
        g_ready = 0; g_node = NULL; age = 0;
        if (take() < 0) { refused = 1; say("the game's crosshair is not as expected: nothing is changed"); }
    }
}

// ---- drawing
// ViceHook draws a plugin's rectangles and outlines with square corners only, but has a call of its own that rounds them:
// parts of the window, the radius and the line (inside the edge; 0: filled) in window heights. NULL under VISE.
static void (*g_round)(float x, float y, float w, float h, uint32_t from, uint32_t to, int across, float radius, float line);
static void rounded(const vise_draw_api_v1 *d, float cx, float cy, float rad, float line, float r, float g, float b, float a)
{
    float w = d->viewport_width, h = d->viewport_height;
    uint32_t c = (uint32_t)(r * 255 + .5f) << 24 | (uint32_t)(g * 255 + .5f) << 16 | (uint32_t)(b * 255 + .5f) << 8 | (uint32_t)(a * 255 + .5f);
    g_round((cx - rad) / w, (cy - rad) / h, 2 * rad / w, 2 * rad / h, c, c, 0, rad / h, line / h);
}
static void disc(const vise_draw_api_v1 *d, float cx, float cy, float size, float r, float g, float b, float a)
{
    if (g_round) rounded(d, cx, cy, size / 2, 0, r, g, b, a);
    else d->draw_rect(d->ctx, cx - size / 2, cy - size / 2, size, size, r, g, b, a, size / 2);
}
typedef struct { const vise_draw_api_v1 *d; float r, g, b, a, o; } Pen;
static void box(const Pen *p, float x, float y, float w, float h)
{
    const vise_draw_api_v1 *d = p->d; float o = p->o, a = p->a * .85f;
    if (o > 0) {                                // around it, not under it: a see-through crosshair keeps its colour
        d->draw_rect(d->ctx, x - o, y - o, w + 2 * o, o, 0, 0, 0, a, 0); d->draw_rect(d->ctx, x - o, y + h, w + 2 * o, o, 0, 0, 0, a, 0);
        d->draw_rect(d->ctx, x - o, y, o, h, 0, 0, 0, a, 0); d->draw_rect(d->ctx, x + w, y, o, h, 0, 0, 0, a, 0);
    }
    d->draw_rect(d->ctx, x, y, w, h, p->r, p->g, p->b, p->a, 0);
}
static void ring(const vise_draw_api_v1 *d, float cx, float cy, float rad, float t, float r, float g, float b, float a)
{
    if (g_round) { rounded(d, cx, cy, rad + t / 2, t, r, g, b, a); return; }
    d->draw_rect_outline(d->ctx, cx - rad, cy - rad, 2 * rad, 2 * rad, r, g, b, a, rad, t);
}
static void crosshair(const vise_draw_api_v1 *d, float cx, float cy)
{
    LONG v[N_SET]; for (int i = 0; i < N_SET; i++) v[i] = g_val[i];
    float k = d->viewport_height / 1080.0f;     // the numbers are pixels of a 1080p picture
    #define PX(n, least) ((n) ? fmaxf(least, roundf((float)(n) * k)) : 0.0f)
    float size = PX(v[LENGTH], 1), gap = PX(v[GAP], 1), t = PX(v[THICK], 1), o = PX(v[OUTLINE], 1);
    float x = roundf(cx - t / 2), y = roundf(cy - t / 2);
    const float *c = RGB[v[COLOUR]]; Pen p = { d, c[0], c[1], c[2], (float)v[OPACITY] / 100, o };
    float mx = x + t / 2, my = y + t / 2;
    switch (v[SHAPE]) {
    case CROSS_DOT: box(&p, x, y, t, t); __attribute__((fallthrough));
    case CROSS: case T_SHAPE:
        if (v[SHAPE] != T_SHAPE) box(&p, x, y - gap - size, t, size);
        box(&p, x, y + t + gap, t, size); box(&p, x - gap - size, y, size, t); box(&p, x + t + gap, y, size, t);
        break;
    case CIRCLE_DOT: box(&p, x, y, t, t); __attribute__((fallthrough));
    case CIRCLE:
        if (o > 0) { ring(d, mx, my, size + (t + o) / 2, o, 0, 0, 0, p.a * .85f); if (size > (t + o) / 2) ring(d, mx, my, size - (t + o) / 2, o, 0, 0, 0, p.a * .85f); }
        ring(d, mx, my, size, t, p.r, p.g, p.b, p.a);
        break;
    default: {
        float s = size, e = s + 2 * o;
        if (o > 0) disc(d, cx, cy, e, 0, 0, 0, p.a * .85f);
        disc(d, cx, cy, s, p.r, p.g, p.b, p.a);
    } }
}
static void VISE_CALL on_draw(void *u, const vise_draw_api_v1 *d)
{
    (void)u; uint32_t state; DWORD now = GetTickCount(); Node *n = g_node;
    if (g_stop || !d || d->size < offsetof(vise_draw_api_v1, draw_text) || !g_val[ON] || d->viewport_height < 1) return;
    int wanted = g_ready && now - g_tick < 300 && n && peek((uintptr_t)&n->state, &state, 4) && state == WANTED;
    if (!wanted && g_preview && (LONG)(g_preview - now) <= 0) g_preview = 0;
    if (wanted || (g_preview && !mods_page_open())) crosshair(d, d->viewport_width / 2, d->viewport_height / 2);
}

// ---- the page in VISE's menu
static HMODULE g_menu; static const vise_menu_ext_v1 *g_ext; static vise_menu_ext_handle_t g_page, g_row[N_SET], g_back;
static void VISE_CALL on_value(void *which, int32_t v)
{
    int i = (int)(intptr_t)which;
    g_val[i] = v < SET[i].lo ? SET[i].lo : v > SET[i].hi ? SET[i].hi : v;
    show_for(5000); InterlockedExchange(&g_dirty, 1);
}
static void VISE_CALL on_reset(void *u) { (void)u; InterlockedExchange(&g_reset, 1); }
static HMODULE hold_menu(void)                  // the newest vise-menu, kept loaded until FreeLibrary
{
    static HMODULE all[2048]; DWORD bytes = 0; HMODULE best = NULL, held = NULL; long best_n = -1;
    HMODULE vh = vicehook(g_host);
    if (vh) return vh;
    if (!EnumProcessModules(GetCurrentProcess(), all, sizeof all, &bytes)) return NULL;
    for (DWORD i = 0; i < bytes / sizeof *all && i < 2048; i++) {
        wchar_t name[MAX_PATH];
        if (!GetModuleBaseNameW(GetCurrentProcess(), all[i], name, MAX_PATH) || _wcsnicmp(name, L"vise-menu.", 10) != 0) continue;
        long n = wcstol(name + 10, NULL, 10); if (n > best_n) best_n = n, best = all[i];
    }
    return best && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)best, &held) ? held : NULL;
}
static void menu_show(void)
{
    if (!g_ext) return;
    for (int i = 0; i < N_SET; i++) {
        if (i == ON) g_ext->set_toggle_state(g_row[i], g_val[i]);
        else if (SET[i].names) g_ext->set_list_index(g_row[i], g_val[i]);
        else g_ext->set_int(g_row[i], g_val[i]);
    }
}
static void menu_in(HMODULE m)
{
    const vise_menu_ext_v1 *e = menu_table(m); int ok = 1;
    g_menu = m; g_ext = NULL;
    if (!e || e->abi_major != VISE_MENU_EXT_ABI_MAJOR || e->size < offsetof(vise_menu_ext_v1, register_info)) { say("this vise-menu is too old (VISE 1.2 is needed): settings in CustomCrosshair.ini only"); return; }
    if (e->register_submenu(PAGE, "Custom Crosshair", "Your own crosshair instead of the game's.", &g_page) != VISE_OK) { say("the page in %s was refused: settings in CustomCrosshair.ini only", MENU_NAME); return; }
    for (int i = 0; i < N_SET; i++) {
        void *u = (void *)(intptr_t)i;
        ok &= (i == ON ? e->register_toggle(PAGE, SET[i].label, SET[i].help, g_val[i], on_value, u, &g_row[i])
             : SET[i].names ? e->register_list(PAGE, SET[i].label, SET[i].help, SET[i].names, (uint32_t)SET[i].hi + 1, g_val[i], on_value, u, &g_row[i])
             : e->register_int(PAGE, SET[i].label, SET[i].help, g_val[i], SET[i].lo, SET[i].hi, SET[i].step, on_value, u, &g_row[i])) == VISE_OK;
    }
    ok &= e->register_action(PAGE, "Reset Defaults", "Put all of these back to normal.", on_reset, NULL, &g_back) == VISE_OK;
    g_ext = e; say(ok ? "page added to %s" : "%s refused some rows", MENU_NAME);
}
static DWORD WINAPI worker(LPVOID u)
{
    (void)u;
    while (!g_stop) {
        HMODULE m = hold_menu();
        if (m != g_menu) { g_menu = NULL; g_ext = NULL; if (m) menu_in(m); }
        if (InterlockedExchange(&g_reset, 0)) { for (int i = 0; i < N_SET; i++) g_val[i] = SET[i].def; menu_show(); show_for(5000); g_dirty = 1; }
        if (InterlockedExchange(&g_show, 0)) menu_show();
        if (InterlockedExchange(&g_dirty, 0)) save_settings();
        else if (read_settings(0)) { menu_show(); show_for(5000); }
        if (m) FreeLibrary(m);
        mods_page_tick();
        Sleep(300);
    }
    if (g_dirty) save_settings();
    HMODULE m = hold_menu();
    if (m && m == g_menu && g_ext) { for (int i = 0; i < N_SET; i++) g_ext->unregister_item(g_row[i]); g_ext->unregister_item(g_back); g_ext->unregister_submenu(g_page); }
    if (m) FreeLibrary(m);
    return 0;
}

// ---- the tab in the pause menu
static void tab_row(int i, mp_row *r)
{
    *r = (mp_row){ i == ON ? MP_TOGGLE : SET[i].names ? MP_CHOICE : MP_SLIDER, SET[i].label, SET[i].help, i == ON ? "General" : i == SHAPE ? "Look" : i == LENGTH ? "Lines" : NULL, SET[i].names, SET[i].lo, SET[i].hi, SET[i].step, SET[i].def };
}
static int tab_get(int i) { return g_val[i]; }
static void tab_set(int i, int v)
{
    g_val[i] = v < SET[i].lo ? SET[i].lo : v > SET[i].hi ? SET[i].hi : v;
    InterlockedExchange(&g_show, 1); InterlockedExchange(&g_dirty, 1);
}
static const mp_mod TAB = { .size = sizeof TAB, .version = MP_VERSION, .title = "Crosshair", .order = 10, .rows = N_SET, .row = tab_row, .get = tab_get, .set = tab_set, .preview = crosshair, .name = "Custom Crosshair", .key = "custom-crosshair", .ver = VERSION, .ini = g_ini };

static HMODULE g_self;
VISE_PLUGIN_ENTRY(const vise_host_api_v1 *host, vise_plugin_info_v1 *info)
{
    if (!host || !info || host->abi_major != VISE_ABI_MAJOR || host->size < offsetof(vise_host_api_v1, register_key)) return VISE_ERR_ABI_MISMATCH;
    g_host = host;
    GetModuleFileNameW(g_self, g_ini, MAX_PATH);
    wchar_t *s = wcsrchr(g_ini, L'\\'); _snwprintf(s ? s + 1 : g_ini, MAX_PATH - (s ? s + 1 - g_ini : 0), L"CustomCrosshair.ini"); g_ini[MAX_PATH - 1] = 0;
    read_settings(1); g_game = find_game();
    HMODULE vh = vicehook(host);
    if (vh) { *(FARPROC *)&g_round = GetProcAddress(vh, "drawGradient"); FreeLibrary(vh); }
    if (!g_game) say("this is not game build 1.0.2.1: nothing is done");
    else if (host->register_hud(host->ctx, on_draw, NULL, &g_hud) != VISE_OK) say("VISE cannot draw over the game here: nothing is done");
    else if (host->register_script(host->ctx, script, NULL, &g_script) != VISE_OK) say("VISE refused the script: nothing is done");
    else { mods_page_join(host, &TAB); g_thread = CreateThread(NULL, 0, worker, NULL, 0, NULL); say(VERSION " loaded"); }
    *info = (vise_plugin_info_v1){ sizeof *info, VISE_ABI_MAJOR, host->abi_minor < VISE_ABI_MINOR ? host->abi_minor : VISE_ABI_MINOR,
        { NAME, sizeof NAME - 1 }, { VERSION, sizeof VERSION - 1 }, { "davehornik", 10 } };
    return VISE_OK;
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1 *host)
{
    g_stop = 1;
    if (host && vise_handle_valid(g_hud)) host->unregister_hud(host->ctx, g_hud);
    if (host && vise_handle_valid(g_script)) host->unregister_script(host->ctx, g_script);
    if (g_thread) { WaitForSingleObject(g_thread, 3000); CloseHandle(g_thread); g_thread = NULL; }
    mods_page_leave();
    if (g_node) give_back();
    g_host = NULL;
}
BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID r) { (void)r; if (why == DLL_PROCESS_ATTACH) { g_self = self; DisableThreadLibraryCalls(self); } return TRUE; }
