// ui.h - the F9 panel: drawing primitives, layout, hit zones. Included by jukebox.c (and by a host-side layout test).
// Needs from the including file: WCHAR, DWORD, TW, TH, g_pix[], g_work[], g_usedW/H, g_dirty, g_busy, the jukebox state
// (g_tr, g_n, g_sel, g_selB, g_bossOn, g_boss[], ...), and two glue functions:
//   GlueText(text, font, w, h, align, cov)  : draws the text into cov[w*h] (0..255 coverage)
//   GlueTextW(text, font)                   : width of the text in pixels
#define PW 1000
#define PH 488
#define ARGB(a,r,g,b) (((unsigned)(a) << 24) | ((unsigned)(r) << 16) | ((unsigned)(g) << 8) | (unsigned)(b))
#define F_NORM 0
#define F_BOLD 1
#define F_SMALL 2

typedef struct { int x, y, w, h, id; } Hit;
static Hit g_hit[128]; static int g_nHit = 0;
static int g_hoverId = 0, g_top = 0, g_keepVis = 1;
static int g_uiRows = 8, g_uiTotal = 0, g_barX = 0, g_barY = 0, g_barH = 0, g_barOn = 0;
static unsigned char g_cov[PW * 40];

enum { K_TAB = 1, K_ROW = 2, K_PREV = 3, K_BOSS = 4, K_BACK = 5, K_OPTM = 6, K_OPTP = 7, K_OPTT = 8, K_CLOSE = 9, K_BOSSSW = 10, K_RESCAN = 11, K_BAR = 12, K_CHAR = 13 };
#define HID(k, i) ((k) * 1000 + (i))

static void UiPut(int x, int y, unsigned s)
{
    if (x < 0 || y < 0 || x >= TW || y >= TH) return;
    unsigned* d = &g_work[y * TW + x]; unsigned sa = s >> 24; if (!sa) return;
    if (sa == 255) { *d = s; return; }
    unsigned da = *d >> 24; if (!da) { *d = s; return; }
    unsigned oa = sa + da * (255 - sa) / 255;
    unsigned sr = (s >> 16) & 255, sg = (s >> 8) & 255, sb = s & 255, dr = (*d >> 16) & 255, dg = (*d >> 8) & 255, db = *d & 255;
    unsigned k = da * (255 - sa) / 255;
    unsigned r = (sr * sa + dr * k) / oa, g = (sg * sa + dg * k) / oa, b = (sb * sa + db * k) / oa;
    *d = (oa << 24) | (r << 16) | (g << 8) | b;
}
static void UiFill(int x, int y, int w, int h, unsigned argb) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) UiPut(x + i, y + j, argb); }
// rounded rectangle (r = corner radius); corners are anti-aliased with 4 sub-samples
static void UiRound(int x, int y, int w, int h, int r, unsigned argb)
{
    unsigned a0 = argb >> 24;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        int cx = i < r ? r : (i >= w - r ? w - r - 1 : -1), cy = j < r ? r : (j >= h - r ? h - r - 1 : -1);
        if (cx < 0 || cy < 0) { UiPut(x + i, y + j, argb); continue; }
        int in = 0;
        for (int s = 0; s < 4; s++) {
            float px = (float)i + ((s & 1) ? 0.75f : 0.25f), py = (float)j + ((s & 2) ? 0.75f : 0.25f);
            float ox = (i < r) ? (float)r : (float)(w - r), oy = (j < r) ? (float)r : (float)(h - r);
            float dx = px - ox, dy = py - oy; if (dx * dx + dy * dy <= (float)(r * r)) in++;
        }
        if (in) UiPut(x + i, y + j, (argb & 0x00FFFFFFu) | ((a0 * (unsigned)in / 4) << 24));
    }
}
static void UiDisc(int cx, int cy, int r, unsigned argb)   // filled circle centred on pixel (cx, cy)
{
    unsigned a0 = argb >> 24;
    for (int j = -r - 1; j <= r + 1; j++) for (int i = -r - 1; i <= r + 1; i++) {
        int in = 0;
        for (int s = 0; s < 4; s++) { float dx = (float)i + ((s & 1) ? 0.25f : -0.25f), dy = (float)j + ((s & 2) ? 0.25f : -0.25f); if (dx * dx + dy * dy <= (float)(r * r)) in++; }
        if (in) UiPut(cx + i, cy + j, (argb & 0x00FFFFFFu) | ((a0 * (unsigned)in / 4) << 24));
    }
}
static void UiRing(int cx, int cy, int r, unsigned argb)   // 2 px wide ring
{
    unsigned a0 = argb >> 24;
    for (int j = -r - 1; j <= r + 1; j++) for (int i = -r - 1; i <= r + 1; i++) {
        int in = 0;
        for (int s = 0; s < 4; s++) { float dx = (float)i + ((s & 1) ? 0.25f : -0.25f), dy = (float)j + ((s & 2) ? 0.25f : -0.25f), d2 = dx * dx + dy * dy; if (d2 <= (float)(r * r) && d2 >= (float)((r - 2) * (r - 2))) in++; }
        if (in) UiPut(cx + i, cy + j, (argb & 0x00FFFFFFu) | ((a0 * (unsigned)in / 4) << 24));
    }
}
// text: align 0 left, 1 centre, 2 right; the box is x,y,w,h and the text is centred vertically in it
static void UiText(int x, int y, int w, int h, const WCHAR* t, DWORD rgb, int align, int font)
{
    if (!t[0] || w <= 0 || h <= 0 || w > PW || h > 40) return;
#ifdef UI_TEXT_TRACE
    UI_TEXT_TRACE(x, y, w, h, t, rgb, align, font);
#endif
    GlueText(t, font, w, h, align, g_cov);
    unsigned r = rgb & 255, g = (rgb >> 8) & 255, b = (rgb >> 16) & 255;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { unsigned c = g_cov[j * w + i]; if (c) UiPut(x + i, y + j, (c << 24) | (r << 16) | (g << 8) | b); }
}
static void UiHitAdd(int x, int y, int w, int h, int id) { if (g_nHit < 128) { Hit q = { x, y, w, h, id }; g_hit[g_nHit++] = q; } }
static void UiPlayIcon(int x, int y, int s, unsigned argb) { for (int k = 0; k < s; k++) { int half = k < s / 2 ? k : s - 1 - k; UiFill(x, y + k, 1 + half * 2 * 1, 1, argb); } }

