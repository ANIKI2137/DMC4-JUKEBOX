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
IMP int WINAPI AddFontResourceExW(LPCWSTR, DWORD, void*);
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
static int g_skipSil = 1;   // SkipLeadingSilence
static int g_normOn = 1, g_normPct = 12, g_normLufs = -16;   // normalisation: FLAC tracks are brought to a common loudness (RMS = g_normPct % of full scale)
static int   g_mode = 0;        // 0 repeat selected, 1 sequential, 2 shuffle
static int   g_duck = 1;
static int   g_duckAmount = 100;
static int g_menuFadeMs = 2500, g_menuHoldMs = 0, g_menuInMs = 3000;   // StatueFadeMs / StatueHoldMs / StatueFadeInMs: the game's own values, from its sound request data and checked against captures: the battle theme fades out linearly over 2.5 s as soon as the statue / shop music starts, and back in linearly over 3 s after the menu closes
static DWORD g_lastPausedAt = 0; static int   g_fadeInMs = 900, g_fadeOutMs = 1800, g_startDelayMs = 400, g_endHoldMs = 0;
static int g_unmuteDelayMs = 1500, g_unmuteFadeMs = 500, g_pauseDelayMs = 0, g_pauseVol = 50; static int g_pauseHz = 800, g_pauseRelMs = 700;   // fallback pause menu bass cut, only used if the game's own filter can't be read (see FxDesign, EqLive); PauseBassCutHz=0 turns the pause menu bass cut off
static int   g_toast = 1, g_blockIn = 1;   // g_blockIn: the game gets no keyboard / mouse input while the panel is open
static int g_duckCats;
static int g_duckMinBytes = 32768, g_duckStereoOnly = 1, g_duckMethod = 1;
static int   g_kMenu = 0x78, g_kPrev = 0x76, g_kNext = 0x77;   // F9, F7, F8
static WCHAR g_selName[260];    // selected combat track file name ("" = game's own music)
static int g_selD = 0, g_char = 0, g_dantePl = 0, g_danteCmb[8], g_nDanteCmb = 0; static WCHAR g_selDName[260];   // Dante has his own regular-fight track (g_dantePl: the game is playing his battle theme)
static int g_ctx = 0, g_curRoom = -1, g_menuCleared = 0; static DWORD g_menuClearedAt = 0;
static int g_tab = 0, g_optRow = 0;   // tab 0 = combat tracks (Nero / Dante), 1 = options
static int g_dropSinceOpen = 0;   // the combat flag dropped while our current track was open (it is fading out / winding down from that fight)
static volatile DWORD g_jingleObj = 0;   // the game's music object that is playing that jingle: exempt from the fight-music duck
static volatile DWORD g_foreignF = 0;   // when the game last started music id f while the player is Nero: the secret-mission clear jingle, not Dante's battle theme
static volatile int g_thmLost = 0;   // the game has started something else on that object: its battle theme is gone, and from here on the object says nothing about it
static volatile DWORD g_thmObj = 0, g_thmTick = 0;   // the stock regular battle-theme object and when the game last asked for its volume (it stops asking when it kills the theme)
static volatile DWORD g_earlyObj = 0, g_earlyAt = 0, g_earlyId = 0, g_earlyTick = 0;   // a regular battle theme the game started before its combat flag went up (a frame early, or seconds early when it comes in under the end of a cutscene), and when the game last asked for its volume: the polling thread takes it over once the flag rises
static volatile DWORD g_regSeenAt = 0;   // when the game last started a regular Nero / Dante battle theme with the combat flag up
static volatile DWORD g_otherAt = 0;   // when the game last started any other music (room ambience, including room 5's, which shares its id with Dante's theme, or a jingle; the statue / shop music does not count)
static volatile int g_thmMode = -1, g_thmLev = -1, g_thmRef = 0;   // the game's own fade of its battle theme: mode (0 none, 1-2 to a set level, 3 out and stop), level now (0..127) and its full level in this fight (0 = not known)
static DWORD g_dropAt = 0, g_carryAt = 0;   // when the combat flag last dropped / when our track was last carried on through a short drop
static DWORD g_benchOkEdge = 0;   // the combat edge for which the player object's class has been read successfully
static volatile int g_rawLast = 0;   // the polling thread's latest reading of the combat flag
static DWORD g_rawEdge = 0; static int g_muteLogged = 1, g_openLogged = 1; static DWORD g_bgmLogged = 0;
static int g_leaving = 0, g_bgmPre = 0; static int g_cutPlay = 0; static DWORD g_roomEnter = 0;
static int g_ignoreRaw = 0;   // after a room change the game's combat flag lingers for a while: ignore it until it drops
static DWORD g_fastCutUntil = 0; static int g_noMission = 0;   // true while the benchmark showcase is detected (see g_benchMode)
static volatile int g_benchMode = 0;   // the player object's class name carries a suffix beyond "uPlayerDante"/"uPlayerNero" (seen only in the benchmark showcase, never in real gameplay)
static int g_inCut = 0;   // cutscene / loading room (id >= 65000): no replacement music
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
static int g_keepIds[8], g_nKeep = 0;   // game music ids that are never muted (victory jingle etc.)
static int g_menuIds[8], g_nMenu = 0; static volatile int g_menuMusic = 0; static volatile int g_menuSnap = 0;   // the game's statue / shop music: it plays over a paused fight and must stay audible
static int InList(const int* a, int n, int v) { for (int i = 0; i < n; i++) if (a[i] == v) return 1; return 0; }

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
    g_bgOp = GetPrivateProfileIntW(L"Jukebox", L"BackgroundOpacity", 35, g_ini); if (g_bgOp < 0) g_bgOp = 0; if (g_bgOp > 100) g_bgOp = 100; g_normOn = GetPrivateProfileIntW(L"Jukebox", L"NormalizeTracks", 1, g_ini); g_normPct = GetPrivateProfileIntW(L"Jukebox", L"NormalizeTargetPercent", 12, g_ini); g_skipSil = GetPrivateProfileIntW(L"Jukebox", L"SkipLeadingSilence", 1, g_ini); if (g_normPct < 2) g_normPct = 2; if (g_normPct > 40) g_normPct = 40; g_normLufs = (int)GetPrivateProfileIntW(L"Jukebox", L"NormalizeTargetLUFS", (UINT)-16, g_ini); if (g_normLufs > 0 || g_normLufs < -40) g_normLufs = 0;   // 0 = use the older RMS method
    g_mode = GetPrivateProfileIntW(L"Jukebox", L"Mode", 0, g_ini); if (g_mode < 0 || g_mode > 2) g_mode = 0;
    g_duck = GetPrivateProfileIntW(L"Jukebox", L"DuckGameMusic", 1, g_ini);
    g_duckAmount = GetPrivateProfileIntW(L"Jukebox", L"DuckAmount", 100, g_ini);
    g_fadeInMs = GetPrivateProfileIntW(L"Jukebox", L"IntroFadeMs", 0, g_ini);
    g_menuFadeMs = GetPrivateProfileIntW(L"Jukebox", L"StatueFadeMs", 2500, g_ini); if (g_menuFadeMs < 50) g_menuFadeMs = 50;
    g_menuHoldMs = GetPrivateProfileIntW(L"Jukebox", L"StatueHoldMs", 0, g_ini); if (g_menuHoldMs < 0) g_menuHoldMs = 0;
    g_menuInMs = GetPrivateProfileIntW(L"Jukebox", L"StatueFadeInMs", 3000, g_ini); if (g_menuInMs < 50) g_menuInMs = 50;
    g_fadeOutMs = GetPrivateProfileIntW(L"Jukebox", L"EndFadeMs", 3500, g_ini);   // fallback when the level of the game's own theme can't be read: the game fades it out linearly over 3500 ms (its sound request data)
    g_startDelayMs = GetPrivateProfileIntW(L"Jukebox", L"CombatStartDelayMs", 0, g_ini);
    g_endHoldMs = GetPrivateProfileIntW(L"Jukebox", L"CombatEndHoldMs", 0, g_ini);
    // Bloody Palace floors: DMC4Hook buckets many floors under one shared room id (e.g. room 705 = floors 1-19), so
    // CurrentRoom() never changes between them and the normal room-change reset never fires. Confirmed via a real BP
    // run (floors 1-3): the room id truly stayed 705 throughout, and a fresh floor's combat flag can rise again as
    // little as ~80 ms after the previous floor's dropped -- far under the normal 2.5 s CombatEndHoldMs, so the old
    // fight's combatState was still latched "on" when the new floor's fight began, and no new track pick ever fired.
    // A short, BP-specific hold fixes this without weakening the normal hold used everywhere else.
    g_toast = GetPrivateProfileIntW(L"Jukebox", L"ShowToast", 1, g_ini);
    g_blockIn = GetPrivateProfileIntW(L"Jukebox", L"BlockGameInput", 1, g_ini);
    g_unmuteDelayMs = GetPrivateProfileIntW(L"Jukebox", L"StockReturnDelayMs", 150, g_ini);
    g_pauseDelayMs = GetPrivateProfileIntW(L"Jukebox", L"PauseDelayMs", 0, g_ini);
    g_pauseHz = GetPrivateProfileIntW(L"Jukebox", L"PauseBassCutHz", 800, g_ini); g_pauseRelMs = GetPrivateProfileIntW(L"Jukebox", L"PauseBassReleaseMs", 700, g_ini);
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
    { WCHAR t3[100]; GetPrivateProfileStringW(L"Jukebox", L"KeepMusicIds", L"a2,13,8b,fa", t3, 100, g_ini); g_nKeep = ParseHexInts(t3, g_keepIds, 8); }
    { WCHAR t[200]; GetPrivateProfileStringW(L"Jukebox", L"MenuMusicIds", L"1c", t, 200, g_ini); g_nMenu = ParseHexInts(t, g_menuIds, 8); { int h = 0; for (int q = 0; q < g_nMenu; q++) if (g_menuIds[q] == 0x12) h = 1; if (!h && g_nMenu < 8) g_menuIds[g_nMenu++] = 0x12; h = 0; for (int q = 0; q < g_nMenu; q++) if (g_menuIds[q] == 0xb) h = 1; if (!h && g_nMenu < 8) g_menuIds[g_nMenu++] = 0xb; h = 0; for (int q = 0; q < g_nMenu; q++) if (g_menuIds[q] == 0) h = 1; if (!h && g_nMenu < 8) g_menuIds[g_nMenu++] = 0; h = 0; for (int q = 0; q < g_nMenu; q++) if (g_menuIds[q] == 0xc) h = 1; if (!h && g_nMenu < 8) g_menuIds[g_nMenu++] = 0xc; } }   // 0x12 = continue / retry / mission menu music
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
    g_sel = 0; g_selD = 0;
    for (int i = 0; i < g_n; i++) { if (g_selName[0] && !lstrcmpiW(g_tr[i], g_selName)) g_sel = i + 1; if (g_selDName[0] && !lstrcmpiW(g_tr[i], g_selDName)) g_selD = i + 1; }
    if (g_cur > g_n) g_cur = g_n;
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
// the time slow of the Key of Cronos statues (uStageSetTimeSlow) sets sMediator::mTimeSlowFlag and, in the same step, switches the game's music to the same sound EQ preset (10) as its pause menu, with the same 60 step ramp in and out. Its volume stays as it is
static int TimeSlow(void)
{
    DWORD med = RD(0xE558B8); if (!med || IsBadReadPtr((void*)(med + 0x124), 1)) return 0;
    return *(unsigned char*)(med + 0x124) != 0;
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
IMP DWORD WINAPI waveOutGetPosition(void*, void*, UINT);
IMP DWORD WINAPI waveOutClose(void*);
IMP DWORD WINAPI waveOutPause(void*);
IMP DWORD WINAPI waveOutRestart(void*);

#define NB 4
#define BF 1024
static short* g_fpcm = 0; static DWORD g_fframes = 0, g_fpos = 0; static void* g_hwo = 0;
static DWORD g_fskip = 0;   // frames of digital silence at the start of the playing track that are skipped (SkipLeadingSilence)
static int g_isFlac = 0; static float g_fgain = 0; static float g_normGain = 1.0f;
// pause menu: the game doesn't just turn its music down, it also cuts the bass. Normally ours follows the game's own filter (EqLive below); this fixed high-pass is only the fallback for when that can't be read.
static float g_fxTarget = 0, g_fxCur = 0; static DWORD g_frate = 44100; static DWORD g_fwr = 0; static int g_reqFlush = 0;   // g_fwr: frames handed to the device since it was opened / last flushed
static float g_hb0, g_hb1, g_hb2, g_ha1, g_ha2; static float g_hx1[2], g_hx2[2], g_hy1[2], g_hy2[2];
static double FxSin(double x) { double x2 = x * x; return x * (1.0 - x2 / 6.0 * (1.0 - x2 / 20.0 * (1.0 - x2 / 42.0 * (1.0 - x2 / 72.0 * (1.0 - x2 / 110.0))))); }
static double FxCos(double x) { double x2 = x * x; return 1.0 - x2 / 2.0 * (1.0 - x2 / 12.0 * (1.0 - x2 / 30.0 * (1.0 - x2 / 56.0 * (1.0 - x2 / 90.0)))); }
static void FxDesign(DWORD rate)   // 2nd-order Butterworth high-pass at g_pauseHz
{
    double w0 = 6.283185307179586 * (double)g_pauseHz / (double)rate; if (w0 > 1.5) w0 = 1.5; if (w0 < 0.001) w0 = 0.001;
    double c = FxCos(w0), al = FxSin(w0) / (2.0 * 0.70710678), a0 = 1.0 + al;
    g_hb0 = (float)((1.0 + c) / 2.0 / a0); g_hb1 = (float)(-(1.0 + c) / a0); g_hb2 = g_hb0; g_ha1 = (float)(-2.0 * c / a0); g_ha2 = (float)((1.0 - al) / a0);
    for (int i = 0; i < 2; i++) g_hx1[i] = g_hx2[i] = g_hy1[i] = g_hy2[i] = 0;
}
// pause menu and time slow: follow the game's own filter live (measured: a 2nd-order high-pass that sweeps from 60 to 1200 Hz in 60 game frames, then on release a low shelf that slides back down), so ours has the same strength and the same fade at any frame rate
static int g_eqMode = 0, g_eqWas = 0; static float g_eqHz = 0, g_eqDb = 0, g_eqCurHz = 0, g_eqCurDb = 0;   // mode: 0 off, 1 high-pass, 2 low shelf
static float g_eb0 = 1, g_eb1 = 0, g_eb2 = 0, g_ea1 = 0, g_ea2 = 0; static float g_ex1[2], g_ex2[2], g_ey1[2], g_ey2[2];
static void EqDesign(void)   // same formulas as the game's code at 0xA4B850 (high-pass) and 0xA4B920 (low shelf)
{
    if (!g_eqMode) { g_eb0 = 1; g_eb1 = g_eb2 = g_ea1 = g_ea2 = 0; return; }
    double w0 = 6.283185307179586 * (double)g_eqCurHz / (double)g_frate; if (w0 > 1.5) w0 = 1.5; if (w0 < 0.001) w0 = 0.001;
    double c = FxCos(w0), al = FxSin(w0) * 0.70710678;
    if (g_eqMode == 1) { double a0 = 1.0 + al; g_eb0 = g_eb2 = (float)((1.0 + c) / 2.0 / a0); g_eb1 = (float)(-(1.0 + c) / a0); g_ea1 = (float)(-2.0 * c / a0); g_ea2 = (float)((1.0 - al) / a0); return; }
    double x = (double)g_eqCurDb * 0.05756462732485115 / 2.0, r = 1.0 + x * (1.0 + x / 2.0 * (1.0 + x / 3.0 * (1.0 + x / 4.0 * (1.0 + x / 5.0 * (1.0 + x / 6.0)))));   // r = sqrt(A), A = 10^(dB/40)
    double A = r * r, k = 2.0 * r * al, a0 = (A + 1.0) + (A - 1.0) * c + k;
    g_eb0 = (float)(A * ((A + 1.0) - (A - 1.0) * c + k) / a0); g_eb1 = (float)(2.0 * A * ((A - 1.0) - (A + 1.0) * c) / a0); g_eb2 = (float)(A * ((A + 1.0) - (A - 1.0) * c - k) / a0);
    g_ea1 = (float)(-2.0 * ((A - 1.0) + (A + 1.0) * c) / a0); g_ea2 = (float)(((A + 1.0) + (A - 1.0) * c - k) / a0);
}
static void EqStep(DWORD left)   // every 64 frames: glide to the newest values within this buffer
{
    if (g_eqMode != g_eqWas) { g_eqWas = g_eqMode; g_eqCurHz = g_eqHz; g_eqCurDb = g_eqDb; EqDesign(); return; }
    if (!g_eqMode || (g_eqCurHz == g_eqHz && g_eqCurDb == g_eqDb)) return;
    float f = left > 64 ? 64.0f / (float)left : 1.0f; if (f >= 1.0f) { g_eqCurHz = g_eqHz; g_eqCurDb = g_eqDb; } else { g_eqCurHz += (g_eqHz - g_eqCurHz) * f; g_eqCurDb += (g_eqDb - g_eqCurDb) * f; }
    EqDesign();
}
static float EqRun(int c, float x)
{
    float y = g_eb0 * x + g_eb1 * g_ex1[c] + g_eb2 * g_ex2[c] - g_ea1 * g_ey1[c] - g_ea2 * g_ey2[c];
    g_ex2[c] = g_ex1[c]; g_ex1[c] = x; g_ey2[c] = g_ey1[c]; g_ey1[c] = y; return y;
}
// the game's live music EQ: 0 if it can't be read
static int EqLive(int* type, int* ramp, float* hz, float* db)
{
    DWORD snd = RD(0xE558A8); if (!snd || IsBadReadPtr((void*)snd, 0x558)) return 0;
    DWORD res = RD(snd + 0x554); if (!res) return 0;
    int n = (int)RD(res + 0x60); DWORD data = RD(res + 0x64); if (!data || n <= 10 || n > 64 || IsBadReadPtr((void*)data, n * 0x48)) return 0;
    const DWORD* p0 = (const DWORD*)(data + 4); const DWORD* p10 = (const DWORD*)(data + 10 * 0x48 + 4); DWORD cat = p10[1]; if (cat > 8 || p10[3] != 2) return 0;
    const DWORD* e = (const DWORD*)(snd + 0xBC + cat * 0x44); if (!(e[2] & 1)) return 0;
    *type = (int)e[3]; *ramp = *(unsigned char*)(snd + 0x20 + cat); *hz = *(const float*)&e[5];
    float g = *(const float*)&e[6], g0 = *(const float*)&p0[6], g10 = *(const float*)&p10[6], d = g10 - g0; if (!(*hz >= 10.0f && *hz <= 20000.0f) || !(d < -0.1f && d > -60.0f)) return 0;
    float t = (g - g0) / d; if (!(t > 0.0f)) t = 0; if (t > 1.0f) t = 1.0f; if (!(g10 < 0.0f && g10 >= -24.0f)) return 0;
    *db = g10 * t;   // the game's music always has a small cut below 60 Hz (preset 0), a replacement does not: so the shelf ends at 0 dB here
    return 1;
}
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
static FCache g_fc[2];   // 0: current character's regular track, 1: the OTHER character's regular track (always kept warm -- see the preload tick)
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
    // Already cached in a DIFFERENT slot: a character switch (Dante <-> Nero) flips which slot is "current" and
    // which is "the other" in the same tick, which would otherwise mean evicting a perfectly good, already-decoded
    // cache for the very track we're about to need and starting a fresh ~1 s decode at the worst possible moment --
    // confirmed via a real log: track 24 finished decoding into slot 1 within ~1.5 s of startup (idle, 28 s before
    // the fight), only to be torn down and re-decoded from scratch the instant combat started and g_dantePl flipped,
    // reproducing the exact ~900 ms "not preloaded" stall this cache was built to prevent. FlacOpen() already
    // searches every slot regardless of index, so there's nothing to gain by duplicating a ready copy here --
    // leave this slot's content alone and let the slot that already has it keep serving it.
    for (int i = 0; i < 2; i++) if (i != slot && (g_fc[i].state == 2 || g_fc[i].state == 1) && !lstrcmpiW(g_fc[i].path, path)) return;   // ready or still decoding in the other slot: never decode the same file twice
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
    g_fwr = 0; g_fpcm = pcm; g_fpShared = got; g_fframes = frames; g_fskip = 0;
    if (g_skipSil && frames > 4000) {   // digital silence (below -60 dB) at the very start is skipped; a quiet intro or a fade-in is not silence and is left alone
        DWORD i = 0; while (i < frames) { int l = pcm[i * 2], r = pcm[i * 2 + 1]; if (l < 0) l = -l; if (r < 0) r = -r; if (l > 33 || r > 33) break; i++; }
        if (i < frames - 2000 && i > 0) { g_fskip = i; Log("flac: skipping %lu ms of silence at the start", (unsigned long)(i / ((rate ? rate : 44100) / 1000))); }
    }
    g_fpos = g_fskip; g_normGain = 1.0f; g_frate = rate ? rate : 44100; FxDesign(g_frate); g_fxCur = 0; g_eqWas = 0; EqDesign(); for (int i = 0; i < 2; i++) g_ex1[i] = g_ex2[i] = g_ey1[i] = g_ey2[i] = 0; if (g_eqMode) EqStep(0);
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
            float up = 1.0f / (0.04f * (float)g_frate), dn = g_pauseRelMs > 0 ? 1000.0f / ((float)g_pauseRelMs * (float)g_frate) : 1.0f;
            for (DWORD k = 0; k < n; k++) {
                if (!(k & 63)) EqStep(n - k);
                if (g_fxCur < g_fxTarget) { g_fxCur += up; if (g_fxCur > g_fxTarget) g_fxCur = g_fxTarget; } else if (g_fxCur > g_fxTarget) { g_fxCur -= dn; if (g_fxCur < g_fxTarget) g_fxCur = g_fxTarget; }
                for (int c = 0; c < 2; c++) {
                    float x = (float)s[k * 2 + c], y = g_hb0 * x + g_hb1 * g_hx1[c] + g_hb2 * g_hx2[c] - g_ha1 * g_hy1[c] - g_ha2 * g_hy2[c];
                    g_hx2[c] = g_hx1[c]; g_hx1[c] = x; g_hy2[c] = g_hy1[c]; g_hy1[c] = y;
                    float v = EqRun(c, x + g_fxCur * (y - x)); int o = (int)(v * (float)gi) >> 10; g_fbuf[i][k * 2 + c] = (short)(o > 32767 ? 32767 : (o < -32768 ? -32768 : o));
                }
            }
            g_fhdr[i][1] = n * 4; g_fhdr[i][4] &= ~1u; g_fpos += n; g_fwr += n;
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
static void FlacRestart(void) { if (!g_hwo) return; waveOutReset(g_hwo); for (int i = 0; i < NB; i++) g_fq[i] = 0; g_fpos = g_fskip; g_fwr = 0; FlacPump(); }
// the device already holds ~80 ms of audio rendered with the old gain / filter setting: take back what hasn't played yet and render it again with the current setting, so a pause or unpause is heard at once, like the game's own
static void FlacRequeue(void)
{
    if (!g_hwo || !g_fpcm) return;
    DWORD mm[3] = { 2 /*TIME_SAMPLES*/, 0, 0 };
    if (waveOutGetPosition(g_hwo, mm, 12) != 0 || mm[0] != 2) return;
    DWORD played = mm[1], un = g_fwr > played ? g_fwr - played : 0; if (un > g_fpos) un = g_fpos;
    waveOutReset(g_hwo); for (int i = 0; i < NB; i++) g_fq[i] = 0; g_fpos -= un; g_fwr = 0;
    if (un) { DWORD pre = g_fpos < 1024 ? g_fpos : 1024; for (DWORD k = g_fpos - pre; k < g_fpos; k++) for (int c = 0; c < 2; c++) EqRun(c, (float)g_fpcm[k * 2 + c]); }   // the filter's memory has to belong to the spot we went back to, or it clicks
    FlacPump();
}

// ---------------------------------------------------------------- MCI
static int g_open = 0, g_mciPaused = 0;
static int g_playIdx = 0;                // 1-based index of open track
static DWORD g_retryHold = 0; static int g_fightOurs = 0;   // this fight started a regular Nero / Dante theme that we replace: only then may the game's music be held silent after a quit / retry / cutscene skip
static int g_volDirty = 0; static DWORD g_failUntil = 0;
static int Mci(const WCHAR* cmd, WCHAR* ret, int n)
{
    DWORD e = mciSendStringW(cmd, ret, n, 0);
    if (e) { WCHAR m[200]; m[0] = 0; mciGetErrorStringW(e, m, 200); char b[260]; int i = 0; for (; m[i] && i < 250; i++) b[i] = m[i] < 128 ? (char)m[i] : '?'; b[i] = 0; Log("MCI error %lu: %s", e, b); LogW("   cmd: ", cmd); }
    return e == 0;
}
static void MciVol(int v1000) { if (g_isFlac) { g_fgain = (float)v1000 / 1000.0f; return; } WCHAR c[80]; wsprintfW(c, L"setaudio jbtrk volume to %d", v1000); DWORD e = mciSendStringW(c, 0, 0, 0); (void)e; }
static void CloseTrack(void) { g_dropSinceOpen = 0; if (g_open && g_isFlac) { FlacClose(); g_open = 0; g_mciPaused = 0; return; } if (g_open) { mciSendStringW(L"stop jbtrk", 0, 0, 0); mciSendStringW(L"close jbtrk", 0, 0, 0); g_open = 0; g_mciPaused = 0; } }
static int FlacCached(const WCHAR* p) { for (int i = 0; i < 2; i++) if (g_fc[i].state == 2 && !lstrcmpiW(g_fc[i].path, p)) return 1; return 0; }
static int OpenTrack(int idx)   // 1-based; returns 1 = playing, 0 = failed, 2 = still loading in the background (try again)
{
    CloseTrack();
    WCHAR cmd[700];
    if (HasExt(g_tr[idx - 1], L".flac")) {
        wsprintfW(cmd, L"%s%s", g_musicDir, g_tr[idx - 1]);
        if (!FlacCached(cmd)) {
            int sl = 0;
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
static void* g_fontB = 0, *g_fontS = 0, *g_fontH = 0;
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
    // Pirata One (title, tabs, character buttons) is loaded from DMC4_Jukebox\\fonts for this process only; without it those fall back to bold Segoe UI
    int havePirata = 0;
    { WCHAR fp[340]; lstrcpyW(fp, g_dir); lstrcatW(fp, L"DMC4_Jukebox\\fonts\\PirataOne-Regular.ttf");
      if (AddFontResourceExW(fp, 0x10, 0) > 0) { havePirata = 1; Log("font loaded: PirataOne-Regular.ttf"); } else Log("font not found, using Segoe UI for the title and tabs: PirataOne-Regular.ttf"); }
    g_font = CreateFontW(-19, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 4, 0, L"Segoe UI");
    g_fontB = CreateFontW(-24, 0, 0, 0, 700, 0, 0, 0, 1, 0, 0, 4, 0, L"Segoe UI");
    g_fontS = CreateFontW(-15, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 4, 0, L"Segoe UI");
    g_fontH = havePirata ? CreateFontW(-28, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 4, 0, L"Pirata One") : CreateFontW(-24, 0, 0, 0, 700, 0, 0, 0, 1, 0, 0, 4, 0, L"Segoe UI");
    SetBkMode(g_dc, 1); SetTextColor(g_dc, 0xFFFFFF);
    HMODULE gd = LoadLibraryA("gdi32.dll"); if (gd) p_GTE = (BOOL (WINAPI*)(void*, LPCWSTR, int, void*))GetProcAddress(gd, "GetTextExtentPoint32W");
}
static void* GlueFontOf(int font) { return font == 3 ? g_fontH : (font == 1 ? g_fontB : (font == 2 ? g_fontS : g_font)); }
static int GlueTextW(const WCHAR* t, int font)
{
    GlueEnsure(); if (!g_dc || !p_GTE) return lstrlenW(t) * 10;
    SelectObject(g_dc, GlueFontOf(font));
    int sz[2] = { 0, 0 }; p_GTE(g_dc, t, lstrlenW(t), sz); return sz[0];
}
static void GlueText(const WCHAR* t, int font, int w, int h, int align, unsigned char* cov)
{
    GlueEnsure(); memset(cov, 0, w * h); if (!g_dc) return;
    memset(g_dib, 0, TW * 4 * h);
    int tw = GlueTextW(t, font), lh = font == 3 ? 34 : (font == 1 ? 31 : (font == 2 ? 20 : 25));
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
static volatile DWORD g_lastPlay = 0; static DWORD g_holdStart = 0;
static volatile DWORD g_bgmSeen[8], g_bgmNewPtr = 0, g_bgmNewTick = 0; static volatile int g_bgmSeenN = 0; static volatile DWORD g_bgmLastTick = 0; static volatile int g_bgmCur = 0;   // timing: when does a new stock BGM object show up?
static int g_getterHooked = 0;
__attribute__((naked, fastcall)) void GetterTramp(void)
{
    __asm__ volatile("movl 0x48(%ecx), %ecx\n\txorl %eax, %eax\n\tpushl $0xA3FCB5\n\tret");
}
static int __attribute__((fastcall)) GetterHook(void* self)
{
    int cat = *(int*)((char*)self + 0x48);
    int v = ((int (__attribute__((fastcall)) *)(void*))GetterTramp)(self);
    if (cat == 1) { g_bgmLastTick = GetTickCount(); g_bgmCur = v; if ((DWORD)self == g_thmObj && !g_thmLost) { g_thmMode = *(int*)((char*)self + 0x328); g_thmLev = *(int*)((char*)self + 0xa8); g_thmTick = g_bgmLastTick; } if ((DWORD)self == g_earlyObj) g_earlyTick = g_bgmLastTick;   // g_thmMode and g_thmLev are kept by the game's own fade code at 0xA40850
        int f = 0; for (int q = 0; q < 8; q++) if (g_bgmSeen[q] == (DWORD)self) f = 1;
        if (!f) { g_bgmSeen[g_bgmSeenN & 7] = (DWORD)self; g_bgmSeenN++; g_bgmNewPtr = (DWORD)self; g_bgmNewTick = GetTickCount(); } }
    if (cat == 1 && v > g_winMax) g_winMax = v;
    if ((unsigned)cat < 4 && (g_duckCats & (1 << cat)) && g_duckScale < 0.999f) {
        int ex = 0; if (cat == 1) { int sid = (int)*(DWORD*)((char*)self + 0x1C); ex = !(sid == 0xa || InList(g_danteCmb, g_nDanteCmb, sid)) || (DWORD)self == g_jingleObj; }   // only the Nero / Dante regular battle themes are ducked: ambience, menu and clear music keep the game's own fades
        if (!ex) v = (int)((float)v * g_duckScale); }
    if (cat == 1 && (g_isoA || g_isoD)) { int sid = (int)*(DWORD*)((char*)self + 0x1C); if ((g_isoA && !g_galA && sid == 0xa) || (g_isoD && InList(g_danteCmb, g_nDanteCmb, sid) && (DWORD)self == g_combObjD)) v = 0; }
    if (cat == 1 && !g_galA && g_tailUntil && GetTickCount() < g_tailUntil) { int sid = (int)*(DWORD*)((char*)self + 0x1C); if (sid == 0xa || (InList(g_danteCmb, g_nDanteCmb, sid) && (DWORD)self == g_combObjD)) v = 0; }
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
static int CurrentRoom(void); static int InCombat(void); static int PlayerChar(void);
__attribute__((naked, fastcall)) static void PlayTramp(void)
{
    __asm__ volatile("pushl %ecx\n\tmovl 0xE559D8, %eax\n\tpushl $0xA40A66\n\tret");
}
// the sound bank a music object was started from, by the bank's own name ("sound\bgm\battle\battle", "...\id\id", "...\stage\stage"): 0 unknown, 1 battle, 2 general (id), 3 stage, 4 other
static int BankKind(void* self)
{
    DWORD b = *(DWORD*)((char*)self + 0x18); if (b < 0x10000 || IsBadReadPtr((void*)(b + 4), 40)) return 0;
    char s[40]; int n = 0; for (; n < 39; n++) { char c = ((const char*)(b + 4))[n]; if (!c) break; s[n] = c; } s[n] = 0;
    if (n < 10 || s[0] != 's' || s[1] != 'o' || s[2] != 'u' || s[3] != 'n' || s[4] != 'd') return 0;
    for (int i = 0; i + 4 < n; i++) {
        if (s[i] == '\\' && s[i + 1] == 'b' && s[i + 2] == 'a' && s[i + 3] == 't' && s[i + 4] == 't') return 1;
        if (s[i] == '\\' && s[i + 1] == 'i' && s[i + 2] == 'd' && s[i + 3] == '\\') return 2;
        if (s[i] == '\\' && s[i + 1] == 's' && s[i + 2] == 't' && s[i + 3] == 'a' && s[i + 4] == 'g') return 3;
    }
    return 4;
}
static void __attribute__((fastcall)) PlayHook(void* self)
{
    int cat = *(int*)((char*)self + 0x48);
    if (cat == 1) {
        int fF = 0; { int sj = (int)*(DWORD*)((char*)self + 0x1C); int bk = BankKind(self);
            // every music object knows which sound bank it was started from, and each bank numbers its own ids: id a / f is a battle theme only inside the 'battle' bank, while the same number in the general 'id' bank is a jingle
            int idJingle = bk == 2 && InCombat() && !InList(g_menuIds, g_nMenu, sj);   // anything from the general bank starting in the middle of a fight is the end-of-room jingle (success or failure)
            int wrongBank = bk >= 2 && InCombat() && (sj == 0xa || InList(g_danteCmb, g_nDanteCmb, sj));   // a battle-theme number coming from a bank that is not the battle bank
            int guess = bk == 0 && ((!InList(g_menuIds, g_nMenu, sj) && g_thmObj && (DWORD)self != g_thmObj && g_regSeenAt && (int)(g_regSeenAt - g_rawEdge) >= -300 && (int)(GetTickCount() - g_regSeenAt) > 1500 && InCombat() && GamePaused()) || (InList(g_danteCmb, g_nDanteCmb, sj) && PlayerChar() == 0));   // bank name unreadable: fall back to timing
            fF = idJingle || wrongBank || guess;
            if (fF) { g_foreignF = GetTickCount(); g_jingleObj = (DWORD)self; Log("music id %x from the %s bank started in the middle of a fight: the game's own jingle, left alone", sj, bk == 2 ? "general (id)" : bk == 3 ? "stage" : bk == 4 ? "other" : "unknown"); }
            else if ((DWORD)self == g_jingleObj) g_jingleObj = 0; }   // game music objects are reused for other ids later
        { int sid0 = (int)*(DWORD*)((char*)self + 0x1C); int nd = g_dantePl; if (InCombat()) { if (InList(g_danteCmb, g_nDanteCmb, sid0) && !fF) nd = 1; else if (sid0 == 0xa) nd = 0; } if (nd != g_dantePl) { g_dantePl = nd; Log("regular battle theme id %x: playing as %s", sid0, nd ? "Dante" : "Nero"); } }
        { int sd = (int)*(DWORD*)((char*)self + 0x1C); if (InList(g_danteCmb, g_nDanteCmb, sd) && !fF) { if (InCombat()) g_combObjD = (DWORD)self; else if (g_combObjD == (DWORD)self) g_combObjD = 0; } else if (g_combObjD == (DWORD)self) g_combObjD = 0; }
        int room = CurrentRoom(), cmb = InCombat();
        int wantR = RegSel() > 0; int sidR = (int)*(DWORD*)((char*)self + 0x1C); int isReg = (sidR == 0xa || InList(g_danteCmb, g_nDanteCmb, sidR)) && !fF;   // only the Nero / Dante regular battle themes are ever replaced
        if ((DWORD)self == g_earlyObj) g_earlyObj = 0;   // object reused for another start
        if ((DWORD)self == g_thmObj && !(cmb && isReg)) { g_thmLost = 1; g_thmTick = GetTickCount() - 1000; }   // same for the fight's own theme. After 'retry mission' (or a quit) the pre-mission menu's music (id b) often starts on it about 60 ms later: the object is asked for its volume again before the 80 ms check below notices the gap, and our track would take the slow statue fade instead of the cut. Before g_earlyObj is set, so the polling thread's takeover (which clears this) always comes later
        if (!cmb && isReg) { int bk = BankKind(self); if (bk == 1 || (bk == 0 && sidR == 0xa)) { g_earlyId = (DWORD)sidR; g_earlyAt = g_earlyTick = GetTickCount(); g_earlyObj = (DWORD)self; } }   // the theme can also start before the flag (mission 2, room 7: a frame early when the cutscene is skipped, about 3 s early when it plays out); stored before the check below, so whichever thread comes second sees the other
        if (!cmb && isReg && g_rawLast && g_rawEdge && (int)(GetTickCount() - g_rawEdge) < 500) cmb = 1;   // the game's combat flag can read 0 for a frame right as the battle theme starts (mission 2, room 7): the polling thread saw the fight begin a moment ago, so this is still that fight's theme
        int dk = g_preDuck && g_duckMethod == 3 && g_n > 0 && (!g_inCut || (cmb && *(DWORD*)((char*)self + 0x1C) == 0xa)) && !g_noMission && cmb && isReg && wantR;   // a combat-music start with the combat flag up counts as gameplay even in a 'cutscene' room (first fight after the credits)
        { int kp = !cmb && InList(g_keepIds, g_nKeep, (int)*(DWORD*)((char*)self + 0x1C)); if (kp) dk = 0; if (!cmb && *(DWORD*)((char*)self + 0x1C) == 0xa) { dk = 0; if (GetTickCount() - g_lastCmbTick > 2500) g_galA = 1; } /* gallery / history music: never a battle theme */ g_keepActive = kp; if (cmb && (*(DWORD*)((char*)self + 0x1C) == 0xa)) g_tailUntil = 0; }
        if (InList(g_menuIds, g_nMenu, (int)*(DWORD*)((char*)self + 0x1C))) { dk = 0; g_menuMusic = 1; { DWORD mi = *(DWORD*)((char*)self + 0x1C); if (mi == 0x12 || mi == 0xb || mi == 0 || mi == 0xc) g_menuSnap = 1; } }
        if (dk) { float sc = 1.0f - (float)g_duckAmount / 100.0f; if (sc < 0) sc = 0; g_duckScale = sc; }
        if (!(cmb && isReg) && !InList(g_menuIds, g_nMenu, sidR)) { g_otherAt = GetTickCount(); if ((DWORD)self == g_thmObj) g_thmRef = 0; }   // the theme's object now plays something else
        g_lastPlay = GetTickCount(); if (cmb && isReg) { g_earlyObj = 0; g_regSeenAt = g_lastPlay; g_thmRef = 0; g_thmMode = -1; g_thmObj = (DWORD)self; g_thmTick = g_lastPlay; g_thmLost = 0; }
        if (g_playLog < 120) { g_playLog++; Log("BGM Play: obj %lx id %lx/%lx state %d room %d combat %d -> %s (caller %lx)", (DWORD)self, *(DWORD*)((char*)self + 0x1C), *(DWORD*)((char*)self + 0x20), *(int*)((char*)self + 0x10), room, cmb, dk ? "stock muted at once" : "left alone", (DWORD)__builtin_return_address(0)); }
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
static void* (WINAPI *p_LoadCursorW)(void*, const void*) = 0; static void* (WINAPI *p_SetCursor)(void*) = 0; static int (WINAPI *p_ShowCursor)(BOOL) = 0; static BOOL (WINAPI *p_GetCursorInfo)(void*) = 0;
static int g_curBumps = 0; static void* g_arrow = 0;
static void MouseInit(void)
{
    static int done = 0; if (done) return; done = 1;
    HMODULE u = LoadLibraryA("user32.dll"); if (!u) return;
    p_GetCursorPos = (BOOL (WINAPI*)(void*))GetProcAddress(u, "GetCursorPos"); p_ScreenToClient = (BOOL (WINAPI*)(void*, void*))GetProcAddress(u, "ScreenToClient");
    p_GetClientRect = (BOOL (WINAPI*)(void*, void*))GetProcAddress(u, "GetClientRect"); p_SetWLong = (LONG (WINAPI*)(void*, int, LONG))GetProcAddress(u, "SetWindowLongW");
    p_CallWP = (LONG (WINAPI*)(LONG, void*, UINT, UINT, LONG))GetProcAddress(u, "CallWindowProcW");
    p_LoadCursorW = (void* (WINAPI*)(void*, const void*))GetProcAddress(u, "LoadCursorW"); p_SetCursor = (void* (WINAPI*)(void*))GetProcAddress(u, "SetCursor");
    p_ShowCursor = (int (WINAPI*)(BOOL))GetProcAddress(u, "ShowCursor"); p_GetCursorInfo = (BOOL (WINAPI*)(void*))GetProcAddress(u, "GetCursorInfo");
    if (p_LoadCursorW) g_arrow = p_LoadCursorW(0, (const void*)32512);   // IDC_ARROW: the user's own Windows pointer
}
static LONG WINAPI WheelProc(void* h, UINT m, UINT w, LONG l)
{
    if (m == 0x020A && g_menu && g_overPanel) { g_wheel += (short)((w >> 16) & 0xFFFF); return 0; }
    if (m == 0x0020 && g_menu && (l & 0xFFFF) == 1 && g_arrow && p_SetCursor) { p_SetCursor(g_arrow); return 1; }   // WM_SETCURSOR over the client area: keep the Windows arrow while the panel is open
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
static int GameCursorShown(void);
static int SysCursorOn(void)   // makes the real Windows cursor visible while the panel is open; returns 1 when it is showing
{
    if (!p_GetCursorInfo || !p_ShowCursor || !p_SetCursor || !g_arrow) return 0;
    DWORD ci[5] = { 20, 0, 0, 0, 0 };
    if (!p_GetCursorInfo(ci)) return 0;
    for (int k = 0; !(ci[1] & 1) && k < 4 && g_curBumps < 24; k++) { p_ShowCursor(1); g_curBumps++; ci[0] = 20; p_GetCursorInfo(ci); }
    p_SetCursor(g_arrow);
    return (ci[1] & 1) ? 1 : 0;
}
static void SysCursorRelease(void)   // gives the game its own cursor visibility back once the panel is closed
{
    while (g_curBumps > 0 && p_ShowCursor) { p_ShowCursor(0); g_curBumps--; }
}
static void Overlay(void* dev)
{
    if (!g_menu) SysCursorRelease();   // (a redraw copying into the buffer no longer skips the frame: the panel is drawn from the texture as it was, and the new image is uploaded on a later frame)
    if (!g_menu && !g_toastUntil) return;
    if (g_usedW == 0) return;
    if (g_texDev != dev) {
        g_tex = 0; g_texDev = dev;
        long hr = ((long (WINAPI*)(void*, UINT, UINT, UINT, DWORD, DWORD, DWORD, void**, void*))VT(dev, 23))(dev, TW, TH, 1, 0, 21, 1 /*MANAGED*/, &g_tex, 0);
        if (hr || !g_tex) { Log("CreateTexture failed %lx", hr); g_tex = 0; return; }
        g_dirty = 1;
    }
    if (!g_tex) return;
    if (g_dirty && !g_busy) {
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
    static int sysCur = 0, sysHid = 99;   // sysCur: 1 = the Windows cursor is showing (only trusted as hidden after 8 frames in a row, so a one-frame blip does not flash our arrow)
    if (g_menu) { int s = SysCursorOn(); sysHid = s ? 0 : (sysHid < 99 ? sysHid + 1 : 99); int v = sysHid < 8; if (v != sysCur) { sysCur = v; Log("Windows cursor %s", v ? "visible: the panel uses it" : "hidden: the panel draws its own arrow"); } }
    { static int lastGc = -1; int gc = g_menu ? GameCursorShown() : lastGc; if (gc != lastGc) { lastGc = gc; Log("game's own cursor %s", gc ? "showing: the panel draws none and leaves the mouse alone" : "hidden: the panel draws its own"); } }
    { float mx, my; if (g_menu && !sysCur && !GameCursorShown() && MouseBB(&mx, &my)) {   // the mouse cursor (a small arrow stored in the texture's top-right corner)
          float k = sc * 1.4f, cw = 11.0f * k, ch = 17.0f * k, u0 = (float)(TW - 16) / TW, u1 = (float)(TW - 16 + 11) / TW, v1 = 17.0f / TH;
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
    if (p17 < base || p17 >= base + size) return 0;       // not a real d3d9 device (yet)
    void** vt = (void**)vtp; DWORD old;
    g_origPresent = (PresentFn)vt[17];
    VirtualProtect(&vt[17], 4, 0x40, &old); vt[17] = (void*)PresentHook; VirtualProtect(&vt[17], 4, old, &old);
    Log("Present hooked (orig %p)", g_origPresent);
    return 1;
}

// ---------------------------------------------------------------- game objects: class names / player character
// every game object knows its class name
static DWORD ClassOf(DWORD obj)
{
    if (!obj || IsBadReadPtr((void*)obj, 8)) return 0;
    void** vt = *(void***)obj; if (!vt || IsBadReadPtr(vt, 0x14)) return 0;
    return (DWORD)((void* (__attribute__((fastcall)) *)(void*, void*))vt[4])((void*)obj, 0);
}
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

// ---------------------------------------------------------------- main loop
static float g_gain = 0, g_gainTarget = 0; static int g_intro = 0;   // g_intro: slow fade-in only when a track has just been opened
static int   g_origBgm = -1, g_wroteBgm = 0;
static unsigned g_rng = 12345; static int g_nextPick = 0;   // g_nextPick: the next regular track for sequential / shuffle, decided once and kept until it has started (so it can be decoded ahead)
static int Rand(int n) { if (!g_rng) g_rng = 0x9E3779B9u; g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return (int)(((unsigned long long)g_rng * (unsigned)n) >> 32); }
// shuffle = a shuffled bag: every track plays once before any repeats, and a fresh bag never starts with the track that just played
static int g_bag[MAXTR], g_bagN = 0, g_bagPos = 0, g_bagLast = 0;
static int NextShuffle(void)
{
    if (g_bagN != g_n || g_bagPos >= g_bagN) {
        g_bagN = g_n; g_bagPos = 0;
        for (int i = 0; i < g_n; i++) g_bag[i] = i + 1;
        for (int i = g_n - 1; i > 0; i--) { int j = Rand(i + 1), t = g_bag[i]; g_bag[i] = g_bag[j]; g_bag[j] = t; }
        if (g_n > 1 && g_bag[0] == g_bagLast) { int j = 1 + Rand(g_n - 1), t = g_bag[0]; g_bag[0] = g_bag[j]; g_bag[j] = t; }
    }
    g_bagLast = g_bag[g_bagPos]; return g_bag[g_bagPos++];
}

static int ActiveSel(void) { if (g_inCut || g_noMission) return 0; if (!g_regSeenAt || (int)(g_regSeenAt - g_rawEdge) < -300) return 0; /* this fight never started a regular battle theme (unique fight): stay out */ return RegSel(); }
static int HoldStock(DWORD now) { return g_fightOurs && g_n > 0 && RegSel() > 0 && now >= g_failUntil; }   // boss and other special fights, a fight left on the game's own music, or a track that failed to open: nothing of ours to cover for, so never mute
#define JINGLE_FADE_MS 500   // the game's sound request data: the jingles (general bank, ids 10 and f) chain to a 500 ms fade-out of the battle theme
static int ThemeKnown(DWORD now) { return g_thmRef > 0 && (int)(now - g_thmTick) <= 80 && g_thmMode >= 0 && g_thmMode <= 3 && g_thmLev >= 0 && g_thmLev <= 127; }   // the game still runs its battle theme and we can read how loud it is
// The game doesn't always end its battle theme when the combat flag drops. In the first seconds of the theme it can keep it at full volume (measured for 2.4 s), and if the flag comes back the theme simply plays on and is never started again.
// Our track then has to play on too (it used to fade out and leave the rest of the fight silent). If the game does end the theme, it fades it out: over about 0.5 s early in the theme, over about 3.5 s otherwise.
static int CarryOn(DWORD now)   // called when the flag rises, before the new edge is noted
{
    if (!g_open || !g_fightOurs || !g_dropSinceOpen || !g_dropAt || now < g_fastCutUntil) return 0;   // nothing of ours playing, or cut on purpose (pause, retry, new room)
    if (g_earlyObj || ActiveSel() <= 0) return 0;
    if ((int)(g_dropAt - g_regSeenAt) < 0) return 0;   // the game has started its theme again since
    if (g_otherAt && (int)(g_otherAt - g_regSeenAt) >= 0) return 0;   // the game has moved on to other music
    if (ThemeKnown(now)) return g_thmMode != 3 && g_thmLev > 0;   // still running and not being faded out
    return (int)(now - g_regSeenAt) < 3500 && (int)(now - g_thmTick) <= 80;   // level not readable: in the first 3.5 s the game can't have changed its music yet
}
static int PickTrack(int startOfFight)
{
    if (g_n == 0) return 0;
    int sel = ActiveSel(); if (!sel) return 0;
    if (g_mode == 0) return sel;
    if (g_mode == 1) return g_playIdx ? (g_playIdx % g_n) + 1 : sel;
    if (g_nextPick < 1 || g_nextPick > g_n) g_nextPick = NextShuffle();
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
    // area+0x3830 (aGame*, room id at +0x6C) is what this read of, until now. Confirmed via two real repro
    // logs that aGame's room id can get permanently stuck on the previous mission's room after quitting a fight
    // through the pause menu and picking a different mission from the full mission-select screen: it never
    // updates for the rest of that session, which left preload logic keyed on it checking the wrong
    // room forever. area+0x3834 (currentMission*, room number at +0x108) tracks correctly across that same
    // transition in both logs (confirmed: it changed to the new mission's room before combat even started, while
    // aGame's field stayed frozen on the old one) -- matches dmc4_hook's own SDK, which reads currentMission's
    // room number rather than aGame's for exactly this kind of check. Use it as the primary source now.
    DWORD area = RD(0xE552C8); if (!area) return -1;
    DWORD cm = RD(area + 0x3834);
    if (cm && !IsBadReadPtr((void*)cm, 0x110)) {
        int cmRoom = (int)RD(cm + 0x108);
        // Sanity check against the old field: everywhere we've tested, the two agree except for a few seconds
        // right after a menu-clear (where aGame's field is the one known to lag/stick). If they ever disagree
        // outside that window during ordinary play, log it (rate-limited) rather than silently trusting either.
        DWORD ag = RD(area + 0x3830);
        if (ag) { int agRoom = (int)RD(ag + 0x6C); static DWORD lastWarn = 0; DWORD now = GetTickCount();
            if (cmRoom != agRoom && now - g_menuClearedAt > 10000 && now - lastWarn > 5000) {
                lastWarn = now; Log("room source mismatch outside a menu-clear window: currentMission.room=%d vs aGame.room_id=%d (using currentMission)", cmRoom, agRoom);
            } }
        return cmRoom;
    }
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

static int KeyEdge(int vk, int* st) { int d = (GetAsyncKeyState(vk) & 0x8000) != 0; int e = d && !*st; *st = d; return e; }

static DWORD g_selfBase = 0, g_selfSize = 0, g_jukeTid = 0;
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
    case 0: g_mode = (g_mode + 3 + dir) % 3; SaveInt(L"Mode", g_mode); break;
    case 1: g_toast = !g_toast; SaveInt(L"ShowToast", g_toast); break;
    }
}
static void UiSetTab(int t)
{
    g_tab = t; g_cur = t == 0 ? (g_char ? g_selD : g_sel) : 0; g_keepVis = 1; g_top = 0;
}
static void UiSetChar(int c) { g_char = c ? 1 : 0; g_cur = g_char ? g_selD : g_sel; g_keepVis = 1; g_top = 0; }
static void UiChoose(int pos)   // use the track at list position pos
{
    SelectTrackFor(g_char, pos);
    if (g_open) CloseTrack();
}
static void UiClick(int id)
{
    int k = id / 1000, i = id % 1000;
    switch (k) {
    case K_TAB: UiSetTab(i); break;
    case K_ROW: g_cur = i; UiChoose(i); break;
    case K_CHAR: UiSetChar(i); break;
    case K_OPTM: g_optRow = i; OptChange(i, -1); break;
    case K_OPTP: g_optRow = i; OptChange(i, 1); break;
    case K_OPTT: g_optRow = i; OptChange(i, 1); break;
    case K_CLOSE: g_menu = 0; g_hoverId = 0; g_overPanel = 0; break;
    case K_RESCAN: Scan(); break;
    }
}
static DWORD WINAPI JukeThread(LPVOID u)
{
    g_jukeTid = MyTid();
    int kMenu = 0, kPrev = 0, kNext = 0, kUp = 0, kDn = 0, kEnter = 0, kL = 0, kR = 0, kRe = 0, kM = 0, kTab = 0, kLb = 0, kN8 = 0, kN2 = 0, kN4 = 0, kN6 = 0, kN5 = 0;
    DWORD getterNext = 0; DWORD pausedSince = 0; DWORD scanNext = 0; DWORD muteLast = 0; float dpos = 0.0f; DWORD preNext = 0;
    DWORD combatSince = 0, noCombatSince = 0, last = GetTickCount(), uiTick = 0; int combatState = 0, lastCombatRaw = 0, uiDirty = 1;
    g_rng ^= GetTickCount() * 2654435761u ^ (unsigned)__builtin_ia32_rdtsc(); for (int w = 0; w < 16; w++) Rand(2);
    Scan();
    g_cur = g_sel;
    for (;;) {
        g_stage = 1; Sleep(10); g_stage = 2; g_loops++;
        DWORD now = GetTickCount(); g_hb = now;
        if (!g_hooked && now >= g_nextHookTry && now > 4000) { g_hooked = HookPresent(); g_hookTries++; g_nextHookTry = now + 1000; if (!g_hooked && g_hookTries == 40) Log("giving up on overlay hook"); if (g_hookTries > 60) g_hooked = 1; } float dt = (now - last) / 1000.0f; last = now; if (dt > 0.2f) dt = 0.2f;
        int focus = GameFocused(); static DWORD lastNoFocus = 0; if (!focus) lastNoFocus = now; int focusSettled = !lastNoFocus || now - lastNoFocus > 1500;   // the game stops asking for its music volumes while it is in the background; right after alt-tabbing back that is not 'the game destroyed its music'

        // ---- hotkeys (only while the game window is focused)
        if (focus) {
            if (KeyEdge(g_kMenu, &kMenu)) { g_menu = !g_menu; if (!g_menu) { g_hoverId = 0; g_overPanel = 0; } uiDirty = 1; if (g_menu) { Scan(); g_cur = g_tab == 0 ? (g_char ? g_selD : g_sel) : 0; g_keepVis = 1; } }
            if (KeyEdge(g_kNext, &kNext) | KeyEdge(g_kPrev, &kPrev)) {
                int dir = (GetAsyncKeyState(g_kPrev) & 0x8000) ? -1 : 1;
                WCHAR b[200], nm[120]; const WCHAR* who; int cs;
                { int ch = g_dantePl; SelectTrackFor(ch, (ch ? g_selD : g_sel) + dir); cs = ch ? g_selD : g_sel; who = ch ? L"Dante" : L"Nero"; }
                if (cs) ShortName(nm, g_tr[cs - 1], 60); else lstrcpyW(nm, L"game's own music");
                wsprintfW(b, L"\x266A %s: %s", who, nm); Toast(b); uiDirty = 1; if (g_open) CloseTrack();
            }
            if (g_menu) {
                MouseInit(); { void* fw = GetForegroundWindow(); if (fw) { g_gameWnd = fw; WheelHook(fw); } }
                int up = KeyEdge(0x26, &kUp) | KeyEdge(0x68, &kN8), dn = KeyEdge(0x28, &kDn) | KeyEdge(0x62, &kN2);
                int lf = KeyEdge(0x25, &kL) | KeyEdge(0x64, &kN4), rt = KeyEdge(0x27, &kR) | KeyEdge(0x66, &kN6);
                int en = KeyEdge(0x0D, &kEnter) | KeyEdge(0x65, &kN5);
                if (KeyEdge(0x09, &kTab)) { int sh = (GetAsyncKeyState(0x10) & 0x8000) != 0; (void)sh; UiSetTab(g_tab == 0 ? 1 : 0); uiDirty = 1; }
                g_ctx = 0;
                int listView = (g_tab == 0), listN = UiListCount();
                if (listView) {
                    if (up) { g_cur--; if (g_cur < 0) g_cur = listN - 1; g_keepVis = 1; uiDirty = 1; }
                    if (dn) { g_cur++; if (g_cur >= listN) g_cur = 0; g_keepVis = 1; uiDirty = 1; }
                    if (g_tab == 0 && (lf || rt)) { UiSetChar(g_char ? 0 : 1); uiDirty = 1; }
                    if (en) { UiChoose(g_cur); uiDirty = 1; }
                } else {
                    if (up || dn) { g_optRow = (g_optRow + 1) % 2; uiDirty = 1; }
                    if (lf) { OptChange(g_optRow, -1); uiDirty = 1; }
                    if (rt || en) { OptChange(g_optRow, 1); uiDirty = 1; }
                }
                                if (KeyEdge('R', &kRe)) { Scan(); uiDirty = 1; }
                if (KeyEdge('M', &kM)) { g_mode = (g_mode + 1) % 3; SaveInt(L"Mode", g_mode); uiDirty = 1; }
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
                  { int wh = g_wheel; g_wheel = 0; if (wh && over && g_menu && (g_tab == 0)) { g_top -= (wh / 120) * 3; uiDirty = 1; } }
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
        g_rawLast = raw;
        if (raw) { if (!lastCombatRaw) combatSince = now;
            noCombatSince = 0; if (!combatState && now - combatSince >= (DWORD)g_startDelayMs) combatState = 1; }
        else { if (lastCombatRaw) { noCombatSince = now; g_dropAt = now; g_carryAt = 0; if (g_open) g_dropSinceOpen = 1; if (combatState && GamePaused()) { combatState = 0; g_fastCutUntil = now + 600; if (HoldStock(now)) { g_retryHold = now + 3500; g_holdStart = now; Log("combat flag dropped while paused or right after the pause ended: quit / retry / cutscene skip, cutting replacement now (stock combat stays muted while it fades out)"); } else Log("combat flag dropped while paused: no replacement in this fight, the game's music is left alone"); } } if (combatState && !lastCombatRaw && pausedSince && GamePaused() && now - pausedSince >= (DWORD)g_pauseDelayMs && (int)(pausedSince - noCombatSince) < 300) {   // only when the pause began right as the flag dropped (cutscene, quit); a pause that starts later (red seal door cutscene) lets the fight fade out normally
 combatState = 0; if (g_duck && HoldStock(now)) { g_retryHold = now + 3000; g_holdStart = now; }   /* the replacement fades out normally */ Log("combat flag is down and the game paused (cutscene / retry): ending the fight now"); } // BP floors: DMC4Hook buckets many floors under one shared room id, so CurrentRoom() never actually changes
              // between them, but a floor being cleared still isn't itself a room change -- in vanilla DMC4 the music
              // keeps fading out right up until you actually step into the teleport to the next floor, same as an
              // ordinary room change elsewhere, so forcing a hard cut here (as an earlier version of this fix did)
              // was wrong: it cut the old floor's track dead the instant the fight ended, even with no next fight in
              // sight yet. Only shorten the hold here, so combatState (and the normal, gradual fade it drives) ends
              // promptly instead of bridging through a floor change on this same 2.5 s timer meant for other rooms.
              { if (combatState && now - noCombatSince >= (DWORD)g_endHoldMs) combatState = 0; } if (!GameplayReady()) combatState = 0; }
        if (raw && !lastCombatRaw && CarryOn(now)) { g_carryAt = now; Log("combat flag was down for %d ms, %d ms after the battle theme started: the game's theme plays on, so our track does too (it is at %d%%)", (int)(now - g_dropAt), (int)(g_dropAt - g_regSeenAt), (int)(g_gain * 100.0f)); }   // still the same fight: its edge and its state stay as they are
        else if (raw && !lastCombatRaw) { g_carryAt = 0; g_retryHold = 0; g_fightOurs = 0; g_rawEdge = now; g_muteLogged = 0; g_openLogged = 0;
        }
        { DWORD eo = g_earlyObj; if (raw && eo) { int ago = (int)(now - g_earlyAt), idle = (int)(now - g_earlyTick); g_earlyObj = 0;
            if (idle < 1000) { int dn = g_earlyId != 0xa; g_thmRef = 0; g_thmMode = -1; g_thmObj = eo; g_thmTick = now; g_thmLost = 0; if (dn) g_combObjD = eo; g_dantePl = dn; g_regSeenAt = now; Log("regular battle theme id %x started %d ms before the combat flag: it belongs to this fight, replacing it", g_earlyId, ago); }
            else Log("regular battle theme id %x started %d ms before the combat flag but stopped %d ms ago: ignored", g_earlyId, ago, idle); } }   // no limit on how early it started, only that it is still playing; the game's own theme stays audible until the flag rises, so the cutscene is untouched. Without this the isolation silences the game's theme while ActiveSel() keeps our track out: a silent fight
        if (raw && g_rawEdge && now - g_rawEdge < 150 && GameplayReady()) { int pc = PlayerChar(); if (pc >= 0 && now - g_rawEdge >= 30) g_benchOkEdge = g_rawEdge; if (pc >= 0 && pc != g_dantePl) { g_dantePl = pc; Log("player character: %s (from the game's player object)", pc ? "Dante" : "Nero"); preNext = 0; } }   // keep re-checking the player object's class for a short moment right after combat starts (not just once on the edge): the benchmark showcase's own player object, and the suffix in its class name that marks it as the showcase, can take up to roughly 100 ms to become readable after the combat flag itself goes up, so a single check exactly on the edge can still read it too early
        // preNext=0 above and below: force the preload tick to run on the very next loop iteration rather than
        // waiting out its usual 1500 ms cadence. A mission that starts you as a different character than last time
        // (e.g. mission 12 opens as Dante) only gets picked up here, by scanning the live player object, which can
        // land in the very same instant combat starts -- if that happens between two scheduled preload ticks, the
        // fight needs its track up to 1500 ms before the next one was due, showing as "not preloaded, loading in
        // the background" even for an entirely ordinary encounter. Same idea for a fresh room: the regular
        // preload is keyed off things (RegSel) that only make sense once g_curRoom is current.
        lastCombatRaw = raw;
        if (combatState != g_stateCombat) { g_stateCombat = combatState; uiDirty = 1; Log("combat %s", combatState ? "START" : "END"); if (combatState) { if (g_inCut) { g_cutPlay = 1; g_inCut = 0; Log("fight began while the game reports a cutscene room: treating it as gameplay"); } } else { g_cutPlay = 0; } if (combatState && g_mode == 1 && g_playIdx) { /* sequential: next track */ } }

        int rdyNow = GameplayReady();
        g_noMission = g_benchMode;   // benchmark showcase detected from the player object's class name (see PlayerChar); the room-list/struct-flag heuristic this used to rely on turned out to flip mid-benchmark and was dropped
        int paused = GamePaused(); if (!paused) { g_menuMusic = 0; g_menuSnap = 0; }
        int menuNow = g_menuMusic && paused;
        // the mission menu / loading screen (pause value 216 or 215, or 20 -- see below): whatever mission comes next
        // hasn't started yet, so invalidate every per-room/per-encounter guess tied to g_curRoom -- not just when
        // leaving a mission. This used to only fire after credits, so quitting mid-mission
        // back to mission select and then picking a *different* mission, when both missions' opening area happens to
        // read as the same room id (room 0 for mission 1 and mission 20 alike, before each stage's real geometry has
        // finished loading in), never counted as a 'room change' -- so stale state learned from the first mission's
        // fight rode
        // along into the next mission's fight and silently suppressed its replacement track, producing several
        // seconds of dead silence instead of either track.
        // 20 is needed as well: quitting straight out of a fight (rather than backing out through mission
        // select first) can transition through a pre-gameplay screen that reports pause value 20 instead of 216/215
        // -- confirmed from a real log where quitting a fight in room 502 and picking mission 1 straight after
        // never showed a 216/215 reading at all, so a clear on 216/215 alone never fired: g_curRoom stayed
        // stuck at 502 straight into mission 1's Dante fight, which meant the Dante-readiness preload check (keyed
        // off the *current* room) evaluated against the wrong, stale room and never preloaded -- producing a late,
        // partially-ducked track start (an audible pop) instead of a clean one.
        // Guarded on a dedicated latch (g_menuCleared), not on g_curRoom itself: the room-change block a few lines
        // below re-reads CurrentRoom() every tick and, seeing g_curRoom freshly reset to -1, immediately writes the
        // real room id straight back into it within the very same tick -- so checking g_curRoom != -1 here fired
        // this block again on every single tick for as long as the menu/loading screen stayed up (confirmed: 668
        // times in one real log from sitting at mission select), instead of once per visit as intended.
        if ((paused == 216 || paused == 215 || paused == 20) && !combatState) {
            if (!g_menuCleared) {
                g_menuCleared = 1;
                Log("mission menu / loading screen (pause value %d): clearing stale per-room state", paused);
                g_cutPlay = 0; g_curRoom = -1; g_menuClearedAt = now;
            }
        } else g_menuCleared = 0;   // re-arm as soon as we're off that screen, so the next visit clears again
        // the game also reports 'paused' for a moment during events such as a red seal breaking: only treat it as a real pause when it lasts
        if (paused) { if (!pausedSince) pausedSince = now; } else pausedSince = 0;
        int pausedLong = paused && pausedSince && (now - pausedSince >= (DWORD)g_pauseDelayMs);
        // the game only ducks its music (and cuts the bass) in the real pause menu: its master music volume drops (95 -> 47) on that very tick. Inspecting items / other 'paused' states leave the volume alone, so ours must stay untouched there too
        int duckNow; { static int volRef = 0, lastC = -1; static DWORD stableAt = 0; int c = g_bgmCur; if (c != lastC) { lastC = c; stableAt = now; } if (!paused && c > 0 && now - stableAt >= 300) volRef = c; duckNow = pausedLong && volRef > 0 && c * 100 <= volRef * 70; }
        { int rm = CurrentRoom(); if (rm < 65000) g_cutPlay = 0; g_inCut = rm >= 65000 && !g_cutPlay; if (rm != 600 && rm < 65000 && rm != g_curRoom) {
              g_curRoom = rm; g_roomEnter = now; combatState = 0; lastCombatRaw = 0; g_fastCutUntil = now + 600; muteLast = 0; dpos = 0.0f; if (raw) g_ignoreRaw = 1; raw = 0; if (g_open) { g_gain = 0.0f; g_volDirty = 1; CloseTrack(); uiDirty = 1; Log("room change: the game cuts its battle theme dead here, cutting the replacement at once"); }   // new room: the old fight's music ends
              uiDirty = 1; preNext = 0; Log("room %d", rm); } }
        // which character the game is really running (Nero / Dante), read from the player object on a short cadence
        if (now - scanNext >= (DWORD)((raw || combatState) ? 100 : 250)) { scanNext = now; if (GameplayReady()) { int pc = PlayerChar(); if (pc >= 0 && pc != g_dantePl) { g_dantePl = pc; Log("player character: %s (from the game's player object)", pc ? "Dante" : "Nero"); preNext = 0; } } }
        int actSel = ActiveSel(); if (raw && actSel > 0) g_fightOurs = 1;
        { static DWORD lastCmb = 0; if (combatState || raw) { lastCmb = now; g_lastCmbTick = now; g_galA = 0; } int base = g_n > 0 && g_duck && !g_noMission && now >= g_failUntil && lastCmb && now - lastCmb < 20000; g_isoA = base && g_sel > 0 && g_sel <= g_n; g_isoD = base && g_selD > 0 && g_selD <= g_n; }
        { static int pcs = 0; if (pcs && !combatState && (g_open || actSel > 0) && g_duck) g_tailUntil = now + 12000; if (combatState) g_tailUntil = 0; pcs = combatState; }
        // the game starts its battle theme afresh only once the old one has finished fading (same room, second group): if our track is still open but almost silent by then, drop it so the normal open path restarts it from the beginning
        { static DWORD regHandled = 0; if (g_regSeenAt != regHandled) { regHandled = g_regSeenAt; if (g_open && (g_dropSinceOpen || g_gain < 0.2f) && !menuNow) { CloseTrack(); uiDirty = 1; Log("battle theme restarted by the game while our track was still winding down from the last fight: restarting the replacement track"); } } }
        int fightWant = actSel > 0 && combatState;
        { static int lastV = -1; if (g_bgmCur != lastV) { Log("game music volume %d -> %d", lastV, g_bgmCur); lastV = g_bgmCur; } }
        { static int prevP = 0, chk = 0; static DWORD upAt = 0; int cur = g_bgmCur, pz = paused ? 1 : 0;
          if (!pz && !upAt && cur > 0) g_bgmPre = cur;
          if (prevP && !pz) { upAt = now; chk = 0; g_bgmPre = g_gameVol; }   // the slider as it stood in the pause menu (it may have been moved there): what 'back to normal' means after the pause
          if (pz) upAt = 0;
          if (upAt && !chk && now - upAt >= 800) { chk = 1; upAt = 0; Log("pause ended 800 ms ago: game music volume %d (before pause %d)", cur, g_bgmPre);
              if (cur > 0 && g_bgmPre > 0 && cur * 100 <= g_bgmPre * 70) { g_leaving = 1; Log("game music still turned down after the pause: leaving the mission (retry / quit), cutting replacement"); } }
          if (g_leaving && g_bgmPre > 0 && cur * 100 >= g_bgmPre * 90) { g_leaving = 0; Log("game music back to normal"); }
          if (g_leaving && !raw && !combatState) g_leaving = 0;
          prevP = pz; }
        // vanilla cuts the battle theme dead the moment the game tears it down (stepping into a Bloody Palace teleport): when the stock theme object stops being polled after the fight flag dropped, ours goes too
        if (g_carryAt && raw && now - g_carryAt < 500 && !menuNow && ThemeKnown(now) && g_thmMode == 3) { g_carryAt = 0; g_rawEdge = now; g_fightOurs = 0; actSel = ActiveSel(); fightWant = actSel > 0 && combatState; Log("the game fades its battle theme out after all: our track fades out too"); }   // the flag was back before the game had reacted to the drop
        if (g_carryAt && raw && (int)(now - g_thmTick) > 250) { Log("the game's battle theme stopped %d ms after the drop although the fight goes on", (int)(now - g_dropAt)); g_carryAt = 0; }
        int thmGone = 0; { static int thmLogged = 0; if (g_open && focusSettled && g_thmObj && !raw && noCombatSince && (int)(now - g_thmTick) > 80) { thmGone = 1; if (!thmLogged) { thmLogged = 1; g_gain = 0.0f; g_volDirty = 1; Log("%s %d ms after the flag dropped: cutting the replacement like the game does", g_thmLost ? "the game started other music in place of its battle theme" : "stock battle theme stopped being polled", (int)(now - noCombatSince)); } } else thmLogged = 0; }
        int jingleGone = g_foreignF && (int)(g_foreignF - g_rawEdge) >= 0;   // the end-of-room jingle started after this fight began: our fight track must give way to it
        static float jingleFrom = 1.0f; { static DWORD jl = 0; if (jingleGone && g_foreignF != jl) { jl = g_foreignF; if (g_open) { jingleFrom = g_gain; Log("secret-mission jingle: fading the replacement out over %d ms like the game's own battle theme", JINGLE_FADE_MS); } } }
        int otherGone = thmGone || g_leaving || (g_getterHooked && g_bgmLastTick && focusSettled && (now - g_bgmLastTick) > 250), bgmGone = otherGone || jingleGone;   // the game destroyed its own music (quit to menu, loading): ours must go too
        int want = (fightWant && !bgmGone) && g_n > 0 && focus;
        int hold = fightWant && !focus;   // keep track, but pause it
        if (raw && !paused && g_thmMode == 0 && g_thmLev > 0 && g_thmLev <= 127 && (int)(now - g_thmTick) <= 80) g_thmRef = g_thmLev;
        // the flag is down: our track is as loud as the game's own theme, which holds its level until the game fades it out
        int follow = g_open && !want && !raw && noCombatSince && g_dropSinceOpen && focus && !menuNow && !g_inCut && !bgmGone && rdyNow && now >= g_fastCutUntil && !(g_retryHold && now < g_retryHold) && ThemeKnown(now);
        { static DWORD fdLogged = 0; if (follow && g_thmMode == 3 && fdLogged != g_dropAt) { fdLogged = g_dropAt; Log("the game began to fade its battle theme %d ms after the flag dropped: our track follows it", (int)(now - g_dropAt)); } }

        if (want) {
            int benchWait = g_rawEdge && (now - g_rawEdge < 50 || (g_benchOkEdge != g_rawEdge && now - g_rawEdge < 150));   // right after a fresh combat edge, give the continuous post-edge PlayerChar() check above a moment to see the benchmark showcase's player object (and the suffix on its class name) before the fight's first track is committed to opening, so a brief blip can't slip through before the showcase is recognised
            int scanWait = benchWait;
            if (!g_open && raw && !scanWait) {   // a closed track is only (re)started by a real combat flag, never by the 'fight still on' wait after the flag dropped (quit / cutscene skip)
                int idx = PickTrack(1); int openRes = 0;
                if (now < g_failUntil) { }
                else if (idx > 0 && idx <= g_n && (openRes = OpenTrack(idx)) == 1) { g_intro = 1; if (!g_openLogged && g_rawEdge) { g_openLogged = 1; Log("timing: replacement track started %d ms after combat flag", (int)(now - g_rawEdge)); } if (idx == g_nextPick) g_nextPick = 0; Log("track pick: opened %d, selected %d, mode %d, dante %d", idx, actSel, g_mode, g_dantePl); WCHAR b[200], nm[120]; ShortName(nm, g_tr[idx - 1], 60); wsprintfW(b, L"\x266A %s", nm); Toast(b); uiDirty = 1; }
                else if (openRes == 2) { }
                else if (idx > 0) { g_failUntil = now + 4000; }
            } else if (g_mciPaused) { if (g_isFlac) waveOutRestart(g_hwo); else mciSendStringW(L"resume jbtrk", 0, 0, 0); g_mciPaused = 0; }
            { float tg = 1.0f; if (!raw && combatState && noCombatSince && g_fadeOutMs > 0) { tg = 1.0f - (float)(now - noCombatSince) / (float)g_fadeOutMs; if (tg < 0) tg = 0; }   // after the combat flag drops, fade out linearly like the game's own music does
              g_gainTarget = menuNow ? 0.0f : (duckNow ? (tg < (float)g_pauseVol / 100.0f ? tg : (float)g_pauseVol / 100.0f) : tg); }   // pause menu: subdued like the game's own music
            if (g_open && MciMode() == 0) {                 // track finished
                if (g_mode == 0) { if (g_isFlac) FlacRestart(); else mciSendStringW(L"play jbtrk from 0", 0, 0, 0); }
                else { int nx = PickTrack(0); if (nx > 0 && OpenTrack(nx) == 1) { g_volDirty = 1; if (nx == g_nextPick) g_nextPick = 0; } }
            }
        } else if (g_open) {
            if (hold) { if (!g_mciPaused) { if (g_isFlac) waveOutPause(g_hwo); else mciSendStringW(L"pause jbtrk", 0, 0, 0); g_mciPaused = 1; } g_gainTarget = 1; }
            else { g_gainTarget = 0; if (follow) { int ref = g_thmRef; float lv = ref > 0 ? (float)g_thmLev / (float)ref : 0.0f; if (lv > 1.0f) lv = 1.0f; g_gainTarget = duckNow ? lv * (float)g_pauseVol / 100.0f : lv; } }
        }
        g_stage = 4;
        // ---- fades
        float rateUp = g_intro ? (g_fadeInMs > 0 ? dt * 1000.0f / (float)g_fadeInMs : 1.0f) : dt / 0.12f, rateDn = g_fadeOutMs > 0 ? dt * 1000.0f / (float)g_fadeOutMs : 1.0f;
        if (g_gainTarget > 0.001f) rateDn = dt / 0.15f;   // quick dip when pausing
        static int leftMenu = 0; static DWORD menuSince = 0; static int prevMenu = 0;
        if (menuNow && !prevMenu) menuSince = now; prevMenu = menuNow;
        if (menuNow) leftMenu = 1; else if (!g_open || g_gain >= g_gainTarget - 0.001f) leftMenu = 0;
        if (menuNow && g_gainTarget <= 0.001f) rateDn = (now - menuSince < (DWORD)g_menuHoldMs) ? 0.0f : dt * 1000.0f / (float)g_menuFadeMs;   // statue / shop music takes over a paused fight: like the game's own battle theme, our track fades out (after an optional hold)
        if (leftMenu && !menuNow) rateUp = dt * 1000.0f / (float)g_menuInMs;   // menu closed: the game's battle theme fades back in slowly, so does ours
        { static int prevPL = 0; if (duckNow != prevPL) { prevPL = duckNow; if (g_open && g_isFlac && !g_mciPaused && !menuNow && !leftMenu) { g_gain = g_gainTarget; g_volDirty = 1; g_reqFlush = 1; } }   // the game's own pause ducking is instant (one step down, one step back up): so is ours
          static int prevSlow = 0, prevWant = 0, eqFollow = 0, eqFull = 0, eqFade = 0; static DWORD eqAt = 0; int slow = TimeSlow(), want = slow || (duckNow && g_pauseHz > 0 && !menuNow), old = 0, qt = 0, qr = 0; float qh = 0, qd = 0;
          if (slow != prevSlow) { prevSlow = slow; Log("time slow %s%s", slow ? "started" : "ended", g_open && g_isFlac ? "" : ": no replacement playing"); }
          if (want != prevWant) { prevWant = want; eqAt = now; eqFull = eqFade = 0; }
          if (want || eqFollow) {
              int ok = EqLive(&qt, &qr, &qh, &qd), young = now - eqAt < 100;   // young: the volume / time slow flag and the filter are not switched at exactly the same moment
              if (ok && qt == 2 && (want || young || (eqFollow && paused && !menuNow))) { eqFollow = 1; g_eqHz = qh; g_eqDb = 0; g_eqMode = 1; if (want && !qr && !eqFull) { eqFull = 1; Log("%s: the game's bass cut is fully in, %d Hz after %d ms, ours follows it", slow ? "time slow" : "pause menu", (int)qh, (int)(now - eqAt)); } }
              else if ((!want || young) && eqFollow && ok && qt == 1 && qr) { eqFade = 1; g_eqHz = qh; g_eqDb = qd; g_eqMode = 2; }
              else { if (want && !young) { if (g_open && g_fxTarget < 0.5f) Log("the game's filter can't be read (%d, type %d): using the fixed bass cut", ok, qt); old = 1; } if (eqFollow && !want) Log("bass cut gone %d ms after the end%s", (int)(now - eqAt), eqFade ? "" : " (no fade seen)"); eqFollow = 0; g_eqMode = 0; }
          }
          g_fxTarget = (old && g_pauseHz > 0 && g_open && !menuNow) ? 1.0f : 0.0f; }
        if (g_inCut || now < g_fastCutUntil) rateDn = dt / 0.2f;                 // cutscene: stop quickly
        if (!rdyNow || bgmGone) rateDn = dt / 0.08f;                 // left the game (quit to menu): stop at once
        if (jingleGone && !otherGone && rdyNow && !g_inCut && now >= g_fastCutUntil) rateDn = dt * 1000.0f / (float)JINGLE_FADE_MS * (jingleFrom > 0.0f ? jingleFrom : 1.0f);   // the jingle takes over: linear fade from the level we had
        float prev = g_gain;
        if (g_gain < g_gainTarget) { g_gain += rateUp; if (g_gain > g_gainTarget) g_gain = g_gainTarget; }
        else if (g_gain > g_gainTarget) { g_gain -= rateDn; if (g_gain < g_gainTarget) g_gain = g_gainTarget; }
        if (g_gain >= g_gainTarget || !g_open) g_intro = 0;
        { static int lastC = -1; static DWORD stableAt = 0; int c = g_bgmCur; if (c != lastC) { lastC = c; stableAt = now; }   // follow the in-game music slider live (also inside the pause / options menu, where the game halves its music: the slider is twice the value it reports); a reading must hold for 40 ms so the one-tick stale value around a pause / unpause is ignored
          if ((!paused || duckNow) && focus && now - stableAt >= 40) { int w = duckNow ? c * 2 : c; if (w > 127) w = 127; int dw = w - g_gameVol; if (dw < 0) dw = -dw; if (dw >= 2 || (w == 0 && g_gameVol != 0)) { g_gameVol = w; g_volDirty = 1; Log("game music volume setting seen as %d", w); } } }
        if (g_open && !g_mciPaused && (g_gain != prev || g_volDirty)) { MciVol((int)(g_gain * 1000.0f * (float)g_gameVol / 127.0f)); g_volDirty = 0; }
        if (g_open && g_gainTarget == 0 && g_gain <= 0.001f && !menuNow) { CloseTrack(); uiDirty = 1; }

        if (g_open && g_isFlac) { if (g_reqFlush) { g_reqFlush = 0; FlacRequeue(); } else FlacPump(); }
        int active = g_open && !g_mciPaused;
        if (active != g_stateActive) { g_stateActive = active; uiDirty = 1; }
        // the fight just ended and our track is fading out: let the game's ambient music in right away, like the stock game does (its combat theme stays silent through the isolation hook)
        int endFade = g_open && !raw && noCombatSince && (int)(now - noCombatSince) >= 0 && (follow || now - noCombatSince < (DWORD)g_fadeOutMs) && !GamePaused() && !(g_retryHold && now < g_retryHold) && !g_inCut && focus;
        int muteStock = ((g_retryHold && now < g_retryHold && g_duck && !g_leaving) || (actSel > 0 && g_n > 0 && (raw || (combatState && !endFade)) && focus && now >= g_failUntil) || ((g_open && !g_mciPaused) && !hold && !endFade));   // stock music stays muted in the pause menu (replacement itself is paused)
        if (muteStock) { muteLast = now; dpos = 1.0f; }
        else if (g_inCut || endFade || now - muteLast >= (DWORD)g_unmuteDelayMs) { dpos -= (g_inCut ? dt / 0.3f : endFade ? dt / 0.25f : (g_unmuteFadeMs > 0 ? dt * 1000.0f / (float)g_unmuteFadeMs : 1.0f)); if (dpos < 0) dpos = 0; }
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
            int t0 = RegSel(); if (g_n > 0) { if (g_mode == 2) { if (g_nextPick < 1 || g_nextPick > g_n) g_nextPick = NextShuffle(); t0 = g_nextPick; } else if (g_mode == 1 && g_playIdx) t0 = (g_playIdx % g_n) + 1; }   // sequential / shuffle: decode the track that will really play next, decided ahead of time (PickTrack() only answers once a fight has started, so the very first fight of a session or mission was never ready)
            pp[0] = 0; if (t0 > 0 && t0 <= g_n && HasExt(g_tr[t0 - 1], L".flac")) { lstrcpyW(pp, g_musicDir); lstrcatW(pp, g_tr[t0 - 1]); }
            // Character flipped: the track slot 0 now needs is already decoded in slot 1 -> swap the slots, so the clear of slot 1 below does not throw the only copy away.
            if (pp[0] && g_fc[0].state != 1 && g_fc[1].state == 2 && !lstrcmpiW(g_fc[1].path, pp) && !(g_fc[0].state == 2 && !lstrcmpiW(g_fc[0].path, pp))) { FCache tmp = g_fc[0]; g_fc[0] = g_fc[1]; g_fc[1] = tmp; }
            Preload(0, pp);
            // Slot 1: the OTHER character's regular track (Nero <-> Dante), kept warm unconditionally, which could otherwise
            // be sitting empty right when it mattered: a mission that opens as the other character (e.g. mission 12 opens
            // as Dante) only reveals that via scanning the live player object, which can land in the very same instant
            // combat starts -- by then there's no time left to decode from scratch, and the confirmed fix for *that*
            // (kicking the preload tick immediately on detection instead of waiting out its 1500 ms cadence) still
            // wasn't enough on its own: the file itself can take the better part of a second to decode, which can be
            // more lead time than there is between a brand-new room loading and its first fight starting. Keeping this
            // track decoded continuously whenever idle, independent of room state, removes the race entirely.
            { int os = g_dantePl ? g_sel : g_selD; pp[0] = 0; if (os > 0 && os <= g_n && os != RegSel() && HasExt(g_tr[os - 1], L".flac")) { lstrcpyW(pp, g_musicDir); lstrcatW(pp, g_tr[os - 1]); } Preload(1, pp); } }
        { static DWORD stN = 0; static int stLast = -1; int sig = (actSel << 8) | (combatState << 7) | (g_open << 5) | (pausedLong << 4) | (paused << 3) | (focus << 2) | (now < g_failUntil);
          if (combatState && (sig != stLast || now - stN >= 5000)) { stLast = sig; stN = now; Log("state: actSel=%d combat=%d open=%d paused=%d pausedLong=%d focus=%d n=%d fail=%d", actSel, combatState, g_open, paused, pausedLong, focus, g_n, now < g_failUntil); } }

        { static DWORD hb = 0; if (now - hb >= 30000) { hb = now; Log("alive: room=%d ready=%d raw=%d combat=%d inCut=%d noMission=%d benchMode=%d sel=%d paused=%d focus=%d bgmVol=%d", g_curRoom, rdyNow, raw, combatState, g_inCut, g_noMission, g_benchMode, g_sel, paused, focus, g_bgmCur); } }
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

// ---- keeps the game from reacting to the keyboard / mouse while the panel is open.
// The game reads both through DirectInput8; we wrap its DirectInput8Create (import table), then CreateDevice, then each device's GetDeviceState / GetDeviceData,
// and hand back "nothing pressed, nothing moved" while g_menu is set. The panel itself reads keys and the cursor another way, so it is unaffected.
// The keyboard and the mouse device have different vtables, so every new one is patched on its own (up to 8).
typedef long (WINAPI *DI8CreateFn)(void*, DWORD, const void*, void**, void*);
typedef long (WINAPI *DICreateDevFn)(void*, const void*, void**, void*);
typedef long (WINAPI *DIGetStateFn)(void*, DWORD, void*);
typedef long (WINAPI *DIGetDataFn)(void*, DWORD, void*, DWORD*, DWORD);
static DI8CreateFn o_DI8Create; static DICreateDevFn o_DICreateDev;
struct DiVt { void** vt; DIGetStateFn getState; DIGetDataFn getData; int kind; };   // kind: 1 keyboard, 2 mouse, 3 both (shared vtable)
static struct DiVt g_diVts[8]; static int g_nDiVts = 0; static int g_diDirPatched = 0;
static struct DiVt* DiFind(void* self) { void** vt = *(void***)self; for (int i = 0; i < g_nDiVts; i++) if (g_diVts[i].vt == vt) return &g_diVts[i]; return 0; }
// The game keeps a pointer to its mouse object at 0xE559DC (original Steam DX9 exe); byte +0x90 says whether the game is showing its own cursor
// (title screen, menus). While it does, that cursor follows the real mouse: the panel then draws no arrow of its own and leaves the mouse alone.
static int GameCursorShown(void)
{
    static int ok = -1;
    if (ok < 0) { char* b = (char*)GetModuleHandleA(0); ok = 0; if (b && (DWORD)b == 0x400000) { char* pe = b + *(DWORD*)(b + 0x3C); if (0xE559DC + 4 <= *(DWORD*)(pe + 0x50)) ok = 1; } }
    if (!ok) return 0;
    char* m = *(char**)0xE559DC; if ((DWORD)m < 0x10000) return 0;
    return m[0x90] != 0;
}
static long WINAPI Hook_DIGetState(void* self, DWORD cb, void* data)
{
    struct DiVt* d = DiFind(self); if (!d) return 0x80004005;
    long hr = d->getState(self, cb, data);
    if (g_menu && g_blockIn && hr == 0 && data && (cb == 256 || ((cb == 16 || cb == 20) && !GameCursorShown()))) memset(data, 0, cb);   // keyboard / mouse state only; the mouse is left alone while the game's own cursor is showing
    return hr;
}
static long WINAPI Hook_DIGetData(void* self, DWORD cbObj, void* rgdod, DWORD* inOut, DWORD flags)
{
    struct DiVt* d = DiFind(self); if (!d) return 0x80004005;
    long hr = d->getData(self, cbObj, rgdod, inOut, flags);
    if (g_menu && g_blockIn && hr >= 0 && rgdod && inOut && (d->kind != 2 || !GameCursorShown())) *inOut = 0;   // the queued events were consumed, report none
    return hr;
}
static long WINAPI Hook_DICreateDev(void* self, const void* guid, void** pp, void* outer)
{
    long hr = o_DICreateDev(self, guid, pp, outer);
    if (hr == 0 && pp && *pp) {
        void** vt = *(void***)*pp;
        DWORD g1 = guid ? *(const DWORD*)guid : 0; int kind = (g1 == 0x6F1D2B61) ? 1 : (g1 == 0x6F1D2B60 || g1 == 0x6F1D2B80 || g1 == 0x6F1D2B81) ? 2 : 0;   // GUID_SysKeyboard / GUID_SysMouse (gamepads are left alone)
        struct DiVt* ex = kind ? DiFind(*pp) : 0;
        if (ex && ex->kind != kind) ex->kind = 3;
        if (kind && !ex && g_nDiVts < 8) {
            struct DiVt* d = &g_diVts[g_nDiVts]; DWORD old;
            d->vt = vt; d->getState = (DIGetStateFn)vt[9]; d->getData = (DIGetDataFn)vt[10]; d->kind = kind; g_nDiVts++;
            VirtualProtect(&vt[9], 8, 0x40, &old); vt[9] = (void*)Hook_DIGetState; vt[10] = (void*)Hook_DIGetData; VirtualProtect(&vt[9], 8, old, &old);
            Log("DirectInput %s hooked (input is blocked while the panel is open)", kind == 1 ? "keyboard" : "mouse");
        }
    }
    return hr;
}
static long WINAPI Hook_DI8Create(void* hi, DWORD ver, const void* riid, void** pp, void* outer)
{
    long hr = o_DI8Create(hi, ver, riid, pp, outer);
    if (hr == 0 && pp && *pp && !g_diDirPatched) {
        void** vt = *(void***)*pp; DWORD old; o_DICreateDev = (DICreateDevFn)vt[3];
        VirtualProtect(&vt[3], 4, 0x40, &old); vt[3] = (void*)Hook_DICreateDev; VirtualProtect(&vt[3], 4, old, &old);
        g_diDirPatched = 1;
    }
    return hr;
}
static int NameEqI(const char* a, const char* b) { for (;; a++, b++) { char x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; if (!x) return 1; } }
static void InstallInputHook(void)   // swap the game exe's DirectInput8Create import for ours
{
    if (!g_blockIn) return;
    char* base = (char*)GetModuleHandleA(0); if (!base) return;
    char* pe = base + *(DWORD*)(base + 0x3C); DWORD impRva = *(DWORD*)(pe + 0x80); if (!impRva) return;
    for (DWORD* d = (DWORD*)(base + impRva); d[3]; d += 5) {   // IMAGE_IMPORT_DESCRIPTOR: OriginalFirstThunk, TimeDateStamp, ForwarderChain, Name, FirstThunk
        if (!NameEqI(base + d[3], "dinput8.dll")) continue;
        DWORD* oft = (DWORD*)(base + (d[0] ? d[0] : d[4])); DWORD* ft = (DWORD*)(base + d[4]);
        for (int i = 0; oft[i]; i++) {
            if (oft[i] & 0x80000000) continue;
            if (!NameEqI(base + oft[i] + 2, "DirectInput8Create")) continue;
            DWORD old; VirtualProtect(&ft[i], 4, 0x40, &old); o_DI8Create = (DI8CreateFn)ft[i]; ft[i] = (DWORD)Hook_DI8Create; VirtualProtect(&ft[i], 4, old, &old);
            Log("DirectInput8Create import hooked"); return;
        }
    }
    Log("DirectInput8Create import not found: game input is not blocked while the panel is open");
}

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
        LoadCfg(); InstallInputHook();
        Log("=== DMC4 Jukebox started (real dsound %s) ===", real ? "ok" : "MISSING");
        g_jukeH = CreateThread(0, 0, JukeThread, 0, 0, 0); CreateThread(0, 0, WatchThread, 0, 0, 0);
    }
    else if (reason == 0) { Log("DETACH: the proxy DLL is being unloaded (process exit: %d)", r ? 1 : 0); g_duckScale = 1.0f; if (g_duckMethod == 1) DsDuck(0.0f); else if (g_duckMethod == 2) ApplyDuck(0.0f); CloseTrack(); }
    return 1;
}
