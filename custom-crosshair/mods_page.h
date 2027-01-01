// Esc -> VISE Plugins -> madPsyko's Mods: one of the game's own settings pages, with a tab for each of these mods that is installed.
// Every mod carries this file. They meet in a piece of shared memory named after the process; the one with the newest page
// (then the one that came first) adds the entry and fills the page, the others only lend their rows. When it goes, another takes over.
// The structs below are the agreement between mods of different ages: only ever add to their ends.
// The game draws the page, reads the pad and has Restore Default; VISE (core/include/vise/game_ui.hpp, MIT) lets us fill it.
#pragma once
#include <windows.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "vise.h"

#define MP_TITLE "madPsyko's Mods"
#define MP_VERSION 2                             // of what is done with the rows; raise it with every change
enum { MP_TOGGLE, MP_CHOICE, MP_SLIDER };
typedef struct { int kind; const char *label, *help, *section; const char *const *names; int lo, hi, step, def; } mp_row;   // section: a heading above this row, or NULL; names: of a choice, from lo on
typedef struct {
    uint32_t size, version;
    const char *title;                           // of the tab
    int order, rows;
    void (*row)(int i, mp_row *out);
    int (*get)(int i);
    void (*set)(int i, int v);                   // on the drawing thread or the game's, so only note it
    void (*preview)(const vise_draw_api_v1 *d, float cx, float cy);     // or NULL
    const char *name, *key, *ver;                // for the updates: what it is called, its folder in the repository, the version
    const wchar_t *ini;                          // its settings file; ours lies next to it
} mp_mod;
#define MP_MODS 32
typedef struct {
    uint32_t magic, size;
    SRWLOCK lock;
    const mp_mod *volatile mod[MP_MODS];
    const mp_mod *volatile owner;
    volatile LONG open, asked;                   // asked: for newer versions, by one of them
} mp_shared;

// the part of vise_gameui_api_v1 used here; MP_AT checks the places, which are those of the real header
typedef struct { uint32_t size, kind; const char *label, *help; int32_t value, lo, hi, step, def; float f[5]; const char *const *options; uint32_t count, flags; } mp_desc;
typedef void (VISE_CALL *mp_closed_fn)(void *user, uint32_t page);
typedef struct {
    uint32_t size, version, available, pad; void *ctx; void *a0;
    vise_status_t (VISE_CALL *notice)(void *, int32_t, const char *, const char *, uint64_t, float, const char *const *, uint32_t, uint32_t *); void *a[69];
    vise_status_t (VISE_CALL *picture)(void *, const char *, uint32_t, uint32_t, const uint8_t *, size_t, uint64_t *); void *g[24];
    vise_status_t (VISE_CALL *create)(void *, const char *, uint32_t *), (VISE_CALL *destroy)(void *, uint32_t), (VISE_CALL *tab)(void *, uint32_t, const char *, uint32_t *), (VISE_CALL *section)(void *, uint32_t, const char *, uint32_t *),
        (VISE_CALL *row)(void *, uint32_t, const mp_desc *, uint32_t *), (VISE_CALL *put)(void *, uint32_t, int32_t); void *b[2];
    vise_status_t (VISE_CALL *poll)(void *, uint32_t, int32_t *, float *, int32_t *), (VISE_CALL *open)(void *, uint32_t), (VISE_CALL *is_open)(void *, uint32_t, int32_t *); void *c;
    vise_status_t (VISE_CALL *focused)(void *, uint32_t, uint32_t *); void *d[7];
    vise_status_t (VISE_CALL *on_closed)(void *, uint32_t, mp_closed_fn, void *);
} mp_ui;
#define MP_AT(f, n) _Static_assert(offsetof(mp_ui, f) == n, #f)
MP_AT(notice, 32); MP_AT(picture, 592); MP_AT(create, 792); MP_AT(row, 824); MP_AT(put, 832); MP_AT(poll, 856); MP_AT(is_open, 872); MP_AT(focused, 888); MP_AT(on_closed, 952); _Static_assert(sizeof(mp_desc) == 80, "row");

#define MP_ROWS 256
static struct {
    HANDLE map; mp_shared *s; const mp_mod *me; const vise_host_api_v1 *host; mp_ui ui;
    vise_handle_t entry, hud; DWORD since, retry; int told;
    uint32_t page, watched; int seen, n;         // the page of this visit, if any; seen: it came up
    struct { const mp_mod *m; int i, lo, was, have; uint32_t id; } row[MP_ROWS];
} g_mp;

