// ViceHook (github.com/0x000NULL/vicehook, MIT) runs VISE plugins too, but shows their settings in its own menu:
// ViceMenu -> Plugins. Here that menu looks like vise-menu's extension table, so the rest of the plugin need not care.
// The functions are looked up in the module that called the plugin: nothing of ViceHook is needed to load it.
// One page to a plugin. ViceMenu has no help texts, and a row's text is part of its label.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include "vise.h"
#include "vise_menu_ext.h"

enum { VH_ACTION, VH_TOGGLE, VH_CHOICE, VH_SLIDER, VH_LINK, VH_INFO };
typedef void (*vh_menu_fn)(int page, int item, int value, void *ctx);
typedef struct { uint32_t size; int kind; const char *label, *options; int value, min, max, step, link; vh_menu_fn fn; void *ctx; } vh_item;
typedef struct { int kind; char label[64], text[64], options[256]; volatile LONG value; int lo, hi, step; void *fn, *user; } vh_row;
static struct {
    int (*page_add)(HMODULE, const char *);
    int (*item_add)(int, const vh_item *);
    BOOL (*item_set)(int, int, int);
    BOOL (*page_clear)(int);                     // these two since 0.39.0
    BOOL (*page_remove)(int);
    int page, n;
    vh_row row[32];
} g_vh;

// The ViceHook that runs this plugin, held until FreeLibrary; NULL under VISE.
static HMODULE vicehook(const vise_host_api_v1 *host)
{
    HMODULE m = NULL;
    if (!host || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)(void *)host->log, &m)) return NULL;
    if (GetProcAddress(m, "menuPageAdd") && GetProcAddress(m, "menuItemAdd") && GetProcAddress(m, "menuItemSet")) return m;
    FreeLibrary(m);
    return NULL;
}

