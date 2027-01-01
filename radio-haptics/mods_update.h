// Is a newer version of these mods out? Asked once per game start, for all of them together, by the mod that owns the page
// (mods_page.h, which includes this file). One small text file is read from our public repository; nothing is sent along,
// downloaded or installed. Each new version is told once, as a message on the phone, or in one of the game's cards if the phone does not take it. madPsykoMods.ini: notify=0 turns it off.
#pragma once
#ifndef MU_HOST                                  // the test has a server of its own
#define MU_HOST L"raw.githubusercontent.com"
#define MU_PORT 443
#define MU_FLAGS 0x00800000                      // WINHTTP_FLAG_SECURE
#endif
#ifndef MU_WAIT
#define MU_WAIT 10000                            // ms of play before the card
#endif
#define MU_PATH L"/davehornik/gtaVI-mods/main/versions.json"
static struct {
    volatile LONG state;                         // 0, 1: asking, 2: answered, 3: read
    int code; char text[8192];
    int on, loaded; volatile LONG save, card;    // card: 1 to be shown, 2 shown
    wchar_t ini[MAX_PATH]; char line[200], help[250]; struct { const char *key; char ver[16]; } told[MP_MODS]; int n;
} g_mu;

static DWORD WINAPI mu_ask(void *module)         // has its own hold on the module, so the mod may be unloaded meanwhile
{
    typedef void *H; HMODULE w = LoadLibraryExW(L"winhttp.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    H (WINAPI *open)(const wchar_t *, DWORD, const wchar_t *, const wchar_t *, DWORD); H (WINAPI *conn)(H, const wchar_t *, WORD, DWORD); H (WINAPI *req)(H, const wchar_t *, const wchar_t *, const wchar_t *, const wchar_t *, const wchar_t **, DWORD);
    BOOL (WINAPI *times)(H, int, int, int, int), (WINAPI *send)(H, const wchar_t *, DWORD, void *, DWORD, DWORD, DWORD_PTR), (WINAPI *recv)(H, void *), (WINAPI *head)(H, DWORD, const wchar_t *, void *, DWORD *, DWORD *), (WINAPI *read)(H, void *, DWORD, DWORD *), (WINAPI *shut)(H);
    #define MU_GET(v, n) *(FARPROC *)&v = w ? GetProcAddress(w, n) : NULL
    MU_GET(open, "WinHttpOpen"); MU_GET(conn, "WinHttpConnect"); MU_GET(req, "WinHttpOpenRequest"); MU_GET(times, "WinHttpSetTimeouts"); MU_GET(send, "WinHttpSendRequest"); MU_GET(recv, "WinHttpReceiveResponse"); MU_GET(head, "WinHttpQueryHeaders"); MU_GET(read, "WinHttpReadData"); MU_GET(shut, "WinHttpCloseHandle");
    DWORD status = 0, n = sizeof status, at = 0, got;
    if (open && conn && req && times && send && recv && head && read && shut) {
        H s = open(L"madPsykoMods", 4, NULL, NULL, 0); if (!s) s = open(L"madPsykoMods", 0, NULL, NULL, 0);     // 4: the system's proxy, from Windows 8.1
        H c = s && times(s, 5000, 5000, 5000, 5000) ? conn(s, MU_HOST, MU_PORT, 0) : NULL, r = c ? req(c, L"GET", MU_PATH, NULL, NULL, NULL, MU_FLAGS) : NULL;
        if (r && send(r, NULL, 0, NULL, 0, 0, 0) && recv(r, NULL) && head(r, 19 | 0x20000000, NULL, &status, &n, NULL) && status == 200)
            while (at < sizeof g_mu.text - 1 && read(r, g_mu.text + at, (DWORD)sizeof g_mu.text - 1 - at, &got) && got) at += got;
        if (r) shut(r);
        if (c) shut(c);
        if (s) shut(s);
    }
    g_mu.text[at] = 0; g_mu.code = (int)status; if (w) FreeLibrary(w);
    InterlockedExchange(&g_mu.state, 2); FreeLibraryAndExitThread(module, 0);
}
static int mu_find(const char *key, char ver[16])        // "key": "1.2.3", digits and dots only: it ends up on the screen
{
    char k[64]; snprintf(k, sizeof k, "\"%s\"", key); const char *p = strstr(g_mu.text, k); int n = 0; if (!p) return 0;
    for (p += strlen(k); *p == ' ' || *p == ':' || *p == '\t'; p++) {}
    if (*p++ != '"') return 0;
    while ((*p >= '0' && *p <= '9') || *p == '.') { if (n >= 15) return 0; ver[n++] = *p++; }
    ver[n] = 0; return n && *p == '"';
}
static int mu_newer(const char *a, const char *b)
{
    for (int i = 0; i < 4; i++) {
        long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10); if (x != y) return x > y;
        if (*a == '.') a++;
        if (*b == '.') b++;
    }
    return 0;
}
static void mu_read(void)
{
    char ver[16], k[64], was[16]; int all = 0, h; if (g_mu.code != 200) { char t[96]; snprintf(t, sizeof t, MP_TITLE ": could not ask for newer versions (%d)", g_mu.code); mp_say(t); return; }
    const mp_mod *first = NULL, *one = NULL; char list[160] = ""; if (!mp_lock(1000)) return;
    h = snprintf(g_mu.help, sizeof g_mu.help, "Out now: "); g_mu.n = 0; g_mu.line[0] = 0;
    for (int i = 0; i < MP_MODS; i++) {
        const mp_mod *m = g_mp.s->mod[i]; if (!m || !mu_find(m->key, ver) || !mu_newer(ver, m->ver)) continue;
        if (h < (int)sizeof g_mu.help) h += snprintf(g_mu.help + h, sizeof g_mu.help - (size_t)h, "%s%s %s", all ? ", " : "", m->name, ver);
        one = all++ ? NULL : m; snprintf(k, sizeof k, "told-%s", m->key); wchar_t wk[64], wv[16]; MultiByteToWideChar(CP_UTF8, 0, k, -1, wk, 64); GetPrivateProfileStringW(L"Updates", wk, L"", wv, 16, g_mu.ini); WideCharToMultiByte(CP_UTF8, 0, wv, -1, was, 16, NULL, NULL); was[15] = 0;
        if (!strcmp(was, ver)) continue;
        size_t at = strlen(list); snprintf(list + at, sizeof list - at, "%s%s %s", at ? ", " : "", m->name, ver);
        if (!g_mu.n) { first = m; }
        g_mu.told[g_mu.n].key = m->key; memcpy(g_mu.told[g_mu.n++].ver, ver, 16);
    }
    if (g_mu.n == 1) snprintf(g_mu.line, sizeof g_mu.line, "Update: %s (you have %s)", list, first->ver);
    else if (g_mu.n) snprintf(g_mu.line, sizeof g_mu.line, "Updates: %s", list);
    mp_unlock();
    if (!all) { g_mu.help[0] = 0; mp_say(MP_TITLE ": no newer versions"); return; }
    if (one && h < (int)sizeof g_mu.help) h += snprintf(g_mu.help + h, sizeof g_mu.help - (size_t)h, " (you have %s)", one->ver);
    if (h < (int)sizeof g_mu.help) snprintf(g_mu.help + h, sizeof g_mu.help - (size_t)h, ". Get it where you got the mod%s.", one ? "" : "s");
    mp_say(g_mu.help); if (g_mu.n) InterlockedExchange(&g_mu.card, 1);
}
static void mu_tick(void)                        // the owner's own thread
{
    if (!g_mu.loaded) {
        wcsncpy(g_mu.ini, g_mp.me->ini, MAX_PATH - 20); wchar_t *p = wcsrchr(g_mu.ini, L'\\'); wcscpy(p ? p + 1 : g_mu.ini, L"madPsykoMods.ini");
        g_mu.on = GetPrivateProfileIntW(L"Updates", L"notify", 1, g_mu.ini) != 0; g_mu.loaded = 1;
    }
    if (InterlockedExchange(&g_mu.save, 0)) WritePrivateProfileStringW(L"Updates", L"notify", g_mu.on ? L"1" : L"0", g_mu.ini);
    if (InterlockedCompareExchange(&g_mu.card, 0, 2) == 2)
        for (int i = 0; i < g_mu.n; i++) { wchar_t k[64], v[16]; _snwprintf(k, 64, L"told-%hs", g_mu.told[i].key); _snwprintf(v, 16, L"%hs", g_mu.told[i].ver); WritePrivateProfileStringW(L"Updates", k, v, g_mu.ini); }
    if (g_mu.on && !g_mu.state && !InterlockedExchange(&g_mp.s->asked, 1)) {
        HMODULE self; HANDLE t = NULL; InterlockedExchange(&g_mu.state, 1);
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (const wchar_t *)(void *)mu_ask, &self)) { t = CreateThread(NULL, 0, mu_ask, self, 0, NULL); if (!t) FreeLibrary(self); }
        if (t) CloseHandle(t); else InterlockedExchange(&g_mu.state, 3);
    }
    if (InterlockedCompareExchange(&g_mu.state, 3, 2) == 2) mu_read();
}
// From the script of every mod, each tick: shows the card once the player has been playing for a while, not in a loading screen.
static int mu_yes(uint64_t native)               // not there: no
{
    vise_native_ctx_v1 c = { .size = sizeof c }; if (g_mp.host->invoke_native(g_mp.host->ctx, native, &c) != VISE_OK) return 0;
    return (c.returns[0] & 0xFF) != 0;
}
static const uint8_t MU_ICON[] = {               // 128x128 RGBA, nastroje/vzhled/ikona_modu.py
#embed "mods_icon.rgba"
};
_Static_assert(sizeof MU_ICON == 128 * 128 * 4, "icon");
// VISE::_PHONE_NOTIFY puts a text message into the phone's own notifications, with its sound. It lives in memory only, never in the save.
static int mu_phone(uint64_t picture)
{
    vise_native_ctx_v1 c = { .size = sizeof c, .arg_count = 7, .args = { 0, (uintptr_t)MP_TITLE, (uintptr_t)MP_TITLE, (uintptr_t)g_mu.line, 1, picture, 10000 } };       // 1: a text message
    return g_mp.host->invoke_native(g_mp.host->ctx, 0x5649534550484E31, &c) == VISE_OK && (uint32_t)c.returns[0];
}
static void mods_page_script(void)
{
    static DWORD next, since; static int tries; DWORD now = GetTickCount(); uint32_t id;
    if (g_mu.card != 1 || !g_mp.s || g_mp.s->owner != g_mp.me || (LONG)(now - next) < 0) return;
    next = now + 500; if (!g_mu.on) { g_mu.card = 0; return; }
    vise_native_ctx_v1 c = { .size = sizeof c }; int ped = g_mp.host->invoke_native(g_mp.host->ctx, 0x6471F11FF69D8A77, &c) == VISE_OK && (c.returns[0] || c.returns[1]);      // PLAYER_PED_ID
    if (!ped || mu_yes(0x6F9A64F38E2B40A7) || mu_yes(0x720E1FEEB8C2F549) || mu_yes(0xAD6886E212DF34E0) || mu_yes(0x5729033625EDA6F2)) { since = 0; return; }     // loading, pause, switch, cutscene
    if (!since) { since = now | 1; return; }
    if (now - since < MU_WAIT) return;
    uint64_t pic = 0; if (g_mp.ui.picture(g_mp.ui.ctx, "madpsyko_mods_icon", 128, 128, MU_ICON, sizeof MU_ICON, &pic) != VISE_OK) pic = 0;
    if (mu_phone(pic) || (pic && mu_phone(0))) { InterlockedExchange(&g_mu.card, 2); mp_say(MP_TITLE ": told on the phone"); return; }
    vise_status_t st = g_mp.ui.notice(g_mp.ui.ctx, 4, MP_TITLE, g_mu.line, pic, 10, NULL, 0, &id);      // 4: a card
    if (st == VISE_OK) {
        vise_native_ctx_v1 s = { .size = sizeof s, .arg_count = 1, .args = { 0x175D347A } }; g_mp.host->invoke_native(g_mp.host->ctx, 0x5649534550485331, &s);      // VISE::_PHONE_PLAY_SOUND: the phone's "notification"
        InterlockedExchange(&g_mu.card, 2); mp_say(MP_TITLE ": told in a card");
    } else if (++tries >= 10) { g_mu.card = 0; mp_say(MP_TITLE ": the game did not take the notification"); } else next = now + 5000;
}

// ---- its tab
static void mu_row(int i, mp_row *r)
{
    (void)i; *r = (mp_row){ MP_TOGGLE, "Update notifications", g_mu.help[0] ? g_mu.help : "Asks GitHub once per game start whether a newer version of these mods is out, and tells you. Nothing is downloaded or installed.", "Updates", NULL, 0, 1, 1, 1 };
}
static int mu_get(int i) { (void)i; return g_mu.on; }
static void mu_set(int i, int v) { (void)i; g_mu.on = v != 0; InterlockedExchange(&g_mu.save, 1); }
static const mp_mod MU_TAB = { .size = sizeof MU_TAB, .title = "Updates", .rows = 1, .row = mu_row, .get = mu_get, .set = mu_set };
