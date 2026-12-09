// DQMWWExpBooster.dll - native helper for the DQMWWExpBooster UE4SS mod
// DRAGON QUEST MONSTERS: The Withered World (PC)
//
// The game copies its enemy table (DT_BattleEnemy) into native memory. Each enemy is stored with
// scout_factor, getting_up_factor, hp, mp as four consecutive int32 (found while making ScoutBoost);
// exp sits at a fixed offset from that group. The Lua half exports "scout getup hp mp exp gold" per
// enemy to ue4ss\DQMWWExpBooster_rows.txt. This DLL:
//   1. finds the (getup, hp, mp) groups in memory (scout is not compared, so it works alongside ScoutBoost)
//   2. works out once where exp (and gold, for extra checking) sit relative to the group, by testing
//      every nearby offset against the known values and keeping the one that matches nearly every row
//   3. multiplies exp in the matching rows, re-checking every value before each write
//
// Safety:
//  - all reads/writes go through ReadProcessMemory/WriteProcessMemory (no faults on freed pages)
//  - only private read/write memory is scanned; only allocations holding many matches are touched
//  - a row is only written when its exp (and gold) equal the exported originals
//  - originals are restored when the boost is toggled off
//
// Files (all in the ue4ss folder):
//   DQMWWExpBooster.ini         enabled=1 / percent=200   (written by the Lua mod, re-read every 2 s)
//   DQMWWExpBooster_rows.txt    "scout getup hp mp exp gold" per line
//   DQMWWExpBooster_native.log  what this DLL did

#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define VERSION "1.0.0"   // build 2: per-cluster calibration, pinned module
#define MIN_CLUSTER 8
#define CHUNK (1u << 20)
#define HASH_BITS 14
#define HASH_SIZE (1u << HASH_BITS)
#define MAXCAND 8
#define WIN 256                 // search exp/gold within +-WIN bytes of the group
#define EXP_CAP 99999999
#define ENC(x) ((int32_t)((uint32_t)(x) ^ 0xA5C35A3Cu))   // our own copies are encoded so the scanner never matches them

typedef struct { int32_t k[3]; int used; int n; int32_t exp[MAXCAND], gold[MAXCAND]; } Sig;   // k = getup, hp, mp
typedef struct { uintptr_t addr; int32_t k0, k1, k2, orig, gold, written; int offExp, offGold, haveGold; } Patch;  // values encoded
typedef struct { int ok, offExp, offGold, haveGold; } Cal;
typedef struct { uintptr_t addr; uintptr_t base; } Hit;

static wchar_t g_dir[MAX_PATH];
static Sig g_hash[HASH_SIZE];
static int g_nsigs;
static Patch *g_patches; static int g_npatch, g_cappatch;
static FILETIME g_rowsTime;
static int g_dumps;   // memory dumps written for failed calibrations (max 4 per session)

static void xlog(const char *fmt, ...) {
    wchar_t path[MAX_PATH]; _snwprintf(path, MAX_PATH, L"%lsDQMWWExpBooster_native.log", g_dir);
    FILE *f = _wfopen(path, L"a"); if (!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(f, "[%02d:%02d:%02d] ", t.wHour, t.wMinute, t.wSecond);
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fputc('\n', f); fclose(f);
}

static uint32_t hash3(const int32_t *v) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < 3; i++) { h ^= (uint32_t)v[i]; h *= 16777619u; }
    return h & (HASH_SIZE - 1);
}
static Sig *sig_find(const int32_t *k) {
    uint32_t h = hash3(k);
    while (g_hash[h].used) {
        if (!memcmp(g_hash[h].k, k, 12)) return &g_hash[h];
        h = (h + 1) & (HASH_SIZE - 1);
    }
    return NULL;
}
static void sig_add(const int32_t *k, int32_t exp, int32_t gold) {
    uint32_t h = hash3(k);
    while (g_hash[h].used && memcmp(g_hash[h].k, k, 12)) h = (h + 1) & (HASH_SIZE - 1);
    Sig *s = &g_hash[h];
    if (!s->used) { memcpy(s->k, k, 12); s->used = 1; g_nsigs++; }
    for (int i = 0; i < s->n; i++) if (s->exp[i] == exp && s->gold[i] == gold) return;
    if (s->n < MAXCAND) { s->exp[s->n] = exp; s->gold[s->n] = gold; s->n++; }
}