static void mp_say(const char *t) { if (g_mp.host) g_mp.host->log(g_mp.host->ctx, VISE_LOG_INFO, (vise_str_view_t){ t, strlen(t) }); }
static int mp_lock(int ms)                       // a mod that crashed while drawing may never give it back
{
    for (int i = 0; !TryAcquireSRWLockExclusive(&g_mp.s->lock); i++) { if (i >= ms) return 0; Sleep(1); }
    return 1;
}
static void mp_unlock(void) { ReleaseSRWLockExclusive(&g_mp.s->lock); }
static __attribute__((unused)) int mods_page_open(void) { return g_mp.s && g_mp.s->open; }

#include "mods_update.h"

// ---- the page; all of this with the lock held, except what says otherwise
static int mp_here(const mp_mod *m) { if (m == &MU_TAB) return 1; for (int i = 0; i < MP_MODS; i++) if (g_mp.s->mod[i] == m) return 1; return 0; }
static void mp_collect(void)                     // what the player changed, to the mods
{
    for (int k = 0; k < g_mp.n; k++) {
        int32_t v, changed;
        if (!mp_here(g_mp.row[k].m) || g_mp.ui.poll(g_mp.ui.ctx, g_mp.row[k].id, &v, NULL, &changed) != VISE_OK || (v += g_mp.row[k].lo) == g_mp.row[k].was) continue;
        g_mp.row[k].was = g_mp.row[k].have = v; g_mp.row[k].m->set(g_mp.row[k].i, v);
    }
}
static void mp_mirror(void)                      // what changed otherwise (by another row, in the other menu, in the file), to the page
{
    for (int k = 0; k < g_mp.n; k++) {
        if (!mp_here(g_mp.row[k].m)) continue;
        int32_t v = g_mp.row[k].m->get(g_mp.row[k].i), changed; if (v == g_mp.row[k].have) continue;
        g_mp.row[k].have = v; if (g_mp.ui.put(g_mp.ui.ctx, g_mp.row[k].id, v - g_mp.row[k].lo) != VISE_OK) continue;
        if (g_mp.ui.poll(g_mp.ui.ctx, g_mp.row[k].id, &v, NULL, &changed) == VISE_OK) g_mp.row[k].was = v + g_mp.row[k].lo;
    }
}
static uint32_t mp_end(void) { uint32_t p = g_mp.page; if (p) mp_collect(); g_mp.page = 0; g_mp.n = g_mp.seen = 0; g_mp.s->open = 0; return p; }     // gives the page to destroy, without the lock
static int mp_build(void)
{
    const mp_mod *tab[MP_MODS + 1]; int n = 0; mp_ui *u = &g_mp.ui; uint32_t t, sec = 0;
    for (int i = 0; i < MP_MODS; i++) {
        const mp_mod *m = g_mp.s->mod[i]; int k = n; if (!m) continue;
        while (k && tab[k - 1]->order > m->order) { tab[k] = tab[k - 1]; k--; }
        tab[k] = m; n++;
    }
    if (n > 7) n = 7;                            // VISE's limit is 8
    tab[n++] = &MU_TAB;
    g_mp.n = g_mp.seen = 0;
    if (u->create(u->ctx, MP_TITLE, &g_mp.page) != VISE_OK) { g_mp.page = 0; return 0; }
    for (int k = 0; k < n; k++) {
        const mp_mod *m = tab[k];
        if (u->tab(u->ctx, g_mp.page, m->title, &t) != VISE_OK) return 0;
        for (int i = 0; i < m->rows && g_mp.n < MP_ROWS; i++) {
            mp_row r = { 0 }; m->row(i, &r); int v = m->get(i), lo = r.kind == MP_CHOICE ? r.lo : 0;
            if ((!i || r.section) && u->section(u->ctx, t, r.section ? r.section : m->title, &sec) != VISE_OK) return 0;
            mp_desc d = { .size = sizeof d, .kind = r.kind == MP_TOGGLE ? 0 : r.kind == MP_CHOICE ? 3 : 1, .label = r.label, .help = r.help, .value = v - lo, .lo = r.lo, .hi = r.hi, .step = r.step, .def = r.def - lo };
            if (r.kind == MP_CHOICE) { d.options = r.names; d.count = (uint32_t)(r.hi - r.lo + 1); }
            g_mp.row[g_mp.n].m = m; g_mp.row[g_mp.n].i = i; g_mp.row[g_mp.n].lo = lo; g_mp.row[g_mp.n].was = g_mp.row[g_mp.n].have = v;
            if (u->row(u->ctx, sec, &d, &g_mp.row[g_mp.n].id) != VISE_OK) return 0;
            int32_t got, changed; if (u->poll(u->ctx, g_mp.row[g_mp.n].id, &got, NULL, &changed) == VISE_OK) g_mp.row[g_mp.n].was = got + lo;    // as rounded to a step: no change of the player's
            g_mp.n++;
        }
    }
    return 1;
}
static void VISE_CALL mp_closed(void *user, uint32_t page)       // by VISE, once it is left; the game may still be paused
{
    (void)user; if (!g_mp.s || !mp_lock(1000)) return;
    uint32_t p = page == g_mp.page ? mp_end() : 0; mp_unlock();
    if (p) g_mp.ui.destroy(g_mp.ui.ctx, p);
}
static int32_t VISE_CALL mp_chosen(void *user, vise_handle_t h)
{
    (void)user; (void)h; uint32_t old = 0, p; int fresh = 0, ok = 1; if (!mp_lock(50)) return 1;
    if (g_mp.page && g_mp.seen) old = mp_end();  // nobody told us it was left
    if (!g_mp.page) { fresh = 1; ok = mp_build(); }                      // otherwise it was asked for and never came up: again
    p = g_mp.page; if (!ok) { g_mp.page = 0; g_mp.n = 0; } mp_unlock();
    if (old) g_mp.ui.destroy(g_mp.ui.ctx, old);
    if (ok && fresh) { ok = g_mp.ui.on_closed(g_mp.ui.ctx, p, mp_closed, NULL) == VISE_OK; if (ok) g_mp.watched = p; }
    if (ok && g_mp.ui.open(g_mp.ui.ctx, p) == VISE_OK) return 1;         // may call us back, so without the lock
    mp_say(MP_TITLE ": the page could not be opened");
    if (mp_lock(1000)) { if (g_mp.page == p) { g_mp.page = 0; g_mp.n = 0; } mp_unlock(); }
    if (p) g_mp.ui.destroy(g_mp.ui.ctx, p);
    return 1;
}
static void VISE_CALL mp_draw(void *user, const vise_draw_api_v1 *d)     // over the page: changes count at once, and a mod may show what they do
{
    (void)user; if (!g_mp.s || !g_mp.page || !d || !TryAcquireSRWLockExclusive(&g_mp.s->lock)) return;
    int32_t on = 0; uint32_t id = 0; const mp_mod *m = NULL;
    if (g_mp.page && g_mp.ui.is_open(g_mp.ui.ctx, g_mp.page, &on) == VISE_OK) {
        g_mp.s->open = on;
        if (on) {
            g_mp.seen = 1; mp_collect(); mp_mirror();
            if (g_mp.ui.focused(g_mp.ui.ctx, g_mp.page, &id) == VISE_OK && id) for (int k = 0; k < g_mp.n; k++) if (g_mp.row[k].id == id && mp_here(g_mp.row[k].m)) m = g_mp.row[k].m;
        }
    }
    if (m && m->preview && d->size >= offsetof(vise_draw_api_v1, push_clip_rect) && d->draw_rect_gradient) {     // under the help text, on a bright and a dark half, as large as in the game
        float W = d->viewport_width, H = d->viewport_height, x = roundf(W * .615f), y = roundf(H * .42f), w = roundf(H * .25f), h = w; if (x + 2 * w > W) w = roundf((W - x) / 2.2f);
        d->draw_rect_gradient(d->ctx, x, y, w, h, .62f, .76f, .86f, 1, .93f, .74f, .62f, 1, VISE_GRADIENT_VERTICAL);
        d->draw_rect_gradient(d->ctx, x + w, y, w, h, .10f, .11f, .17f, 1, .22f, .17f, .27f, 1, VISE_GRADIENT_VERTICAL);
        m->preview(d, roundf(x + w / 2), roundf(y + h / 2)); m->preview(d, roundf(x + w * 1.5f), roundf(y + h / 2));
    }
    mp_unlock();
}

