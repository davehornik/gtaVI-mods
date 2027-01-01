// Stands in for ViceHook.dll: its menu registry (the same limits), its log and its rounded rectangle. The rows look like
// mock_menu.c's, so the same tests run on both; a press goes the way ViceMenu's does.
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "../vise.h"
typedef struct { uint32_t size; int kind; const char *label, *options; int value, min, max, step, link; void (*fn)(int, int, int, void *); void *ctx; } Item;
typedef struct { char label[64]; int kind, v, lo, hi, step; void *fn, *user; char text[64]; } Row;
#define API __declspec(dllexport)
API Row rows[32]; API int pages, live, wrong; API char options[32][256];
API void (VISE_CALL *sink)(void *, vise_log_level_t, vise_str_view_t);
API void (*grad)(float, float, float, float, uint32_t, uint32_t, int, float, float);
static Item it[32]; static int page; static HMODULE owner; static CRITICAL_SECTION cs;
#define IN EnterCriticalSection(&cs)
#define OUT LeaveCriticalSection(&cs)
API void VISE_CALL host_log(void *c, vise_log_level_t l, vise_str_view_t m) { sink(c, l, m); }
API void drawGradient(float x, float y, float w, float h, uint32_t a, uint32_t b, int s, float r, float l) { if (grad) grad(x, y, w, h, a, b, s, r, l); }
static int clampv(Item *i, int v) { if (i->kind == 1) return v != 0; if (i->kind == 2) { int n = 0; for (const char *c = options[i - it]; *c; c++) n += *c == '\n'; return v < 0 ? 0 : v > n ? n : v; } if (i->kind == 3) return v < i->min ? i->min : v > i->max ? i->max : v; return 0; }
static void VISE_CALL use(void *u, int v)        // the player on a row; the callback runs without the lock
{
    Row *r = u; int i = r - rows - 1; IN; Item c = it[i]; if (!page || i >= live || c.kind > 3) { OUT; return; }
    if (c.kind) { v = clampv(&it[i], v); r->v = v; } else v = 0; OUT; c.fn(page, i, v, c.ctx);
}
API int menuPageAdd(HMODULE m, const char *t) { if (!t || !*t || strlen(t) > 128) return 0; IN; if (page) wrong++; owner = m; pages++; page = 40 + pages; live = 0; OUT; return page; }
API int menuItemAdd(int p, const Item *i)
{
    if (!i || i->size < sizeof *i || !i->label || !*i->label || strlen(i->label) > 256 || i->kind < 0 || i->kind > 5 || (i->kind == 2 && (!i->options || !*i->options)) || (i->kind == 3 && (i->min > i->max || i->step <= 0))) { wrong++; return -1; }
    IN; if (p != page || live >= 31) { wrong++; OUT; return -1; }
    int n = live++; Row *r = &rows[n + 1]; memset(r, 0, sizeof *r); it[n] = *i; snprintf(options[n], 256, "%s", i->options ? i->options : "");
    snprintf(r->label, 64, "%s", i->label); char *s = i->kind == 5 ? strstr(r->label, ": ") : NULL; if (s) { strcpy(r->text, s + 2); *s = 0; }
    r->lo = i->min; r->hi = i->max; r->step = i->step; r->v = clampv(&it[n], i->value); r->fn = i->fn ? use : NULL; r->user = r; r->kind = i->kind + 1; OUT; return n;
}
API BOOL menuItemSet(int p, int i, int v) { IN; BOOL ok = p == page && i >= 0 && i < live; if (ok) rows[i + 1].v = clampv(&it[i], v); else wrong++; OUT; return ok; }
API BOOL menuPageClear(int p) { IN; BOOL ok = p == page; if (ok) { live = 0; for (int i = 1; i < 32; i++) rows[i].kind = 0; } else wrong++; OUT; return ok; }
API BOOL menuPageRemove(int p) { BOOL ok = menuPageClear(p); IN; if (ok) { page = 0; pages--; } OUT; return ok; }
API HMODULE page_owner(void) { return owner; }
API const void *VISE_CALL vise_menu_get_ext_v1(void) { wrong++; return NULL; }      // the real one has toggles and actions only
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r) { if (why == DLL_PROCESS_ATTACH) InitializeCriticalSection(&cs); return TRUE; }