static int load_rows(void) {
    wchar_t path[MAX_PATH]; _snwprintf(path, MAX_PATH, L"%lsDQMWWExpBooster_rows.txt", g_dir);
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &a)) return 0;
    if (g_nsigs && !memcmp(&a.ftLastWriteTime, &g_rowsTime, sizeof g_rowsTime)) return g_nsigs;
    FILE *f = _wfopen(path, L"r"); if (!f) return 0;
    memset(g_hash, 0, sizeof g_hash); g_nsigs = 0;
    int32_t s, k[3], e, g;
    while (fscanf(f, "%d %d %d %d %d %d", &s, &k[0], &k[1], &k[2], &e, &g) == 6)
        if (e > 0) sig_add(k, e, g);
    fclose(f);
    g_rowsTime = a.ftLastWriteTime;
    xlog("loaded %d enemy signatures", g_nsigs);
    return g_nsigs;
}

static void read_ini(int *enabled, int *percent) {
    wchar_t path[MAX_PATH]; _snwprintf(path, MAX_PATH, L"%lsDQMWWExpBooster.ini", g_dir);
    *enabled = 1; *percent = 200;
    FILE *f = _wfopen(path, L"r"); if (!f) return;
    char line[128];
    while (fgets(line, sizeof line, f)) {
        int x;
        if (sscanf(line, "enabled=%d", &x) == 1) *enabled = x;
        else if (sscanf(line, "percent=%d", &x) == 1 && x >= 100 && x <= 10000) *percent = x;
    }
    fclose(f);
}

static int rd(uintptr_t a, void *buf, SIZE_T n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), (LPCVOID)a, buf, n, &got) && got == n;
}
static int wr32(uintptr_t a, int32_t v) {
    SIZE_T put = 0;
    return WriteProcessMemory(GetCurrentProcess(), (LPVOID)a, &v, 4, &put) && put == 4;
}
static int32_t target(int32_t orig, int percent) {
    int64_t t = ((int64_t)orig * percent + 50) / 100;
    if (t > EXP_CAP) t = EXP_CAP;
    if (t < orig) t = orig;
    return (int32_t)t;
}
static int patch_known(uintptr_t a) {
    for (int i = 0; i < g_npatch; i++) if (g_patches[i].addr == a) return 1;
    return 0;
}

// group address = address of scout_factor; key (getup,hp,mp) is at +4
// Each table copy is calibrated on its own: copies can have different layouts (seen in game: a small
// 25-row copy with exp at -12, while the main table differs). Rows we already patched are skipped.
static Cal calibrate(Hit *hits, int nh) {
    static int cntE[2 * WIN / 4 + 1], cntG[2 * WIN / 4 + 1];
    Cal c = {0, 0, 0, 0};
    memset(cntE, 0, sizeof cntE); memset(cntG, 0, sizeof cntG);
    int used = 0;
    int dumpThis = g_dumps < 4;
    int32_t buf[2 * WIN / 4 + 4];
    for (int i = 0; i < nh; i++) {
        if (patch_known(hits[i].addr)) continue;
        if (!rd(hits[i].addr - WIN, buf, sizeof buf)) continue;
        int32_t *k = &buf[WIN / 4 + 1];
        Sig *s = sig_find(k);
        if (!s || s->n != 1) continue;
        used++;
        for (int j = 0; j <= 2 * WIN / 4; j++) {
            int d = j * 4 - WIN;
            if (d >= 0 && d < 16) continue;
            if (buf[j] == s->exp[0]) cntE[j]++;
            if (buf[j] == s->gold[0]) cntG[j]++;
        }
    }
    int bE = 0, bG = -1;
    for (int j = 0; j <= 2 * WIN / 4; j++) if (cntE[j] > cntE[bE]) bE = j;
    for (int j = 0; j <= 2 * WIN / 4; j++) if (j != bE && (bG < 0 || cntG[j] > cntG[bG])) bG = j;
    int need = used * 6 / 10; if (need < MIN_CLUSTER) need = MIN_CLUSTER;
    if (used && cntE[bE] >= need) {
        c.ok = 1; c.offExp = bE * 4 - WIN;
        c.haveGold = cntG[bG] >= need; c.offGold = bG * 4 - WIN;
        xlog("  table of %d rows: exp at %+d (%d/%d match), gold %s%+d", nh, c.offExp, cntE[bE], used,
             c.haveGold ? "at " : "not found, best ", c.haveGold ? c.offGold : bG * 4 - WIN);
    } else if (used >= MIN_CLUSTER) {
        xlog("  table of %d rows: exp not found (best offset %+d matched %d of %d)", nh, bE * 4 - WIN, cntE[bE], used);
        if (dumpThis) {   // dump two rows so the layout can be worked out by hand
            g_dumps++;
            int shown = 0;
            for (int i = 0; i < nh && shown < 2; i++) {
                if (!rd(hits[i].addr - WIN, buf, sizeof buf)) continue;
                int32_t *k = &buf[WIN / 4 + 1];
                Sig *s = sig_find(k);
                if (!s || s->n != 1) continue;
                shown++;
                xlog("  dump: expected exp=%d gold=%d, scout/getup/hp/mp=%d/%d/%d/%d at +0", s->exp[0], s->gold[0], buf[WIN / 4], k[0], k[1], k[2]);
                for (int j = 0; j <= 2 * WIN / 4; j += 8) {
                    char line[256]; int n = snprintf(line, sizeof line, "  %+5d:", j * 4 - WIN);
                    for (int m = j; m < j + 8 && m <= 2 * WIN / 4; m++) n += snprintf(line + n, sizeof line - n, " %d", buf[m]);
                    xlog("%s", line);
                }
            }
        }
    }
    return c;
}