// ---- who owns it
static int mp_ready(void)                        // VISE's table may come a little later than the mods
{
    int (VISE_CALL *get)(void *, uint32_t); HMODULE core = GetModuleHandleW(L"vise_core.dll"); mp_ui u = { 0 };
    *(FARPROC *)&get = core ? GetProcAddress(core, "vise_core_get_gameui_api") : NULL;
    if (!get || !get(&u, sizeof u) || u.version != 1 || !u.available || u.size < sizeof u || !u.notice || !u.picture || !u.create || !u.destroy || !u.tab || !u.section || !u.row || !u.put || !u.poll || !u.open || !u.is_open || !u.focused || !u.on_closed) return 0;
    g_mp.ui = u; return 1;
}
static void mods_page_join(const vise_host_api_v1 *host, const mp_mod *me)
{
    wchar_t name[64]; int32_t there = 0; static const char CAP[] = "pause_menu";
    // under ViceHook, or a VISE without this menu, the other menu is enough
    if (host->abi_minor < 5 || host->size < offsetof(vise_host_api_v1, unregister_pause_entry) + sizeof(void *) || !host->query_capability || !host->register_pause_entry || !host->unregister_pause_entry ||
        !host->register_hud || !host->unregister_hud || !host->invoke_native || host->query_capability(host->ctx, (vise_str_view_t){ CAP, sizeof CAP - 1 }, &there) != VISE_OK || !there) return;
    _snwprintf(name, 64, L"Local\\madPsykoMods-%lu", GetCurrentProcessId());
    g_mp.map = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 4096, name);
    mp_shared *s = g_mp.map ? MapViewOfFile(g_mp.map, FILE_MAP_ALL_ACCESS, 0, 0, 4096) : NULL;
    if (!s) return;
    if (!InterlockedCompareExchange((volatile LONG *)&s->magic, 0x4B59534D, 0)) s->size = sizeof *s;       // zeroed memory is an open lock
    g_mp.host = host; g_mp.me = me; g_mp.s = s; g_mp.since = GetTickCount();
    if (mp_lock(1000)) { for (int i = 0; i < MP_MODS; i++) if (!s->mod[i]) { s->mod[i] = me; break; } mp_unlock(); }
}
static void mp_resign(void)
{
    const vise_host_api_v1 *h = g_mp.host; uint32_t p = 0;
    if (vise_handle_valid(g_mp.entry)) h->unregister_pause_entry(h->ctx, g_mp.entry);
    if (vise_handle_valid(g_mp.hud)) h->unregister_hud(h->ctx, g_mp.hud);
    memset(&g_mp.entry, 0, sizeof g_mp.entry); memset(&g_mp.hud, 0, sizeof g_mp.hud);
    if (g_mp.watched) g_mp.ui.on_closed(g_mp.ui.ctx, g_mp.watched, NULL, NULL);      // waits until mp_closed is not running
    g_mp.watched = 0; if (mp_lock(1000)) { p = mp_end(); mp_unlock(); }
    if (p) g_mp.ui.destroy(g_mp.ui.ctx, p);
    InterlockedCompareExchangePointer((void *volatile *)&g_mp.s->owner, NULL, (void *)g_mp.me);
}
static void mods_page_tick(void)                 // from the mod's own thread, a few times a second
{
    DWORD now = GetTickCount(); const mp_mod *best = NULL; mp_shared *s = g_mp.s;
    if (!s || now - g_mp.since < 1500 || !mp_lock(200)) return;          // let all of them come first
    for (int i = 0; i < MP_MODS; i++) if (s->mod[i] && (!best || s->mod[i]->version > best->version)) best = s->mod[i];
    int mine = s->owner == g_mp.me, busy = s->open; mp_unlock();
    if (mine && best != g_mp.me && !busy) { mp_resign(); return; }
    if (mine) mu_tick();
    if (mine || best != g_mp.me || (g_mp.retry && (LONG)(now - g_mp.retry) < 0)) return;
    if (InterlockedCompareExchangePointer((void *volatile *)&s->owner, (void *)g_mp.me, NULL)) return;
    vise_pause_entry_desc_v1 e = { .size = sizeof e, .label = { MP_TITLE, sizeof MP_TITLE - 1 }, .on_select = mp_chosen };
    const vise_host_api_v1 *h = g_mp.host;
    if (mp_ready() && h->register_hud(h->ctx, mp_draw, NULL, &g_mp.hud) == VISE_OK && h->register_pause_entry(h->ctx, &e, &g_mp.entry) == VISE_OK) { mp_say(MP_TITLE ": in the pause menu, VISE Plugins"); return; }
    mp_resign(); g_mp.retry = (now + 2000) | 1;
    if (!g_mp.told++) mp_say(MP_TITLE ": not in the pause menu yet");
}
static void mods_page_leave(void)                // once the mod's own thread has ended
{
    mp_shared *s = g_mp.s; if (!s) return;
    if (s->owner == g_mp.me) mp_resign();
    int ok = mp_lock(1000);
    for (int i = 0; i < MP_MODS; i++) if (s->mod[i] == g_mp.me) s->mod[i] = NULL;
    if (ok) mp_unlock();
    g_mp.s = NULL; UnmapViewOfFile(s); CloseHandle(g_mp.map);
}
