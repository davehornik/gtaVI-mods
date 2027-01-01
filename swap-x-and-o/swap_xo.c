// Swap X and O: O confirms and X cancels in the game's menus (B and A on an Xbox pad).
// Only the game's data is changed (which button the menu actions read), and it is put back when the mod is off.
#include <windows.h>
#include <psapi.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "vise.h"
#include "vise_menu_ext.h"
#include "vicehook.h"
#include "mods_page.h"

#define NAME "SwapXO"
#define VERSION "1.0.0"
#define PAGE "swap_xo"
#define GAME_STAMP 0x6AF783D4u                  // game build 1.0.2.1
#define GAME_SIZE 0x0B06D000u                   // some launchers map it larger
#define RVA_ACTIONS 0x0AB77B90ull               // the pad's actions: { hash, index } at +30h, the actions at +48h
#define ACTION 0x160u                           // size of one; the button of its picture at +28h, its reader at +10h
typedef struct { uint32_t hash; uint16_t index; uint8_t layer, pad; } Entry;

static const vise_host_api_v1 *g_host;
static uintptr_t g_game;
static vise_handle_t g_script;
static HANDLE g_thread;
static wchar_t g_ini[MAX_PATH];
static volatile LONG g_stop;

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
static int poke(uintptr_t at, const void *v, size_t n)
{
    SIZE_T got = 0;
    return WriteProcessMemory(GetCurrentProcess(), (LPVOID)at, v, n, &got) && got == n;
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
enum { ON, SCRIPTS, N_SET };
static const struct { const wchar_t *key; int def, lo, hi; const char *label, *help; } SET[N_SET] = {
    { L"enabled", 1, 0, 1, "Swap X and O", "O confirms and X cancels in menus. Saved to SwapXO.ini." },
    { L"shops", 1, 0, 1, "Also in shops and on screens in the world", "Turn this off if a button does the wrong thing while you play." },
};
static volatile LONG g_val[N_SET], g_dirty, g_reset, g_show;   // g_show: changed on the other page
static FILETIME g_seen;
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
        int v = (int)GetPrivateProfileIntW(L"SwapXO", SET[i].key, SET[i].def, g_ini);
        g_val[i] = v < SET[i].lo ? SET[i].lo : v > SET[i].hi ? SET[i].hi : v;
    }
    return 1;
}
static void save_settings(void)
{
    int ok = 1; wchar_t v[16];
    for (int i = 0; i < N_SET; i++) {
        _snwprintf(v, 16, L"%ld", g_val[i]);
        ok &= WritePrivateProfileStringW(L"SwapXO", SET[i].key, v, g_ini) != 0;
    }
    WritePrivateProfileStringW(NULL, NULL, NULL, g_ini); stamp_of(&g_seen);
    if (!ok) say("SwapXO.ini could not be written: the settings last until the game is closed");
}

// ---- the game's buttons
// An action has a reader, which reads the pad through a pointer to a button, and the button's code for the picture in
// the help text. Both are swapped between "confirm" and "cancel".
#define PAIRS 4
static const struct { const char *name; uint32_t yes, no; } PAIR[PAIRS] = {
    { "game menu", 0x43DBF61F, 0x308588E6 }, { "frontend", 0xC7B5340A, 0x156F7119 }, { "scripts", 0x37933367, 0x22A3B800 }, { "map", 0x8DDDC16E, 0xB28245D7 } };
