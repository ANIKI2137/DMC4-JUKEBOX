// ui.h - the F9 panel: drawing primitives, layout, hit zones. Included by jukebox.c (and by a host-side layout test).
// Needs from the including file: WCHAR, DWORD, TW, TH, g_pix[], g_work[], g_usedW/H, g_dirty, g_busy, the jukebox state
// (g_tr, g_n, g_sel, g_selD, ...), and two glue functions:
//   GlueText(text, font, w, h, align, cov)  : draws the text into cov[w*h] (0..255 coverage)
//   GlueTextW(text, font)                   : width of the text in pixels
#define PW 1000
#define PH 488
#define ARGB(a,r,g,b) (((unsigned)(a) << 24) | ((unsigned)(r) << 16) | ((unsigned)(g) << 8) | (unsigned)(b))
#define F_NORM 0
#define F_BOLD 1
#define F_SMALL 2
#define F_HEAD 3   // title, tabs, character buttons

typedef struct { int x, y, w, h, id; } Hit;
static Hit g_hit[128]; static int g_nHit = 0;
static int g_hoverId = 0, g_top = 0, g_keepVis = 1;
static int g_uiRows = 8, g_uiTotal = 0, g_barX = 0, g_barY = 0, g_barH = 0, g_barOn = 0;
static unsigned char g_cov[PW * 40];

enum { K_TAB = 1, K_ROW = 2, K_OPTM = 6, K_OPTP = 7, K_OPTT = 8, K_CLOSE = 9, K_RESCAN = 11, K_BAR = 12, K_CHAR = 13 };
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

static const char* g_curSprite[] = {
    "X          ", "XX         ", "X.X        ", "X..X       ", "X...X      ", "X....X     ", "X.....X    ", "X......X   ", "X.......X  ", "X........X ",
    "X.....XXXXX", "X..X..X    ", "X.X X..X   ", "XX  X..X   ", "X    X..X  ", "     X..X  ", "      XX   " };
static void UiCursorSprite(void)   // the mouse cursor lives in the texture too (strip right of the panel); the overlay draws it where the mouse is
{
    for (int j = 0; j < 17; j++) for (int i = 0; i < 11; i++) { char c = g_curSprite[j][i]; g_work[j * TW + (TW - 16) + i] = c == 'X' ? ARGB(255, 0, 0, 0) : c == '.' ? ARGB(255, 255, 255, 255) : 0; }   // at x = TW-16, right of the panel (PW = 1000), so nothing of the panel shows through its empty pixels
}

static void ListName(int pos, WCHAR* out) { if (pos == 0) lstrcpyW(out, L"The game's own music"); else ShortName(out, g_tr[pos - 1], 62); }
static int ListSelPos(void) { return g_char ? g_selD : g_sel; }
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
    UiText(x + 38, y, 210, 28, val, RGB_(255, 255, 255), 1, F_NORM);
    UiRound(x + 252, y, 34, 28, 8, hp ? ARGB(255, 74, 84, 118) : ARGB(255, 46, 52, 74)); UiText(x + 252, y, 34, 28, L"+", RGB_(235, 237, 245), 1, F_NORM); UiHitAdd(x + 252, y, 34, 28, HID(K_OPTP, row));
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

// side glow: Dante red from the left edge and Nero blue from the right edge, fading towards the middle where they meet
static void UiGradient(int gw, int gh)
{
    const int rr = 232, rg = 56, rb = 68, br = 72, bg = 150, bb = 255;   // the two accent colours
    const int reach = gw * 75 / 100, maxA = 150;   // how far each side reaches (px) and how strong it is at the edge (of 255)
    for (int i = 0; i < gw; i++) {
        int dl = i, dr = gw - 1 - i;
        int wl = dl < reach ? (reach - dl) * 1000 / reach : 0, wr = dr < reach ? (reach - dr) * 1000 / reach : 0;   // 0..1000, linear
        wl = wl * wl / 1000; wr = wr * wr / 1000;   // ease out: strongest at the edges, soft in the middle
        int sw = wl + wr; if (!sw) continue;
        unsigned a = (unsigned)(maxA * (sw > 1000 ? 1000 : sw) / 1000);
        unsigned r = (unsigned)((rr * wl + br * wr) / sw), g = (unsigned)((rg * wl + bg * wr) / sw), b = (unsigned)((rb * wl + bb * wr) / sw);
        for (int j = 0; j < gh; j++) {
            unsigned* d = &g_work[j * TW + i]; unsigned da = *d >> 24; if (!da) continue;
            unsigned dr0 = (*d >> 16) & 255, dg0 = (*d >> 8) & 255, db0 = *d & 255;
            *d = (da << 24) | (((dr0 * (255 - a) + r * a) / 255) << 16) | (((dg0 * (255 - a) + g * a) / 255) << 8) | ((db0 * (255 - a) + b * a) / 255);
        }
    }
}