static int full_scan(int percent) {
    Hit *hits = NULL; int nh = 0, ch = 0;
    unsigned char *buf = (unsigned char *)VirtualAlloc(NULL, CHUNK + 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!buf) return 0;
    MEMORY_BASIC_INFORMATION mbi;
    uintptr_t a = 0x10000;
    DWORD t0 = GetTickCount();
    while (a < (uintptr_t)0x7FFFFFFF0000ull && VirtualQuery((LPCVOID)a, &mbi, sizeof mbi)) {
        uintptr_t start = (uintptr_t)mbi.BaseAddress, end = start + mbi.RegionSize;
        if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE && mbi.AllocationBase != (PVOID)buf &&
            (mbi.Protect & PAGE_READWRITE) && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
            for (uintptr_t p = start; p < end; p += CHUNK) {
                SIZE_T n = (end - p) > CHUNK + 12 ? CHUNK + 12 : (SIZE_T)(end - p);
                if (n < 16 || !rd(p, buf, n)) continue;
                SIZE_T lim = n - 16 < CHUNK ? n - 16 : CHUNK - 4;
                for (SIZE_T i = 0; i <= lim; i += 4) {
                    int32_t *v = (int32_t *)(buf + i);
                    if ((uint32_t)v[1] > 254 || v[2] < 1 || v[2] > 999999 || v[3] < 1 || v[3] > 99999) continue;
                    if ((uint32_t)v[0] > 1000000) continue;           // scout factor (any value, ScoutBoost may have raised it)
                    if (!sig_find(v + 1)) continue;
                    if (nh == ch) { ch = ch ? ch * 2 : 2048; hits = (Hit *)realloc(hits, sizeof(Hit) * ch); }
                    hits[nh].addr = p + i; hits[nh].base = (uintptr_t)mbi.AllocationBase; nh++;
                }
            }
        }
        a = end;
    }
    VirtualFree(buf, 0, MEM_RELEASE);

    int added = 0, clusters = 0;
    for (int i = 0; i < nh; i++) {
        if (!hits[i].base) continue;
        uintptr_t b = hits[i].base; int cnt = 0, first = i;
        for (int j = i; j < nh; j++) if (hits[j].base == b) cnt++;
        if (cnt >= MIN_CLUSTER) {
            clusters++;
            // gather this cluster's hits into a contiguous list for calibration
            Hit *cl = (Hit *)malloc(sizeof(Hit) * cnt); int m = 0;
            for (int j = first; j < nh; j++) if (hits[j].base == b) cl[m++] = hits[j];
            Cal cal = calibrate(cl, m);
            if (cal.ok) {
                for (int j = 0; j < m; j++) {
                    uintptr_t ga = cl[j].addr;
                    if (patch_known(ga)) continue;
                    int32_t k[3], e, g = 0;
                    if (!rd(ga + 4, k, 12) || !rd(ga + cal.offExp, &e, 4)) continue;
                    if (cal.haveGold && !rd(ga + cal.offGold, &g, 4)) continue;
                    Sig *s = sig_find(k); if (!s) continue;
                    int ok = 0;
                    for (int c = 0; c < s->n; c++)
                        if (s->exp[c] == e && (!cal.haveGold || s->gold[c] == g)) { ok = 1; break; }
                    if (!ok) continue;
                    int32_t t = target(e, percent);
                    if (t != e && !wr32(ga + cal.offExp, t)) continue;
                    if (g_npatch == g_cappatch) {
                        g_cappatch = g_cappatch ? g_cappatch * 2 : 1024;
                        g_patches = (Patch *)realloc(g_patches, sizeof(Patch) * g_cappatch);
                    }
                    Patch *pp = &g_patches[g_npatch++];
                    pp->addr = ga; pp->k0 = ENC(k[0]); pp->k1 = ENC(k[1]); pp->k2 = ENC(k[2]);
                    pp->orig = ENC(e); pp->gold = ENC(g); pp->written = ENC(t);
                    pp->offExp = cal.offExp; pp->offGold = cal.offGold; pp->haveGold = cal.haveGold;
                    added++;
                }
            }
            free(cl);
        }
        for (int j = i; j < nh; j++) if (hits[j].base == b) hits[j].base = 0;
    }
    xlog("scan: %d matches, %d table cluster(s), %d new rows set to %d%% exp (%lu ms)",
         nh, clusters, added, percent, (unsigned long)(GetTickCount() - t0));
    free(hits);
    return added;
}