typedef struct { uintptr_t action, reader; uint64_t button; uint32_t code, tag; } Side;
static struct { Side s[2]; int in; } g_pair[PAIRS];
static int find(uint32_t hash, Entry *e)
{
    uint32_t n; uintptr_t b; uint8_t c[144];    // groups of 16: a byte of the hash each, then the entries
    if (!peek(g_game + RVA_ACTIONS + 0x30, &n, 4) || !peek(g_game + RVA_ACTIONS + 0x38, &b, 8) || !n || n > 4096 || (n & (n - 1))) return 0;
    for (uint32_t i = 0; i < n; i++) {
        if (!peek(b + 144 * i, c, 144)) return 0;
        for (int k = 0; k < 16; k++)
            if (c[k] == (hash & 0x7F) && !memcmp(c + 16 + 8 * k, &hash, 4)) { memcpy(e, c + 16 + 8 * k, 8); return 1; }
    }
    return 0;
}
static int side(uint32_t hash, Side *s)         // reads one action and checks that everything in it fits together
{
    Entry e; uintptr_t all, codes; uint32_t own, tag, n[2], pressed;
    if (!find(hash, &e) || !e.index || !peek(g_game + RVA_ACTIONS + 0x48, &all, 8)) return 0;
    s->action = all + (uintptr_t)ACTION * e.index;
    if (!peek(s->action + 0x128, &own, 4) || own != hash || !peek(s->action + 4, &n[0], 4) || !peek(s->action + 0x1C, &n[1], 4) || n[0] != 1 || n[1] != 1) return 0;
    if (!peek(s->action + 0x20, &codes, 8) || codes != s->action + 0x28 || !peek(codes, &s->code, 4) || !peek(s->action + 0x10, &s->reader, 8)) return 0;
    s->tag = e.index | (uint32_t)e.layer << 16;
    if (!peek(s->reader + 0x18, &tag, 4) || tag != s->tag || !peek(s->reader + 0x10, &s->button, 8)) return 0;
    return peek((uintptr_t)s->button + 8, &codes, 8) && peek(codes, &pressed, 4) && pressed == s->code;
}
static int holds(int i)                         // are both still swapped?
{
    for (int k = 0; k < 2; k++) {
        const Side *s = &g_pair[i].s[k], *o = &g_pair[i].s[!k]; uint32_t code, own, tag; uint64_t button; uintptr_t reader;
        if (!peek(s->action + 0x128, &own, 4) || own != (k ? PAIR[i].no : PAIR[i].yes) || !peek(s->action + 0x28, &code, 4) || code != o->code ||
            !peek(s->action + 0x10, &reader, 8) || reader != s->reader || !peek(reader + 0x18, &tag, 4) || tag != s->tag || !peek(reader + 0x10, &button, 8) || button != o->button) return 0;
    }
    return 1;
}
static int put_back(int i)                      // only what still holds our value; the rest is the game's by now
{
    int n = 0;
    for (int k = 0; k < 2 && g_pair[i].in; k++) {
        const Side *s = &g_pair[i].s[k], *o = &g_pair[i].s[!k]; uint32_t code, own, tag; uint64_t button; uintptr_t reader;
        if (!peek(s->action + 0x128, &own, 4) || own != (k ? PAIR[i].no : PAIR[i].yes)) continue;
        if (peek(s->action + 0x28, &code, 4) && code == o->code) n += poke(s->action + 0x28, &s->code, 4);
        if (peek(s->action + 0x10, &reader, 8) && reader == s->reader && peek(reader + 0x18, &tag, 4) && tag == s->tag && peek(reader + 0x10, &button, 8) && button == o->button)
            n += poke(reader + 0x10, &s->button, 8);
    }
    if (g_pair[i].in) say("%s: back to normal (%d of 4)", PAIR[i].name, n);
    g_pair[i].in = 0; return n;
}
static int swap(int i)                          // 0: cannot be done (yet)
{
    Side *s = g_pair[i].s; int ok = 1;
    if (!side(PAIR[i].yes, &s[0]) || !side(PAIR[i].no, &s[1]) || s[0].code == s[1].code || s[0].button == s[1].button) return 0;
    g_pair[i].in = 1;
    for (int k = 0; k < 2; k++) ok &= poke(s[k].reader + 0x10, &s[!k].button, 8) && poke(s[k].action + 0x28, &s[!k].code, 4);
    if (!ok) { put_back(i); return 0; }
    say("%s: swapped (confirm %x, cancel %x)", PAIR[i].name, s[1].code, s[0].code);
    return 1;
}
static void VISE_CALL script(void *u)
{
    (void)u; int tries[PAIRS] = { 0 }, wait = 0;
    while (!g_stop && g_host->script_wait(g_host->ctx, 0) == VISE_OK && !g_stop) {
        mods_page_script();
        if (wait > 0) wait--;
        for (int i = 0; i < PAIRS; i++) {
            if (!g_val[ON] || (i == 2 && !g_val[SCRIPTS])) { put_back(i); tries[i] = 0; continue; }
            if (g_pair[i].in && holds(i)) continue;
            put_back(i);                        // new, or the game set its buttons anew (another layout)
            if (wait || tries[i] >= 20) continue;
            if (swap(i)) tries[i] = 0; else if (++tries[i] == 20) say("%s: the buttons are not as expected, nothing is changed", PAIR[i].name);
        }
        if (!wait) wait = 60;
    }
}