// outline all the way round the panel, Dante red on the left blending into Nero blue on the right (t = thickness in px)
static int UiCover(int gw, int gh, int i, int j, int inset, int r)   // sub-samples (0..4) of pixel i,j inside the rounded rectangle shrunk by 'inset'
{
    int in = 0, w = gw - 2 * inset, h = gh - 2 * inset;
    for (int s = 0; s < 4; s++) {
        float px = (float)i + ((s & 1) ? 0.75f : 0.25f) - (float)inset, py = (float)j + ((s & 2) ? 0.75f : 0.25f) - (float)inset;
        if (px < 0 || py < 0 || px >= (float)w || py >= (float)h) continue;
        float ox = px < (float)r ? (float)r : (px >= (float)(w - r) ? (float)(w - r) : px), oy = py < (float)r ? (float)r : (py >= (float)(h - r) ? (float)(h - r) : py);
        float dx = px - ox, dy = py - oy; if (dx * dx + dy * dy <= (float)(r * r)) in++;
    }
    return in;
}
static void UiBorder(int gw, int gh, int t)
{
    for (int j = 0; j < gh; j++) for (int i = 0; i < gw; i++) {
        if (i >= t + 10 && i < gw - t - 10 && j >= t + 10 && j < gh - t - 10) continue;   // well inside: nothing to draw
        int c = UiCover(gw, gh, i, j, 0, 10) - UiCover(gw, gh, i, j, t, 10 - t); if (c <= 0) continue;
        unsigned k = (unsigned)(i * 255 / (gw - 1));
        UiPut(i, j, ARGB(255 * (unsigned)c / 4, (232 * (255 - k) + 72 * k) / 255, (56 * (255 - k) + 150 * k) / 255, (68 * (255 - k) + 255 * k) / 255));
    }
}