static void vh_used(int page, int item, int value, void *ctx)    // on ViceHook's script thread
{
    vh_row *r = ctx;
    if (r->kind == VH_ACTION) { ((vise_menu_action_fn)r->fn)(r->user); return; }
    r->value = value;
    g_vh.item_set(page, item, value);            // the page may just have been filled again with the old one
    ((vise_menu_int_fn)r->fn)(r->user, value);
}
static int vh_put(vh_row *r)
{
    char label[132];
    snprintf(label, sizeof label, r->kind == VH_INFO ? "%s: %s" : "%s", r->label, r->text);
    vh_item it = { sizeof it, r->kind, label, r->kind == VH_CHOICE ? r->options : NULL, r->value, r->lo, r->hi, r->step, 0, r->kind == VH_INFO ? NULL : vh_used, r };
    return g_vh.item_add(g_vh.page, &it);
}
static vise_status_t vh_new(int kind, const char *label, const char *text, int v, int lo, int hi, int step, void *fn, void *user, vise_menu_ext_handle_t *out)
{
    if (!g_vh.page || g_vh.n >= (int)(sizeof g_vh.row / sizeof *g_vh.row)) return VISE_ERR_OUT_OF_MEMORY;
    vh_row *r = &g_vh.row[g_vh.n];
    r->kind = kind; r->value = v; r->lo = lo; r->hi = hi; r->step = step; r->fn = fn; r->user = user;
    snprintf(r->label, sizeof r->label, "%s", label); snprintf(r->text, sizeof r->text, "%s", text);
    if (vh_put(r) != g_vh.n) return VISE_ERR_INVALID_ARG;        // a handle is the row's number + 1
    *out = (vise_menu_ext_handle_t)++g_vh.n;
    return VISE_OK;
}
static vise_status_t VISE_CALL vh_submenu(const char *id, const char *title, const char *help, vise_menu_ext_handle_t *out)
{
    (void)id; (void)help; HMODULE self = NULL;   // the page goes with the module it is given for
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(void *)vh_used, &self);
    g_vh.n = 0; g_vh.page = self ? g_vh.page_add(self, title) : 0; *out = 1;
    return g_vh.page > 0 ? VISE_OK : VISE_ERR_UNAVAILABLE;
}
static vise_status_t VISE_CALL vh_submenu_out(vise_menu_ext_handle_t h)
{
    (void)h;
    if (g_vh.page && g_vh.page_remove) g_vh.page_remove(g_vh.page);      // an older one drops it when the plugin is unloaded
    g_vh.page = g_vh.n = 0;
    return VISE_OK;
}
static vise_status_t VISE_CALL vh_item_out(vise_menu_ext_handle_t h) { (void)h; return VISE_OK; }     // they go with the page
static vise_status_t VISE_CALL vh_action(const char *id, const char *label, const char *help, vise_menu_action_fn fn, void *u, vise_menu_ext_handle_t *out)
{ (void)id; (void)help; return vh_new(VH_ACTION, label, "", 0, 0, 0, 1, (void *)fn, u, out); }
static vise_status_t VISE_CALL vh_toggle(const char *id, const char *label, const char *help, int32_t v, vise_menu_toggle_fn fn, void *u, vise_menu_ext_handle_t *out)
{ (void)id; (void)help; return vh_new(VH_TOGGLE, label, "", v != 0, 0, 1, 1, (void *)fn, u, out); }
static vise_status_t VISE_CALL vh_int(const char *id, const char *label, const char *help, int32_t v, int32_t lo, int32_t hi, int32_t step, vise_menu_int_fn fn, void *u, vise_menu_ext_handle_t *out)
{ (void)id; (void)help; return vh_new(VH_SLIDER, label, "", v, lo, hi, step, (void *)fn, u, out); }
static vise_status_t VISE_CALL vh_list(const char *id, const char *label, const char *help, const char *const *options, uint32_t n, int32_t v, vise_menu_int_fn fn, void *u, vise_menu_ext_handle_t *out)
{
    (void)id; (void)help;
    if (g_vh.n >= (int)(sizeof g_vh.row / sizeof *g_vh.row)) return VISE_ERR_OUT_OF_MEMORY;
    char *to = g_vh.row[g_vh.n].options; size_t at = 0, room = sizeof g_vh.row[0].options;
    for (uint32_t i = 0; i < n; i++) {
        int k = snprintf(to + at, room - at, i ? "\n%s" : "%s", options[i]);
        if (k < 0 || (size_t)k >= room - at) return VISE_ERR_INVALID_ARG;
        at += (size_t)k;
    }
    return vh_new(VH_CHOICE, label, "", v, 0, (int)n - 1, 1, (void *)fn, u, out);
}
static vise_status_t VISE_CALL vh_info(const char *id, const char *label, const char *text, vise_menu_ext_handle_t *out)
{ (void)id; return vh_new(VH_INFO, label, text, 0, 0, 0, 1, NULL, NULL, out); }
static vise_status_t VISE_CALL vh_set(vise_menu_ext_handle_t h, int32_t v)
{
    if (!h || h > (vise_menu_ext_handle_t)g_vh.n) return VISE_ERR_NOT_FOUND;
    g_vh.row[h - 1].value = v;
    return g_vh.item_set(g_vh.page, (int)h - 1, v) ? VISE_OK : VISE_ERR_NOT_FOUND;
}
static vise_status_t VISE_CALL vh_set_text(vise_menu_ext_handle_t h, const char *text)
{
    if (!h || h > (vise_menu_ext_handle_t)g_vh.n) return VISE_ERR_NOT_FOUND;
    if (!strcmp(g_vh.row[h - 1].text, text)) return VISE_OK;
    if (!g_vh.page_clear) return VISE_ERR_NOT_SUPPORTED;
    snprintf(g_vh.row[h - 1].text, sizeof g_vh.row[0].text, "%s", text);
    if (!g_vh.page_clear(g_vh.page)) return VISE_ERR_NOT_FOUND;  // a row's label cannot be changed: all of them again
    for (int i = 0; i < g_vh.n; i++) vh_put(&g_vh.row[i]);
    for (int i = 0; i < g_vh.n; i++) if (g_vh.row[i].kind != VH_ACTION && g_vh.row[i].kind != VH_INFO) g_vh.item_set(g_vh.page, i, g_vh.row[i].value);
    return VISE_OK;
}

// M from vicehook() or a vise-menu: its table, or NULL.
static const vise_menu_ext_v1 *menu_table(HMODULE m)
{
    static const vise_menu_ext_v1 table = {
        .size = offsetof(vise_menu_ext_v1, run_row), .abi_major = VISE_MENU_EXT_ABI_MAJOR, .abi_minor = 2,
        .register_submenu = vh_submenu, .unregister_submenu = vh_submenu_out, .register_action = vh_action, .register_toggle = vh_toggle,
        .unregister_item = vh_item_out, .set_toggle_state = vh_set, .register_int = vh_int, .register_list = vh_list,
        .set_int = vh_set, .set_list_index = vh_set, .register_info = vh_info, .set_info_text = vh_set_text };
    typedef const vise_menu_ext_v1 *(VISE_CALL * get_fn)(void);
    *(FARPROC *)&g_vh.page_add = GetProcAddress(m, "menuPageAdd");
    if (!g_vh.page_add) { get_fn get = (get_fn)(void *)GetProcAddress(m, "vise_menu_get_ext_v1"); return get ? get() : NULL; }
    *(FARPROC *)&g_vh.item_add = GetProcAddress(m, "menuItemAdd"); *(FARPROC *)&g_vh.item_set = GetProcAddress(m, "menuItemSet");
    *(FARPROC *)&g_vh.page_clear = GetProcAddress(m, "menuPageClear"); *(FARPROC *)&g_vh.page_remove = GetProcAddress(m, "menuPageRemove");
    return &table;
}
#define MENU_NAME (g_vh.page_add ? "ViceMenu, Plugins" : "VISE's menu, Extensions & Custom Menus")