static const char* g_curSprite[] = {
    "X          ", "XX         ", "X.X        ", "X..X       ", "X...X      ", "X....X     ", "X.....X    ", "X......X   ", "X.......X  ", "X........X ",
    "X.....XXXXX", "X..X..X    ", "X.X X..X   ", "XX  X..X   ", "X    X..X  ", "     X..X  ", "      XX   " };
static void UiCursorSprite(void)   // the mouse cursor lives in the texture too (top-right corner); the overlay draws it where the mouse is
{
    for (int j = 0; j < 17; j++) for (int i = 0; i < 11; i++) { char c = g_curSprite[j][i]; if (c == 'X') g_work[j * TW + (TW - 32) + i] = ARGB(255, 0, 0, 0); else if (c == '.') g_work[j * TW + (TW - 32) + i] = ARGB(255, 255, 255, 255); }
}

static int g_curBossName(WCHAR* out);   // forward (defined below)
static int g_curBossName(WCHAR* out) { out[0] = 0; if (g_curBoss >= 0 && g_curBoss < g_nBossEnt) { lstrcpyW(out, g_boss[g_curBoss].name); return 1; } return 0; }

static void ListName(int pos, WCHAR* out) { if (pos == 0) lstrcpyW(out, L"The game's own music"); else ShortName(out, g_tr[pos - 1], 62); }
static int ListTrackOf(int pos) { return pos; }
static int ListSelPos(void) { if (g_tab == 0) return g_char ? g_selD : g_sel; return g_bossRow >= 0 ? g_boss[g_bossRow].sel : 0; }
static int UiListCount(void) { return g_n + 1; }

static void UiSwitch(int x, int y, int on, int hover)
{
    UiRound(x, y, 50, 24, 12, on ? ARGB(255, 70, 140, 255) : (hover ? ARGB(255, 90, 96, 116) : ARGB(255, 66, 72, 92)));
    UiDisc(on ? x + 38 : x + 12, y + 12, 9, ARGB(255, 245, 247, 250));
}
static void UiStepper(int x, int y, int row, const WCHAR* val, int minusOnly)
{
    int hm = g_hoverId == HID(K_OPTM, row), hp = g_hoverId == HID(K_OPTP, row);
    UiRound(x, y, 34, 28, 8, hm ? ARGB(255, 74, 84, 118) : ARGB(255, 46, 52, 74)); UiText(x, y, 34, 28, L"\x2212", RGB_(235, 237, 245), 1, F_NORM); UiHitAdd(x, y, 34, 28, HID(K_OPTM, row));
    UiText(x + 38, y, 130, 28, val, RGB_(255, 255, 255), 1, F_NORM);
    UiRound(x + 172, y, 34, 28, 8, hp ? ARGB(255, 74, 84, 118) : ARGB(255, 46, 52, 74)); UiText(x + 172, y, 34, 28, L"+", RGB_(235, 237, 245), 1, F_NORM); UiHitAdd(x + 172, y, 34, 28, HID(K_OPTP, row));
}

