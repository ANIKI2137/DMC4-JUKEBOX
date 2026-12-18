// DMC4 Jukebox  (Devil May Cry 4, original Steam DX9 exe)  -  dsound.dll proxy plugin
//
//  * detects combat with the game's own "is any enemy fighting" function (exe+0x93640)
//  * plays your own music (mp3 / wav / wma / m4a / aac / mid) through Windows MCI while in combat
//  * fades the game's own music down while your track plays (game sound-manager BGM volume field)
//  * small overlay (via a hook on IDirect3DDevice9::Present) with a track list
//
// Freestanding build (no CRT, no Windows SDK needed) - see build.sh.
// Loader: dsound.dll (the game imports only DirectSoundCreate8, ordinal 11). It does not touch dinput8.dll /
// xinput1_3.dll or any address DMC4Hook patches, so it can live next to DMC4Hook.

typedef unsigned char BYTE; typedef unsigned short WORD; typedef unsigned long DWORD; typedef int BOOL;
typedef void* HANDLE; typedef void* HMODULE; typedef void* LPVOID; typedef unsigned short WCHAR;
typedef const char* LPCSTR; typedef char* LPSTR; typedef const WCHAR* LPCWSTR; typedef WCHAR* LPWSTR;
typedef unsigned int UINT; typedef unsigned int size_t; typedef long LONG;
#define WINAPI __stdcall
#define IMP __declspec(dllimport)
#define NULL ((void*)0)