// ---- the page in VISE's menu
static HMODULE g_menu; static const vise_menu_ext_v1 *g_ext; static vise_menu_ext_handle_t g_page, g_row[N_SET], g_back;
static void VISE_CALL on_value(void *which, int32_t v)
{
    int i = (int)(intptr_t)which;
    g_val[i] = v < SET[i].lo ? SET[i].lo : v > SET[i].hi ? SET[i].hi : v;
    InterlockedExchange(&g_dirty, 1);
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
    for (int i = 0; i < N_SET; i++) g_ext->set_toggle_state(g_row[i], g_val[i]);
}
static void menu_in(HMODULE m)
{
    const vise_menu_ext_v1 *e = menu_table(m); int ok = 1;
    g_menu = m; g_ext = NULL;
    if (!e || e->abi_major != VISE_MENU_EXT_ABI_MAJOR || e->size < offsetof(vise_menu_ext_v1, is_menu_open)) { say("this vise-menu is too old: settings in SwapXO.ini only"); return; }
    if (e->register_submenu(PAGE, "Swap X and O", "O confirms and X cancels in menus.", &g_page) != VISE_OK) { say("the page in %s was refused: settings in SwapXO.ini only", MENU_NAME); return; }
    for (int i = 0; i < N_SET; i++) {
        void *u = (void *)(intptr_t)i;
        ok &= e->register_toggle(PAGE, SET[i].label, SET[i].help, g_val[i], on_value, u, &g_row[i]) == VISE_OK;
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
        if (InterlockedExchange(&g_reset, 0)) { for (int i = 0; i < N_SET; i++) g_val[i] = SET[i].def; menu_show(); g_dirty = 1; }
        if (InterlockedExchange(&g_show, 0)) menu_show();
        if (InterlockedExchange(&g_dirty, 0)) save_settings();
        else if (read_settings(0)) { menu_show(); }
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
    *r = (mp_row){ MP_TOGGLE, SET[i].label, SET[i].help, i == ON ? "Menus" : NULL, NULL, 0, 1, 1, SET[i].def };
}
static int tab_get(int i) { return g_val[i]; }
static void tab_set(int i, int v)
{
    g_val[i] = v < SET[i].lo ? SET[i].lo : v > SET[i].hi ? SET[i].hi : v;
    InterlockedExchange(&g_show, 1); InterlockedExchange(&g_dirty, 1);
}
static const mp_mod TAB = { .size = sizeof TAB, .version = MP_VERSION, .title = "Swap X/O", .order = 40, .rows = N_SET, .row = tab_row, .get = tab_get, .set = tab_set, .name = "Swap X and O", .key = "swap-x-and-o", .ver = VERSION, .ini = g_ini };

static HMODULE g_self;
VISE_PLUGIN_ENTRY(const vise_host_api_v1 *host, vise_plugin_info_v1 *info)
{
    if (!host || !info || host->abi_major != VISE_ABI_MAJOR || host->size < offsetof(vise_host_api_v1, register_hud)) return VISE_ERR_ABI_MISMATCH;
    g_host = host;
    GetModuleFileNameW(g_self, g_ini, MAX_PATH);
    wchar_t *s = wcsrchr(g_ini, L'\\'); _snwprintf(s ? s + 1 : g_ini, MAX_PATH - (s ? s + 1 - g_ini : 0), L"SwapXO.ini"); g_ini[MAX_PATH - 1] = 0;
    read_settings(1); g_game = find_game();
    if (!g_game) say("this is not game build 1.0.2.1: nothing is done");
    else if (host->register_script(host->ctx, script, NULL, &g_script) != VISE_OK) say("VISE refused the script: nothing is done");
    else { mods_page_join(host, &TAB); g_thread = CreateThread(NULL, 0, worker, NULL, 0, NULL); say(VERSION " loaded"); }
    *info = (vise_plugin_info_v1){ sizeof *info, VISE_ABI_MAJOR, host->abi_minor < VISE_ABI_MINOR ? host->abi_minor : VISE_ABI_MINOR,
        { NAME, sizeof NAME - 1 }, { VERSION, sizeof VERSION - 1 }, { "davehornik", 10 } };
    return VISE_OK;
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1 *host)
{
    g_stop = 1;
    if (host && vise_handle_valid(g_script)) host->unregister_script(host->ctx, g_script);
    if (g_thread) { WaitForSingleObject(g_thread, 3000); CloseHandle(g_thread); g_thread = NULL; }
    mods_page_leave();
    for (int i = 0; i < PAIRS; i++) put_back(i);
    g_host = NULL;
}
BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID r) { (void)r; if (why == DLL_PROCESS_ATTACH) { g_self = self; DisableThreadLibraryCalls(self); } return TRUE; }