// keep rows at the target; returns how many rows vanished (table moved -> rescan)
static int maintain(int enabled, int percent) {
    int w = 0, fixed = 0, dropped = 0;
    for (int i = 0; i < g_npatch; i++) {
        Patch *p = &g_patches[i];
        int32_t k[3], e, g = 0;
        int32_t orig = ENC(p->orig), written = ENC(p->written);
        if (!rd(p->addr + 4, k, 12) || k[0] != ENC(p->k0) || k[1] != ENC(p->k1) || k[2] != ENC(p->k2) ||
            !rd(p->addr + p->offExp, &e, 4) || (e != orig && e != written) ||
            (p->haveGold && (!rd(p->addr + p->offGold, &g, 4) || g != ENC(p->gold)))) { dropped++; continue; }
        int32_t want = enabled ? target(orig, percent) : orig;
        if (e != want) { if (wr32(p->addr + p->offExp, want)) { fixed++; p->written = ENC(want); } }
        if (enabled) g_patches[w++] = *p;
    }
    if (!enabled) { if (g_npatch) xlog("disabled: restored %d rows", fixed); g_npatch = 0; return 0; }
    g_npatch = w;
    if (fixed || dropped) xlog("maintain: updated %d, dropped %d (memory reused)", fixed, dropped);
    return dropped;
}

static DWORD WINAPI worker(LPVOID unused) {
    (void)unused;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    xlog("DQMWWExpBooster native helper started (v" VERSION ")");
    DWORD lastScan = 0; int prevEnabled = -1, prevPercent = 0;
    for (;;) {
        int enabled, percent;
        read_ini(&enabled, &percent);
        if (enabled != prevEnabled || percent != prevPercent) {
            xlog("settings: enabled=%d multiplier=%d.%02dx", enabled, percent / 100, percent % 100);
            prevEnabled = enabled; prevPercent = percent;
        }
        if (maintain(enabled, percent) > 0) lastScan = 0;
        if (enabled && load_rows() > 0) {
            DWORD now = GetTickCount();
            // 5 s until the first scan, 60 s between retries while nothing is patched, then a slow 10-min check
            DWORD interval = g_npatch ? 600000 : (lastScan ? 60000 : 5000);
            if (!lastScan || now - lastScan >= interval) { full_scan(percent); lastScan = GetTickCount(); }
        } else if (!enabled) {
            lastScan = 0;
        }
        Sleep(2000);
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        // Pin this DLL so it can never be unloaded: UE4SS closes the Lua state on a mod reload (Ctrl+R),
        // and Lua then FreeLibrary()s everything package.loadlib opened, which would pull the code out
        // from under the running worker thread and crash the game.
        HMODULE self;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)(void *)&DllMain, &self);
        // dll lives in ue4ss\Mods\DQMWWExpBooster\native\ -> files go in ue4ss\ (four components up)
        wchar_t path[MAX_PATH]; GetModuleFileNameW(inst, path, MAX_PATH);
        for (wchar_t *c = path; *c; c++) if (*c == L'/') *c = L'\\';
        for (int up = 0; up < 4; up++) { wchar_t *s = wcsrchr(path, L'\\'); if (s) *s = 0; }
        _snwprintf(g_dir, MAX_PATH, L"%ls\\", path);
        HANDLE t = CreateThread(NULL, 0, worker, NULL, 0, NULL);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