#ifndef NO_BG   /* the public release is built with -DNO_BG: no background picture is included */
#include "bg_data.h"
// semi-transparent picture over the whole panel (clipped to the rounded corners)
static void UiBackground(void)
{
    if (g_bgOp <= 0) return;
    for (int j = 0; j < PH; j++) {
        int sy = j * 128 / 2, y1 = sy >> 7, wy = sy & 127; if (y1 >= BGH - 1) { y1 = BGH - 2; wy = 127; }
        for (int i = 0; i < PW; i++) {
            unsigned* d = &g_work[j * TW + i]; unsigned da = *d >> 24; if (!da) continue;
            unsigned al = da * (unsigned)g_bgOp / 100u;
            int sx = i * 128 / 2, x1 = sx >> 7, wx = sx & 127; if (x1 >= BGW - 1) { x1 = BGW - 2; wx = 127; }
            const unsigned char* p00 = g_bgImg + (y1 * BGW + x1) * 3; const unsigned char* p10 = p00 + 3; const unsigned char* p01 = p00 + BGW * 3; const unsigned char* p11 = p01 + 3;
            unsigned c[3];
            for (int k = 0; k < 3; k++) { unsigned t = p00[k] * (128 - wx) + p10[k] * wx, bt = p01[k] * (128 - wx) + p11[k] * wx; c[k] = (t * (128 - wy) + bt * wy) >> 14; }
            unsigned dr = (*d >> 16) & 255, dg = (*d >> 8) & 255, db = *d & 255;
            *d = (da << 24) | (((dr * (255 - al) + c[0] * al) / 255) << 16) | (((dg * (255 - al) + c[1] * al) / 255) << 8) | ((db * (255 - al) + c[2] * al) / 255);
        }
    }
}
#else
static void UiBackground(void) {}
#endif