static void UiPanel(void)
{
    WCHAR b[260], nm[140];
    const DWORD cWhite = RGB_(250, 251, 253), cText = RGB_(208, 212, 222), cDim = RGB_(130, 137, 156), cGreen = (g_tab == 0 && g_char) ? RGB_(255, 140, 146) : RGB_(140, 196, 255);
    const unsigned accent = (g_tab == 0 && g_char) ? ARGB(255, 232, 56, 68) : ARGB(255, 72, 150, 255);   // Nero blue, Dante red
    memset(g_work, 0, TW * 4 * PH);
    UiRound(0, 0, PW, PH, 10, ARGB(238, 15, 17, 26));
    UiBackground();
    UiGradient(PW, PH);
    UiBorder(PW, PH, 2);
    // ---- header
    UiText(22, 10, 240, 34, L"DMC4 Jukebox", cWhite, 0, F_HEAD);
    { WCHAR st[200]; int on = g_stateActive, cb = g_stateCombat; DWORD col = on ? (g_dantePl ? RGB_(232, 56, 68) : RGB_(72, 150, 255)) : cDim;   // red while Dante's track plays, blue for Nero's, grey otherwise
      st[0] = 0;
      wsprintfW(b, L"room %d   \x00B7   %s", g_curRoom, on ? L"\x25CF playing" : (cb ? L"in combat" : L"idle")); lstrcatW(st, b);
      UiText(250, 10, PW - 500, 34, st, col, 1, F_SMALL); }   // centred in the header
    { int h = g_hoverId == HID(K_CLOSE, 0); UiRound(PW - 52, 8, 36, 36, 8, h ? ARGB(255, 190, 60, 70) : ARGB(255, 36, 40, 58)); UiText(PW - 52, 8, 36, 36, L"\x00D7", cWhite, 1, F_BOLD); UiHitAdd(PW - 52, 8, 36, 36, HID(K_CLOSE, 0)); }
    UiFill(16, 52, PW - 32, 1, ARGB(255, 44, 49, 70));
    // ---- tabs
    { static const WCHAR* tn[2] = { L"Combat", L"Options" };
      for (int t = 0; t < 2; t++) { int x = 16 + t * 128, act = g_tab == t, h = g_hoverId == HID(K_TAB, t);
        if (h && !act) UiRound(x, 58, 120, 40, 8, ARGB(60, 255, 255, 255));
        UiText(x, 58, 120, 38, tn[t], act ? cWhite : (h ? cText : cDim), 1, F_HEAD);
        if (act) UiFill(x + 14, 95, 92, 3, accent);
        UiHitAdd(x, 58, 120, 40, HID(K_TAB, t)); }
      UiFill(16, 98, PW - 32, 1, ARGB(255, 44, 49, 70)); }
    const int cy = 108;   // content origin
    g_barOn = 0;
    int listView = g_tab == 0;
    if (listView) {
        int ly = cy, rows = 9;
        {
            for (int c = 0; c < 2; c++) { int x = c ? 16 : PW - 16 - 116, act = g_char == c, h = g_hoverId == HID(K_CHAR, c);
                if (act) UiRound(x, cy, 116, 34, 8, c ? ARGB(255, 214, 46, 60) : ARGB(255, 60, 136, 250));
                else { UiRound(x, cy, 116, 34, 8, h ? (c ? ARGB(255, 255, 150, 158) : ARGB(255, 160, 205, 255)) : (c ? ARGB(255, 226, 120, 130) : ARGB(255, 122, 172, 245)));   // light outline in the character's colour
                       UiRound(x + 2, cy + 2, 112, 30, 6, h ? (c ? ARGB(255, 112, 40, 52) : ARGB(255, 46, 72, 128)) : (c ? ARGB(255, 70, 30, 40) : ARGB(255, 30, 44, 76))); }
                UiText(x, cy, 116, 34, c ? L"Dante" : L"Nero", cWhite, 1, F_HEAD); UiHitAdd(x, cy, 116, 34, HID(K_CHAR, c)); }
            wsprintfW(b, L"Mode: %s", ModeName()); UiText(148, cy, PW - 296, 34, b, cDim, 1, F_SMALL); ly = cy + 44; rows = 8;
        }
        int total = UiListCount(); g_uiRows = rows; g_uiTotal = total;
        if (g_keepVis) { if (g_cur < g_top) g_top = g_cur; if (g_cur >= g_top + rows) g_top = g_cur - rows + 1; g_keepVis = 0; }
        if (g_top > total - rows) g_top = total - rows; if (g_top < 0) g_top = 0;
        int selPos = ListSelPos();
        for (int k = 0; k < rows && g_top + k < total; k++) {
            int i = g_top + k, ry = ly + k * 34, hov = g_hoverId == HID(K_ROW, i), isSel = i == selPos, isCur = i == g_cur;
            int nr = g_char == 0, rx = nr ? PW - 58 : 56, rowx = nr ? 16 : 32;   // mirrored: Nero's scroll bar and tick are at the right, Dante's at the left   // Nero's tick sits at the right edge (the blue side), Dante's at the left (the red side)
            if (hov) UiRound(rowx, ry, PW - 48, 32, 8, ARGB(255, 36, 42, 62)); else if (isCur) UiRound(rowx, ry, PW - 48, 32, 8, ARGB(255, 28, 33, 50));
            if (isCur) UiFill(nr ? PW - 35 : rowx, ry + 6, 3, 20, accent);   // cursor bar on the same side as the character's tick-free edge: left for Dante, right for Nero
            if (isSel) { UiRing(rx, ry + 16, 8, accent); UiDisc(rx, ry + 16, 4, accent); } else { UiDisc(rx, ry + 16, 8, ARGB(170, 10, 12, 20)); UiRing(rx, ry + 16, 8, ARGB(255, 178, 186, 208)); }   // unselected: dark centre + pale ring so it stands out from the picture
            ListName(i, nm);
            UiText(70, ry, PW - 140, 32, nm, isSel ? cGreen : (hov || isCur ? cWhite : cText), 1, F_NORM);   // track name centred on the panel, clear of the ticks
            UiHitAdd(rowx, ry, PW - 48, 32, HID(K_ROW, i));
        }
        if (g_n == 0) UiText(22, ly + 80, PW - 44, 60, L"No tracks yet. Put mp3 / flac / wav / wma files into DMC4_Jukebox\\music, then press Rescan.", RGB_(255, 150, 120), 1, F_NORM);
        if (total > rows) {   // scroll bar
            int bh = rows * 34 - 2, th = bh * rows / total; if (th < 24) th = 24; int ty = (bh - th) * g_top / (total - rows);
            int sbx = g_char == 0 ? PW - 26 : 18;
            UiRound(sbx, ly, 8, bh, 4, ARGB(255, 30, 35, 52)); UiRound(sbx, ly + ty, 8, th, 4, accent);   // red for Dante, blue for Nero
            g_barOn = 1; g_barX = sbx - 4; g_barY = ly; g_barH = bh; UiHitAdd(sbx - 6, ly, 20, bh, HID(K_BAR, 0));
        }
    } else {
        static const WCHAR* lab[2] = { L"Track mode", L"Show the track name on screen" };
        for (int i = 0; i < 2; i++) {
            int ry = cy + i * 40, hov = g_hoverId == HID(K_OPTT, i), isCur = i == g_optRow; int toggle = i == 1;
            if ((hov && toggle) || isCur) UiRound(16, ry, PW - 32, 38, 8, (hov && toggle) ? ARGB(255, 36, 42, 62) : ARGB(255, 28, 33, 50));
            UiText(34, ry, 480, 38, lab[i], cWhite, 0, F_NORM);
            if (toggle) { UiSwitch(PW - 84, ry + 7, g_toast, hov); UiHitAdd(16, ry, PW - 32, 38, HID(K_OPTT, i)); }
            else { UiStepper(PW - 36 - 286, ry + 5, i, ModeName(), 0); }
        }
    }
    // ---- footer
    UiFill(16, PH - 44, PW - 32, 1, ARGB(255, 44, 49, 70));
    { const WCHAR* hint = g_tab == 0 ? L"\x2191\x2193 choose   Enter use   \x2190\x2192 Dante / Nero   Tab next tab   F9 close"
                         : L"\x2191\x2193 choose   \x2190\x2192 change   Tab next tab   F9 close";
      const WCHAR* keys = g_tab == 0 ? L"Keys:  M mode   R rescan   F7 / F8 track"
                        : L"Keys:  M mode   R rescan";
      const DWORD cHint = RGB_(196, 203, 220), cShadow = RGB_(8, 10, 18);   // pale text with a 1 px dark shadow: readable over the picture without a box
      UiText(23, PH - 39, 620, 20, hint, cShadow, 0, F_SMALL); UiText(23, PH - 21, 620, 20, keys, cShadow, 0, F_SMALL);
      UiText(22, PH - 40, 620, 20, hint, cHint, 0, F_SMALL); UiText(22, PH - 22, 620, 20, keys, cHint, 0, F_SMALL); }
    if (listView) { int h = g_hoverId == HID(K_RESCAN, 0); UiRound(PW - 150, PH - 37, 128, 28, 8, h ? ARGB(255, 70, 80, 112) : ARGB(255, 40, 46, 66)); UiText(PW - 150, PH - 37, 128, 28, L"Rescan folder", cWhite, 1, F_SMALL); UiHitAdd(PW - 150, PH - 37, 128, 28, HID(K_RESCAN, 0)); }
    UiCursorSprite();
}
static int UiToast(void)
{
    int w = GlueTextW(g_toastText, F_NORM) + 44; if (w > 700) w = 700; if (w < 120) w = 120;
    memset(g_work, 0, TW * 4 * 44);
    UiRound(0, 0, w, 40, 10, ARGB(228, 15, 17, 26)); UiGradient(w, 40); UiBorder(w, 40, 2);   // same side glow and red-to-blue outline as the main panel
    UiText(22, 4, w - 30, 34, g_toastText, RGB_(250, 251, 253), 0, F_NORM);
    UiCursorSprite(); return w;
}