IMP HMODULE WINAPI GetModuleHandleA(LPCSTR);
IMP DWORD WINAPI GetModuleFileNameW(HMODULE, LPWSTR, DWORD);
IMP HMODULE WINAPI LoadLibraryW(LPCWSTR);
IMP HMODULE WINAPI LoadLibraryA(LPCSTR);
IMP void* WINAPI GetProcAddress(HMODULE, LPCSTR);
IMP DWORD WINAPI GetSystemDirectoryW(LPWSTR, DWORD);
IMP void WINAPI Sleep(DWORD);
IMP DWORD WINAPI GetTickCount(void);
static DWORD MyTid(void) { DWORD t; __asm__ volatile("movl %%fs:0x24, %0" : "=r"(t)); return t; }
IMP int WINAPI SetThreadPriority(HANDLE, int);
IMP HANDLE WINAPI GetCurrentThread(void);
IMP HANDLE WINAPI CreateThread(void*, DWORD, DWORD (WINAPI*)(LPVOID), LPVOID, DWORD, DWORD*);
IMP BOOL WINAPI DisableThreadLibraryCalls(HMODULE);
IMP HANDLE WINAPI CreateFileA(LPCSTR, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
IMP BOOL WINAPI WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
IMP BOOL WINAPI CloseHandle(HANDLE);
IMP BOOL WINAPI IsBadReadPtr(const void*, DWORD);
IMP BOOL WINAPI VirtualProtect(void*, DWORD, DWORD, DWORD*);
IMP DWORD WINAPI GetCurrentProcessId(void);
IMP DWORD WINAPI lstrlenA(LPCSTR);
IMP int WINAPI lstrlenW(LPCWSTR);
IMP LPWSTR WINAPI lstrcpyW(LPWSTR, LPCWSTR);
IMP LPWSTR WINAPI lstrcatW(LPWSTR, LPCWSTR);
IMP int WINAPI lstrcmpiW(LPCWSTR, LPCWSTR);
IMP DWORD WINAPI GetPrivateProfileIntW(LPCWSTR, LPCWSTR, int, LPCWSTR);
IMP DWORD WINAPI GetPrivateProfileStringW(LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, DWORD, LPCWSTR);
IMP BOOL WINAPI WritePrivateProfileStringW(LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR);
IMP HANDLE WINAPI FindFirstFileW(LPCWSTR, void*);
IMP BOOL WINAPI FindNextFileW(HANDLE, void*);
IMP BOOL WINAPI FindClose(HANDLE);

IMP short WINAPI GetAsyncKeyState(int);
IMP void* WINAPI GetForegroundWindow(void);
IMP DWORD WINAPI GetWindowThreadProcessId(void*, DWORD*);
IMP int __cdecl wsprintfW(LPWSTR, LPCWSTR, ...);
IMP int __cdecl wsprintfA(LPSTR, LPCSTR, ...);
IMP int WINAPI wvsprintfA(LPSTR, LPCSTR, void*);

IMP void* WINAPI CreateCompatibleDC(void*);
IMP void* WINAPI CreateDIBSection(void*, const void*, UINT, void**, HANDLE, DWORD);
IMP void* WINAPI SelectObject(void*, void*);
IMP void* WINAPI CreateFontW(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, LPCWSTR);
IMP int WINAPI SetBkMode(void*, int);
IMP DWORD WINAPI SetTextColor(void*, DWORD);
IMP BOOL WINAPI TextOutW(void*, int, int, LPCWSTR, int);
IMP BOOL WINAPI GdiFlush(void);

IMP DWORD WINAPI mciSendStringW(LPCWSTR, LPWSTR, UINT, void*);
IMP BOOL WINAPI mciGetErrorStringW(DWORD, LPWSTR, UINT);

int _fltused;

// ---------------------------------------------------------------- tiny runtime
void* memset(void* d, int c, size_t n) { void* r = d; __asm__ volatile("rep stosb" : "+D"(d), "+c"(n) : "a"(c) : "memory"); return r; }
void* memcpy(void* d, const void* s, size_t n) { void* r = d; __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory"); return r; }

// ---------------------------------------------------------------- log
static char g_logPath[300];
static int  g_logOn = 1;
static char g_pend[300][640]; static int g_pendLen[300], g_pendN = 0, g_pendLost = 0; static DWORD g_logErr = 0; static volatile long g_logLock = 0; static volatile int g_logStolen = 0, g_stage = 0; static volatile DWORD g_loops = 0;
static void Log(const char* fmt, ...)
{
    if (!g_logOn) return;
    char line[640]; DWORD t0 = GetTickCount(); wsprintfA(line, "[%u.%03u] ", (t0 / 1000) % 10000, t0 % 1000);
    __builtin_va_list ap; __builtin_va_start(ap, fmt);
    wvsprintfA(line + lstrlenA(line), fmt, (void*)ap); __builtin_va_end(ap);
    int n = lstrlenA(line); line[n++] = '\r'; line[n++] = '\n'; line[n] = 0;
    { int sp = 0; while (__sync_lock_test_and_set(&g_logLock, 1)) { Sleep(0); if (++sp > 3000) { g_logStolen++; break; } } }
    HANDLE f = CreateFileA(g_logPath, 4, 7, 0, 4, 0x80, 0);   // share read+write+delete so other programs touching the file can't block us
    if (f == (HANDLE)-1) {
        { DWORD le; __asm__ volatile("movl %%fs:0x34, %0" : "=r"(le)); g_logErr = le; }
        if (g_pendN < 300) { memcpy(g_pend[g_pendN], line, n + 1); g_pendLen[g_pendN++] = n; } else g_pendLost++;
    } else {
        DWORD w;
        if (g_pendN || g_pendLost) { char m[200]; int mn; wsprintfA(m, "[%u.%03u] LOG: the log file was unavailable (error %lu); %d delayed lines follow, %d lines lost\r\n", (t0 / 1000) % 10000, t0 % 1000, g_logErr, g_pendN, g_pendLost); mn = lstrlenA(m); WriteFile(f, m, mn, &w, 0);
            for (int q = 0; q < g_pendN; q++) WriteFile(f, g_pend[q], g_pendLen[q], &w, 0); g_pendN = 0; g_pendLost = 0; }
        WriteFile(f, line, n, &w, 0); CloseHandle(f);
    }
    __sync_lock_release(&g_logLock);
}
static void LogW(const char* tag, const WCHAR* ws)
{
    char b[400]; int i = 0;
    for (; ws[i] && i < 390; i++) b[i] = ws[i] < 128 ? (char)ws[i] : '?';
    b[i] = 0; Log("%s%s", tag, b);
}

// ---------------------------------------------------------------- config
static WCHAR g_dir[300];        // exe directory incl. trailing backslash
static WCHAR g_ini[320];
static WCHAR g_musicDir[320];
static int g_bgOp = 35;   // panel background picture opacity, percent (0 = off)
static int g_normOn = 1, g_normPct = 12, g_normLufs = -16;   // normalisation: FLAC tracks are brought to a common loudness (RMS = g_normPct % of full scale)
static int   g_vol = 100;        // 0..100
static int   g_mode = 0;        // 0 repeat selected, 1 sequential, 2 shuffle
static int   g_duck = 1;
static int   g_duckAmount = 100;
static int g_cutFadeMs = 150; static DWORD g_lastPausedAt = 0; static int   g_fadeInMs = 900, g_fadeOutMs = 1800, g_startDelayMs = 400, g_endHoldMs = 2500;
static int g_unmuteDelayMs = 1500, g_unmuteFadeMs = 500, g_pauseDelayMs = 100, g_pauseVol = 50;
static int   g_toast = 1;
static int g_duckCats;
static int g_duckMinBytes = 32768, g_duckStereoOnly = 1, g_duckMethod = 1;
static int   g_kMenu = 0x78, g_kPrev = 0x76, g_kNext = 0x77;   // F9, F7, F8
static WCHAR g_selName[260];    // selected combat track file name ("" = game's own music)
static WCHAR g_selBName[260];   // selected boss track
static int g_specRooms[16], g_nSpec = 0, g_specOn = 2; static volatile int g_uniqueFight = 0;   // rooms that can have their own unique combat music. g_specOn: 1 = always replaced, 2 = only the unique-music fights keep the game's music
static int g_bossNoEnemy = 1; static int g_bossOn = 0; static int g_bossRooms[32]; static int g_nBossRooms = 0; static int g_learnedRooms[32]; static int g_nLearned = 0;
static int g_selD = 0, g_char = 0, g_dantePl = 0, g_danteCmb[8], g_nDanteCmb = 0; static WCHAR g_selDName[260];   // Dante has his own regular-fight track (g_dantePl: the game is playing his battle theme)
static int g_selB = 0, g_ctx = 0, g_curRoom = -1, g_inBossRoom = 0;
#define MAXBOSS 24
typedef struct { char cls[16]; WCHAR name[48]; WCHAR trk[260]; int sel; int room; } BossEnt;   // sel: -1 = default boss track, 0 = the game's own music, >0 = track number
static BossEnt g_boss[MAXBOSS]; static int g_nBossEnt = 0, g_curBoss = -1, g_anyBossSel = 0;
static int RoomKnownSel(int room) { if (room <= 0) return -2; for (int k = 0; k < g_nBossEnt; k++) if (g_boss[k].room == room) return g_boss[k].sel >= 0 ? g_boss[k].sel : g_selB; return -2; }   // track setting of the boss learned for this room (-2 = unknown)
static int g_tab = 0, g_pick = 0, g_bossRow = 0, g_optRow = 0;
static void BossInit(void); static void BossResolve(void); static void BossAssign(int b, int sel); static void BossLearn(int idx);
static int NameEq(const char* a, const char* b);
static int g_noEnIgn[16], g_nNoEnIgn = 0;          // rooms where 'combat without enemies' is NOT a boss fight (Bloody Palace Dante)
static DWORD g_rawEdge = 0; static int g_muteLogged = 1, g_openLogged = 1; static DWORD g_bgmLogged = 0;
static int g_leaving = 0, g_bgmPre = 0; static int g_cutPlay = 0; static DWORD g_endEnd = 0; static DWORD g_roomEnter = 0, g_diagUntil = 0;
static int g_noEnPending = 0;   // fast room, fight with no enemy objects yet: wait to see whether it is Dante before starting any track
static int g_ignoreRaw = 0;   // after a room change the game's combat flag lingers for a while: ignore it until it drops
static DWORD g_fastCutUntil = 0; static int g_noMission = 0;   // true while the benchmark showcase is detected (see g_benchMode)
static volatile int g_benchMode = 0;   // the player object's class name carries a suffix beyond "uPlayerDante"/"uPlayerNero" (seen only in the benchmark showcase, never in real gameplay)
static int g_inCut = 0;   // cutscene / loading room (id >= 65000): no replacement music
static int g_fastRooms[16], g_nFastRooms = 0, g_fastMs = 250;   // rooms where an enemy-less fight is reliably Dante
static int g_endRooms[16], g_nEndRooms = 0; static char g_endCls[16]; static int g_sawEnd = 0, g_endgame = 0;   // after this boss: leave the game's own music alone
static int ParseInts(const WCHAR* w, int* out, int max)
{
    int n = 0, v = -1;
    for (int i = 0;; i++) { WCHAR c = w[i]; if (c >= '0' && c <= '9') v = (v < 0 ? 0 : v) * 10 + (c - '0'); else { if (v >= 0 && n < max) out[n++] = v; v = -1; if (!c) break; } }
    return n;
}
static int ParseHexInts(const WCHAR* w, int* out, int max)   // list of hex numbers (the game's music ids as the log prints them)
{
    int n = 0, v = -1;
    for (int i = 0;; i++) { WCHAR c = w[i]; int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1; if (d >= 0) v = (v < 0 ? 0 : v) * 16 + d; else { if (v >= 0 && n < max) out[n++] = v; v = -1; if (!c) break; } }
    return n;
}
static volatile DWORD g_combObjD = 0;   // the stock object that started Dante's id f during a fight (the same id also plays as the clear / results music, which must stay audible)
static volatile int g_isoA = 0, g_isoD = 0;   // isolation: the stock regular battle themes (Nero id a, Dante id f) are silent whenever a replacement track is chosen for that character
static volatile int g_galA = 0; static volatile DWORD g_lastCmbTick = 0;   // gallery-like stock battle theme (started outside any fight): never isolated
static volatile DWORD g_tailUntil = 0;   // after a replaced fight: the stock combat theme (still fading out in the game) stays silent until then
static volatile int g_keepActive = 0;   // the stock music now playing is an ambient one that may stay audible
static int g_keepIds[8], g_nKeep = 0;   // game music ids that are never muted in a boss room (victory jingle etc.)
static int g_menuIds[8], g_nMenu = 0; static volatile int g_menuMusic = 0; static volatile int g_menuSnap = 0;   // the game's statue / shop music: it plays over a paused fight and must stay audible
static int g_danteIds[16], g_nDante = 0; static volatile int g_danteFight = 0; static volatile DWORD g_dantePlay = 0; static int g_dpId[16], g_dpRoom[16], g_nDp = 0; static volatile int g_danteSure = 0; static volatile DWORD g_dantePend = 0;   // Dante's boss theme (known id@room) started before the combat flag
static int DanteRoom(int room) { for (int q = 0; q < g_nDp; q++) if (g_dpRoom[q] == room) return 1; return 0; }   // room where the game's boss-style Dante fight is known to happen
static int g_uniqIds[16], g_nUniq = 0;   // the game's music ids of the unique first-encounter fights
static int InList(const int* a, int n, int v) { for (int i = 0; i < n; i++) if (a[i] == v) return 1; return 0; }
static int SpecialStock(int room) { return g_specOn == 2 && g_uniqueFight; }   // unique-music room whose own combat music we keep

static void ParseBossClasses(const WCHAR* w); static void ParseRoomClass(const WCHAR* w); static int g_bossNoEnemyMs = 300;
static int ParseKey(const WCHAR* s, int def)
{
    if (!s[0]) return def;
    if ((s[0] == 'F' || s[0] == 'f') && s[1] >= '0' && s[1] <= '9') { int n = 0; for (int i = 1; s[i] >= '0' && s[i] <= '9'; i++) n = n * 10 + (s[i] - '0'); if (n >= 1 && n <= 24) return 0x6F + n; }
    if (s[1] == 0) { WCHAR c = s[0]; if (c >= 'a' && c <= 'z') c -= 32; return c; }
    int n = 0; int hex = (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'));
    for (int i = hex ? 2 : 0; s[i]; i++) { int d = s[i] <= '9' ? s[i] - '0' : (s[i] | 32) - 'a' + 10; n = n * (hex ? 16 : 10) + d; }
    return n ? n : def;
}
static void LoadCfg(void)
{
    WCHAR t[64];
    g_logOn = GetPrivateProfileIntW(L"Jukebox", L"Log", 1, g_ini);
    g_bgOp = GetPrivateProfileIntW(L"Jukebox", L"BackgroundOpacity", 35, g_ini); if (g_bgOp < 0) g_bgOp = 0; if (g_bgOp > 100) g_bgOp = 100; g_normOn = GetPrivateProfileIntW(L"Jukebox", L"NormalizeTracks", 1, g_ini); g_normPct = GetPrivateProfileIntW(L"Jukebox", L"NormalizeTargetPercent", 12, g_ini); if (g_normPct < 2) g_normPct = 2; if (g_normPct > 40) g_normPct = 40; g_normLufs = (int)GetPrivateProfileIntW(L"Jukebox", L"NormalizeTargetLUFS", (UINT)-16, g_ini); if (g_normLufs > 0 || g_normLufs < -40) g_normLufs = 0;   // 0 = use the older RMS method
    g_vol = GetPrivateProfileIntW(L"Jukebox", L"Volume", 100, g_ini); if (g_vol < 0) g_vol = 0; if (g_vol > 100) g_vol = 100;
    g_mode = GetPrivateProfileIntW(L"Jukebox", L"Mode", 0, g_ini); if (g_mode < 0 || g_mode > 2) g_mode = 0;
    g_duck = GetPrivateProfileIntW(L"Jukebox", L"DuckGameMusic", 1, g_ini);
    g_duckAmount = GetPrivateProfileIntW(L"Jukebox", L"DuckAmount", 100, g_ini);
    g_fadeInMs = GetPrivateProfileIntW(L"Jukebox", L"IntroFadeMs", 700, g_ini); g_cutFadeMs = GetPrivateProfileIntW(L"Jukebox", L"EventFadeMs", 150, g_ini);
    g_fadeOutMs = GetPrivateProfileIntW(L"Jukebox", L"EndFadeMs", 3450, g_ini);   // measured: the game fades its own combat music out linearly over ~3.45 s from the moment the combat flag drops
    g_startDelayMs = GetPrivateProfileIntW(L"Jukebox", L"CombatStartDelayMs", 40, g_ini);
    g_endHoldMs = GetPrivateProfileIntW(L"Jukebox", L"CombatEndHoldMs", 2500, g_ini);
    g_toast = GetPrivateProfileIntW(L"Jukebox", L"ShowToast", 1, g_ini);
    g_unmuteDelayMs = GetPrivateProfileIntW(L"Jukebox", L"StockReturnDelayMs", 150, g_ini);
    g_bossNoEnemy = 0;   // Dante is recognised by his music id now (DanteMusicIds)
    g_pauseDelayMs = GetPrivateProfileIntW(L"Jukebox", L"PauseDelayMs", 100, g_ini);
    g_pauseVol = GetPrivateProfileIntW(L"Jukebox", L"PauseVolume", 50, g_ini); if (g_pauseVol < 0) g_pauseVol = 0; if (g_pauseVol > 100) g_pauseVol = 100;
    g_unmuteFadeMs = GetPrivateProfileIntW(L"Jukebox", L"UnmuteFadeMs", 500, g_ini);
    g_duckMethod = GetPrivateProfileIntW(L"Jukebox", L"DuckMethod", 3, g_ini);
    g_duckCats = GetPrivateProfileIntW(L"Jukebox", L"DuckCategories", 2, g_ini);
    g_duckMinBytes = GetPrivateProfileIntW(L"Jukebox", L"DuckMinBytes", 32768, g_ini);
    g_duckStereoOnly = GetPrivateProfileIntW(L"Jukebox", L"DuckStereoOnly", 1, g_ini);
    GetPrivateProfileStringW(L"Jukebox", L"KeyMenu", L"F9", t, 64, g_ini); g_kMenu = ParseKey(t, 0x78);
    GetPrivateProfileStringW(L"Jukebox", L"KeyPrev", L"F7", t, 64, g_ini); g_kPrev = ParseKey(t, 0x76);
    GetPrivateProfileStringW(L"Jukebox", L"KeyNext", L"F8", t, 64, g_ini); g_kNext = ParseKey(t, 0x77);
    GetPrivateProfileStringW(L"Jukebox", L"Selected", L"", g_selName, 260, g_ini);
    GetPrivateProfileStringW(L"Jukebox", L"SelectedDante", L"", g_selDName, 260, g_ini);
    { WCHAR t2[100]; GetPrivateProfileStringW(L"Jukebox", L"DanteCombatIds", L"f", t2, 100, g_ini); g_nDanteCmb = ParseHexInts(t2, g_danteCmb, 8); }
    g_bossOn = GetPrivateProfileIntW(L"Jukebox", L"BossReplace", 0, g_ini);
    { WCHAR t[200]; GetPrivateProfileStringW(L"Jukebox", L"SpecialRooms", L"207,400", t, 200, g_ini); g_nSpec = ParseInts(t, g_specRooms, 16); GetPrivateProfileStringW(L"Jukebox", L"UniqueMusicIds", L"23,24", t, 200, g_ini); g_nUniq = ParseHexInts(t, g_uniqIds, 16); GetPrivateProfileStringW(L"Jukebox", L"DanteMusicIds", L"1e,1f", t, 200, g_ini); g_nDante = ParseHexInts(t, g_danteIds, 16);
      { WCHAR t3[100]; GetPrivateProfileStringW(L"Jukebox", L"KeepMusicIds", L"a2,13,8b,fa", t3, 100, g_ini); g_nKeep = ParseHexInts(t3, g_keepIds, 8); }
      GetPrivateProfileStringW(L"Jukebox", L"MenuMusicIds", L"1c", t, 200, g_ini); g_nMenu = ParseHexInts(t, g_menuIds, 8); { int h = 0; for (int q = 0; q < g_nMenu; q++) if (g_menuIds[q] == 0x12) h = 1; if (!h && g_nMenu < 8) g_menuIds[g_nMenu++] = 0x12; h = 0; for (int q = 0; q < g_nMenu; q++) if (g_menuIds[q] == 0xb) h = 1; if (!h && g_nMenu < 8) g_menuIds[g_nMenu++] = 0xb; h = 0; for (int q = 0; q < g_nMenu; q++) if (g_menuIds[q] == 0) h = 1; if (!h && g_nMenu < 8) g_menuIds[g_nMenu++] = 0; h = 0; for (int q = 0; q < g_nMenu; q++) if (g_menuIds[q] == 0xc) h = 1; if (!h && g_nMenu < 8) g_menuIds[g_nMenu++] = 0xc; }   // 0x12 = continue / retry / mission menu music
      GetPrivateProfileStringW(L"Jukebox", L"DanteFights", L"1f@0,1e@408", t, 200, g_ini);   // music id @ room: certain Dante fights, no enemy scan needed
      { g_nDp = 0; const WCHAR* p = t; while (*p && g_nDp < 16) { int id = 0, rm = 0, ok = 0; while (*p == ' ' || *p == ',') p++; while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) { id = id * 16 + (*p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10); p++; ok = 1; } if (*p == '@') { p++; while (*p >= '0' && *p <= '9') { rm = rm * 10 + (*p - '0'); p++; } if (ok) { g_dpId[g_nDp] = id; g_dpRoom[g_nDp] = rm; g_nDp++; } } while (*p && *p != ',') p++; } } g_specOn = GetPrivateProfileIntW(L"Jukebox", L"SpecialReplace", 2, g_ini); if (g_specOn != 1) g_specOn = 2; }
    { WCHAR bc[300]; GetPrivateProfileStringW(L"Jukebox", L"BossClasses", L"uEm018,uEm019,uEm021,uEm022,uEm023,uEm025,uEm026,uEm029,uEm030,uEm031", bc, 300, g_ini); ParseBossClasses(bc); }
    { WCHAR t[200]; GetPrivateProfileStringW(L"Jukebox", L"NoEnemyIgnoreRooms", L"700", t, 200, g_ini); g_nNoEnIgn = ParseInts(t, g_noEnIgn, 16);
      GetPrivateProfileStringW(L"Jukebox", L"NoEnemyFastRooms", L"0,408", t, 200, g_ini); g_nFastRooms = ParseInts(t, g_fastRooms, 16); g_fastMs = GetPrivateProfileIntW(L"Jukebox", L"NoEnemyFastMs", 250, g_ini);
      GetPrivateProfileStringW(L"Jukebox", L"EndgameRooms", L"13,11", t, 200, g_ini); g_nEndRooms = ParseInts(t, g_endRooms, 16);
      GetPrivateProfileStringW(L"Jukebox", L"EndgameClass", L"uEm030", t, 200, g_ini); { int k = 0; while (t[k] && k < 14) { g_endCls[k] = (char)t[k]; k++; } g_endCls[k] = 0; } }
    { WCHAR rc[200]; GetPrivateProfileStringW(L"Jukebox", L"BossRoomClasses", L"", rc, 200, g_ini); ParseRoomClass(rc); }
    g_bossNoEnemyMs = GetPrivateProfileIntW(L"Jukebox", L"BossIfNoEnemiesMs", 300, g_ini);
    { WCHAR br[200]; GetPrivateProfileStringW(L"Jukebox", L"BossRooms", L"502,503,504,505", br, 200, g_ini);
      int v = -1; g_nBossRooms = 0;
      for (int i = 0;; i++) { WCHAR c = br[i]; if (c >= '0' && c <= '9') { v = (v < 0 ? 0 : v) * 10 + (c - '0'); } else { if (v >= 0 && g_nBossRooms < 32) g_bossRooms[g_nBossRooms++] = v; v = -1; if (!c) break; } } }
    BossInit();
    WCHAR f[300];
    GetPrivateProfileStringW(L"Jukebox", L"MusicFolder", L"DMC4_Jukebox\\music", f, 300, g_ini);
    if (f[1] == ':' || f[0] == '\\') lstrcpyW(g_musicDir, f); else { lstrcpyW(g_musicDir, g_dir); lstrcatW(g_musicDir, f); }
    int n = lstrlenW(g_musicDir); if (n && g_musicDir[n - 1] != '\\') lstrcatW(g_musicDir, L"\\");
}
static void SaveInt(const WCHAR* key, int v) { WCHAR b[16]; wsprintfW(b, L"%d", v); WritePrivateProfileStringW(L"Jukebox", key, b, g_ini); }

// ---------------------------------------------------------------- track list
#define MAXTR 256
static WCHAR g_tr[MAXTR][260];  // file names (without folder)
static int   g_n = 0;           // number of tracks
static int   g_sel = 0;         // selected: 0 = game music, 1..g_n = track
#define RegSel() (g_dantePl ? g_selD : g_sel)
static int   g_cur = 0;         // menu cursor

static int HasExt(const WCHAR* n, const WCHAR* e)
{
    int a = lstrlenW(n), b = lstrlenW(e); if (a < b) return 0;
    for (int i = 0; i < b; i++) { WCHAR c = n[a - b + i]; if (c >= 'A' && c <= 'Z') c += 32; if (c != e[i]) return 0; }
    return 1;
}
static void Scan(void)
{
    unsigned char fd[600];  // WIN32_FIND_DATAW = 592
    WCHAR pat[340]; lstrcpyW(pat, g_musicDir); lstrcatW(pat, L"*.*");
    g_n = 0;
    HANDLE h = FindFirstFileW(pat, fd);
    if (h != (HANDLE)-1) {
        do {
            DWORD attr = *(DWORD*)fd; const WCHAR* name = (const WCHAR*)(fd + 44);
            if (attr & 0x10) continue;
            if (HasExt(name, L".mp3") || HasExt(name, L".wav") || HasExt(name, L".wma") || HasExt(name, L".m4a") ||
                HasExt(name, L".aac") || HasExt(name, L".flac") || HasExt(name, L".mid") || HasExt(name, L".mp4")) {
                if (g_n < MAXTR) {
                    int i = g_n++;               // insertion sort
                    while (i > 0 && lstrcmpiW(g_tr[i - 1], name) > 0) { lstrcpyW(g_tr[i], g_tr[i - 1]); i--; }
                    lstrcpyW(g_tr[i], name);
                }
            }
        } while (FindNextFileW(h, fd));
        FindClose(h);
    }
    g_sel = 0; g_selB = 0; g_selD = 0;
    for (int i = 0; i < g_n; i++) { if (g_selName[0] && !lstrcmpiW(g_tr[i], g_selName)) g_sel = i + 1; if (g_selDName[0] && !lstrcmpiW(g_tr[i], g_selDName)) g_selD = i + 1; }
    if (g_cur > g_n) g_cur = g_n;
    BossResolve();
    Log("scanned music folder: %d tracks, selected=%d", g_n, g_sel);
}

// ---------------------------------------------------------------- game access
static DWORD RD(DWORD addr) { if (IsBadReadPtr((void*)addr, 4)) return 0; return *(DWORD*)addr; }
static int GameplayReady(void)
{
    DWORD area = RD(0xE552C8), med = RD(0xE558B8), rsc = RD(0xE552CC);
    if (!area || !med || !rsc) return 0;
    if (IsBadReadPtr((void*)(rsc + 0x44), 4)) return 0;
    return 1;
}
static int GamePaused(void)
{
    DWORD area = RD(0xE552C8); if (!area) return 0;
    DWORD ag = RD(area + 0x3830); if (!ag) return 0;
    if (IsBadReadPtr((void*)(ag + 0x1D1), 1)) return 0;
    return *(unsigned char*)(ag + 0x1D1);
}
static int InCombat(void)
{
    if (!GameplayReady()) return 0;
    return ((unsigned char (__cdecl*)(void))0x493640)() != 0;
}
// game BGM master volume (0..127) lives in the sound manager at [0xE559D8]+0x3C984
static int* BgmField(void)
{
    DWORD o = RD(0xE559D8); if (!o) return 0;
    int* p = (int*)(o + 0x3C984); if (IsBadReadPtr(p, 4)) return 0; return p;
}
static int GameFocused(void)
{
    void* w = GetForegroundWindow(); if (!w) return 0;
    DWORD pid = 0; GetWindowThreadProcessId(w, &pid); return pid == GetCurrentProcessId();
}

// ---------------------------------------------------------------- FLAC (own decoder -> waveOut)
typedef struct { const BYTE* d; DWORD size; DWORD pos; } BR;     // pos = bit position
static unsigned RB(BR* b, int n)
{
    unsigned v = 0;
    while (n > 0) {
        DWORD i = b->pos >> 3; unsigned by = i < b->size ? b->d[i] : 0;
        int avail = 8 - (b->pos & 7), take = n < avail ? n : avail;
        v = (v << take) | ((by >> (avail - take)) & ((1u << take) - 1));
        b->pos += take; n -= take;
    }
    return v;
}
static int RBS(BR* b, int n) { if (n <= 0) return 0; unsigned u = RB(b, n); if (n < 32 && (u & (1u << (n - 1)))) u |= ~0u << n; return (int)u; }
static int Eof(BR* b) { return (b->pos >> 3) >= b->size; }

static int g_fch[8][65536 + 32];
static int FlacResidual(BR* b, int bs, int order, int* out)
{
    int method = RB(b, 2); if (method > 1) return 0;
    int po = RB(b, 4), np = 1 << po, idx = order;
    for (int p = 0; p < np; p++) {
        int param = RB(b, method ? 5 : 4), esc = method ? 31 : 15;
        int n = (p == 0) ? (bs >> po) - order : (bs >> po);
        if (n < 0) return 0;
        if (param == esc) { int bits = RB(b, 5); for (int i = 0; i < n; i++) out[idx++] = bits ? RBS(b, bits) : 0; }
        else for (int i = 0; i < n; i++) {
            unsigned q = 0; while (!RB(b, 1)) { q++; if (Eof(b) || q > 1000000) return 0; }
            unsigned u = (q << param) | (param ? RB(b, param) : 0);
            out[idx++] = (int)(u >> 1) ^ -(int)(u & 1);
        }
    }
    return 1;
}
static int FlacSub(BR* b, int bs, int sbps, int* s)
{
    if (RB(b, 1)) return 0;
    int type = RB(b, 6), wasted = 0;
    if (RB(b, 1)) { wasted = 1; while (!RB(b, 1)) { wasted++; if (Eof(b)) return 0; } }
    sbps -= wasted; if (sbps < 1) return 0;
    if (type == 0) { int v = RBS(b, sbps); for (int i = 0; i < bs; i++) s[i] = v; }
    else if (type == 1) { for (int i = 0; i < bs; i++) s[i] = RBS(b, sbps); }
    else if (type >= 8 && type <= 12) {
        int o = type - 8; for (int i = 0; i < o; i++) s[i] = RBS(b, sbps);
        if (!FlacResidual(b, bs, o, s)) return 0;
        for (int i = o; i < bs; i++) {
            int r = s[i], p = 0;
            if (o == 1) p = s[i-1]; else if (o == 2) p = 2*s[i-1] - s[i-2];
            else if (o == 3) p = 3*s[i-1] - 3*s[i-2] + s[i-3];
            else if (o == 4) p = 4*s[i-1] - 6*s[i-2] + 4*s[i-3] - s[i-4];
            s[i] = r + p;
        }
    } else if (type >= 32) {
        int o = type - 31; for (int i = 0; i < o; i++) s[i] = RBS(b, sbps);
        int prec = RB(b, 4) + 1; if (prec > 15) return 0;
        int shift = RBS(b, 5), co[32];
        for (int i = 0; i < o; i++) co[i] = RBS(b, prec);
        if (!FlacResidual(b, bs, o, s)) return 0;
        for (int i = o; i < bs; i++) {
            long long sum = 0; for (int j = 0; j < o; j++) sum += (long long)co[j] * (long long)s[i - 1 - j];
            s[i] = s[i] + (int)(sum >> shift);
        }
    } else return 0;
    if (wasted) for (int i = 0; i < bs; i++) s[i] <<= wasted;
    return 1;
}
// decodes one frame, appends interleaved stereo int16 at out[*frames]. returns 0 on end/error
static int FlacFrame(BR* b, int sibps, int sinch, short* out, DWORD* frames, DWORD cap)
{
    b->pos = (b->pos + 7) & ~7u;
    if (Eof(b)) return 0;
    if (RB(b, 14) != 0x3FFE) return 0;
    RB(b, 1); RB(b, 1);
    int bsc = RB(b, 4), src = RB(b, 4), ca = RB(b, 4), ssc = RB(b, 3); RB(b, 1);
    unsigned first = RB(b, 8);
    if (first >= 0xC0) { int ones = 0; for (unsigned t = first; t & 0x80; t <<= 1) ones++; for (int i = 1; i < ones; i++) RB(b, 8); }
    int bs = bsc == 1 ? 192 : (bsc >= 2 && bsc <= 5) ? 576 << (bsc - 2) : bsc == 6 ? (int)RB(b, 8) + 1 : bsc == 7 ? (int)RB(b, 16) + 1 : bsc >= 8 ? 256 << (bsc - 8) : 0;
    if (src == 12) RB(b, 8); else if (src == 13 || src == 14) RB(b, 16);
    RB(b, 8);
    if (bs <= 0 || bs > 65535) return 0;
    int bps = ssc == 0 ? sibps : ssc == 1 ? 8 : ssc == 2 ? 12 : ssc == 4 ? 16 : ssc == 5 ? 20 : ssc == 6 ? 24 : 0;
    if (!bps) return 0;
    int nch = ca < 8 ? ca + 1 : 2; if (nch > 8) return 0;
    for (int c = 0; c < nch; c++) {
        int sb = bps + (((ca == 8 && c == 1) || (ca == 9 && c == 0) || (ca == 10 && c == 1)) ? 1 : 0);
        if (!FlacSub(b, bs, sb, g_fch[c])) return 0;
    }
    b->pos = (b->pos + 7) & ~7u; RB(b, 16);
    if (*frames + bs > cap) bs = (int)(cap - *frames);
    int sh = bps - 16;
    for (int i = 0; i < bs; i++) {
        int l, r;
        if (ca == 8) { l = g_fch[0][i]; r = l - g_fch[1][i]; }
        else if (ca == 9) { r = g_fch[1][i]; l = g_fch[0][i] + r; }
        else if (ca == 10) { int m = g_fch[0][i], sd = g_fch[1][i]; m = (m << 1) | (sd & 1); l = (m + sd) >> 1; r = (m - sd) >> 1; }
        else { l = g_fch[0][i]; r = nch > 1 ? g_fch[1][i] : l; }
        if (sh > 0) { l >>= sh; r >>= sh; } else if (sh < 0) { l <<= -sh; r <<= -sh; }
        if (l > 32767) l = 32767; if (l < -32768) l = -32768; if (r > 32767) r = 32767; if (r < -32768) r = -32768;
        out[(*frames + i) * 2] = (short)l; out[(*frames + i) * 2 + 1] = (short)r;
    }
    *frames += bs;
    return 1;
}

IMP void* WINAPI VirtualAlloc(void*, DWORD, DWORD, DWORD);
IMP BOOL WINAPI VirtualFree(void*, DWORD, DWORD);
IMP HANDLE WINAPI CreateFileW(LPCWSTR, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
IMP BOOL WINAPI ReadFile(HANDLE, void*, DWORD, DWORD*, void*);
IMP DWORD WINAPI GetFileSize(HANDLE, DWORD*);
IMP DWORD WINAPI waveOutOpen(void**, UINT, const void*, DWORD, DWORD, DWORD);
IMP DWORD WINAPI waveOutPrepareHeader(void*, void*, UINT);
IMP DWORD WINAPI waveOutUnprepareHeader(void*, void*, UINT);
IMP DWORD WINAPI waveOutWrite(void*, void*, UINT);
IMP DWORD WINAPI waveOutReset(void*);
IMP DWORD WINAPI waveOutClose(void*);
IMP DWORD WINAPI waveOutPause(void*);
IMP DWORD WINAPI waveOutRestart(void*);

#define NB 4
#define BF 1024
static short* g_fpcm = 0; static DWORD g_fframes = 0, g_fpos = 0; static void* g_hwo = 0;
static int g_isFlac = 0; static float g_fgain = 0; static float g_normGain = 1.0f;
static volatile int g_winMax = 0; static int g_gameVol = 95;   // the game's own music volume (what its stock music objects ask for): replacement tracks follow it
static short g_fbuf[NB][BF * 2]; static unsigned g_fhdr[NB][8]; static int g_fq[NB];

static volatile long g_flLock = 0;
static int FlacLoad(const WCHAR* path, short** outPcm, DWORD* outFrames, DWORD* outRate)
{
    while (__sync_lock_test_and_set(&g_flLock, 1)) Sleep(1);
    int ok = 0;
    HANDLE f = CreateFileW(path, 0x80000000, 1, 0, 3, 0x80, 0);
    if (f == (HANDLE)-1) { Log("flac: cannot open file"); __sync_lock_release(&g_flLock); return 0; }
    DWORD sz = GetFileSize(f, 0), got = 0;
    if (sz < 42 || sz > 700u * 1024 * 1024) { CloseHandle(f); Log("flac: bad size"); __sync_lock_release(&g_flLock); return 0; }
    BYTE* d = (BYTE*)VirtualAlloc(0, sz, 0x3000, 4);
    if (!d || !ReadFile(f, d, sz, &got, 0) || got != sz) { CloseHandle(f); if (d) VirtualFree(d, 0, 0x8000); Log("flac: read failed"); __sync_lock_release(&g_flLock); return 0; }
    CloseHandle(f);
    BR b; b.d = d; b.size = sz; b.pos = 0;
    DWORD frames = 0;
    if (d[0] == 'f' && d[1] == 'L' && d[2] == 'a' && d[3] == 'C') {
        b.pos = 32; int last = 0, sibps = 16, sinch = 2; DWORD rate = 44100, total = 0;
        while (!last && !Eof(&b)) {
            last = RB(&b, 1); int type = RB(&b, 7); DWORD len = RB(&b, 24);
            if (type == 0) { RB(&b, 16); RB(&b, 16); RB(&b, 24); RB(&b, 24); rate = RB(&b, 20); sinch = RB(&b, 3) + 1; sibps = RB(&b, 5) + 1; RB(&b, 4); total = RB(&b, 32); b.pos += 128; }
            else b.pos += len * 8;
        }
        if (total == 0 || total > 60u * 1000 * 1000) { Log("flac: unknown/too long length (%lu frames)", total); }
        else {
            short* pcm = (short*)VirtualAlloc(0, total * 4, 0x3000, 4);
            if (pcm) {
                while (frames < total && FlacFrame(&b, sibps, sinch, pcm, &frames, total)) { }
                if (frames > rate) { *outPcm = pcm; *outFrames = frames; *outRate = rate; ok = 1; Log("flac: decoded %lu frames @ %lu Hz", frames, rate); }
                else { Log("flac: decode failed after %lu frames", frames); VirtualFree(pcm, 0, 0x8000); }
            }
        }
    } else Log("flac: not a flac file");
    VirtualFree(d, 0, 0x8000);
    __sync_lock_release(&g_flLock);
    return ok;
}
// cache so that a FLAC is already decoded when the fight starts
typedef struct { WCHAR path[620]; short* pcm; DWORD frames, rate; volatile int state; double rms; int pk; double lufs; } FCache;   // state 0 empty, 1 loading, 2 ready, 3 failed
static FCache g_fc[2];
// ---- loudness (ITU-R BS.1770 / EBU R128 integrated loudness, LUFS) - no CRT, x87 for the few math functions needed
static double X87Log2(double x) { double r; __asm__("fld1\n\tfldl %1\n\tfyl2x\n\tfstpl %0" : "=m"(r) : "m"(x) : "st", "st(1)"); return r; }
static double X87Exp2(double y)
{
    int n = (int)(y >= 0 ? y + 0.5 : y - 0.5); double f = y - (double)n, r;
    __asm__("fldl %1\n\tf2xm1\n\tfstpl %0" : "=m"(r) : "m"(f) : "st");
    union { double d; unsigned long long u; } s; s.u = (unsigned long long)(n + 1023) << 52;
    return (r + 1.0) * s.d;
}
static double X87Tan(double x) { double r; __asm__("fldl %1\n\tfptan\n\tfstp %%st(0)\n\tfstpl %0" : "=m"(r) : "m"(x) : "st", "st(1)"); return r; }
static double PowD(double b, double e) { return X87Exp2(e * X87Log2(b)); }
static double Log10D(double x) { return X87Log2(x) * 0.30102999566398119521; }
static int Loudness(const short* pcm, DWORD frames, DWORD rate, double* out)   // stereo 16-bit; 1 = ok
{
    DWORD step = rate / 10; if (rate < 8000 || frames < step * 4) return 0;
    DWORD nsub = frames / step;
    double* sub = (double*)VirtualAlloc(0, (nsub + 1) * 8, 0x3000, 4); if (!sub) return 0;
    const double PI = 3.14159265358979323846;
    double a1[2], a2[2], b0[2], b1[2], b2[2];
    { double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196, K = X87Tan(PI * f0 / (double)rate), Vh = PowD(10.0, G / 20.0), Vb = PowD(Vh, 0.4996667741545416);
      double a0 = 1.0 + K / Q + K * K; b0[0] = (Vh + Vb * K / Q + K * K) / a0; b1[0] = 2.0 * (K * K - Vh) / a0; b2[0] = (Vh - Vb * K / Q + K * K) / a0; a1[0] = 2.0 * (K * K - 1.0) / a0; a2[0] = (1.0 - K / Q + K * K) / a0; }
    { double f0 = 38.13547087602444, Q = 0.5003270373238773, K = X87Tan(PI * f0 / (double)rate);
      double a0 = 1.0 + K / Q + K * K; b0[1] = 1.0; b1[1] = -2.0; b2[1] = 1.0; a1[1] = 2.0 * (K * K - 1.0) / a0; a2[1] = (1.0 - K / Q + K * K) / a0; }
    double s[2][2][4]; for (int c = 0; c < 2; c++) for (int t = 0; t < 2; t++) for (int q = 0; q < 4; q++) s[c][t][q] = 0;   // [channel][stage]{x1,x2,y1,y2}
    for (DWORD k = 0; k < nsub; k++) {
        double acc = 0; const short* p = pcm + (unsigned long long)k * step * 2;
        for (DWORD i = 0; i < step; i++) for (int c = 0; c < 2; c++) {
            double x = (double)p[i * 2 + c] * (1.0 / 32768.0);
            double* z = s[c][0]; double y = b0[0] * x + b1[0] * z[0] + b2[0] * z[1] - a1[0] * z[2] - a2[0] * z[3]; z[1] = z[0]; z[0] = x; z[3] = z[2]; z[2] = y;
            x = y; z = s[c][1]; y = b0[1] * x + b1[1] * z[0] + b2[1] * z[1] - a1[1] * z[2] - a2[1] * z[3]; z[1] = z[0]; z[0] = x; z[3] = z[2]; z[2] = y;
            acc += y * y;
        }
        sub[k] = acc;
    }
    DWORD nb = nsub - 3; double inv = 1.0 / (4.0 * (double)step);
    double absThr = PowD(10.0, (-70.0 + 0.691) / 10.0), sum = 0; DWORD cnt = 0;
    for (DWORD j = 0; j < nb; j++) { double e = (sub[j] + sub[j + 1] + sub[j + 2] + sub[j + 3]) * inv; if (e > absThr) { sum += e; cnt++; } }
    int ok = 0;
    if (cnt) {
        double relThr = sum / (double)cnt * 0.1, sum2 = 0; DWORD cnt2 = 0;
        for (DWORD j = 0; j < nb; j++) { double e = (sub[j] + sub[j + 1] + sub[j + 2] + sub[j + 3]) * inv; if (e > absThr && e > relThr) { sum2 += e; cnt2++; } }
        if (cnt2) { *out = -0.691 + 10.0 * Log10D(sum2 / (double)cnt2); ok = 1; }
    }
    VirtualFree(sub, 0, 0x8000);
    return ok;
}
static void NormStats(const short* pcm, DWORD frames, double* rms, int* pk)   // loudness: RMS over the whole track, peak for the clipping guard
{
    double sum = 0; int pe = 1; DWORD n2 = frames * 2;
    for (DWORD k = 0; k < n2; k++) { int v = pcm[k]; sum += (double)v * (double)v; int a = v < 0 ? -v : v; if (a > pe) pe = a; }
    double q2 = n2 ? sum / (double)n2 : 0, r; __asm__("sqrtsd %1, %0" : "=x"(r) : "x"(q2)); if (r < 1.0) r = 1.0;
    *rms = r; *pk = pe;
}
static int g_fpShared = 0;   // 1: the open track plays straight from a cache slot's buffer (the cache owns it unless a slot is re-used meanwhile)
static DWORD WINAPI PreloadThread(LPVOID p)
{
    FCache* c = (FCache*)p; short* pcm = 0; DWORD fr = 0, rt = 0;
    SetThreadPriority(GetCurrentThread(), -1);   // background work: below normal, so it never competes with the game's own threads
    if (FlacLoad(c->path, &pcm, &fr, &rt)) { NormStats(pcm, fr, &c->rms, &c->pk); { double lu; c->lufs = Loudness(pcm, fr, rt, &lu) ? lu : -1000.0; } c->pcm = pcm; c->frames = fr; c->rate = rt; c->state = 2; } else c->state = 3;
    return 0;
}
static void Preload(int slot, const WCHAR* path)    // path == 0: clear
{
    FCache* c = &g_fc[slot];
    if (c->state == 1) return;
    if (!path || !path[0]) { if (c->state == 2 && c->pcm) { if (c->pcm == g_fpcm && g_fpShared) g_fpShared = 0; else VirtualFree(c->pcm, 0, 0x8000); } c->pcm = 0; c->state = 0; c->path[0] = 0; return; }
    if (c->state != 0 && !lstrcmpiW(c->path, path)) return;
    if (c->state == 2 && c->pcm) { if (c->pcm == g_fpcm && g_fpShared) g_fpShared = 0; else VirtualFree(c->pcm, 0, 0x8000); }   // still playing from it: the player keeps the buffer and frees it on close
    c->pcm = 0; lstrcpyW(c->path, path); c->state = 1;
    CreateThread(0, 0, PreloadThread, c, 0, 0);
}
static int FlacOpen(const WCHAR* path)
{
    short* pcm = 0; DWORD frames = 0, rate = 0; int got = 0; double crms = 0, clufs = -1000.0; int cpk = 0;
    for (int i = 0; i < 2 && !got; i++) if (g_fc[i].state == 2 && !lstrcmpiW(g_fc[i].path, path)) {
        pcm = g_fc[i].pcm; frames = g_fc[i].frames; rate = g_fc[i].rate; crms = g_fc[i].rms; cpk = g_fc[i].pk; clufs = g_fc[i].lufs; got = 1; Log("flac: using preloaded copy");   // the copy stays in the cache and is reused: no second decode after the fight
    }
    if (!got && !FlacLoad(path, &pcm, &frames, &rate)) return 0;
    g_fpcm = pcm; g_fpShared = got; g_fframes = frames; g_fpos = 0; g_normGain = 1.0f;
    if (g_normOn && frames > 1000) {   // loudness: RMS over the whole track, peak for the clipping guard
        double rms; int pk; if (got && crms > 0) { rms = crms; pk = cpk; } else NormStats(pcm, frames, &rms, &pk);
        double lu = clufs; if (!got && g_normLufs != 0) { if (!Loudness(pcm, frames, rate, &lu)) lu = -1000.0; }
        double g; int byLufs = g_normLufs != 0 && lu > -999.0;
        if (byLufs) g = PowD(10.0, ((double)g_normLufs - lu) / 20.0); else g = (double)g_normPct / 100.0 * 32768.0 / rms;
        if (g > 4.0) g = 4.0; if (g * pk > 32767.0 * 0.97) g = 32767.0 * 0.97 / pk;
        g_normGain = (float)g;
        if (byLufs) Log("normalise: loudness %d.%d LUFS (target %d), peak %d%%, gain x%d.%02d", (int)lu, (int)((lu < 0 ? -lu : lu) * 10.0) % 10, g_normLufs, pk * 100 / 32768, (int)g, (int)((g - (int)g) * 100.0));
        else Log("normalise: track RMS %d%% of full scale, peak %d%%, gain x%d.%02d", (int)(rms * 100.0 / 32768.0 + 0.5), pk * 100 / 32768, (int)g, (int)((g - (int)g) * 100.0));
    }
    WORD fmt[9]; unsigned* fm = (unsigned*)fmt;   // WAVEFORMATEX, 18 bytes
    fmt[0] = 1; fmt[1] = 2; fm[1] = rate; fm[2] = rate * 4; fmt[6] = 4; fmt[7] = 16; fmt[8] = 0;
    if (waveOutOpen(&g_hwo, 0xFFFFFFFF, fmt, 0, 0, 0) != 0) { Log("flac: waveOutOpen failed"); if (!g_fpShared) VirtualFree(pcm, 0, 0x8000); g_fpcm = 0; g_fpShared = 0; return 0; }
    for (int i = 0; i < NB; i++) { memset(g_fhdr[i], 0, 32); g_fhdr[i][0] = (unsigned)g_fbuf[i]; g_fhdr[i][1] = BF * 4; g_fq[i] = 0; waveOutPrepareHeader(g_hwo, g_fhdr[i], 32); }
    return 1;
}
static void FlacClose(void)
{
    if (g_hwo) { waveOutReset(g_hwo); for (int i = 0; i < NB; i++) waveOutUnprepareHeader(g_hwo, g_fhdr[i], 32); waveOutClose(g_hwo); g_hwo = 0; }
    if (g_fpcm) { if (!g_fpShared) VirtualFree(g_fpcm, 0, 0x8000); g_fpcm = 0; g_fpShared = 0; }
    g_isFlac = 0;
}
static void FlacPump(void)
{
    if (!g_hwo) return;
    int gi = (int)(g_fgain * g_normGain * 1024.0f); if (gi > 4096) gi = 4096; if (gi < 0) gi = 0;
    for (int i = 0; i < NB; i++) {
        if (g_fq[i] && (g_fhdr[i][4] & 1)) g_fq[i] = 0;
        if (!g_fq[i] && g_fpos < g_fframes) {
            DWORD n = g_fframes - g_fpos; if (n > BF) n = BF;
            const short* s = g_fpcm + g_fpos * 2;
            for (DWORD k = 0; k < n * 2; k++) { int o = (s[k] * gi) >> 10; g_fbuf[i][k] = (short)(o > 32767 ? 32767 : (o < -32768 ? -32768 : o)); }
            g_fhdr[i][1] = n * 4; g_fhdr[i][4] &= ~1u; g_fpos += n;
            if (waveOutWrite(g_hwo, g_fhdr[i], 32) == 0) g_fq[i] = 1;
        }
    }
}
static int FlacDone(void)
{
    if (!g_hwo || g_fpos < g_fframes) return 0;
    for (int i = 0; i < NB; i++) if (g_fq[i] && !(g_fhdr[i][4] & 1)) return 0;
    return 1;
}
static void FlacRestart(void) { if (!g_hwo) return; waveOutReset(g_hwo); for (int i = 0; i < NB; i++) g_fq[i] = 0; g_fpos = 0; FlacPump(); }

// ---------------------------------------------------------------- MCI
static int g_open = 0, g_mciPaused = 0;
static int g_playIdx = 0;                // 1-based index of open track
static int g_openedBoss = 0;
static DWORD g_scanAt = 0; static DWORD g_bossHold = 0; static int g_volDirty = 0; static DWORD g_failUntil = 0;
static int Mci(const WCHAR* cmd, WCHAR* ret, int n)
{
    DWORD e = mciSendStringW(cmd, ret, n, 0);
    if (e) { WCHAR m[200]; m[0] = 0; mciGetErrorStringW(e, m, 200); char b[260]; int i = 0; for (; m[i] && i < 250; i++) b[i] = m[i] < 128 ? (char)m[i] : '?'; b[i] = 0; Log("MCI error %lu: %s", e, b); LogW("   cmd: ", cmd); }
    return e == 0;
}
static void MciVol(int v1000) { if (g_isFlac) { g_fgain = (float)v1000 / 1000.0f; return; } WCHAR c[80]; wsprintfW(c, L"setaudio jbtrk volume to %d", v1000); DWORD e = mciSendStringW(c, 0, 0, 0); (void)e; }
static void CloseTrack(void) { if (g_open && g_isFlac) { FlacClose(); g_open = 0; g_mciPaused = 0; return; } if (g_open) { mciSendStringW(L"stop jbtrk", 0, 0, 0); mciSendStringW(L"close jbtrk", 0, 0, 0); g_open = 0; g_mciPaused = 0; } }
static int FlacCached(const WCHAR* p) { for (int i = 0; i < 2; i++) if (g_fc[i].state == 2 && !lstrcmpiW(g_fc[i].path, p)) return 1; return 0; }
static int OpenTrack(int idx)   // 1-based; returns 1 = playing, 0 = failed, 2 = still loading in the background (try again)
{
    CloseTrack();
    WCHAR cmd[700];
    if (HasExt(g_tr[idx - 1], L".flac")) {
        wsprintfW(cmd, L"%s%s", g_musicDir, g_tr[idx - 1]);
        if (!FlacCached(cmd)) {
            int sl = g_inBossRoom ? 1 : 0;
            if (g_fc[sl].state == 3 && !lstrcmpiW(g_fc[sl].path, cmd)) { g_fc[sl].state = 0; g_fc[sl].path[0] = 0; return 0; }
            Preload(sl, cmd);
            { static DWORD lg = 0; DWORD t = GetTickCount(); if (t - lg > 3000) { lg = t; Log("flac: not preloaded, loading in the background"); } }
            return 2;
        }
        if (!FlacOpen(cmd)) return 0;
        g_isFlac = 1; g_open = 1; g_playIdx = idx; g_mciPaused = 0; g_volDirty = 1; g_fgain = 0; FlacPump(); Log("playing flac track %d", idx); return 1;
    }
    wsprintfW(cmd, L"open \"%s%s\" alias jbtrk", g_musicDir, g_tr[idx - 1]);
    if (!Mci(cmd, 0, 0)) {
        wsprintfW(cmd, L"open \"%s%s\" type mpegvideo alias jbtrk", g_musicDir, g_tr[idx - 1]);
        if (!Mci(cmd, 0, 0)) return 0;
    }
    g_open = 1; g_playIdx = idx; g_mciPaused = 0; g_volDirty = 1;
    mciSendStringW(L"set jbtrk time format milliseconds", 0, 0, 0);
    MciVol(0);
    if (!Mci(L"play jbtrk from 0", 0, 0)) { CloseTrack(); return 0; }
    Log("playing track %d", idx);
    return 1;
}
static int MciMode(void)   // 1 playing, 0 stopped, 2 paused, -1 unknown
{
    if (g_isFlac) return FlacDone() ? 0 : (g_mciPaused ? 2 : 1);
    WCHAR r[40]; r[0] = 0;
    if (mciSendStringW(L"status jbtrk mode", r, 40, 0)) return -1;
    if (r[0] == 'p' && r[1] == 'l') return 1;
    if (r[0] == 'p' && r[1] == 'a') return 2;
    if (r[0] == 's') return 0;
    return -1;
}

// ---------------------------------------------------------------- overlay text buffer (GDI -> BGRA)
#define TW 1024
#define TH 512
static unsigned int g_pix[TW * TH];     // finished ARGB
static volatile int g_dirty = 0, g_busy = 0;
static int g_usedW = 0, g_usedH = 0;
static void* g_dc = 0; static unsigned int* g_dib = 0; static void* g_font = 0;
static unsigned int g_work[TW * TH];   // the panel is composed here, then copied to g_pix
static void* g_fontB = 0, *g_fontS = 0;
static BOOL (WINAPI *p_GTE)(void*, LPCWSTR, int, void*) = 0;
#define RGB_(r,g,b) ((DWORD)(r) | ((DWORD)(g) << 8) | ((DWORD)(b) << 16))
static void GlueEnsure(void)
{
    if (g_dc) return;
    g_dc = CreateCompatibleDC(0);
    unsigned int bmi[11]; memset(bmi, 0, sizeof(bmi));
    bmi[0] = 40; bmi[1] = TW; bmi[2] = (unsigned)(-TH); bmi[3] = 1 | (32 << 16);
    void* bits = 0; void* bm = CreateDIBSection(g_dc, bmi, 0, &bits, 0, 0);
    if (!bm || !bits) { Log("CreateDIBSection failed"); g_dc = 0; return; }
    g_dib = (unsigned int*)bits; SelectObject(g_dc, bm);
    g_font = CreateFontW(-19, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 4, 0, L"Segoe UI");
    g_fontB = CreateFontW(-24, 0, 0, 0, 700, 0, 0, 0, 1, 0, 0, 4, 0, L"Segoe UI");
    g_fontS = CreateFontW(-15, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 4, 0, L"Segoe UI");
    SetBkMode(g_dc, 1); SetTextColor(g_dc, 0xFFFFFF);
    HMODULE gd = LoadLibraryA("gdi32.dll"); if (gd) p_GTE = (BOOL (WINAPI*)(void*, LPCWSTR, int, void*))GetProcAddress(gd, "GetTextExtentPoint32W");
}
static int GlueTextW(const WCHAR* t, int font)
{
    GlueEnsure(); if (!g_dc || !p_GTE) return lstrlenW(t) * 10;
    SelectObject(g_dc, font == 1 ? g_fontB : (font == 2 ? g_fontS : g_font));
    int sz[2] = { 0, 0 }; p_GTE(g_dc, t, lstrlenW(t), sz); return sz[0];
}
static void GlueText(const WCHAR* t, int font, int w, int h, int align, unsigned char* cov)
{
    GlueEnsure(); memset(cov, 0, w * h); if (!g_dc) return;
    memset(g_dib, 0, TW * 4 * h);
    int tw = GlueTextW(t, font), lh = font == 1 ? 31 : (font == 2 ? 20 : 25);
    int x = align == 1 ? (w - tw) / 2 : (align == 2 ? w - tw : 0); if (x < 0) x = 0;
    TextOutW(g_dc, x, (h - lh) / 2, t, lstrlenW(t));
    GdiFlush();
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) cov[j * w + i] = (unsigned char)((g_dib[j * TW + i] >> 8) & 255);
}
static void ShortName(WCHAR* out, const WCHAR* name, int maxc)
{
    int n = lstrlenW(name); int dot = n; for (int i = n - 1; i > 0; i--) if (name[i] == '.') { dot = i; break; }
    if (dot > maxc) { for (int i = 0; i < maxc - 1; i++) out[i] = name[i]; out[maxc - 1] = 0x2026; out[maxc] = 0; }
    else { for (int i = 0; i < dot; i++) out[i] = name[i]; out[dot] = 0; }
}

static int g_menu = 0;          // panel open
static DWORD g_toastUntil = 0;
static WCHAR g_toastText[160];
static int g_preview = 0;
static int g_stateCombat = 0, g_stateActive = 0;

static const WCHAR* ModeName(void) { return g_mode == 0 ? L"repeat selected" : g_mode == 1 ? L"next track each fight" : L"shuffle"; }

#include "ui.h"
static void RenderUi(void)
{
    GlueEnsure(); if (!g_dc) return;
    g_nHit = 0; int W, H;
    if (g_menu) { UiPanel(); W = PW; H = PH; }
    else if (g_toastUntil) { W = UiToast(); H = 44; }
    else return;
    while (g_busy) Sleep(1);
    g_busy = 1; memcpy(g_pix, g_work, (size_t)TW * 4 * (H > 32 ? H : 32)); g_usedW = W; g_usedH = H; g_dirty = 1; g_busy = 0;
}
static void Toast(const WCHAR* s) { if (!g_toast) return; lstrcpyW(g_toastText, s); g_toastUntil = GetTickCount() + 3500; if (!g_toastUntil) g_toastUntil = 1; }

// ---------------------------------------------------------------- DirectSound hook (ducking of the game's music)
// The game creates its buffers through IDirectSound8::CreateSoundBuffer. We patch that (and SetVolume / Release of the
// buffers) so we know every buffer, what volume the game wants, and can add an attenuation to the "music-like" ones.
typedef long (WINAPI *DSCreateBufFn)(void*, const void*, void**, void*);
typedef long (WINAPI *DSSetVolFn)(void*, long);
typedef DWORD (WINAPI *DSRelFn)(void*);
typedef long (WINAPI *DSGetVolFn)(void*, long*);
static DSGetVolFn o_GetVol = 0;
static DSCreateBufFn o_CreateBuf = 0; static DSSetVolFn o_SetVol = 0; static DSRelFn o_Rel = 0;
static void* g_patchedBufVt[4]; static int g_nPatchedVt = 0; static int g_dsPatched = 0;
static long (WINAPI *real_DSC8)(void*, void**, void*) = 0;
typedef struct { void* buf; long gameVol; int seen; int cand; DWORD bytes; int ch; DWORD rate; DWORD flags; } DsRec;
#define MAXDS 1024
static DsRec g_ds[MAXDS]; static int g_nds = 0; static volatile long g_dsLock = 0;
static long g_dsOffset = 0; static int g_dsLogged = 0, g_dsVolLogged = 0;
static void DsLock(void) { while (__sync_lock_test_and_set(&g_dsLock, 1)) Sleep(0); }
static void DsUnlock(void) { __sync_lock_release(&g_dsLock); }
static long Clamp(long v) { return v < -10000 ? -10000 : v > 0 ? 0 : v; }

static long WINAPI Hook_SetVolume(void* self, long vol)
{
    long adj = vol; int cand = 0;
    DsLock();
    for (int i = 0; i < g_nds; i++) if (g_ds[i].buf == self) { g_ds[i].gameVol = vol; g_ds[i].seen = 1; cand = g_ds[i].cand; if (cand) adj = Clamp(vol + g_dsOffset); break; }
    DsUnlock();
    if (cand && g_dsVolLogged < 25) { g_dsVolLogged++; Log("DS SetVolume buf=%p game=%ld applied=%ld", self, vol, adj); }
    return o_SetVol(self, adj);
}
static DWORD WINAPI Hook_Release(void* self)
{
    DWORD r = o_Rel(self);
    if (r == 0) { DsLock(); for (int i = 0; i < g_nds; i++) if (g_ds[i].buf == self) { g_ds[i] = g_ds[--g_nds]; break; } DsUnlock(); }
    return r;
}
static void PatchBufVt(void* buf)
{
    void** vt = *(void***)buf;
    for (int i = 0; i < g_nPatchedVt; i++) if (g_patchedBufVt[i] == vt) return;
    if (g_nPatchedVt >= 4) return;
    g_patchedBufVt[g_nPatchedVt++] = vt;
    DWORD old; VirtualProtect(&vt[2], 56, 0x40, &old);
    if (!o_SetVol) { o_SetVol = (DSSetVolFn)vt[15]; o_Rel = (DSRelFn)vt[2]; o_GetVol = (DSGetVolFn)vt[6]; }
    vt[15] = (void*)Hook_SetVolume; vt[2] = (void*)Hook_Release;
    VirtualProtect(&vt[2], 56, old, &old);
    Log("DS buffer vtable %p patched", vt);
}
static long WINAPI Hook_CreateBuf(void* self, const void* desc, void** out, void* outer)
{
    long hr = o_CreateBuf(self, desc, out, outer);
    if (hr == 0 && out && *out && desc) {
        DWORD flags = ((const DWORD*)desc)[1], bytes = ((const DWORD*)desc)[2]; const WORD* wf = (const WORD*)((const DWORD*)desc)[4];
        if (!(flags & 1) && wf) {                       // not the primary buffer
            DsRec r; r.buf = *out; r.gameVol = 0; r.seen = 0; r.bytes = bytes; r.flags = flags; r.ch = wf[1]; r.rate = *(const DWORD*)(wf + 2);
            r.cand = (bytes >= (DWORD)g_duckMinBytes) && (!g_duckStereoOnly || r.ch >= 2) && (flags & 0x80 /*CTRLVOLUME*/);
            PatchBufVt(*out);
            DsLock(); if (g_nds < MAXDS) g_ds[g_nds++] = r; DsUnlock();
            if (g_dsLogged < 400) { g_dsLogged++; Log("DS buffer %p flags=%lx bytes=%lu ch=%d rate=%lu cand=%d", r.buf, r.flags, r.bytes, r.ch, r.rate, r.cand); }
        }
    }
    return hr;
}
long WINAPI Hook_DirectSoundCreate8(void* guid, void** pp, void* outer)
{
    long hr = real_DSC8 ? real_DSC8(guid, pp, outer) : (long)0x80004005;
    if (hr == 0 && pp && *pp && !g_dsPatched) {
        void** vt = *(void***)*pp; DWORD old;
        o_CreateBuf = (DSCreateBufFn)vt[3];
        VirtualProtect(&vt[3], 4, 0x40, &old); vt[3] = (void*)Hook_CreateBuf; VirtualProtect(&vt[3], 4, old, &old);
        g_dsPatched = 1; Log("IDirectSound8 CreateSoundBuffer hooked");
    }
    return hr;
}
__pragma(comment(linker, "/export:DirectSoundCreate8=_Hook_DirectSoundCreate8@12,@11"))
static int g_lastOff = 1;
static void DsDuck(float pos)   // pos 0..1
{
    long off = (pos <= 0.001f) ? 0 : -(long)(pos * (float)g_duckAmount * 80.0f);
    if (off == g_lastOff) return;
    g_lastOff = off;
    if (!o_SetVol) { g_dsOffset = off; return; }
    DsLock();
    if (g_dsOffset == 0 && off != 0 && o_GetVol) for (int i = 0; i < g_nds; i++) if (g_ds[i].cand && !g_ds[i].seen) { long v = 0; if (o_GetVol(g_ds[i].buf, &v) == 0) g_ds[i].gameVol = v; }
    g_dsOffset = off;
    int n = 0;
    for (int i = 0; i < g_nds; i++) if (g_ds[i].cand) { o_SetVol(g_ds[i].buf, Clamp(g_ds[i].gameVol + off)); n++; }
    DsUnlock();
    static int logged = 0; if ((off == 0 || logged < 6) && logged < 40) { logged++; Log("DS duck offset %ld on %d buffers", off, n); }
}

// ---------------------------------------------------------------- hook on the game's "category master volume" getter (exe+0xA3FCB0)
// every per-sound volume calculation asks this function for the master volume of its category
// (0 = SE, 1 = BGM, 2 = ENV, 3 = VOICE, read from the sound object at +0x48). We scale the result for the music category.
static volatile float g_duckScale = 1.0f; static int g_duckCats = 2;   // bit mask of categories (2 = BGM)
static volatile int g_bgmMax = 0, g_bgmMin = 0x7fffffff;
static volatile DWORD g_lastPlay = 0; static DWORD g_holdStart = 0;
static volatile DWORD g_bgmSeen[8], g_bgmNewPtr = 0, g_bgmNewTick = 0; static volatile int g_bgmSeenN = 0; static volatile DWORD g_bgmLastTick = 0; static volatile int g_bgmCur = 0;   // timing probe: when does a new stock BGM object show up?
static int g_getterHooked = 0; static volatile unsigned g_catCnt[6], g_callerCnt[4];
__attribute__((naked, fastcall)) void GetterTramp(void)
{
    __asm__ volatile("movl 0x48(%ecx), %ecx\n\txorl %eax, %eax\n\tpushl $0xA3FCB5\n\tret");
}
static volatile DWORD g_snapObj[40], g_snapVt[20], g_snapStk[24], g_snapPtr = 0, g_snapTick = 0; static volatile int g_snapStkN = 0, g_snapReady = 0;
static void SnapNewBgm(void* self, DWORD* sp)
{
    if (g_snapReady) return;   // one snapshot at a time, main thread logs it
    g_snapPtr = (DWORD)self; g_snapTick = GetTickCount();
    for (int i = 0; i < 40; i++) g_snapObj[i] = IsBadReadPtr((char*)self + i * 4, 4) ? 0 : ((DWORD*)self)[i];
    DWORD vt = g_snapObj[0];
    for (int i = 0; i < 20; i++) g_snapVt[i] = (vt && !IsBadReadPtr((char*)vt + i * 4, 4)) ? ((DWORD*)vt)[i] : 0;
    int n = 0; for (int i = 0; i < 160 && n < 24; i++) { if (IsBadReadPtr(sp + i, 4)) break; DWORD w = sp[i]; if (w >= 0x401000 && w < 0xD00000) g_snapStk[n++] = w; }
    g_snapStkN = n; g_snapReady = 1;
}
static volatile int g_oSid[8], g_oRaw[8], g_oOut[8], g_oSt[8], g_oN = 0;   // diagnostics: what the game asked for and what the plugin returned, per music object
static int __attribute__((fastcall)) GetterHook(void* self)
{
    int cat = *(int*)((char*)self + 0x48);
    unsigned ret = (unsigned)__builtin_return_address(0);
    int v = ((int (__attribute__((fastcall)) *)(void*))GetterTramp)(self);
    g_catCnt[(unsigned)cat < 5 ? cat : 5]++;
    if (cat == 1) { g_bgmLastTick = GetTickCount(); g_bgmCur = v; if (v > g_bgmMax) g_bgmMax = v; if (v < g_bgmMin) g_bgmMin = v;
        int f = 0; for (int q = 0; q < 8; q++) if (g_bgmSeen[q] == (DWORD)self) f = 1;
        if (!f) { g_bgmSeen[g_bgmSeenN & 7] = (DWORD)self; g_bgmSeenN++; g_bgmNewPtr = (DWORD)self; g_bgmNewTick = GetTickCount(); SnapNewBgm(self, (DWORD*)__builtin_frame_address(0)); } }
    int rawV = v; if (cat == 1 && v > g_winMax) g_winMax = v;
    g_callerCnt[ret == 0xA3F7CD ? 0 : ret == 0xA405B9 ? 1 : ret == 0xA40CD9 ? 2 : 3]++;
    if ((unsigned)cat < 4 && (g_duckCats & (1 << cat)) && g_duckScale < 0.999f) {
        int ex = 0; if (cat == 1) { int sid = (int)*(DWORD*)((char*)self + 0x1C); ex = InList(g_keepIds, g_nKeep, sid) || InList(g_menuIds, g_nMenu, sid); }   // menu / clear / ambient music is never ducked
        if (!ex) v = (int)((float)v * g_duckScale); }
    if (cat == 1 && (g_isoA || g_isoD)) { int sid = (int)*(DWORD*)((char*)self + 0x1C); if ((g_isoA && !g_galA && sid == 0xa) || (g_isoD && InList(g_danteCmb, g_nDanteCmb, sid) && (DWORD)self == g_combObjD)) v = 0; }
    if (cat == 1 && !g_galA && g_tailUntil && GetTickCount() < g_tailUntil) { int sid = (int)*(DWORD*)((char*)self + 0x1C); if (sid == 0xa || (InList(g_danteCmb, g_nDanteCmb, sid) && (DWORD)self == g_combObjD)) v = 0; }
    if (cat == 1) { int sid = (int)*(DWORD*)((char*)self + 0x1C), q = 0; for (; q < g_oN; q++) if (g_oSid[q] == sid) break; if (q == g_oN && g_oN < 8) { g_oSid[g_oN++] = sid; } if (q < 8) { g_oRaw[q] = rawV; g_oOut[q] = v; g_oSt[q] = *(int*)((char*)self + 0x10); } }
    return v;
}
static int HookGetter(void)
{
    unsigned char* p = (unsigned char*)0xA3FCB0;
    if (IsBadReadPtr(p, 8)) return 0;
    if (!(p[0] == 0x8B && p[1] == 0x49 && p[2] == 0x48 && p[3] == 0x33 && p[4] == 0xC0)) {
        static int n = 0; n++; if (n <= 2 || n % 120 == 0) Log("getter: code not ready yet (%02x %02x %02x %02x %02x), try %d", p[0], p[1], p[2], p[3], p[4], n);
        return 0; }
    DWORD old; VirtualProtect(p, 8, 0x40, &old);
    p[0] = 0xE9; *(int*)(p + 1) = (int)((unsigned)GetterHook - (unsigned)p - 5);
    VirtualProtect(p, 8, old, &old);
    g_getterHooked = 1; Log("category getter hooked"); return 1;
}

// ---- music Play hook (vtable[1] of the game's BGM object, 0xA40A60: state 0->1 = start playing)
static int g_playHooked = 0, g_preDuck = 1, g_playLog = 0;
static volatile DWORD g_playMuteUntil = 0;   // stock theme started in a boss room: keep it muted until the fight begins
static int CurrentRoom(void); static int InCombat(void);
__attribute__((naked, fastcall)) static void PlayTramp(void)
{
    __asm__ volatile("pushl %ecx\n\tmovl 0xE559D8, %eax\n\tpushl $0xA40A66\n\tret");
}
static void __attribute__((fastcall)) PlayHook(void* self)
{
    int cat = *(int*)((char*)self + 0x48);
    if (cat == 1) {
        { int sid0 = (int)*(DWORD*)((char*)self + 0x1C); int nd = g_dantePl; if (InCombat()) { if (InList(g_danteCmb, g_nDanteCmb, sid0)) nd = 1; else if (sid0 == 0xa) nd = 0; } if (nd != g_dantePl) { g_dantePl = nd; Log("regular battle theme id %x: playing as %s", sid0, nd ? "Dante" : "Nero"); } }
        { int sd = (int)*(DWORD*)((char*)self + 0x1C); if (InList(g_danteCmb, g_nDanteCmb, sd)) { if (InCombat()) g_combObjD = (DWORD)self; else if (g_combObjD == (DWORD)self) g_combObjD = 0; } else if (g_combObjD == (DWORD)self) g_combObjD = 0; }
        int room = CurrentRoom(), cmb = InCombat(), inBoss = InList(g_bossRooms, g_nBossRooms, room) || InList(g_learnedRooms, g_nLearned, room);   // learned rooms only mute the stock music early; fights there keep their own track settings
        { DWORD sid = *(DWORD*)((char*)self + 0x1C); if (cmb && (InList(g_uniqIds, g_nUniq, (int)sid) || InList(g_specRooms, g_nSpec, room))) { int u = InList(g_uniqIds, g_nUniq, (int)sid); if (u != g_uniqueFight) { g_uniqueFight = u; Log(u ? "unique-music fight in room %d (game music id %lx): the game's own music stays" : "normal combat music in room %d (id %lx): replaced as usual", room, sid); } } }
        int wantB = g_bossOn && (g_selB > 0 || g_anyBossSel), wantR = RegSel() > 0;
        { int ks = RoomKnownSel(room); if (inBoss && ks != -2) wantB = g_bossOn && ks > 0; }
        int dk = g_preDuck && g_duckMethod == 3 && g_n > 0 && !g_endgame && !SpecialStock(room) && (!g_inCut || (cmb && *(DWORD*)((char*)self + 0x1C) == 0xa)) && !g_noMission && ((inBoss && wantB) || (cmb && (wantR || wantB)));   // a combat-music start with the combat flag up counts as gameplay even in a 'cutscene' room (first fight after the credits)
        { int kp = !cmb && InList(g_keepIds, g_nKeep, (int)*(DWORD*)((char*)self + 0x1C)); if (kp) dk = 0; if (!cmb && *(DWORD*)((char*)self + 0x1C) == 0xa) { dk = 0; if (GetTickCount() - g_lastCmbTick > 2500) g_galA = 1; } /* gallery / history music: never a boss theme */ g_keepActive = kp; if (cmb && (*(DWORD*)((char*)self + 0x1C) == 0xa)) g_tailUntil = 0; }
        if (InList(g_menuIds, g_nMenu, (int)*(DWORD*)((char*)self + 0x1C))) { dk = 0; g_menuMusic = 1; { DWORD mi = *(DWORD*)((char*)self + 0x1C); if (mi == 0x12 || mi == 0xb || mi == 0 || mi == 0xc) g_menuSnap = 1; } }
        if (dk) { float sc = 1.0f - (float)g_duckAmount / 100.0f; if (sc < 0) sc = 0; g_duckScale = sc; if (inBoss && !cmb && *(DWORD*)((char*)self + 0x1C) != 0x12) g_playMuteUntil = GetTickCount() + 4000; }
        { DWORD sid2 = *(DWORD*)((char*)self + 0x1C);
          int pm = 0; for (int q = 0; q < g_nDp; q++) if (g_dpId[q] == (int)sid2 && g_dpRoom[q] == room) pm = 1;
          if ((cmb || pm) && InList(g_danteIds, g_nDante, (int)sid2)) {
              if (!cmb) g_dantePend = GetTickCount();
              for (int q = 0; q < g_nDp; q++) if (g_dpId[q] == (int)sid2 && g_dpRoom[q] == room && !g_danteSure) { g_danteSure = 1; int ds = g_selB; for (int k = 0; k < g_nBossEnt; k++) if (NameEq(g_boss[k].cls, "Dante") && g_boss[k].sel >= 0) ds = g_boss[k].sel; Log("Dante's fight (music id %lx in room %d)", sid2, room);
                  dk = cmb && g_preDuck && g_duckMethod == 3 && g_n > 0 && !g_endgame && !g_noMission && g_bossOn && ds > 0; if (dk) {   /* theme started inside the cutscene (cmb == 0): its intro stays audible until the fight begins */ float sc = 1.0f - (float)g_duckAmount / 100.0f; if (sc < 0) sc = 0; g_duckScale = sc; } }
              if (!g_danteFight) { g_danteFight = 1; g_dantePlay = GetTickCount(); Log("boss-style theme (game music id %lx): Dante unless the enemy scan finds a boss", sid2); }
          } }
        g_lastPlay = GetTickCount();
        if (g_playLog < 120) { g_playLog++; Log("BGM Play: obj %lx id %lx/%lx state %d room %d combat %d bossRoom %d -> %s (caller %lx)", (DWORD)self, *(DWORD*)((char*)self + 0x1C), *(DWORD*)((char*)self + 0x20), *(int*)((char*)self + 0x10), room, cmb, inBoss, dk ? "stock muted at once" : "left alone", (DWORD)__builtin_return_address(0)); }
    }
    ((void (__attribute__((fastcall)) *)(void*))PlayTramp)(self);
}
static int HookPlay(void)
{
    unsigned char* p = (unsigned char*)0xA40A60;
    if (IsBadReadPtr(p, 8)) return 0;
    if (!(p[0] == 0x51 && p[1] == 0xA1 && p[2] == 0xD8 && p[3] == 0x59 && p[4] == 0xE5 && p[5] == 0x00)) return 0;
    DWORD old; VirtualProtect(p, 8, 0x40, &old);
    p[0] = 0xE9; *(int*)(p + 1) = (int)((unsigned)PlayHook - (unsigned)p - 5); p[5] = 0x90;
    VirtualProtect(p, 8, old, &old);
    g_playHooked = 1; Log("music Play hooked"); return 1;
}

// ---------------------------------------------------------------- D3D9 Present hook
typedef long (WINAPI *PresentFn)(void*, const void*, const void*, void*, const void*);
static PresentFn g_origPresent = 0;
static void* g_tex = 0; static void* g_texDev = 0;
#define VT(o, i) ((*(void***)(o))[i])
typedef struct { float x, y, z, rhw, u, v; } Vtx;

// ---------------------------------------------------------------- mouse support for the panel
static volatile int g_ovVpX = 0, g_ovVpY = 0, g_ovVpW = 0, g_ovVpH = 0; static volatile float g_ovSc = 1.0f, g_ovX0 = 0, g_ovY0 = 0;
static void* g_gameWnd = 0; static volatile int g_overPanel = 0; static volatile int g_wheel = 0;
static BOOL (WINAPI *p_GetCursorPos)(void*) = 0; static BOOL (WINAPI *p_ScreenToClient)(void*, void*) = 0; static BOOL (WINAPI *p_GetClientRect)(void*, void*) = 0;
static LONG (WINAPI *p_SetWLong)(void*, int, LONG) = 0; static LONG (WINAPI *p_CallWP)(LONG, void*, UINT, UINT, LONG) = 0;
static LONG g_oldProc = 0; static void* g_subWnd = 0;
static void MouseInit(void)
{
    static int done = 0; if (done) return; done = 1;
    HMODULE u = LoadLibraryA("user32.dll"); if (!u) return;
    p_GetCursorPos = (BOOL (WINAPI*)(void*))GetProcAddress(u, "GetCursorPos"); p_ScreenToClient = (BOOL (WINAPI*)(void*, void*))GetProcAddress(u, "ScreenToClient");
    p_GetClientRect = (BOOL (WINAPI*)(void*, void*))GetProcAddress(u, "GetClientRect"); p_SetWLong = (LONG (WINAPI*)(void*, int, LONG))GetProcAddress(u, "SetWindowLongW");
    p_CallWP = (LONG (WINAPI*)(LONG, void*, UINT, UINT, LONG))GetProcAddress(u, "CallWindowProcW");
}
static LONG WINAPI WheelProc(void* h, UINT m, UINT w, LONG l)
{
    if (m == 0x020A && g_menu && g_overPanel) { g_wheel += (short)((w >> 16) & 0xFFFF); return 0; }
    return p_CallWP(g_oldProc, h, m, w, l);
}
static void WheelHook(void* wnd)   // lets the mouse wheel scroll the panel; every other message goes to the game's own window procedure
{
    if (!wnd || wnd == g_subWnd || !p_SetWLong || !p_CallWP) return;
    if (g_subWnd) return;   // one window only
    LONG old = p_SetWLong(wnd, -4, (LONG)WheelProc); if (!old) return;
    g_oldProc = old; g_subWnd = wnd; Log("mouse wheel hook installed");
}
static int MouseBB(float* bx, float* by)   // mouse position in back-buffer pixels; 0 when it is outside the game window
{
    if (!g_gameWnd || !p_GetCursorPos || !p_ScreenToClient || !p_GetClientRect || g_ovVpW <= 0) return 0;
    int pt[2] = { 0, 0 }, rc[4] = { 0, 0, 0, 0 };
    if (!p_GetCursorPos(pt)) return 0; p_ScreenToClient(g_gameWnd, pt); p_GetClientRect(g_gameWnd, rc);
    if (rc[2] <= 0 || rc[3] <= 0 || pt[0] < 0 || pt[1] < 0 || pt[0] >= rc[2] || pt[1] >= rc[3]) return 0;
    *bx = (float)g_ovVpX + (float)pt[0] * (float)g_ovVpW / (float)rc[2]; *by = (float)g_ovVpY + (float)pt[1] * (float)g_ovVpH / (float)rc[3]; return 1;
}
static int MousePanel(int* px, int* py)   // mouse position in panel coordinates
{
    float bx, by; if (!MouseBB(&bx, &by)) return 0;
    *px = (int)((bx - g_ovX0) / g_ovSc); *py = (int)((by - g_ovY0) / g_ovSc); return 1;
}
static void Overlay(void* dev)
{
    if (g_busy) return;
    if (!g_menu && !g_toastUntil) return;
    if (g_usedW == 0) return;
    if (g_texDev != dev) {
        g_tex = 0; g_texDev = dev;
        long hr = ((long (WINAPI*)(void*, UINT, UINT, UINT, DWORD, DWORD, DWORD, void**, void*))VT(dev, 23))(dev, TW, TH, 1, 0, 21, 1 /*MANAGED*/, &g_tex, 0);
        if (hr || !g_tex) { Log("CreateTexture failed %lx", hr); g_tex = 0; return; }
        g_dirty = 1;
    }
    if (!g_tex) return;
    if (g_dirty) {
        struct { int pitch; void* bits; } lr;
        if (((long (WINAPI*)(void*, UINT, void*, void*, DWORD))VT(g_tex, 19))(g_tex, 0, &lr, 0, 0) == 0) {
            g_busy = 1;
            { int ch = g_usedH > 32 ? g_usedH : 32; for (int y = 0; y < ch; y++) memcpy((char*)lr.bits + y * lr.pitch, &g_pix[y * TW], TW * 4); }
            g_busy = 0;
            ((long (WINAPI*)(void*, UINT))VT(g_tex, 20))(g_tex, 0);
            g_dirty = 0;
        }
    }
    DWORD vp[6]; ((long (WINAPI*)(void*, void*))VT(dev, 48))(dev, vp);
    float sc = (float)vp[3] / 1080.0f; if (sc < 0.55f) sc = 0.55f;
    float x0 = (float)vp[0] + 18.0f * sc, y0 = (float)vp[1] + 18.0f * sc;
    float w = (float)g_usedW * sc, h = (float)g_usedH * sc;
    g_ovVpX = (int)vp[0]; g_ovVpY = (int)vp[1]; g_ovVpW = (int)vp[2]; g_ovVpH = (int)vp[3]; g_ovSc = sc; g_ovX0 = x0; g_ovY0 = y0;
    Vtx v[4] = {
        { x0 - 0.5f,     y0 - 0.5f,     0, 1, 0, 0 },
        { x0 + w - 0.5f, y0 - 0.5f,     0, 1, (float)g_usedW / TW, 0 },
        { x0 - 0.5f,     y0 + h - 0.5f, 0, 1, 0, (float)g_usedH / TH },
        { x0 + w - 0.5f, y0 + h - 0.5f, 0, 1, (float)g_usedW / TW, (float)g_usedH / TH } };

    void* sb = 0;
    if (((long (WINAPI*)(void*, UINT, void**))VT(dev, 59))(dev, 1, &sb) != 0 || !sb) return;
    ((long (WINAPI*)(void*))VT(sb, 4))(sb);                       // Capture
    long bs = ((long (WINAPI*)(void*))VT(dev, 41))(dev);          // BeginScene
    typedef long (WINAPI *RS)(void*, DWORD, DWORD); RS SetRS = (RS)VT(dev, 57);
    typedef long (WINAPI *TSS)(void*, DWORD, DWORD, DWORD); TSS SetTSS = (TSS)VT(dev, 67);
    typedef long (WINAPI *SS)(void*, DWORD, DWORD, DWORD); SS SetSS = (SS)VT(dev, 69);
    SetRS(dev, 7, 0); SetRS(dev, 14, 0); SetRS(dev, 15, 0); SetRS(dev, 22, 1); SetRS(dev, 27, 1);
    SetRS(dev, 19, 5); SetRS(dev, 20, 6); SetRS(dev, 28, 0); SetRS(dev, 52, 0); SetRS(dev, 137, 0);
    SetRS(dev, 168, 15); SetRS(dev, 171, 1); SetRS(dev, 174, 0); SetRS(dev, 194, 0);
    SetTSS(dev, 0, 1, 2); SetTSS(dev, 0, 2, 2); SetTSS(dev, 0, 4, 2); SetTSS(dev, 0, 5, 2);
    SetTSS(dev, 1, 1, 1); SetTSS(dev, 1, 4, 1);
    SetSS(dev, 0, 5, 2); SetSS(dev, 0, 6, 2); SetSS(dev, 0, 1, 3); SetSS(dev, 0, 2, 3);
    ((long (WINAPI*)(void*, void*))VT(dev, 92))(dev, 0);          // SetVertexShader(NULL)
    ((long (WINAPI*)(void*, void*))VT(dev, 107))(dev, 0);         // SetPixelShader(NULL)
    ((long (WINAPI*)(void*, DWORD))VT(dev, 89))(dev, 0x104);      // SetFVF(XYZRHW|TEX1)
    ((long (WINAPI*)(void*, DWORD, void*))VT(dev, 65))(dev, 0, g_tex);
    ((long (WINAPI*)(void*, DWORD, UINT, const void*, UINT))VT(dev, 83))(dev, 5, 2, v, sizeof(Vtx));
    { float mx, my; if (g_menu && MouseBB(&mx, &my)) {   // the mouse cursor (a small arrow stored in the texture's top-right corner)
          float k = sc * 1.4f, cw = 11.0f * k, ch = 17.0f * k, u0 = (float)(TW - 32) / TW, u1 = (float)(TW - 32 + 11) / TW, v1 = 17.0f / TH;
          Vtx cv[4] = { { mx - 0.5f, my - 0.5f, 0, 1, u0, 0 }, { mx + cw - 0.5f, my - 0.5f, 0, 1, u1, 0 }, { mx - 0.5f, my + ch - 0.5f, 0, 1, u0, v1 }, { mx + cw - 0.5f, my + ch - 0.5f, 0, 1, u1, v1 } };
          ((long (WINAPI*)(void*, DWORD, UINT, const void*, UINT))VT(dev, 83))(dev, 5, 2, cv, sizeof(Vtx)); } }
    if (bs == 0) ((long (WINAPI*)(void*))VT(dev, 42))(dev);       // EndScene
    ((long (WINAPI*)(void*))VT(sb, 5))(sb);                       // Apply
    ((long (WINAPI*)(void*))VT(sb, 2))(sb);                       // Release
}
static long WINAPI PresentHook(void* dev, const void* a, const void* b, void* c, const void* d)
{
    Overlay(dev);
    return g_origPresent(dev, a, b, c, d);
}

static int g_hooked = 0; static DWORD g_nextHookTry = 0; static int g_hookTries = 0;
static int HookPresent(void)
{
    HMODULE d3d = GetModuleHandleA("d3d9.dll"); if (!d3d) return 0;
    DWORD base = (DWORD)d3d, size = RD(base + RD(base + 0x3C) + 24 + 56);
    DWORD m = RD(0xE5574C), rend = m ? RD(m + 0x10348) : 0, dev = rend ? RD(rend + 0x34) : 0;
    if (!dev) return 0;
    DWORD vtp = RD(dev); if (!vtp) return 0;
    DWORD p17 = RD(vtp + 17 * 4);
    if (g_hookTries < 3) Log("device probe: main=%lx render=%lx dev=%lx vtbl=%lx Present=%lx d3d9=%lx+%lx", m, rend, dev, vtp, p17, base, size);
    if (p17 < base || p17 >= base + size) return 0;       // not a real d3d9 device (yet)
    void** vt = (void**)vtp; DWORD old;
    g_origPresent = (PresentFn)vt[17];
    VirtualProtect(&vt[17], 4, 0x40, &old); vt[17] = (void*)PresentHook; VirtualProtect(&vt[17], 4, old, &old);
    Log("Present hooked (orig %p)", g_origPresent);
    return 1;
}

// ---------------------------------------------------------------- enemy classes (boss detection)
// the game keeps its enemies in groups ([[0xE552CC]+0x44] chain, members at group+0x48); every object knows its class name
static char g_bossCls[24][16]; static int g_nBossCls = 0;
static char g_seen[24][16]; static int g_nSeen = 0;
static int g_roomBoss = 0, g_bossFight = 0, g_scanMembers = 0;
static int g_brcRoom[8]; static char g_brcCls[8][16]; static int g_nBrc = 0;   // 'room:class' pairs: a class that is only a boss in one room
static void ParseRoomClass(const WCHAR* w)
{
    g_nBrc = 0; int room = -1, n = 0; char cur[16];
    for (int i = 0;; i++) {
        WCHAR c = w[i];
        if (c >= '0' && c <= '9' && n == 0) { room = (room < 0 ? 0 : room) * 10 + (c - '0'); }
        else if (c == ':') { n = 0; }
        else if (c == ',' || c == ' ' || c == 0) { if (room >= 0 && n && g_nBrc < 8) { cur[n] = 0; g_brcRoom[g_nBrc] = room; for (int k = 0; k <= n; k++) g_brcCls[g_nBrc][k] = cur[k]; g_nBrc++; } room = -1; n = 0; if (!c) break; }
        else if (n < 14) cur[n++] = (char)c;
    }
}
static void ParseBossClasses(const WCHAR* w)
{
    g_nBossCls = 0; int n = 0; char cur[16];
    for (int i = 0;; i++) {
        WCHAR c = w[i];
        if (c == ',' || c == ' ' || c == 0) { if (n && g_nBossCls < 24) { cur[n] = 0; for (int k = 0; k <= n; k++) g_bossCls[g_nBossCls][k] = cur[k]; g_nBossCls++; } n = 0; if (!c) break; }
        else if (n < 14) cur[n++] = (char)c;
    }
}
static void BossKeyW(int b, WCHAR* k) { int i = 0; for (; g_boss[b].cls[i] && i < 15; i++) k[i] = (WCHAR)(unsigned char)g_boss[b].cls[i]; k[i] = 0; }
static void BossResolve(void)   // maps the stored track names to list numbers; runs after every folder scan
{
    g_anyBossSel = 0;
    for (int b = 0; b < g_nBossEnt; b++) {
        BossEnt* e = &g_boss[b]; e->sel = 0;
        if (e->trk[0] == '*' && !e->trk[1]) e->sel = 0;
        else if (e->trk[0] == '-' && !e->trk[1]) e->sel = 0;
        else if (e->trk[0]) for (int i = 0; i < g_n; i++) if (!lstrcmpiW(g_tr[i], e->trk)) e->sel = i + 1;
        if (e->sel > 0) g_anyBossSel = 1;
    }
}
static void BossInit(void)
{
    static const struct { const char* c; const WCHAR* n; } dn[] = { { "uEm018", L"Berial" }, { "uEm022", L"Angelo Credo" }, { "uEm025", L"The Savior" }, { "uEm030", L"Sanctus (2nd)" }, { "uEm019", L"Bael / Dagon" }, { "uEm021", L"Echidna" }, { "uEm023", L"Angelo Agnus" }, { "uEm029", L"Sanctus (1st)" }, { "uEm031", L"Agnus" } };
    g_nBossEnt = 0;
    for (int q = 0; q < g_nBossCls && g_nBossEnt < MAXBOSS; q++) {
        if (NameEq(g_bossCls[q], "uEm026")) continue;   // the final scene after Sanctus Diabolica: the game's own music, no entry in the list
        int b = g_nBossEnt++; BossEnt* e = &g_boss[b]; memset(e, 0, sizeof(*e));
        for (int k = 0; k < 16; k++) e->cls[k] = g_bossCls[q][k];
        WCHAR key[20], def[60]; BossKeyW(b, key); wsprintfW(def, L"Boss %s", key);
        int known = 0; for (int d = 0; d < 9; d++) if (NameEq(e->cls, dn[d].c)) { lstrcpyW(def, dn[d].n); known = 1; }
        if (known) lstrcpyW(e->name, def); else GetPrivateProfileStringW(L"BossNames", key, def, e->name, 48, g_ini);
        GetPrivateProfileStringW(L"BossTracks", key, L"", e->trk, 260, g_ini);
        e->room = GetPrivateProfileIntW(L"BossRooms", key, -1, g_ini); e->sel = 0;
        if (e->room >= 0 && e->room < 65000 && !InList(g_learnedRooms, g_nLearned, e->room) && g_nLearned < 32) g_learnedRooms[g_nLearned++] = e->room;   // a room where this boss was met is a boss room: its music is muted from the first note
    }
    if (g_nBossEnt < MAXBOSS) {   // Dante has no enemy class (he is found by the 'combat without enemies' rule); his boss theme is unique, so he keeps the game's own music unless a track is chosen
        int b = g_nBossEnt++; BossEnt* e = &g_boss[b]; memset(e, 0, sizeof(*e)); { const char* dc = "Dante"; for (int k = 0; dc[k]; k++) e->cls[k] = dc[k]; }
        lstrcpyW(e->name, L"Dante");
        GetPrivateProfileStringW(L"BossTracks", L"Dante", L"-", e->trk, 260, g_ini);
        e->room = GetPrivateProfileIntW(L"BossRooms", L"Dante", -1, g_ini); e->sel = 0;
    }
    {   // list order: Dante, Berial, Bael / Dagon, Agnus, Echidna, Angelo Credo, Angelo Agnus, Sanctus (1st), The Savior, Sanctus (2nd)
        static const char* ord[] = { "Dante", "uEm018", "uEm019", "uEm031", "uEm021", "uEm022", "uEm023", "uEm029", "uEm025", "uEm030" };
        int rk[MAXBOSS]; for (int b = 0; b < g_nBossEnt; b++) { rk[b] = 50 + b; for (int d = 0; d < 10; d++) if (NameEq(g_boss[b].cls, ord[d])) rk[b] = d; }
        for (int i = 1; i < g_nBossEnt; i++) for (int j = i; j > 0 && rk[j] < rk[j - 1]; j--) { BossEnt t = g_boss[j]; g_boss[j] = g_boss[j - 1]; g_boss[j - 1] = t; int r = rk[j]; rk[j] = rk[j - 1]; rk[j - 1] = r; }
    }
}
static void BossAssign(int b, int sel)
{
    BossEnt* e = &g_boss[b]; WCHAR key[20]; BossKeyW(b, key);
    if (sel < 0) sel = 0;
    e->sel = sel; e->trk[0] = 0;
    if (sel < 0 && NameEq(e->cls, "Dante")) { e->trk[0] = '*'; e->trk[1] = 0; } else if (sel == 0) { e->trk[0] = '-'; e->trk[1] = 0; } else if (sel > 0) lstrcpyW(e->trk, g_tr[sel - 1]);
    WritePrivateProfileStringW(L"BossTracks", key, e->trk[0] ? e->trk : 0, g_ini);
    g_anyBossSel = 0; for (int q = 0; q < g_nBossEnt; q++) if (g_boss[q].sel > 0) g_anyBossSel = 1;
}
static void BossLearn(int idx)   // remember in which room this boss was met, so its track can be preloaded next time
{
    if (idx < 0 || idx >= g_nBossEnt || g_curRoom < 0 || g_curRoom >= 65000 || g_boss[idx].room == g_curRoom) return;
    WCHAR key[20], v[16]; BossKeyW(idx, key); wsprintfW(v, L"%d", g_curRoom); g_boss[idx].room = g_curRoom; if (!NameEq(g_boss[idx].cls, "Dante") && !InList(g_learnedRooms, g_nLearned, g_curRoom) && g_nLearned < 32) g_learnedRooms[g_nLearned++] = g_curRoom;
    WritePrivateProfileStringW(L"BossRooms", key, v, g_ini);
}
static int BossSel(void) { if (g_curBoss >= 0 && g_curBoss < g_nBossEnt && g_boss[g_curBoss].sel >= 0) return g_boss[g_curBoss].sel; return g_selB; }
static int NameEq(const char* a, const char* b) { for (int i = 0; i < 16; i++) { char x = a[i], y = b[i]; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; if (!x) return 1; } return 1; }
static DWORD ClassOf(DWORD obj)
{
    if (!obj || IsBadReadPtr((void*)obj, 8)) return 0;
    void** vt = *(void***)obj; if (!vt || IsBadReadPtr(vt, 0x14)) return 0;
    return (DWORD)((void* (__attribute__((fastcall)) *)(void*, void*))vt[4])((void*)obj, 0);
}
// returns 1 if a boss-class enemy exists; records all class names seen
static int PlayerChar(void)   // the character the game is really running: 1 = Dante, 0 = Nero, -1 = unknown (class name of the player object)
{
    DWORD med = RD(0xE558B8); if (!med) return -1;
    DWORD pl = RD(med + 0x24); if (!pl || IsBadReadPtr((void*)pl, 0x70)) return -1;
    DWORD dti = ClassOf(pl); if (!dti) return -1;
    const char* nm = (const char*)RD(dti + 4); if (!nm || IsBadReadPtr(nm, 16)) return -1;
    static char last[16];
    char cn[16]; int i = 0; for (; i < 15 && nm[i] >= 32 && nm[i] < 127; i++) cn[i] = nm[i]; cn[i] = 0;
    { int diff = 0; for (int k = 0; k < 16; k++) if (last[k] != cn[k]) diff = 1; if (diff) { for (int k = 0; k < 16; k++) last[k] = cn[k]; Log("player object class: %s", cn); } }
    int isDante = nm[0] == 'u' && nm[1] == 'P' && nm[2] == 'l' && nm[3] == 'a' && nm[4] == 'y' && nm[5] == 'e' && nm[6] == 'r' && nm[7] == 'D';
    int isNero  = nm[0] == 'u' && nm[1] == 'P' && nm[2] == 'l' && nm[3] == 'a' && nm[4] == 'y' && nm[5] == 'e' && nm[6] == 'r' && nm[7] == 'N';
    if (isDante || isNero) {   // real gameplay: class name is exactly "uPlayerDante" / "uPlayerNero"; the benchmark showcase appends a suffix (seen truncated as "...DanteBen" / "...NeroBenc" -> "...Benchmark")
        int baseLen = isDante ? 12 : 11;
        int nb = nm[baseLen] ? 1 : 0;
        if (nb != g_benchMode) { g_benchMode = nb; Log(nb ? "player class has a suffix beyond the base name: treating this as the benchmark showcase (jukebox stepping back)" : "player class is the plain base name: real gameplay, jukebox active"); }
    }
    if (nm[0] == 'u' && nm[1] == 'P' && nm[2] == 'l' && nm[3] == 'a' && nm[4] == 'y' && nm[5] == 'e' && nm[6] == 'r') { if (nm[7] == 'D') return 1; if (nm[7] == 'N') return 0; }
    return -1;
}
static int ScanEnemies(void)
{
    g_scanMembers = 0; DWORD root = RD(0xE552CC); if (!root) return 0;
    DWORD g = RD(root + 0x44), clsName = RD(0xE5978C); int boss = 0, guard = 0, fidx = -1;
    while (g && guard++ < 64) {
        if (IsBadReadPtr((void*)g, 0x70)) break;
        DWORD dti = ClassOf(g); int match = 0;
        for (int d = (int)dti, k = 0; d && k < 8; d = (int)RD(d + 0x10), k++) if (RD(d + 4) == clsName) match = 1;
        if (match) {
            DWORD n = RD(g + 0x48); int guard2 = 0;
            while (n && guard2++ < 128) {
                DWORD en = RD(n), edti = ClassOf(en);
                if (edti) {
                    g_scanMembers++;
                    const char* nm = (const char*)RD(edti + 4);
                    if (nm && !IsBadReadPtr(nm, 16)) {
                        char cn[16]; int i = 0; for (; i < 15 && nm[i] >= 32 && nm[i] < 127; i++) cn[i] = nm[i]; cn[i] = 0;
                        for (int q = 0; q < g_nBossCls; q++) if (NameEq(cn, g_bossCls[q])) { boss = 1; if (fidx < 0) fidx = q; }
                        if (g_endCls[0] && NameEq(cn, g_endCls)) g_sawEnd = 1;
                        for (int q = 0; q < g_nBrc; q++) if (g_brcRoom[q] == g_curRoom && NameEq(cn, g_brcCls[q])) boss = 1;
                        int have = 0; for (int q = 0; q < g_nSeen; q++) if (NameEq(cn, g_seen[q])) have = 1;
                        if (!have && g_nSeen < 24) { for (int k = 0; k <= i; k++) g_seen[g_nSeen][k] = cn[k]; g_nSeen++; Log("enemy class seen: %s (room %d)%s", cn, g_curRoom, boss ? " [boss]" : ""); }
                    }
                }
                n = RD(n + 4);
            }
        }
        g = RD(g + 8);
    }
    if (boss && fidx >= 0) { int gi = -1; for (int q = 0; q < g_nBossEnt; q++) if (NameEq(g_boss[q].cls, g_bossCls[fidx])) gi = q; fidx = gi; }
    if (boss && fidx >= 0 && fidx < g_nBossEnt) { if (g_curBoss != fidx) { g_curBoss = fidx; Log("boss identified: %s", g_boss[fidx].cls); } BossLearn(fidx); }
    return boss;
}

// ---------------------------------------------------------------- main loop
static float g_gain = 0, g_gainTarget = 0; static int g_intro = 0; static DWORD g_softUntil = 0;   // g_intro: slow fade-in only when a track has just been opened; g_softUntil: cuts that may fade out gently
static int   g_origBgm = -1, g_wroteBgm = 0;
static unsigned g_rng = 12345; static int g_nextPick = 0;   // g_nextPick: the next regular track for sequential / shuffle, decided once and kept until it has started (so it can be decoded ahead)
static int Rand(int n) { g_rng = g_rng * 1664525u + 1013904223u; return (int)((g_rng >> 16) % (unsigned)n); }

static int ActiveSel(void) { if (g_endgame || g_inCut || g_noMission || SpecialStock(g_curRoom)) return 0; return g_inBossRoom ? (g_bossOn ? BossSel() : 0) : RegSel(); }
static int PickTrack(int startOfFight)
{
    if (g_n == 0) return 0;
    int sel = ActiveSel(); if (!sel) return 0;
    if (g_inBossRoom || g_curBoss >= 0 || g_mode == 0) return sel;
    if (g_mode == 1) return g_playIdx ? (g_playIdx % g_n) + 1 : sel;
    if (g_nextPick < 1 || g_nextPick > g_n) { int r = 1 + Rand(g_n), t = 0; while (g_n > 1 && r == g_playIdx && t++ < 12) r = 1 + Rand(g_n); g_nextPick = r; }   // no immediate repeat
    return g_nextPick;
}
static void SelectTrackFor(int ctx, int s)
{
    if (s < 0) s = g_n; if (s > g_n) s = 0;
    if (ctx == 0) { g_sel = s; g_selName[0] = 0; if (s) lstrcpyW(g_selName, g_tr[s - 1]); WritePrivateProfileStringW(L"Jukebox", L"Selected", g_selName, g_ini); }
    else { g_selD = s; g_selDName[0] = 0; if (s) lstrcpyW(g_selDName, g_tr[s - 1]); WritePrivateProfileStringW(L"Jukebox", L"SelectedDante", g_selDName, g_ini); }
    g_cur = s;
}
static int CurrentRoom(void)
{
    DWORD area = RD(0xE552C8); if (!area) return -1;
    DWORD ag = RD(area + 0x3830); if (!ag) return -1;
    return (int)RD(ag + 0x6C);
}
static void ApplyDuck(float pos)    // pos 0 = game music untouched, 1 = fully ducked
{
    int* f = BgmField(); if (!f) return;
    if (!g_wroteBgm) { g_origBgm = *f; }
    if (pos <= 0.001f) { if (g_wroteBgm) { *f = g_origBgm; g_wroteBgm = 0; Log("game BGM volume restored to %d", g_origBgm); } else g_origBgm = *f; return; }
    int v = (int)((float)g_origBgm * (1.0f - pos * (float)g_duckAmount / 100.0f)); if (v < 0) v = 0;
    if (!g_wroteBgm) Log("ducking game BGM volume %d ->", g_origBgm);
    *f = v; g_wroteBgm = 1;
}

static void ProbeGame(const char* why)
{
    DWORD g = RD(0xE552C8); if (!g) return; DWORD a = RD(g + 0x3830); if (!a) return;
    for (int o = 0x40; o < 0x100; o += 0x20)
        Log("probe %s +%02x: %lx %lx %lx %lx %lx %lx %lx %lx", why, o, RD(a + o), RD(a + o + 4), RD(a + o + 8), RD(a + o + 12), RD(a + o + 16), RD(a + o + 20), RD(a + o + 24), RD(a + o + 28));
}
static int KeyEdge(int vk, int* st) { int d = (GetAsyncKeyState(vk) & 0x8000) != 0; int e = d && !*st; *st = d; return e; }

static DWORD g_selfBase = 0, g_selfSize = 0, g_jukeTid = 0; static volatile int g_jukeAlive = 0;
static long WINAPI CrashLog(void* ep)   // diagnostics only: log exceptions that originate in this DLL, then let the game handle them as before
{
    DWORD* er = *(DWORD**)ep; DWORD* cx = *(DWORD**)((char*)ep + 4);
    DWORD code = er[0], addr = er[3];
    if ((code & 0xF0000000) == 0xC0000000 && addr >= g_selfBase && addr < g_selfBase + g_selfSize) {
        Log("EXCEPTION %lx at plugin+%lx (thread %lu, plugin thread %lu) access %lx eax=%lx ecx=%lx edx=%lx esi=%lx edi=%lx", code, addr - g_selfBase, MyTid(), g_jukeTid, er[2] >= 2 ? ((DWORD*)er)[6] : 0, cx[44/4+0], cx[0x9C/4], cx[0x98/4], cx[0xA0/4], cx[0xA4/4]);
    }
    return 0;
}
static volatile DWORD g_hb = 0; static HANDLE g_jukeH = 0;
static DWORD WINAPI WatchThread(LPVOID u)   // diagnostics: says so in the log if the plugin's main thread stops running, and where it is stuck
{
    HMODULE k = GetModuleHandleA("kernel32.dll");
    DWORD (WINAPI* susp)(HANDLE) = (DWORD (WINAPI*)(HANDLE))GetProcAddress(k, "SuspendThread");
    DWORD (WINAPI* resu)(HANDLE) = (DWORD (WINAPI*)(HANDLE))GetProcAddress(k, "ResumeThread");
    BOOL (WINAPI* gctx)(HANDLE, void*) = (BOOL (WINAPI*)(HANDLE, void*))GetProcAddress(k, "GetThreadContext");
    BOOL (WINAPI* gexit)(HANDLE, DWORD*) = (BOOL (WINAPI*)(HANDLE, DWORD*))GetProcAddress(k, "GetExitCodeThread");
    int reported = 0;
    for (;;) {
        Sleep(1000);
        DWORD now = GetTickCount(); if (!g_hb) continue;
        DWORD ec = 259; if (gexit && g_jukeH) gexit(g_jukeH, &ec);
        if (ec != 259) { if (reported != 2) { reported = 2; Log("WATCHDOG: the plugin thread has EXITED (code %lu)", ec); } continue; }
        if (now - g_hb > 3000) {
            if (!reported) { reported = 1;
                static DWORD ctx[300]; ctx[0] = 0x10001;   // CONTEXT_CONTROL
                if (susp && gctx && resu && susp(g_jukeH) != (DWORD)-1) { BOOL ok = gctx(g_jukeH, ctx); DWORD eip = ctx[0xB8 / 4], esp = ctx[0xC4 / 4];
                    Log("WATCHDOG: plugin thread has not run for %lu ms; eip=%lx (plugin+%lx) esp=%lx ctx=%d", now - g_hb, eip, eip - g_selfBase, esp, (int)ok);
                    if (ok) { char b[300]; int n = 0; for (int i = 0; i < 64 && n < 12; i++) { if (IsBadReadPtr((void*)(esp + i * 4), 4)) break; DWORD w = *(DWORD*)(esp + i * 4); if ((w >= g_selfBase && w < g_selfBase + g_selfSize) || (w >= 0x401000 && w < 0xD00000) || (w >= 0x70000000 && w < 0x7FFFFFFF)) { wsprintfA(b + n * 9, "%08lx ", w); n++; } } b[n * 9] = 0; Log("WATCHDOG: stack: %s", b); }
                    resu(g_jukeH); } }
        } else if (reported == 1) { reported = 0; Log("WATCHDOG: plugin thread running again"); }
    }
    return 0;
}
static void OptChange(int row, int dir)
{
    switch (row) {
    case 0: g_vol += 5 * dir; if (g_vol < 0) g_vol = 0; if (g_vol > 100) g_vol = 100; SaveInt(L"Volume", g_vol); g_volDirty = 1; break;
    case 1: g_mode = (g_mode + 3 + dir) % 3; SaveInt(L"Mode", g_mode); break;
    case 2: g_duck = !g_duck; SaveInt(L"DuckGameMusic", g_duck); break;
    case 3: g_bossOn = !g_bossOn; SaveInt(L"BossReplace", g_bossOn); if (g_open) CloseTrack(); break;
    case 4: g_specOn = g_specOn == 2 ? 1 : 2; SaveInt(L"SpecialReplace", g_specOn); if (g_open) CloseTrack(); break;
    case 5: g_toast = !g_toast; SaveInt(L"ShowToast", g_toast); break;
    }
}
static void UiSetTab(int t)
{
    g_tab = t; if (t == 1 && g_curBoss >= 0 && g_curBoss < g_nBossEnt) g_bossRow = g_curBoss;
    g_pick = 0; g_preview = 0; g_cur = t == 0 ? (g_char ? g_selD : g_sel) : 0; g_keepVis = 1; g_top = 0;
}
static void UiSetChar(int c) { g_char = c ? 1 : 0; g_preview = 0; g_cur = g_char ? g_selD : g_sel; g_keepVis = 1; g_top = 0; }
static void UiChoose(int pos)   // use the track at list position pos
{
    if (g_tab == 0) SelectTrackFor(g_char, pos);
    else { BossAssign(g_bossRow, pos); g_pick = 0; }
    g_preview = 0; if (g_open) CloseTrack();
}
static void UiOpenPicker(void)
{
    if (g_nBossEnt <= 0 || g_bossRow < 0) return;
    g_pick = 1; g_cur = g_boss[g_bossRow].sel; g_keepVis = 1; g_top = 0;
}
static void UiPreviewPos(int pos)
{
    int tr = ListTrackOf(pos); if (tr <= 0) return;
    if (g_preview == tr && g_open) g_preview = 0; else { g_preview = tr; if (g_open) CloseTrack(); }
}
static void UiClick(int id)
{
    int k = id / 1000, i = id % 1000;
    switch (k) {
    case K_TAB: UiSetTab(i); break;
    case K_ROW: g_cur = i; UiChoose(i); break;
    case K_PREV: g_cur = i; UiPreviewPos(i); break;
    case K_BOSS: g_bossRow = i; UiOpenPicker(); break;
    case K_CHAR: UiSetChar(i); break;
    case K_BACK: g_pick = 0; g_preview = 0; break;
    case K_OPTM: g_optRow = i; OptChange(i, -1); break;
    case K_OPTP: g_optRow = i; OptChange(i, 1); break;
    case K_OPTT: g_optRow = i; OptChange(i, 1); break;
    case K_CLOSE: g_menu = 0; g_preview = 0; g_pick = 0; g_hoverId = 0; g_overPanel = 0; break;
    case K_BOSSSW: g_bossRow = -1; g_bossOn = !g_bossOn; SaveInt(L"BossReplace", g_bossOn); if (g_open) CloseTrack(); break;
    case K_RESCAN: Scan(); break;
    }
}
static DWORD WINAPI JukeThread(LPVOID u)
{
    g_jukeTid = MyTid();
    int kMenu = 0, kPrev = 0, kNext = 0, kUp = 0, kDn = 0, kEnter = 0, kL = 0, kR = 0, kRe = 0, kM = 0, kD = 0, kP = 0, kTab = 0, kB = 0, kU = 0, kEsc = 0, kBs = 0, kLb = 0, kN8 = 0, kN2 = 0, kN4 = 0, kN6 = 0, kN5 = 0;
    DWORD getterNext = 0; DWORD pausedSince = 0; DWORD scanNext = 0; DWORD muteLast = 0; float dpos = 0.0f; DWORD preNext = 0; DWORD dbgLast = 0; int dbgLines = 0;
    DWORD combatSince = 0, noCombatSince = 0, last = GetTickCount(), uiTick = 0; int combatState = 0, lastCombatRaw = 0, uiDirty = 1;
    g_rng ^= GetTickCount();
    Scan();
    g_cur = g_sel;
    for (;;) {
        g_stage = 1; Sleep(10); g_stage = 2; g_loops++;
        DWORD now = GetTickCount(); g_hb = now;
        if (!g_hooked && now >= g_nextHookTry && now > 4000) { g_hooked = HookPresent(); g_hookTries++; g_nextHookTry = now + 1000; if (!g_hooked && g_hookTries == 40) Log("giving up on overlay hook"); if (g_hookTries > 60) g_hooked = 1; } float dt = (now - last) / 1000.0f; last = now; if (dt > 0.2f) dt = 0.2f;
        int focus = GameFocused();

        // ---- hotkeys (only while the game window is focused)
        if (focus) {
            if (KeyEdge(g_kMenu, &kMenu)) { g_menu = !g_menu; if (!g_menu) { g_preview = 0; g_pick = 0; g_hoverId = 0; g_overPanel = 0; } uiDirty = 1; if (g_menu) { Scan(); g_cur = g_tab == 0 ? (g_char ? g_selD : g_sel) : 0; g_keepVis = 1; } }
            if (KeyEdge(g_kNext, &kNext) | KeyEdge(g_kPrev, &kPrev)) {
                int shift = (GetAsyncKeyState(0x10) & 0x8000) != 0;
                int dir = (GetAsyncKeyState(g_kPrev) & 0x8000) ? -1 : 1;
                WCHAR b[200], nm[120]; const WCHAR* who; int cs;
                if (!shift) { int ch = g_dantePl; SelectTrackFor(ch, (ch ? g_selD : g_sel) + dir); cs = ch ? g_selD : g_sel; who = ch ? L"Dante" : L"Nero"; }
                else { int bi = g_curBoss >= 0 ? g_curBoss : (g_bossRow >= 0 ? g_bossRow : 0); if (bi < g_nBossEnt) { int ns = g_boss[bi].sel + dir; if (ns < 0) ns = g_n; if (ns > g_n) ns = 0; BossAssign(bi, ns); cs = ns; who = g_boss[bi].name; } else { cs = 0; who = L"Boss"; } }
                if (cs) ShortName(nm, g_tr[cs - 1], 60); else lstrcpyW(nm, L"game's own music");
                wsprintfW(b, L"\x266A %s: %s", who, nm); Toast(b); uiDirty = 1; if (g_open) CloseTrack();
            }
            if (g_menu) {
                MouseInit(); { void* fw = GetForegroundWindow(); if (fw) { g_gameWnd = fw; WheelHook(fw); } }
                int up = KeyEdge(0x26, &kUp) | KeyEdge(0x68, &kN8), dn = KeyEdge(0x28, &kDn) | KeyEdge(0x62, &kN2);
                int lf = KeyEdge(0x25, &kL) | KeyEdge(0x64, &kN4), rt = KeyEdge(0x27, &kR) | KeyEdge(0x66, &kN6);
                int en = KeyEdge(0x0D, &kEnter) | KeyEdge(0x65, &kN5);
                int esc = KeyEdge(0x1B, &kEsc) | KeyEdge(0x08, &kBs);
                if (KeyEdge(0x09, &kTab)) { int sh = (GetAsyncKeyState(0x10) & 0x8000) != 0; UiSetTab((g_tab + (sh ? 2 : 1)) % 3); uiDirty = 1; }
                g_ctx = 0;
                int listView = (g_tab == 0) || (g_tab == 1 && g_pick), listN = UiListCount(), nb = g_nBossEnt < 10 ? g_nBossEnt : 10;
                if (esc && g_pick) { g_pick = 0; g_preview = 0; uiDirty = 1; }
                if (listView) {
                    if (up) { g_cur--; if (g_cur < 0) g_cur = listN - 1; g_keepVis = 1; uiDirty = 1; }
                    if (dn) { g_cur++; if (g_cur >= listN) g_cur = 0; g_keepVis = 1; uiDirty = 1; }
                    if (g_tab == 0 && (lf || rt)) { UiSetChar(g_char ? 0 : 1); uiDirty = 1; }
                    if (en) { UiChoose(g_cur); uiDirty = 1; }
                } else if (g_tab == 1) {
                    if (up) { g_bossRow--; if (g_bossRow < -1) g_bossRow = nb - 1; uiDirty = 1; } if (dn) { g_bossRow++; if (g_bossRow >= nb) g_bossRow = -1; uiDirty = 1; }
                    if (g_bossRow < 0) { if (lf || rt || en) { g_bossOn = !g_bossOn; SaveInt(L"BossReplace", g_bossOn); if (g_open) CloseTrack(); uiDirty = 1; } }
                    else if (en || rt) { UiOpenPicker(); uiDirty = 1; }
                } else {
                    if (up) { g_optRow = (g_optRow + 5) % 6; uiDirty = 1; } if (dn) { g_optRow = (g_optRow + 1) % 6; uiDirty = 1; }
                    if (lf) { OptChange(g_optRow, -1); uiDirty = 1; }
                    if (rt || en) { OptChange(g_optRow, 1); uiDirty = 1; }
                }
                if (KeyEdge('U', &kU)) { g_specOn = g_specOn == 2 ? 1 : 2; SaveInt(L"SpecialReplace", g_specOn); uiDirty = 1; if (g_open) CloseTrack(); }
                if (KeyEdge('B', &kB)) { g_bossOn = !g_bossOn; SaveInt(L"BossReplace", g_bossOn); uiDirty = 1; if (g_open) CloseTrack(); }
                if (KeyEdge('R', &kRe)) { Scan(); uiDirty = 1; }
                if (KeyEdge('M', &kM)) { g_mode = (g_mode + 1) % 3; SaveInt(L"Mode", g_mode); uiDirty = 1; }
                if (KeyEdge('D', &kD)) { g_duck = !g_duck; SaveInt(L"DuckGameMusic", g_duck); uiDirty = 1; }
                if (KeyEdge('P', &kP)) { if (listView) UiPreviewPos(g_cur); uiDirty = 1; }
                // ---- mouse: hover, click, scroll bar drag and wheel
                { int px = 0, py = 0, hov = 0, over = 0; static int drag = 0;
                  if (MousePanel(&px, &py)) { over = (px >= 0 && py >= 0 && px < PW && py < PH);
                      if (over) for (int q = g_nHit - 1; q >= 0; q--) if (px >= g_hit[q].x && px < g_hit[q].x + g_hit[q].w && py >= g_hit[q].y && py < g_hit[q].y + g_hit[q].h) { hov = g_hit[q].id; break; } }
                  g_overPanel = over;
                  int lb = (GetAsyncKeyState(1) & 0x8000) != 0;
                  if (lb && !kLb && hov) { if (hov / 1000 == K_BAR) drag = 1; else UiClick(hov); uiDirty = 1; }
                  if (!lb) drag = 0;
                  if (drag && g_barOn && g_uiTotal > g_uiRows && g_menu) { int f = py - g_barY; if (f < 0) f = 0; if (f > g_barH) f = g_barH; int nt = f * (g_uiTotal - g_uiRows) / (g_barH ? g_barH : 1); if (nt != g_top) { g_top = nt; uiDirty = 1; } }
                  kLb = lb;
                  { int wh = g_wheel; g_wheel = 0; if (wh && over && g_menu && ((g_tab == 0) || (g_tab == 1 && g_pick))) { g_top -= (wh / 120) * 3; uiDirty = 1; } }
                  if (!g_menu) hov = 0;
                  if (hov != g_hoverId) { g_hoverId = hov; uiDirty = 1; } }
            }
        }

        g_stage = 3;
        // ---- combat state with debounce
        { static int prevSp = 0; int sp = GamePaused() > 1;   // value >1 (246/240) = continue / retry / mission-end screen: the fight is over, cut at once
          if (sp && !prevSp && (combatState || InCombat())) { combatState = 0; lastCombatRaw = 0; g_ignoreRaw = 1; g_fastCutUntil = now + 600; muteLast = 0; dpos = 0.0f; Log("continue / retry screen (pause value %d): cutting replacement now", GamePaused()); }
          prevSp = sp; }
        if (GamePaused()) g_lastPausedAt = now;
        int raw = InCombat(); if (!raw) g_ignoreRaw = 0; if (g_ignoreRaw) raw = 0;
        if (g_endgame && !raw && !combatState && g_endEnd && now - g_endEnd > 75000) { g_endgame = 0; g_sawEnd = 0; Log("endgame over (75 s without a fight)"); }
        if (raw) { if (!lastCombatRaw) combatSince = now; noCombatSince = 0; if (!combatState && now - combatSince >= (DWORD)g_startDelayMs) combatState = 1; }
        else { if (lastCombatRaw) { noCombatSince = now; if (combatState && GamePaused()) { combatState = 0; g_fastCutUntil = now + 600; g_bossHold = now + 3500; g_holdStart = now; Log("combat flag dropped while paused or right after the pause ended: quit / retry / cutscene skip, cutting replacement now (stock combat stays muted while it fades out)"); } } if (combatState && !lastCombatRaw && pausedSince && GamePaused() && now - pausedSince >= (DWORD)g_pauseDelayMs && (int)(pausedSince - noCombatSince) < 300) {   // only when the pause began right as the flag dropped (boss-kill cutscene, quit); a pause that starts later (red seal door cutscene) lets the fight fade out normally
 combatState = 0; if (!g_inBossRoom && g_curBoss < 0 && !g_danteFight) { if (g_duck) { g_bossHold = now + 3000; g_holdStart = now; } }   /* regular fight cleared (secret mission): the replacement fades out normally */ else { g_fastCutUntil = now + 600; g_softUntil = now + 600; dpos = 0.0f; } Log("combat flag is down and the game paused (boss kill cutscene / retry): ending the fight now"); } if (combatState && now - noCombatSince >= (DWORD)g_endHoldMs) combatState = 0; if (!GameplayReady()) combatState = 0; }
        if (raw && !lastCombatRaw) { g_bossHold = 0; g_rawEdge = now; g_muteLogged = 0; g_openLogged = 0; }
        if (raw && g_rawEdge && now - g_rawEdge < 150 && GameplayReady()) { int pc = PlayerChar(); if (pc >= 0 && pc != g_dantePl) { g_dantePl = pc; Log("player character: %s (from the game's player object)", pc ? "Dante" : "Nero"); } }   // keep re-checking the player object's class for a short moment right after combat starts (not just once on the edge): the benchmark showcase's own player object, and the suffix in its class name that marks it as the showcase, can take up to roughly 100 ms to become readable after the combat flag itself goes up, so a single check exactly on the edge can still read it too early
        lastCombatRaw = raw;
        if (combatState != g_stateCombat) { g_stateCombat = combatState; uiDirty = 1; Log("combat %s", combatState ? "START" : "END"); if (!combatState) g_diagUntil = now + 9000; if (combatState) { if (g_inCut) { g_cutPlay = 1; g_inCut = 0; Log("fight began while the game reports a cutscene room: treating it as gameplay"); } } else { g_cutPlay = 0; g_uniqueFight = 0; if (g_endgame) g_endEnd = now; } if (!combatState) g_diagUntil = now + 8000; if (combatState) ProbeGame("combat"); if (combatState && g_mode == 1 && g_playIdx) { /* sequential: next track */ } }

        int rdyNow = GameplayReady(); if (!raw) g_noEnPending = 0;
        g_noMission = g_benchMode;   // benchmark showcase detected from the player object's class name (see PlayerChar); the room-list/struct-flag heuristic this used to rely on turned out to flip mid-benchmark and was dropped
        int paused = GamePaused(); if (!paused) { g_menuMusic = 0; g_menuSnap = 0; }
        int menuNow = g_menuMusic && paused;
        // the mission menu / loading screen (pause value 216 or 215) after the credits: the next mission has begun, even though the game keeps reporting the cutscene room
        if (g_endgame && (paused == 216 || paused == 215) && !combatState) { g_endgame = 0; g_sawEnd = 0; g_cutPlay = 0; g_endEnd = 0; g_curRoom = -1; Log("endgame over (mission menu / loading screen, pause value %d)", paused); }
        // the game also reports 'paused' for a moment during events such as a red seal breaking: only treat it as a real pause when it lasts
        if (paused) { if (!pausedSince) pausedSince = now; } else pausedSince = 0;
        int pausedLong = paused && pausedSince && (now - pausedSince >= (DWORD)g_pauseDelayMs);
        { int rm = CurrentRoom(); if (rm < 65000) g_cutPlay = 0; g_inCut = rm >= 65000 && !g_cutPlay; if (rm != 600 && rm < 65000 && rm != g_curRoom) { g_curRoom = rm; g_uniqueFight = 0; g_curBoss = -1; g_roomEnter = now; g_diagUntil = now + 8000; g_bossFight = 0; combatState = 0; lastCombatRaw = 0; g_fastCutUntil = now + 600; g_softUntil = now + 600; muteLast = 0; dpos = 0.0f; if (raw) g_ignoreRaw = 1; raw = 0;   // new room: the old fight's music ends
              { int inEnd = InList(g_endRooms, g_nEndRooms, rm); if (g_sawEnd) { if (inEnd) { g_endgame = 1; g_endEnd = now; Log("endgame: the game's own music from here on"); } g_sawEnd = 0; } else if (!inEnd && g_endgame) { g_endgame = 0; Log("endgame over"); } } if (rm < 0 && (g_endgame || g_sawEnd)) { g_endgame = 0; g_sawEnd = 0; Log("endgame over (menu / loading screen)"); } int bi = 0; for (int q = 0; q < g_nBossRooms; q++) if (g_bossRooms[q] == rm) bi = 1;
              g_roomBoss = bi; uiDirty = 1; g_nSeen = 0; Log("room %d%s", rm, bi ? " (boss room)" : ""); if (bi && (raw || combatState || (g_open && !g_openedBoss))) { g_bossHold = now + 3000; g_holdStart = now; Log("boss room entered during a fight: keeping the stock combat music muted for 3 s"); } ProbeGame("room"); } }
        if (now - scanNext >= (DWORD)((raw || combatState) ? 100 : 250)) { scanNext = now; g_scanAt = now; int rdy = GameplayReady(); if (rdy) { int pc = PlayerChar(); if (pc >= 0 && pc != g_dantePl) { g_dantePl = pc; Log("player character: %s (from the game's player object)", pc ? "Dante" : "Nero"); } } int bn = rdy ? ScanEnemies() : 0; int realBoss = bn; static int noEnBlock = 0, noEnLatch = 0;
              if (!raw && !combatState) noEnBlock = 0; else if (rdy && g_scanMembers > 0) noEnBlock = 1;   // a fight that has had enemies is never Dante: an empty gap between waves must not start the boss track
              if (noEnLatch && g_scanMembers > 0) { noEnLatch = 0; noEnBlock = 1; g_bossFight = 0; Log("enemies appeared: not a Dante fight"); }
              { static DWORD noEn = 0; if (g_bossNoEnemy && rdy && raw && !noEnBlock && g_scanMembers == 0 && !InList(g_noEnIgn, g_nNoEnIgn, g_curRoom)) { if (!noEn) noEn = now; if (now - noEn >= (DWORD)(InList(g_fastRooms, g_nFastRooms, g_curRoom) ? g_fastMs : g_bossNoEnemyMs)) bn = 1; } else noEn = 0; }   // combat with no enemy objects = Dante (a player-type fighter)
              if (!raw && !combatState && !(g_dantePend && now - g_dantePend < 20000)) { g_danteFight = 0; g_danteSure = 0; } if (raw || combatState) g_dantePend = 0;
              if (g_danteSure) g_dantePlay = 0;
              if (g_danteFight && (raw || combatState) && realBoss && !g_danteSure) { g_danteFight = 0; Log("not Dante: a boss enemy is present"); }
              if (g_danteFight && (raw || combatState) && (rdy || g_danteSure) && (g_danteSure || g_scanAt >= g_dantePlay)) { bn = 1; for (int q = 0; q < g_nBossEnt; q++) if (NameEq(g_boss[q].cls, "Dante")) { if (g_curBoss != q) { g_curBoss = q; Log("boss identified: Dante"); } BossLearn(q); } }
              g_noEnPending = (g_bossNoEnemy && rdy && raw && !noEnBlock && g_scanMembers == 0 && !bn && InList(g_fastRooms, g_nFastRooms, g_curRoom)) ? 1 : 0;
              if (bn && !realBoss) { noEnLatch = 1; for (int q = 0; q < g_nBossEnt; q++) if (NameEq(g_boss[q].cls, "Dante")) { if (g_curBoss != q) { g_curBoss = q; Log("boss identified: Dante"); } BossLearn(q); } } else if (!bn) noEnLatch = 0;
              int nb = bn || (g_bossFight && combatState); if (nb != g_bossFight) { g_bossFight = nb; if (!nb) g_curBoss = -1; Log("boss fight %s", nb ? "detected" : "over"); } }
        { int ib = (g_roomBoss || g_bossFight) ? 1 : 0; if (ib != g_inBossRoom) { g_inBossRoom = ib; uiDirty = 1; } }
        int actSel = ActiveSel();
        { static DWORD lastCmb = 0; if (combatState || raw) { lastCmb = now; g_lastCmbTick = now; g_galA = 0; } int base = g_n > 0 && g_duck && !g_endgame && !g_noMission && now >= g_failUntil && !SpecialStock(g_curRoom) && lastCmb && now - lastCmb < 20000; g_isoA = base && g_sel > 0 && g_sel <= g_n; g_isoD = base && g_selD > 0 && g_selD <= g_n; }
        { static int pcs = 0; if (pcs && !combatState && (g_open || actSel > 0) && g_duck) g_tailUntil = now + 12000; if (combatState) g_tailUntil = 0; pcs = combatState; }
        int wantPreview = g_preview > 0;
        int fightWant = actSel > 0 && combatState;
        if (g_snapReady) { Log("NEW BGM OBJECT %lx (snapshot): vtable %lx", g_snapPtr, g_snapObj[0]);
            for (int i = 0; i < 40; i += 8) Log("  obj +%02x: %lx %lx %lx %lx %lx %lx %lx %lx", i * 4, g_snapObj[i], g_snapObj[i+1], g_snapObj[i+2], g_snapObj[i+3], g_snapObj[i+4], g_snapObj[i+5], g_snapObj[i+6], g_snapObj[i+7]);
            for (int i = 0; i < 20; i += 8) Log("  vtbl +%02x: %lx %lx %lx %lx %lx %lx %lx %lx", i * 4, g_snapVt[i], g_snapVt[i+1], g_snapVt[i+2], g_snapVt[i+3], g_snapVt[i+4], g_snapVt[i+5], g_snapVt[i+6], g_snapVt[i+7]);
            { char b[400]; b[0] = 0; for (int i = 0; i < g_snapStkN && i < 24; i++) { wsprintfA(b + i * 9, "%08lx ", g_snapStk[i]); } Log("  stack code addrs: %s", b); }
            g_snapReady = 0; }
        { static int lastV = -1; if (g_bgmCur != lastV) { Log("game music volume %d -> %d", lastV, g_bgmCur); lastV = g_bgmCur; } }
        { static int prevP = 0, chk = 0; static DWORD upAt = 0; int cur = g_bgmCur, pz = paused ? 1 : 0;
          if (!pz && !upAt && cur > 0) g_bgmPre = cur;
          if (prevP && !pz) { upAt = now; chk = 0; }
          if (pz) upAt = 0;
          if (upAt && !chk && now - upAt >= 800) { chk = 1; upAt = 0; Log("pause ended 800 ms ago: game music volume %d (before pause %d)", cur, g_bgmPre);
              if (cur > 0 && g_bgmPre > 0 && cur * 100 <= g_bgmPre * 70) { g_leaving = 1; Log("game music still turned down after the pause: leaving the mission (retry / quit), cutting replacement"); } }
          if (g_leaving && g_bgmPre > 0 && cur * 100 >= g_bgmPre * 90) { g_leaving = 0; Log("game music back to normal"); }
          if (g_leaving && !raw && !combatState) g_leaving = 0;
          prevP = pz; }
        int bgmGone = g_leaving || (g_getterHooked && g_bgmLastTick && (now - g_bgmLastTick) > 250);   // the game destroyed its own music (quit to menu, loading): ours must go too
        int want = (wantPreview || (fightWant && !bgmGone && !g_noEnPending)) && g_n > 0 && focus;
        int hold = (wantPreview || fightWant) && !focus;   // keep track, but pause it
        // the boss was identified after another boss track was opened: switch to its own track
        if (g_open && g_inBossRoom && g_openedBoss && !wantPreview && actSel > 0 && g_playIdx != actSel) CloseTrack();
        // an open track of the wrong list (e.g. we walked into a boss room) is replaced
        if (g_open && !wantPreview && g_playIdx && (g_inBossRoom ? 1 : 0) != g_openedBoss) CloseTrack();

        if (want) {
            int learnedBoss = 0; for (int q = 0; q < g_nBossEnt; q++) if (g_boss[q].room == g_curRoom && !g_inBossRoom && g_curBoss < 0) learnedBoss = 1;
            int danteWait = !wantPreview && g_rawEdge && now - g_rawEdge < 450 && !g_inBossRoom && g_curBoss < 0 && (g_danteSure || (g_danteFight && g_dantePlay && g_scanAt < g_dantePlay) || (DanteRoom(g_curRoom) && !g_danteFight && (int)(g_lastPlay - g_rawEdge) < -150));   // Dante boss fight (or a room where it can happen, until the game's combat theme has shown which kind of fight this is): never open a regular combat track before the enemy scan has recognised him
            int benchWait = !wantPreview && g_rawEdge && now - g_rawEdge < 150;   // right after a fresh combat edge, give the continuous post-edge PlayerChar() check above a moment to see the benchmark showcase's player object (and the suffix on its class name) before the fight's first track is committed to opening, so a brief blip can't slip through before the showcase is recognised
            int scanWait = danteWait || benchWait || (learnedBoss && !wantPreview && g_rawEdge && g_scanAt < g_rawEdge && now - g_rawEdge < 400);   // a boss was met in this room before: let one enemy scan run first so a boss fight never starts with the regular track
            if (!g_open && (raw || wantPreview) && !scanWait) {   // a closed track is only (re)started by a real combat flag, never by the 'fight still on' wait after the flag dropped (quit / cutscene skip)
                int idx = wantPreview ? g_preview : PickTrack(1); int openRes = 0;
                if (now < g_failUntil) { }
                else if (idx > 0 && idx <= g_n && (openRes = OpenTrack(idx)) == 1) { g_intro = 1; if (!g_openLogged && g_rawEdge) { g_openLogged = 1; Log("timing: replacement track started %d ms after combat flag", (int)(now - g_rawEdge)); } g_openedBoss = g_inBossRoom ? 1 : 0; if (idx == g_nextPick) g_nextPick = 0; Log("track pick: opened %d, selected %d, mode %d, dante %d", idx, actSel, g_mode, g_dantePl); WCHAR b[200], nm[120]; ShortName(nm, g_tr[idx - 1], 60); wsprintfW(b, L"\x266A %s", nm); Toast(b); uiDirty = 1; }
                else if (openRes == 2) { }
                else if (idx > 0) { g_preview = 0; g_failUntil = now + 4000; }
            } else if (g_mciPaused) { if (g_isFlac) waveOutRestart(g_hwo); else mciSendStringW(L"resume jbtrk", 0, 0, 0); g_mciPaused = 0; }
            { float tg = 1.0f; if (!raw && combatState && noCombatSince && g_fadeOutMs > 0) { tg = 1.0f - (float)(now - noCombatSince) / (float)g_fadeOutMs; if (tg < 0) tg = 0; }   // after the combat flag drops, fade out linearly like the game's own music does
              g_gainTarget = menuNow ? 0.0f : (pausedLong ? (tg < (float)g_pauseVol / 100.0f ? tg : (float)g_pauseVol / 100.0f) : tg); }   // pause menu: subdued like the game's own music
            if (g_open && MciMode() == 0) {                 // track finished
                if (g_mode == 0 || g_preview) { if (g_isFlac) FlacRestart(); else mciSendStringW(L"play jbtrk from 0", 0, 0, 0); }
                else { int nx = PickTrack(0); if (nx > 0 && OpenTrack(nx) == 1) { g_volDirty = 1; if (nx == g_nextPick) g_nextPick = 0; } }
            }
        } else if (g_open) {
            if (hold) { if (!g_mciPaused) { if (g_isFlac) waveOutPause(g_hwo); else mciSendStringW(L"pause jbtrk", 0, 0, 0); g_mciPaused = 1; } g_gainTarget = 1; }
            else g_gainTarget = 0;
        }
        g_stage = 4;
        // ---- fades
        float rateUp = g_intro ? (g_fadeInMs > 0 ? dt * 1000.0f / (float)g_fadeInMs : 1.0f) : dt / 0.12f, rateDn = g_fadeOutMs > 0 ? dt * 1000.0f / (float)g_fadeOutMs : 1.0f;
        if (g_gainTarget > 0.001f) rateDn = dt / 0.15f;   // quick dip when pausing
        if (g_inCut || now < g_fastCutUntil) rateDn = dt / 0.2f;                 // cutscene: stop quickly
        if (now < g_softUntil && now < g_fastCutUntil && g_cutFadeMs > 0) rateDn = dt * 1000.0f / (float)g_cutFadeMs;   // room change / boss-kill cutscene: a gentler fade-out
        if (!rdyNow || (bgmGone && !wantPreview)) rateDn = dt / 0.08f;                 // left the game (quit to menu): stop at once
        float prev = g_gain;
        if (g_gain < g_gainTarget) { g_gain += rateUp; if (g_gain > g_gainTarget) g_gain = g_gainTarget; }
        else if (g_gain > g_gainTarget) { g_gain -= rateDn; if (g_gain < g_gainTarget) g_gain = g_gainTarget; }
        if (g_gain >= g_gainTarget || !g_open) g_intro = 0;
        { static DWORD gvNext = 0; if (now >= gvNext) { gvNext = now + 500; int w = g_winMax; g_winMax = 0; if (!paused && focus && w >= 8) { if (w > 127) w = 127; if (w != g_gameVol) { g_gameVol = w; g_volDirty = 1; Log("game music volume setting seen as %d", w); } } } }
        if (g_open && !g_mciPaused && (g_gain != prev || g_volDirty)) { MciVol((int)(g_gain * (float)g_vol * 10.0f * (float)g_gameVol / 127.0f)); g_volDirty = 0; }
        if (g_open && g_gainTarget == 0 && g_gain <= 0.001f && !menuNow) { CloseTrack(); uiDirty = 1; }

        if (g_open && g_isFlac) FlacPump();
        int active = g_open && !g_mciPaused;
        if (active != g_stateActive) { g_stateActive = active; uiDirty = 1; }
        int muteStock = ((g_playMuteUntil && now < g_playMuteUntil && g_duck && focus && !g_leaving && g_n > 0) || (g_bossHold && now < g_bossHold && g_duck && !g_leaving) || (actSel > 0 && g_n > 0 && (raw || combatState) && focus && now >= g_failUntil) || ((g_open && !g_mciPaused) && !hold)
                        || (g_roomBoss && (actSel > 0 || (g_curBoss < 0 && g_bossOn && (RoomKnownSel(g_curRoom) == -2 ? g_anyBossSel : RoomKnownSel(g_curRoom) > 0))) && g_n > 0 && focus && !g_inCut && !paused && !combatState && g_roomEnter && now - g_roomEnter < 25000 && !g_keepActive && now >= g_failUntil));   // boss room: silence stock music before the fight so its first beat can't leak   // stock music stays muted in the pause menu (replacement itself is paused)
        if (muteStock) { muteLast = now; dpos = 1.0f; }
        else if (g_inCut || now - muteLast >= (DWORD)g_unmuteDelayMs) { dpos -= (g_inCut ? dt / 0.3f : (g_unmuteFadeMs > 0 ? dt * 1000.0f / (float)g_unmuteFadeMs : 1.0f)); if (dpos < 0) dpos = 0; }
        if (g_bgmNewTick != g_bgmLogged) { g_bgmLogged = g_bgmNewTick; if (g_rawEdge && (int)(g_bgmLogged - g_rawEdge) < 8000 && combatState + raw) Log("timing: new stock BGM object %lx at %d ms after combat flag (duckScale %d%%)", g_bgmNewPtr, (int)(g_bgmLogged - g_rawEdge), (int)(g_duckScale * 100)); }
        if (!g_muteLogged && g_duckScale < 0.01f && g_rawEdge) { g_muteLogged = 1; Log("timing: stock music muted %d ms after combat flag", (int)(now - g_rawEdge)); }
        if (!muteStock && menuNow && g_menuSnap && dpos > 0.0f) { dpos -= dt / 0.12f; if (dpos < 0) dpos = 0; }   // retry / continue menu music: let it in quickly, not after the usual unmute delay
        float duckPos = g_duck ? dpos : 0.0f;
        if (g_duckMethod == 1) DsDuck(duckPos); else if (g_duckMethod == 2) ApplyDuck(duckPos);
        else if (g_duckMethod == 3) {
            if (!g_getterHooked && now >= getterNext) { getterNext = now + 1000; HookGetter(); }
            if (g_getterHooked && !g_playHooked) HookPlay();
            float sc = 1.0f - duckPos * (float)g_duckAmount / 100.0f; if (sc < 0) sc = 0; g_duckScale = sc;
        }
        if (now - preNext >= 1500 && !(combatState && g_open)) { preNext = now; WCHAR pp[620];   // never start a decode while a fight is on and its music is already playing 
            int t0 = RegSel(); if (g_mode != 0 && !g_inBossRoom && g_curBoss < 0) { int nx = PickTrack(0); if (nx > 0) t0 = nx; }   // sequential / shuffle: decode the track that will really play next
            pp[0] = 0; if (t0 > 0 && t0 <= g_n && HasExt(g_tr[t0 - 1], L".flac")) { lstrcpyW(pp, g_musicDir); lstrcatW(pp, g_tr[t0 - 1]); } Preload(0, pp);
            { int bs = g_selB; if (g_curBoss >= 0 && g_boss[g_curBoss].sel >= 0) bs = g_boss[g_curBoss].sel; else for (int q = 0; q < g_nBossEnt; q++) if (g_boss[q].room == g_curRoom && g_boss[q].sel >= 0) { bs = g_boss[q].sel; break; }
              if (bs <= 0 && g_curBoss < 0 && DanteRoom(g_curRoom)) for (int q = 0; q < g_nBossEnt; q++) if (NameEq(g_boss[q].cls, "Dante") && g_boss[q].sel >= 0) { bs = g_boss[q].sel; break; }   /* Dante's boss track ready before his fight starts (first time in this session) */
              pp[0] = 0; if (g_bossOn && bs > 0 && HasExt(g_tr[bs - 1], L".flac")) { lstrcpyW(pp, g_musicDir); lstrcatW(pp, g_tr[bs - 1]); }
              if (!pp[0]) { int os = g_dantePl ? g_sel : g_selD; if (os > 0 && os <= g_n && os != RegSel() && HasExt(g_tr[os - 1], L".flac")) { lstrcpyW(pp, g_musicDir); lstrcatW(pp, g_tr[os - 1]); } }   /* no boss track to prepare: have the other character's regular track ready (Nero <-> Dante, e.g. mission 12 starts as Dante) */
              Preload(1, pp); } }
        { static DWORD stN = 0; static int stLast = -1; int sig = (actSel << 8) | (combatState << 7) | (g_bossFight << 6) | (g_open << 5) | (pausedLong << 4) | (paused << 3) | (focus << 2) | (g_roomBoss << 1) | (now < g_failUntil);
          if (combatState && (sig != stLast || now - stN >= 5000)) { stLast = sig; stN = now; Log("state: actSel=%d selB=%d bossOn=%d combat=%d bossFight=%d roomBoss=%d open=%d openedBoss=%d paused=%d pausedLong=%d focus=%d n=%d fail=%d", actSel, g_selB, g_bossOn, combatState, g_bossFight, g_roomBoss, g_open, g_openedBoss, paused, pausedLong, focus, g_n, now < g_failUntil); } }
        if (g_getterHooked && now - dbgLast >= 1000) {
            dbgLast = now;
            unsigned t = g_catCnt[0] + g_catCnt[1] + g_catCnt[2] + g_catCnt[3] + g_catCnt[4] + g_catCnt[5];
            if (now < g_diagUntil || combatState) { char ob[200]; int n = 0; for (int q = 0; q < g_oN && n < 150; q++) n += wsprintfA(ob + n, " %x:%d>%d/s%d", g_oSid[q], g_oRaw[q], g_oOut[q], g_oSt[q]); ob[n] = 0; g_oN = 0; Log("bgm objects (id:asked>returned)%s | duckScale=%d%% hold=%d iso=%d%d tail=%d", ob, (int)(g_duckScale * 100), g_bossHold > now, g_isoA, g_isoD, g_tailUntil > now); }
            if (t && dbgLines < 60 && (combatState || dbgLines < 6 || now < g_diagUntil)) { dbgLines++; Log("getter calls/s: SE=%u BGM=%u ENV=%u VOICE=%u other=%u | callers %u %u %u %u | duckScale=%d%% combat=%d bgmRaw=%d..%d paused=%d", g_catCnt[0], g_catCnt[1], g_catCnt[2], g_catCnt[3], g_catCnt[4] + g_catCnt[5], g_callerCnt[0], g_callerCnt[1], g_callerCnt[2], g_callerCnt[3], (int)(g_duckScale * 100), combatState, g_bgmMin == 0x7fffffff ? -1 : g_bgmMin, g_bgmMax, paused); }
            g_bgmMax = 0; g_bgmMin = 0x7fffffff;
            for (int q = 0; q < 6; q++) g_catCnt[q] = 0; for (int q = 0; q < 4; q++) g_callerCnt[q] = 0;
        }

        { static DWORD hb = 0; if (now - hb >= 30000) { hb = now; Log("alive: room=%d ready=%d raw=%d combat=%d endgame=%d inCut=%d noMission=%d benchMode=%d sel=%d selB=%d bossOn=%d paused=%d focus=%d bgmVol=%d", g_curRoom, rdyNow, raw, combatState, g_endgame, g_inCut, g_noMission, g_benchMode, g_sel, g_selB, g_bossOn, paused, focus, g_bgmCur); } }
        g_stage = 5;
        // ---- UI
        if (g_toastUntil && (int)(g_toastUntil - now) < 0 && !g_menu) { g_toastUntil = 0; g_usedW = 0; uiDirty = 0; }
        if (g_toastUntil && !g_menu && uiTick != g_toastUntil) { uiTick = g_toastUntil; uiDirty = 1; }
        if (uiDirty) { uiDirty = 0; if (g_menu || g_toastUntil) RenderUi(); else g_usedW = 0; }
        if (!g_menu && !g_toastUntil) g_usedW = 0;
    }
    return 0;
}

// ---------------------------------------------------------------- dsound.dll proxy
#define FWDN(name, ord) \
    static void* real_##name; \
    __attribute__((naked)) void Fwd_##name(void) { __asm__ volatile("jmp *%0" : : "m"(real_##name)); } \
    __pragma(comment(linker, "/export:" #name "=_Fwd_" #name ",@" #ord))
FWDN(DirectSoundCreate, 1)
FWDN(DirectSoundEnumerateA, 2)
FWDN(DirectSoundEnumerateW, 3)
FWDN(DllCanUnloadNow, 4)
FWDN(DllGetClassObject, 5)
FWDN(DirectSoundCaptureCreate, 6)
FWDN(DirectSoundCaptureEnumerateA, 7)
FWDN(DirectSoundCaptureEnumerateW, 8)
FWDN(GetDeviceID, 9)
FWDN(DirectSoundFullDuplexCreate, 10)
FWDN(DirectSoundCaptureCreate8, 12)

BOOL WINAPI DllMain(HMODULE h, DWORD reason, LPVOID r)
{
    if (reason == 1) {
        { BOOL (WINAPI* gmx)(DWORD, const void*, HMODULE*) = (BOOL (WINAPI*)(DWORD, const void*, HMODULE*))GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetModuleHandleExW"); HMODULE pm; if (gmx) gmx(5 /*PIN | FROM_ADDRESS*/, (const void*)DllMain, &pm); }   // the game must not be able to unload this proxy
        DisableThreadLibraryCalls(h); g_selfBase = (DWORD)h; g_selfSize = *(DWORD*)((char*)h + *(DWORD*)((char*)h + 0x3C) + 0x50); { void* (WINAPI* avh)(unsigned long, long (WINAPI*)(void*)) = (void* (WINAPI*)(unsigned long, long (WINAPI*)(void*)))GetProcAddress(GetModuleHandleA("kernel32.dll"), "AddVectoredExceptionHandler"); if (avh) avh(1, CrashLog); }
        WCHAR sys[300]; GetSystemDirectoryW(sys, 260); lstrcatW(sys, L"\\dsound.dll");
        HMODULE real = LoadLibraryW(sys);
        if (real) {
            real_DirectSoundCreate = GetProcAddress(real, "DirectSoundCreate");
            real_DirectSoundEnumerateA = GetProcAddress(real, "DirectSoundEnumerateA");
            real_DirectSoundEnumerateW = GetProcAddress(real, "DirectSoundEnumerateW");
            real_DllCanUnloadNow = GetProcAddress(real, "DllCanUnloadNow");
            real_DllGetClassObject = GetProcAddress(real, "DllGetClassObject");
            real_DirectSoundCaptureCreate = GetProcAddress(real, "DirectSoundCaptureCreate");
            real_DirectSoundCaptureEnumerateA = GetProcAddress(real, "DirectSoundCaptureEnumerateA");
            real_DirectSoundCaptureEnumerateW = GetProcAddress(real, "DirectSoundCaptureEnumerateW");
            real_GetDeviceID = GetProcAddress(real, "GetDeviceID");
            real_DirectSoundFullDuplexCreate = GetProcAddress(real, "DirectSoundFullDuplexCreate");
            real_DSC8 = (long (WINAPI*)(void*, void**, void*))GetProcAddress(real, "DirectSoundCreate8");
            real_DirectSoundCaptureCreate8 = GetProcAddress(real, "DirectSoundCaptureCreate8");
        }
        WCHAR p[300]; GetModuleFileNameW(0, p, 300);
        int n = lstrlenW(p); while (n > 0 && p[n - 1] != '\\') n--; for (int i = 0; i < n; i++) g_dir[i] = p[i]; g_dir[n] = 0;
        lstrcpyW(g_ini, g_dir); lstrcatW(g_ini, L"DMC4_Jukebox.ini");
        { int i = 0; WCHAR lp[320]; lstrcpyW(lp, g_dir); lstrcatW(lp, L"DMC4_Jukebox.log"); for (; lp[i] && i < 299; i++) g_logPath[i] = (char)lp[i]; g_logPath[i] = 0; }
        LoadCfg();
        Log("=== DMC4 Jukebox started (real dsound %s) ===", real ? "ok" : "MISSING");
        g_jukeH = CreateThread(0, 0, JukeThread, 0, 0, 0); CreateThread(0, 0, WatchThread, 0, 0, 0);
    }
    else if (reason == 0) { Log("DETACH: the proxy DLL is being unloaded (process exit: %d)", r ? 1 : 0); g_duckScale = 1.0f; if (g_duckMethod == 1) DsDuck(0.0f); else if (g_duckMethod == 2) ApplyDuck(0.0f); CloseTrack(); }
    return 1;
}