static void UiPanel(void)
{
    WCHAR b[260], nm[140], bn[80];
    const DWORD cWhite = RGB_(250, 251, 253), cText = RGB_(208, 212, 222), cDim = RGB_(130, 137, 156), cGreen = (g_tab == 0 && g_char) ? RGB_(255, 140, 146) : RGB_(140, 196, 255), cAmber = RGB_(255, 128, 128);
    const unsigned accent = (g_tab == 0 && g_char) ? ARGB(255, 232, 56, 68) : ARGB(255, 72, 150, 255);   // Nero blue, Dante red
    memset(g_work, 0, TW * 4 * PH);
    UiRound(0, 0, PW, PH, 10, ARGB(238, 15, 17, 26));
    UiBackground();
    for (int i = 12; i < PW - 12; i++) { unsigned t = (unsigned)((i - 12) * 255 / (PW - 25)); UiFill(i, 0, 1, 3, ARGB(255, (72 * (255 - t) + 232 * t) / 255, (150 * (255 - t) + 56 * t) / 255, (255 * (255 - t) + 68 * t) / 255)); }
    // ---- header
    UiText(22, 10, 240, 34, L"DMC4 Jukebox", cWhite, 0, F_BOLD);
    { WCHAR st[200]; int on = g_stateActive, cb = g_stateCombat; DWORD col = on ? cGreen : (cb ? cAmber : cDim);
      st[0] = 0; if (g_curBossName(bn)) { lstrcpyW(st, bn); lstrcatW(st, L"   \x00B7   "); } else if (g_inBossRoom) lstrcatW(st, L"Boss fight   \x00B7   ");
      wsprintfW(b, L"room %d   \x00B7   %s", g_curRoom, on ? L"\x25CF playing" : (cb ? L"in combat" : L"idle")); lstrcatW(st, b);
      UiText(250, 10, PW - 250 - 64, 34, st, col, 2, F_SMALL); }
    { int h = g_hoverId == HID(K_CLOSE, 0); UiRound(PW - 52, 8, 36, 36, 8, h ? ARGB(255, 190, 60, 70) : ARGB(255, 36, 40, 58)); UiText(PW - 52, 8, 36, 36, L"\x00D7", cWhite, 1, F_BOLD); UiHitAdd(PW - 52, 8, 36, 36, HID(K_CLOSE, 0)); }
    UiFill(16, 52, PW - 32, 1, ARGB(255, 44, 49, 70));
    // ---- tabs
    { static const WCHAR* tn[3] = { L"Combat", L"Bosses", L"Options" };
      for (int t = 0; t < 3; t++) { int x = 16 + t * 128, act = g_tab == t, h = g_hoverId == HID(K_TAB, t);
        if (h && !act) UiRound(x, 58, 120, 40, 8, ARGB(60, 255, 255, 255));
        UiText(x, 58, 120, 38, tn[t], act ? cWhite : (h ? cText : cDim), 1, act ? F_BOLD : F_NORM);
        if (act) UiFill(x + 14, 95, 92, 3, accent);
        UiHitAdd(x, 58, 120, 40, HID(K_TAB, t)); }
      UiFill(16, 98, PW - 32, 1, ARGB(255, 44, 49, 70)); }
    const int cy = 108;   // content origin
    g_barOn = 0;
    int listView = (g_tab == 0) || (g_tab == 1 && g_pick);
    if (listView) {
        int ly = cy, rows = 9;
        if (g_tab == 0) {
            for (int c = 0; c < 2; c++) { int x = 16 + c * 124, act = g_char == c, h = g_hoverId == HID(K_CHAR, c);
                UiRound(x, cy, 116, 34, 8, act ? (c ? ARGB(255, 214, 46, 60) : ARGB(255, 60, 136, 250)) : (h ? (c ? ARGB(255, 112, 40, 52) : ARGB(255, 46, 72, 128)) : (c ? ARGB(255, 70, 30, 40) : ARGB(255, 30, 44, 76))));
                UiText(x, cy, 116, 34, c ? L"Dante" : L"Nero", cWhite, 1, act ? F_BOLD : F_NORM); UiHitAdd(x, cy, 116, 34, HID(K_CHAR, c)); }
            wsprintfW(b, L"Regular fights   \x00B7   mode: %s", ModeName()); UiText(272, cy, PW - 272 - 22, 34, b, cDim, 2, F_SMALL); ly = cy + 44; rows = 8;
        } else {
            int h = g_hoverId == HID(K_BACK, 0);
            UiRound(16, cy, 96, 34, 8, h ? ARGB(255, 70, 80, 112) : ARGB(255, 40, 46, 66)); UiText(16, cy, 96, 34, L"\x2039  Back", cWhite, 1, F_NORM); UiHitAdd(16, cy, 96, 34, HID(K_BACK, 0));
            wsprintfW(b, L"Track for %s", g_boss[g_bossRow].name); UiText(126, cy, PW - 150, 34, b, cWhite, 0, F_NORM);
            ly = cy + 42; rows = 8;
        }
        int total = UiListCount(); g_uiRows = rows; g_uiTotal = total;
        if (g_keepVis) { if (g_cur < g_top) g_top = g_cur; if (g_cur >= g_top + rows) g_top = g_cur - rows + 1; g_keepVis = 0; }
        if (g_top > total - rows) g_top = total - rows; if (g_top < 0) g_top = 0;
        int selPos = ListSelPos();
        for (int k = 0; k < rows && g_top + k < total; k++) {
            int i = g_top + k, ry = ly + k * 34, hov = g_hoverId == HID(K_ROW, i) || g_hoverId == HID(K_PREV, i), isSel = i == selPos, isCur = i == g_cur;
            int trk = ListTrackOf(i);
            if (hov) UiRound(16, ry, PW - 48, 32, 8, ARGB(255, 36, 42, 62)); else if (isCur) UiRound(16, ry, PW - 48, 32, 8, ARGB(255, 28, 33, 50));
            if (isCur) UiFill(16, ry + 6, 3, 20, accent);
            if (isSel) { UiRing(40, ry + 16, 8, accent); UiDisc(40, ry + 16, 4, accent); } else UiRing(40, ry + 16, 8, ARGB(255, 92, 99, 120));
            ListName(i, nm);
            UiText(62, ry, PW - 62 - 150, 32, nm, isSel ? cGreen : (hov || isCur ? cWhite : cText), 0, F_NORM);
            UiHitAdd(16, ry, PW - 48, 32, HID(K_ROW, i));
            if (trk > 0 && (hov || isCur || g_preview == trk)) {
                int ph = g_hoverId == HID(K_PREV, i), act = g_preview == trk; int bx = PW - 138;
                UiRound(bx, ry + 4, 84, 24, 12, ph ? ARGB(255, 84, 96, 136) : ARGB(255, 52, 60, 86));
                if (act) { UiFill(bx + 14, ry + 11, 9, 9, ARGB(255, 250, 251, 253)); UiText(bx + 26, ry + 4, 56, 24, L"Stop", cWhite, 0, F_SMALL); }
                else { UiPlayIcon(bx + 14, ry + 10, 11, ARGB(255, 250, 251, 253)); UiText(bx + 30, ry + 4, 52, 24, L"Play", cWhite, 0, F_SMALL); }
                UiHitAdd(bx, ry + 4, 84, 24, HID(K_PREV, i));
            }
        }
        if (g_n == 0) UiText(22, ly + 80, PW - 44, 60, L"No tracks yet. Put mp3 / flac / wav / wma files into DMC4_Jukebox\\music, then press Rescan.", RGB_(255, 150, 120), 1, F_NORM);
        if (total > rows) {   // scroll bar
            int bh = rows * 34 - 2, th = bh * rows / total; if (th < 24) th = 24; int ty = (bh - th) * g_top / (total - rows);
            UiRound(PW - 26, ly, 8, bh, 4, ARGB(255, 30, 35, 52)); UiRound(PW - 26, ly + ty, 8, th, 4, ARGB(255, 110, 118, 146));
            g_barOn = 1; g_barX = PW - 30; g_barY = ly; g_barH = bh; UiHitAdd(PW - 32, ly, 20, bh, HID(K_BAR, 0));
        }
    } else if (g_tab == 1) {
        { int h = g_hoverId == HID(K_BOSSSW, 0), foc = g_bossRow < 0;
          if (h) UiRound(16, cy, PW - 32, 44, 8, ARGB(255, 36, 42, 62)); else if (foc) UiRound(16, cy, PW - 32, 44, 8, ARGB(255, 28, 33, 50));
          if (foc) UiFill(16, cy + 8, 3, 28, accent);
          UiText(34, cy, 400, 26, L"Boss replacement", cWhite, 0, F_NORM);
          UiText(34, cy + 23, 560, 20, L"Each boss below plays its own track, or the game's own music", cDim, 0, F_SMALL);
          UiSwitch(PW - 84, cy + 10, g_bossOn, h); UiHitAdd(16, cy, PW - 32, 44, HID(K_BOSSSW, 0)); }
        UiFill(16, cy + 48, PW - 32, 1, ARGB(255, 44, 49, 70));
        for (int i = 0; i < g_nBossEnt && i < 10; i++) {
            BossEnt* e = &g_boss[i]; int ry = cy + 52 + i * 28, hov = g_hoverId == HID(K_BOSS, i), isCur = i == g_bossRow;
            if (hov) UiRound(16, ry, PW - 32, 27, 8, ARGB(255, 36, 42, 62)); else if (isCur) UiRound(16, ry, PW - 32, 27, 8, ARGB(255, 28, 33, 50));
            if (isCur) UiFill(16, ry + 5, 3, 17, accent);
            UiText(34, ry, 230, 27, e->name, hov || isCur ? cWhite : cText, 0, F_NORM);
            if (i == g_curBoss) UiText(250, ry, 130, 27, L"\x25CF fighting now", cAmber, 0, F_SMALL);
            if (e->sel <= 0) lstrcpyW(nm, L"The game's own music"); else ShortName(nm, g_tr[e->sel - 1], 40);
            UiText(380, ry, PW - 380 - 58, 27, nm, e->sel > 0 ? cGreen : cDim, 2, F_NORM);
            UiText(PW - 58, ry, 24, 27, L"\x203A", hov ? cWhite : cDim, 1, F_BOLD);
            UiHitAdd(16, ry, PW - 32, 27, HID(K_BOSS, i));
        }
        if (g_nBossEnt == 0) UiText(22, cy + 80, PW - 44, 40, L"No bosses configured (BossClasses in the .ini).", RGB_(255, 150, 120), 1, F_NORM);
    } else {
        static const WCHAR* lab[6] = { L"Volume", L"Track mode", L"Mute the game's music", L"Boss replacement", L"Unique fights keep the game's music", L"Show the track name on screen" };
        static const WCHAR* sub[6] = { L"100% = as loud as the game's own music; follows the in-game music volume", L"", L"Silences the stock music while a replacement track plays", L"", L"Library and Gran Album Bridge: first-visit fights keep the stock music", L"" };
        for (int i = 0; i < 6; i++) {
            int ry = cy + i * 40, hov = g_hoverId == HID(K_OPTT, i), isCur = i == g_optRow; int toggle = (i == 2 || i == 3 || i == 4 || i == 5);
            if ((hov && toggle) || isCur) UiRound(16, ry, PW - 32, 38, 8, (hov && toggle) ? ARGB(255, 36, 42, 62) : ARGB(255, 28, 33, 50));
            if (isCur) UiFill(16, ry + 8, 3, 22, accent);
            if (sub[i][0]) { UiText(34, ry + 1, 480, 22, lab[i], cWhite, 0, F_NORM); UiText(34, ry + 21, 560, 18, sub[i], cDim, 0, F_SMALL); }
            else UiText(34, ry, 480, 38, lab[i], cWhite, 0, F_NORM);
            if (toggle) {
                int on = i == 2 ? g_duck : i == 3 ? g_bossOn : i == 4 ? (g_specOn == 2) : g_toast;
                UiSwitch(PW - 84, ry + 7, on, hov); UiHitAdd(16, ry, PW - 32, 38, HID(K_OPTT, i));
            } else {
                if (i == 0) wsprintfW(nm, L"%d%%", g_vol); else if (i == 1) lstrcpyW(nm, ModeName()); else nm[0] = 0;
                UiStepper(PW - 36 - 206, ry + 5, i, nm, 0);
            }
        }
    }
    // ---- footer
    UiFill(16, PH - 44, PW - 32, 1, ARGB(255, 44, 49, 70));
    { const WCHAR* hint = g_tab == 0 ? L"\x2191\x2193 choose   Enter use   \x2190\x2192 Nero / Dante   P preview   Tab next tab   F9 close"
                         : g_tab == 1 ? (g_pick ? L"\x2191\x2193 choose   Enter use   Esc back   P preview   Tab next tab   F9 close" : L"\x2191\x2193 choose   Enter pick a track   Tab next tab   F9 close")
                         : L"\x2191\x2193 choose   \x2190\x2192 change   Tab next tab   F9 close";
      const WCHAR* keys = g_tab == 0 ? L"Keys:  M mode   D mute game music   U unique fights   R rescan   F7 / F8 track"
                        : g_tab == 1 ? L"Keys:  B boss replacement   D mute game music   R rescan   Shift+F7 / F8 boss track"
                        : L"Keys:  M mode   D mute game music   B boss replacement   U unique fights   R rescan";
      UiText(22, PH - 40, 620, 20, hint, cDim, 0, F_SMALL); UiText(22, PH - 22, 620, 20, keys, cDim, 0, F_SMALL); }
    if (listView) { int h = g_hoverId == HID(K_RESCAN, 0); UiRound(PW - 150, PH - 37, 128, 28, 8, h ? ARGB(255, 70, 80, 112) : ARGB(255, 40, 46, 66)); UiText(PW - 150, PH - 37, 128, 28, L"Rescan folder", cWhite, 1, F_SMALL); UiHitAdd(PW - 150, PH - 37, 128, 28, HID(K_RESCAN, 0)); }
    UiCursorSprite();
}
static int UiToast(void)
{
    int w = GlueTextW(g_toastText, F_NORM) + 44; if (w > 700) w = 700; if (w < 120) w = 120;
    memset(g_work, 0, TW * 4 * 44);
    UiRound(0, 0, w, 40, 10, ARGB(228, 15, 17, 26)); for (int i = 12; i < w - 12; i++) { unsigned t = (unsigned)((i - 12) * 255 / (w - 25 > 0 ? w - 25 : 1)); UiFill(i, 0, 1, 2, ARGB(255, (72 * (255 - t) + 232 * t) / 255, (150 * (255 - t) + 56 * t) / 255, (255 * (255 - t) + 68 * t) / 255)); }
    UiText(22, 4, w - 30, 34, g_toastText, RGB_(250, 251, 253), 0, F_NORM);
    UiCursorSprite(); return w;
}
