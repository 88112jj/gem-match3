#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <string.h>
#include "controller.h"

/* ============================================================
   ui_win32.c —— D 模块 v0.5
   Win32 GDI：8x8 棋盘 + 鼠标交换 + HUD + 撤销/提示/重开
   动画：交换滑动、消除闪烁、下落/补位、坠地抖动
   特效：普通宝石保留底色；直线用抖动箭头，炸弹用上浮的全身金光，不写特效字
   ============================================================ */

#define WIN_W 980
#define WIN_H 740
#define BOARD_X 30
#define BOARD_Y 96
#define CELL    74
#define PAD     3

#define TIMER_ANIM 1
#define SWAP_MS   140
#define CLEAR_MS  240
#define FALL_MS   420

static HWND g_hwnd = NULL;
static game_t g;
static board_t g_view;                 /* 当前画在屏幕上的棋盘，动画期间与 g.b 不同 */
static int g_sel_r = -1, g_sel_c = -1;
static cell_t g_hint_a = { -1, -1 };
static cell_t g_hint_b = { -1, -1 };
static wchar_t g_msg[160] = L"点击两颗相邻的宝石交换";
static HFONT g_fTitle, g_fBig, g_fMid, g_fSmall;
static HFONT g_fLetter, g_fFx;
static HBRUSH g_brGem[GEM_KIND_NUM];
static HBRUSH g_brGemTrail[GEM_KIND_NUM];   /* 下落拖影用的浅色宝石笔刷 */
static HBRUSH g_brBg, g_brPanel;

static const COLORREF GEM_COLOR[GEM_KIND_NUM] = {
    0,
    RGB(214,  69,  65),   /* R 红 */
    RGB( 45, 138,  86),   /* G 绿 */
    RGB(230, 168,  25),   /* Y 黄 */
    RGB(124,  92, 180),   /* P 紫 */
    RGB( 38, 120, 200),   /* B 蓝 */
    RGB(230, 120,  20),   /* CROSS 兜底色 */
    RGB( 20, 150, 150),   /* ROW 兜底色 */
    RGB(110,  70, 160)    /* COL 兜底色 */
};

static const wchar_t *GEM_GLYPH[GEM_KIND_NUM] = {
    L"", L"R", L"G", L"Y", L"P", L"B", L"彩", L"横", L"竖"
};

/* ---------------- 动画状态 ---------------- */
typedef enum {
    ANIM_NONE = 0,
    ANIM_SWAP,
    ANIM_CLEAR,
    ANIM_FALL
} anim_kind_t;

typedef struct {
    anim_kind_t  kind;
    DWORD        start;
    turn_result_t tr;
    board_t      before_swap;
    cell_t       a, b;
    int          round;
} anim_t;

static anim_t g_anim;

static void set_msg(const wchar_t *s)
{
    wcsncpy(g_msg, s, 159);
    g_msg[159] = 0;
}

static void set_msg_utf8(const char *utf8)
{
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, g_msg, 159);
    g_msg[159] = 0;
}

static void cell_to_xy(int r, int c, int *x, int *y)
{
    *x = BOARD_X + c * CELL;
    *y = BOARD_Y + r * CELL;
}

static int xy_to_cell(int x, int y, int *r, int *c)
{
    int cc = (x - BOARD_X) / CELL;
    int rr = (y - BOARD_Y) / CELL;
    if (x < BOARD_X || y < BOARD_Y || cc < 0 || cc >= BOARD_COLS || rr < 0 || rr >= BOARD_ROWS)
        return 0;
    *r = rr;
    *c = cc;
    return 1;
}

static void draw_round_rect(HDC hdc, int x, int y, int w, int h, HBRUSH brush)
{
    HGDIOBJ old = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    RoundRect(hdc, x, y, x + w, y + h, 14, 14);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, old);
}

static void draw_text(HDC hdc, const wchar_t *s, int x, int y, int w, int h,
                      HFONT font, COLORREF color, UINT flags)
{
    SelectObject(hdc, font);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    RECT rc = { x, y, x + w, y + h };
    DrawTextW(hdc, s, -1, &rc, flags);
}

static int ease100(int pct)
{
    if (pct < 0) return 0;
    if (pct > 100) return 100;
    return pct * pct * (300 - 2 * pct) / 10000;
}

static int lerp_int(int a, int b, int pct100)
{
    return a + (b - a) * pct100 / 100;
}

static int phase_percent(DWORD duration)
{
    DWORD e = GetTickCount() - g_anim.start;
    if (e >= duration) return 100;
    return (int)(e * 100 / duration);
}

static void landing_bounce(int pct, int *dx, int *dy)
{
    *dx = 0;
    *dy = 0;
    if (pct <= 82) return;
    {
        int t = pct - 82;
        *dy = -(18 - t) * 6 / 18;                 /* 落地后向上轻微回弹 */
        if (t > 9) *dx = ((t / 5) & 1) ? 2 : -2;  /* 落地横向小抖动 */
    }
}

static void gem_visual(cell_t p, gem_t marker, gem_t *base, fx_kind_t *fx, const wchar_t **glyph)
{
    int k = match_fx_kind(p);
    *fx = (fx_kind_t)k;
    *base = marker;

    /* 特殊宝石不写字：横/竖靠抖动箭头，炸弹靠全身金光，彩虹靠彩环。 */
    if (k > FX_NONE || marker >= GEM_CROSS) {
        *glyph = L"";
    } else {
        *glyph = GEM_GLYPH[(marker >= 0 && marker < GEM_KIND_NUM) ? marker : GEM_EMPTY];
    }

    if (k > FX_NONE) {
        gem_t c = match_fx_color(p);
        if (c >= GEM_R && c <= GEM_B) *base = c;   /* 特殊宝石保留原色 */
    }
}

static void draw_gold_glow(HDC hdc, int x, int y, int inset)
{
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    HPEN p1 = CreatePen(PS_SOLID, 4, RGB(255, 196, 0));
    HPEN p2 = CreatePen(PS_SOLID, 2, RGB(255, 246, 160));
    HGDIOBJ oldPen = SelectObject(hdc, p1);

    RoundRect(hdc, x + inset - 2, y + inset - 2,
              x + CELL - inset + 2, y + CELL - inset + 2, 16, 16);
    SelectObject(hdc, p2);
    RoundRect(hdc, x + inset + 3, y + inset + 3,
              x + CELL - inset - 3, y + CELL - inset - 3, 12, 12);

    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(p2);
    DeleteObject(p1);
}

static int fx_wobble(int period_ms, int range)
{
    int t = (int)(GetTickCount() % (DWORD)period_ms);
    int half = period_ms / 2;
    if (t < half) return -range + (2 * range * t / half);
    return range - (2 * range * (t - half) / half);
}

static void chevron_path_h(HDC hdc, int left, int right, int cy, int arm)
{
    MoveToEx(hdc, left + arm, cy - arm, NULL);
    LineTo(hdc, left, cy);
    LineTo(hdc, left + arm, cy + arm);
    MoveToEx(hdc, right - arm, cy - arm, NULL);
    LineTo(hdc, right, cy);
    LineTo(hdc, right - arm, cy + arm);
}

static void chevron_path_v(HDC hdc, int cx, int top, int bottom, int arm)
{
    MoveToEx(hdc, cx - arm, top + arm, NULL);
    LineTo(hdc, cx, top);
    LineTo(hdc, cx + arm, top + arm);
    MoveToEx(hdc, cx - arm, bottom - arm, NULL);
    LineTo(hdc, cx, bottom);
    LineTo(hdc, cx + arm, bottom - arm);
}

static void draw_fx_chevrons(HDC hdc, int x, int y, int inset, int horizontal)
{
    HPEN glow = CreatePen(PS_SOLID, 6, RGB(40, 150, 220));
    HPEN lit  = CreatePen(PS_SOLID, 2, RGB(235, 255, 255));
    HGDIOBJ oldPen = SelectObject(hdc, glow);
    int dx = fx_wobble(360, 4);
    int dy = fx_wobble(360, 4);

    if (horizontal) {
        int cy = y + CELL / 2;
        int left  = x + inset - 2 + dx;
        int right = x + CELL - inset + 2 + dx;
        chevron_path_h(hdc, left, right, cy, 10);
        SelectObject(hdc, lit);
        chevron_path_h(hdc, left, right, cy, 10);
    } else {
        int cx = x + CELL / 2;
        int top    = y + inset - 2 + dy;
        int bottom = y + CELL - inset + 2 + dy;
        chevron_path_v(hdc, cx, top, bottom, 10);
        SelectObject(hdc, lit);
        chevron_path_v(hdc, cx, top, bottom, 10);
    }

    SelectObject(hdc, oldPen);
    DeleteObject(lit);
    DeleteObject(glow);
}

static COLORREF gold_fade(int t)
{
    if (t < 0) t = 0;
    if (t > 100) t = 100;
    return RGB(255, 210 + 40 * t / 100, 90 + 150 * t / 100);
}

static void draw_bomb_glow(HDC hdc, int x, int y, int inset)
{
    /* 从底部上冒的金点 */
    static const int MX[10] = {
        -20, -10,  -4,   6,  16,  22, -16,  -6,   4,  14
    };
    static const int MY[10] = {
         12,  20,  26,  16,  22,  28,  14,  24,  18,  26
    };
    const int CYCLE = 1200;
    DWORD now = GetTickCount();
    int phase = (int)(now % CYCLE);
    int phase2 = (phase + CYCLE / 2) % CYCLE;
    int lift1 = phase  * 8 / CYCLE;
    int lift2 = phase2 * 8 / CYCLE;
    int cx = x + CELL / 2;
    int cy = y + CELL / 2;
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    HPEN halo1 = CreatePen(PS_SOLID, 1, gold_fade(phase  * 100 / CYCLE));
    HPEN halo2 = CreatePen(PS_SOLID, 1, gold_fade(phase2 * 100 / CYCLE));
    HPEN edge1 = CreatePen(PS_SOLID, 1, RGB(255, 232, 150));
    HPEN edge2 = CreatePen(PS_SOLID, 2, RGB(255, 246, 200));
    HPEN edge3 = CreatePen(PS_SOLID, 1, RGB(255, 255, 240));
    HBRUSH spark = CreateSolidBrush(RGB(255, 246, 150));
    HBRUSH mist  = CreateSolidBrush(RGB(255, 252, 220));
    HGDIOBJ oldPen = SelectObject(hdc, halo2);

    /* 很淡的两层光环向上飘；边框改成细的浅金/近白描边，不再用粗黄实线。 */
    RoundRect(hdc, x + inset - 7 - lift2 / 3, y + inset - 8 - lift2,
              x + CELL - inset + 7 + lift2 / 3, y + CELL - inset + 8 - lift2,
              21, 21);
    SelectObject(hdc, halo1);
    RoundRect(hdc, x + inset - 5 - lift1 / 3, y + inset - 6 - lift1,
              x + CELL - inset + 5 + lift1 / 3, y + CELL - inset + 6 - lift1,
              19, 19);

    SelectObject(hdc, edge1);
    RoundRect(hdc, x + inset - 4, y + inset - 4,
              x + CELL - inset + 4, y + CELL - inset + 4, 18, 18);
    SelectObject(hdc, edge2);
    RoundRect(hdc, x + inset, y + inset,
              x + CELL - inset, y + CELL - inset, 15, 15);
    SelectObject(hdc, edge3);
    RoundRect(hdc, x + inset + 3, y + inset + 3,
              x + CELL - inset - 3, y + CELL - inset - 3, 12, 12);

    /* 金光点从宝石底部冒出：起步慢、越往上越快，越往上越小越淡。 */
    SelectObject(hdc, GetStockObject(NULL_PEN));
    for (int i = 0; i < 10; ++i) {
        int p = (phase + i * 117) % CYCLE;
        int rise = p * p * 48 / (CYCLE * CYCLE);
        int sx = cx + MX[i];
        int sy = cy + MY[i] - rise;
        int rad = 3 - rise / 18;
        if (rad < 1) rad = 1;
        SelectObject(hdc, (rise > 18) ? mist : spark);
        Ellipse(hdc, sx - rad, sy - rad, sx + rad, sy + rad);
    }

    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(mist);
    DeleteObject(spark);
    DeleteObject(edge3);
    DeleteObject(edge2);
    DeleteObject(edge1);
    DeleteObject(halo2);
    DeleteObject(halo1);
}

static void draw_rainbow_glow(HDC hdc, int x, int y, int inset)
{
    static const COLORREF C[5] = {
        RGB(235,  70,  70), RGB(255, 170,  40), RGB(250, 230,  70),
        RGB( 70, 200, 120), RGB( 70, 150, 235)
    };
    HPEN pens[5];
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));

    for (int i = 0; i < 5; ++i) {
        pens[i] = CreatePen(PS_SOLID, 3, C[i]);
        SelectObject(hdc, pens[i]);
        RoundRect(hdc, x + inset - 4 + i, y + inset - 4 + i,
                  x + CELL - inset + 4 - i, y + CELL - inset + 4 - i,
                  18 - i, 18 - i);
    }

    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    for (int i = 0; i < 5; ++i) DeleteObject(pens[i]);
}

static void draw_gem_at(HDC hdc, cell_t pos, gem_t marker, int x, int y,
                        int shrink, int force_glow)
{
    gem_t base;
    fx_kind_t fx;
    const wchar_t *glyph;
    int idx, inset;
    HBRUSH br;

    gem_visual(pos, marker, &base, &fx, &glyph);
    idx = (base >= 0 && base < GEM_KIND_NUM) ? base : GEM_EMPTY;
    br = g_brGem[idx];
    if (base == GEM_EMPTY) {
        br = (HBRUSH)GetStockObject(DC_BRUSH);
        SetDCBrushColor(hdc, RGB(235, 238, 242));
    }

    inset = PAD + shrink;
    if (inset > CELL / 2 - 5) inset = CELL / 2 - 5;
    draw_round_rect(hdc, x + inset, y + inset,
                    CELL - 2 * inset, CELL - 2 * inset, br);

    if (fx != FX_NONE || marker >= GEM_CROSS || force_glow) {
        int row_fx  = (fx == FX_ROW) || (fx == FX_NONE && marker == GEM_ROW);
        int col_fx  = (fx == FX_COL) || (fx == FX_NONE && marker == GEM_COL);
        int bomb_fx = (fx == FX_BOMB) || (fx == FX_NONE && marker == GEM_CROSS);

        if (force_glow) {
            draw_gold_glow(hdc, x, y, inset);
        } else if (bomb_fx) {
            draw_bomb_glow(hdc, x, y, inset);
        } else if (fx == FX_RAINBOW) {
            draw_rainbow_glow(hdc, x, y, inset);
        }

        if (row_fx)      draw_fx_chevrons(hdc, x, y, inset, 1);
        else if (col_fx) draw_fx_chevrons(hdc, x, y, inset, 0);
        SelectObject(hdc, g_fFx);
    } else {
        SelectObject(hdc, g_fLetter);
    }

    if (shrink < 18) {
        COLORREF tc = (base == GEM_Y) ? RGB(80, 55, 0) : RGB(255, 255, 255);
        if (force_glow) tc = RGB(255, 240, 120);
        draw_text(hdc, glyph, x, y, CELL, CELL,
                  force_glow ? g_fFx : g_fLetter,
                  tc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static COLORREF gem_trail_color(COLORREF c)
{
    int r = GetRValue(c);
    int g = GetGValue(c);
    int b = GetBValue(c);
    return RGB(r + (255 - r) * 55 / 100,
               g + (255 - g) * 55 / 100,
               b + (255 - b) * 55 / 100);
}

static void draw_fall_trail(HDC hdc, cell_t pos, gem_t marker,
                            int x, int y, int level)
{
    gem_t base;
    fx_kind_t fx;
    const wchar_t *glyph;
    int idx, inset;
    HGDIOBJ oldPen, oldBrush;

    gem_visual(pos, marker, &base, &fx, &glyph);
    idx = (base >= 0 && base < GEM_KIND_NUM) ? base : GEM_EMPTY;
    inset = PAD + 10 + level * 5;
    if (inset > CELL / 2 - 6) inset = CELL / 2 - 6;

    oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    oldBrush = SelectObject(hdc, g_brGemTrail[idx]);
    RoundRect(hdc, x + inset, y + inset,
              x + CELL - inset, y + CELL - inset, 12, 12);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
}

static void draw_board(HDC hdc, const board_t *b,
                       int skip[BOARD_ROWS][BOARD_COLS],
                       const cellset_t *clearing, int clear_pct)
{
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            int x, y;
            cell_t p = { r, c };
            uint64_t bit = 1ULL << (r * BOARD_COLS + c);
            int shrink = 0;
            int glow = 0;

            if (skip && skip[r][c]) continue;
            cell_to_xy(r, c, &x, &y);

            if (clearing && (clearing->bits & bit)) {
                shrink = clear_pct * 24 / 100;
                glow = 1;
                /* v0.5.3：不要在这里提前 continue 隐藏宝石。
                   原来 clear_pct>=94 就跳过绘制，最后 ~14ms 这些格子直接露出底板，
                   看着就是“消除的一瞬间整片空白”。让宝石缩到最小一直画到 CLEAR 结束，
                   下一阶段 FALL 的第一帧就由下落宝石接手。 */
            }
            draw_gem_at(hdc, p, b->grid[r][c], x, y, shrink, glow);
        }
    }
}

static void draw_frame(HDC hdc, int r, int c, COLORREF color, int width, int inset)
{
    int x, y;
    cell_to_xy(r, c, &x, &y);
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    RoundRect(hdc, x + inset, y + inset, x + CELL - inset, y + CELL - inset, 14, 14);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}

static void draw_clear_effects(HDC hdc, const round_t *rd, int pct)
{
    static const int OFF[6][2] = {
        { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { -1, -1 }
    };
    HBRUSH gold = CreateSolidBrush(RGB(255, 205, 60));
    HGDIOBJ oldBrush = SelectObject(hdc, gold);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));

    for (int i = 0; i < rd->cleared.count && i < MAX_CELLS; ++i) {
        cell_t p = rd->cleared.cells[i];
        int x, y, cx, cy, spread = 6 + pct * 22 / 100;
        cell_to_xy(p.r, p.c, &x, &y);
        cx = x + CELL / 2;
        cy = y + CELL / 2;
        for (int k = 0; k < 6; ++k) {
            int dx = cx + OFF[k][0] * spread;
            int dy = cy + OFF[k][1] * spread - pct * 8 / 100;
            Ellipse(hdc, dx - 3, dy - 3, dx + 3, dy + 3);
        }
    }

    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(gold);

    {
        wchar_t buf[32];
        swprintf(buf, 32, L"+%d", score_for_round(rd, rd->index));
        draw_text(hdc, buf, BOARD_X, BOARD_Y + 140 - pct * 70,
                  CELL * BOARD_COLS, 60, g_fBig, RGB(255, 196, 0),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static void draw_current_board(HDC hdc)
{
    int skip[BOARD_ROWS][BOARD_COLS];
    memset(skip, 0, sizeof skip);

    if (g_anim.kind == ANIM_NONE) {
        draw_board(hdc, &g_view, NULL, NULL, 0);
    } else if (g_anim.kind == ANIM_SWAP) {
        int p = phase_percent(SWAP_MS);
        int e = ease100(p);
        int ax, ay, bx, by;
        skip[g_anim.a.r][g_anim.a.c] = 1;
        skip[g_anim.b.r][g_anim.b.c] = 1;
        draw_board(hdc, &g_anim.before_swap, skip, NULL, 0);

        cell_to_xy(g_anim.a.r, g_anim.a.c, &ax, &ay);
        cell_to_xy(g_anim.b.r, g_anim.b.c, &bx, &by);
        draw_gem_at(hdc, g_anim.b, g_anim.before_swap.grid[g_anim.a.r][g_anim.a.c],
                    lerp_int(ax, bx, e), lerp_int(ay, by, e), 0, 0);
        draw_gem_at(hdc, g_anim.a, g_anim.before_swap.grid[g_anim.b.r][g_anim.b.c],
                    lerp_int(bx, ax, e), lerp_int(by, ay, e), 0, 0);
    } else if (g_anim.kind == ANIM_CLEAR) {
        round_t *rd = &g_anim.tr.rounds[g_anim.round];
        int p = phase_percent(CLEAR_MS);
        draw_board(hdc, &rd->before, NULL, &rd->cleared, p);
        draw_clear_effects(hdc, rd, p);
    } else if (g_anim.kind == ANIM_FALL) {
        round_t *rd = &g_anim.tr.rounds[g_anim.round];
        int p = phase_percent(FALL_MS);
        int travel = (p <= 82) ? p * 100 / 82 : 100;
        int move_pct = travel * travel / 100;   /* 重力加速：越落越快 */
        int show_trail = (p < 82 && move_pct > 4);

        for (int i = 0; i < rd->fall_count && i < MAX_CELLS; ++i) {
            cell_t to = rd->falls[i].to;
            skip[to.r][to.c] = 1;
        }
        for (int r = 0; r < BOARD_ROWS; ++r) {
            for (int c = 0; c < BOARD_COLS; ++c) {
                if (rd->refilled & (1ULL << (r * BOARD_COLS + c)))
                    skip[r][c] = 1;
            }
        }
        draw_board(hdc, &rd->after, skip, NULL, 0);

        /* v0.5.3：下落/补充的宝石只允许画在棋盘区域内。
           原来 refill 的宝石起始 y = BOARD_Y-(r+1)*CELL，会画到棋盘上方、
           压住标题（截图里标题上的那颗 Y）。裁剪之后它们从棋盘上沿进入。 */
        int saved_dc = SaveDC(hdc);
        IntersectClipRect(hdc, BOARD_X, BOARD_Y,
                          BOARD_X + CELL * BOARD_COLS, BOARD_Y + CELL * BOARD_ROWS);

        for (int i = 0; i < rd->fall_count && i < MAX_CELLS; ++i) {
            cell_t from = rd->falls[i].from;
            cell_t to = rd->falls[i].to;
            int fx, fy, tx, ty, dx, dy;
            cell_to_xy(from.r, from.c, &fx, &fy);
            cell_to_xy(to.r, to.c, &tx, &ty);
            dx = lerp_int(fx, tx, move_pct);
            dy = lerp_int(fy, ty, move_pct);
            if (show_trail) {
                for (int k = 3; k >= 1; --k)
                    draw_fall_trail(hdc, to, rd->after.grid[to.r][to.c],
                                    dx, dy - k * 12, k);
            }
            landing_bounce(p, &dx, &dy);
            draw_gem_at(hdc, to, rd->after.grid[to.r][to.c], dx, dy, 0, 0);
        }

        for (int r = 0; r < BOARD_ROWS; ++r) {
            for (int c = 0; c < BOARD_COLS; ++c) {
                int x, y, start_y, dx, dy;
                if (!(rd->refilled & (1ULL << (r * BOARD_COLS + c)))) continue;
                cell_to_xy(r, c, &x, &y);
                start_y = BOARD_Y - CELL;   /* v0.5.3: 从棋盘上沿外一格进入，别从老远的上方飞进来 */
                cell_t pcell = { r, c };
                dx = x;
                dy = lerp_int(start_y, y, move_pct);
                if (show_trail) {
                    for (int k = 3; k >= 1; --k)
                        draw_fall_trail(hdc, pcell, rd->after.grid[r][c],
                                        dx, dy - k * 12, k);
                }
                landing_bounce(p, &dx, &dy);
                draw_gem_at(hdc, pcell, rd->after.grid[r][c], dx, dy, 0, 0);
            }
        }

        RestoreDC(hdc, saved_dc);
    }

    if (g_sel_r >= 0 && g_sel_c >= 0)
        draw_frame(hdc, g_sel_r, g_sel_c, RGB(11, 59, 111), 4, 1);

    if (g_hint_a.r >= 0 && g_hint_b.r >= 0 && ((GetTickCount() / 180) & 1)) {
        COLORREF hc = RGB(255, 170, 0);
        draw_frame(hdc, g_hint_a.r, g_hint_a.c, hc, 4, 2);
        draw_frame(hdc, g_hint_b.r, g_hint_b.c, hc, 4, 2);
    }
}

static void paint(HDC hdc)
{
    wchar_t buf[160];

    SelectObject(hdc, g_brBg);
    PatBlt(hdc, 0, 0, WIN_W, WIN_H, PATCOPY);

    draw_text(hdc, L"宝石消消乐", BOARD_X, 24, 400, 50, g_fTitle, RGB(11, 59, 111), DT_LEFT | DT_VCENTER);
    draw_text(hdc, L"数据结构综合实训 · 专题 06", BOARD_X + 320, 40, 420, 30, g_fSmall,
              RGB(90, 110, 120), DT_RIGHT | DT_VCENTER);

    draw_round_rect(hdc, BOARD_X - 8, BOARD_Y - 8, CELL * BOARD_COLS + 16, CELL * BOARD_ROWS + 16,
                    g_brPanel);
    draw_current_board(hdc);

    /* ---- 右侧面板 ---- */
    int px = BOARD_X + CELL * BOARD_COLS + 30;
    int py = BOARD_Y;
    int pw = WIN_W - px - 24;

    draw_text(hdc, L"得分", px, py, pw, 24, g_fSmall, RGB(100, 115, 125), DT_LEFT);
    swprintf(buf, 160, L"%d", g.score);
    draw_text(hdc, buf, px, py + 22, pw, 44, g_fBig, RGB(11, 59, 111), DT_LEFT);

    py += 84;
    draw_text(hdc, L"剩余步数", px, py, pw, 24, g_fSmall, RGB(100, 115, 125), DT_LEFT);
    swprintf(buf, 160, L"%d", g.moves_left);
    draw_text(hdc, buf, px, py + 22, pw, 44, g_fBig, RGB(11, 59, 111), DT_LEFT);

    py += 84;
    int cur = 0, need = 0;
    controller_progress(&g, &cur, &need);
    if (g.goal == GOAL_COLLECT) swprintf(buf, 160, L"目标：收集 %ls × %d", GEM_GLYPH[g.target_gem], need);
    else swprintf(buf, 160, L"目标：得分 %d", need);
    draw_text(hdc, buf, px, py, pw, 26, g_fSmall, RGB(100, 115, 125), DT_LEFT);

    RECT bar = { px, py + 32, px + pw, py + 48 };
    HBRUSH bbar = CreateSolidBrush(RGB(222, 230, 236));
    FillRect(hdc, &bar, bbar);
    DeleteObject(bbar);
    int ratio = need > 0 ? (cur * 100 / need) : 0;
    if (ratio > 100) ratio = 100;
    if (ratio < 0) ratio = 0;
    RECT fill = { px, py + 32, px + pw * ratio / 100, py + 48 };
    HBRUSH bfill = CreateSolidBrush(RGB(26, 160, 184));
    FillRect(hdc, &fill, bfill);
    DeleteObject(bfill);
    swprintf(buf, 160, L"%d / %d", cur, need);
    draw_text(hdc, buf, px, py + 54, pw, 22, g_fSmall, RGB(100, 115, 125), DT_LEFT);

    py += 104;
    HBRUSH bmsg = CreateSolidBrush(RGB(234, 244, 247));
    RECT mr = { px - 8, py - 6, px + pw + 8, py + 62 };
    FillRect(hdc, &mr, bmsg);
    DeleteObject(bmsg);
    draw_text(hdc, g_msg, px, py, pw, 56, g_fMid, RGB(20, 70, 90),
              DT_LEFT | DT_VCENTER | DT_WORDBREAK);

    py += 90;
    draw_text(hdc, L"操作说明", px, py, pw, 24, g_fSmall, RGB(100, 115, 125), DT_LEFT);
    py += 28;
    draw_text(hdc, L"鼠标：点相邻两颗宝石交换", px, py, pw, 22, g_fSmall, RGB(60, 80, 90), DT_LEFT);
    py += 24;
    draw_text(hdc, L"Z：撤销一步　　H：提示", px, py, pw, 22, g_fSmall, RGB(60, 80, 90), DT_LEFT);
    py += 24;
    draw_text(hdc, L"R：重开本关　1/2/3：选关", px, py, pw, 22, g_fSmall, RGB(60, 80, 90), DT_LEFT);
    py += 24;
    draw_text(hdc, L"S：保存进度　L：读取进度", px, py, pw, 22, g_fSmall, RGB(60, 80, 90), DT_LEFT);
    py += 30;
    draw_text(hdc, L"特效宝石：横竖箭头抖动 · 炸弹金光上浮", px, py, pw, 22, g_fSmall, RGB(150, 115, 20), DT_LEFT);

    draw_text(hdc, L"v0.5.3", BOARD_X, WIN_H - 26, 120, 20, g_fSmall, RGB(150, 160, 170), DT_LEFT | DT_VCENTER);

    if (g.state == ST_OVER && g_anim.kind == ANIM_NONE) {
        RECT all = { BOARD_X - 8, BOARD_Y - 8, BOARD_X + CELL * BOARD_COLS + 8, BOARD_Y + CELL * BOARD_ROWS + 8 };
        HBRUSH dim = CreateSolidBrush(RGB(30, 40, 50));
        FillRect(hdc, &all, dim);
        DeleteObject(dim);
        int win = (g.score >= g.target_score && g.goal == GOAL_SCORE) ||
                  (g.collected >= g.target_count && g.goal == GOAL_COLLECT);
        draw_text(hdc, win ? L"过关！" : L"本局结束", BOARD_X, BOARD_Y + 190, CELL * BOARD_COLS, 70,
                  g_fBig, win ? RGB(255, 220, 120) : RGB(255, 255, 255), DT_CENTER | DT_VCENTER);
        draw_text(hdc, L"按 R 重新开始", BOARD_X, BOARD_Y + 270, CELL * BOARD_COLS, 40,
                  g_fMid, RGB(230, 235, 240), DT_CENTER | DT_VCENTER);
    }
}

/* ---------------- 动画推进 ---------------- */
static void anim_stop(void)
{
    memset(&g_anim, 0, sizeof g_anim);
    g_view = g.b;
}

static void anim_begin(cell_t a, cell_t b, const board_t *before, const turn_result_t *tr)
{
    anim_stop();
    if (!tr->valid || tr->round_count <= 0) {
        g_view = g.b;
        return;
    }

    g_anim.tr = *tr;
    g_anim.before_swap = *before;
    g_anim.a = a;
    g_anim.b = b;
    g_anim.round = 0;
    g_view = *before;
    g_anim.kind = ANIM_SWAP;
    g_anim.start = GetTickCount();
}

static void anim_next_phase(void)
{
    if (g_anim.kind == ANIM_NONE) return;

    if (g_anim.kind == ANIM_SWAP) {
        if (g_anim.tr.round_count > 0) {
            g_anim.round = 0;
            g_view = g_anim.tr.rounds[0].before;
            g_anim.kind = ANIM_CLEAR;
            g_anim.start = GetTickCount();
        } else {
            anim_stop();
        }
    } else if (g_anim.kind == ANIM_CLEAR) {
        if (g_anim.round < g_anim.tr.round_count) {
            g_view = g_anim.tr.rounds[g_anim.round].before;
            g_anim.kind = ANIM_FALL;
            g_anim.start = GetTickCount();
        } else {
            anim_stop();
        }
    } else if (g_anim.kind == ANIM_FALL) {
        if (g_anim.round < g_anim.tr.round_count) {
            g_view = g_anim.tr.rounds[g_anim.round].after;
            ++g_anim.round;
            if (g_anim.round < g_anim.tr.round_count) {
                g_anim.kind = ANIM_CLEAR;
                g_anim.start = GetTickCount();
            } else {
                anim_stop();
            }
        } else {
            anim_stop();
        }
    }
}

static void anim_tick(void)
{
    DWORD dur;
    if (g_anim.kind == ANIM_NONE) return;
    dur = (g_anim.kind == ANIM_SWAP) ? SWAP_MS :
          (g_anim.kind == ANIM_CLEAR) ? CLEAR_MS : FALL_MS;
    if (GetTickCount() - g_anim.start >= dur)
        anim_next_phase();
}

static void on_click(int x, int y)
{
    int r, c;
    board_t before;

    if (g_anim.kind != ANIM_NONE) { set_msg(L"动画播放中，请稍候"); return; }
    if (g.state != ST_OVER && g.state != ST_WAIT) { set_msg(L"正在结算，请稍候"); return; }
    if (g.state == ST_OVER) { set_msg(L"本局已结束，按 R 重开"); return; }
    if (!xy_to_cell(x, y, &r, &c)) return;

    g_hint_a.r = g_hint_b.r = -1;

    if (g_sel_r < 0) { g_sel_r = r; g_sel_c = c; set_msg(L"已选中，再点相邻的一颗"); return; }
    if (g_sel_r == r && g_sel_c == c) { g_sel_r = g_sel_c = -1; set_msg(L"已取消选择"); return; }

    {
        cell_t a = { g_sel_r, g_sel_c };
        cell_t b = { r, c };
        turn_result_t tr;

        if (!board_adjacent(a, b)) {
            g_sel_r = r; g_sel_c = c;
            set_msg(L"只能交换相邻的两颗，已改选");
            return;
        }

        board_clone(&g.b, &before);
        if (!controller_attempt_swap(&g, a, b, &tr)) {
            g_sel_r = g_sel_c = -1;
            g_view = g.b;
            set_msg_utf8(tr.message);
            return;
        }

        g_sel_r = g_sel_c = -1;
        {
            wchar_t buf[160];
            if (tr.status == STATUS_WIN)      set_msg(L"过关！按 R 可以再玩一局");
            else if (tr.status == STATUS_LOSE) set_msg(L"步数用尽，本局结束");
            else if (tr.round_count > 1) { swprintf(buf, 160, L"连锁 ×%d！本回合 +%d 分", tr.round_count, tr.score_gained); set_msg(buf); }
            else { swprintf(buf, 160, L"消除成功，+%d 分", tr.score_gained); set_msg(buf); }
        }
        if (tr.status == STATUS_WIN) MessageBeep(MB_ICONASTERISK);
        else if (tr.status == STATUS_LOSE) MessageBeep(MB_ICONHAND);
        else if (tr.score_gained > 0) MessageBeep(MB_OK);
        anim_begin(a, b, &before, &tr);
    }
}

static void on_key(WPARAM key)
{
    if (g_anim.kind != ANIM_NONE) return;

    if (key == 'Z') {
        if (controller_can_undo(&g) && controller_undo(&g)) {
            g_view = g.b;
            set_msg(L"已撤销一步");
        } else {
            set_msg(L"没有可以撤销的步骤");
        }
    } else if (key == 'H') {
        cell_t a, b;
        if (controller_hint(&g, &a, &b)) {
            g_hint_a = a;
            g_hint_b = b;
            g_sel_r = a.r; g_sel_c = a.c;
            set_msg(L"提示：高亮的两颗宝石可以交换");
        } else {
            set_msg(L"当前没有可行的交换");
        }
    } else if (key == 'R') {
        game_new(&g, g.level, (unsigned)GetTickCount());
        anim_stop();
        g_sel_r = g_sel_c = -1;
        g_hint_a.r = g_hint_b.r = -1;
        set_msg(L"点击两颗相邻的宝石交换");
    } else if (key == '1' || key == '2' || key == '3') {
        game_new(&g, (int)(key - '1'), (unsigned)GetTickCount());
        anim_stop();
        g_sel_r = g_sel_c = -1;
        g_hint_a.r = g_hint_b.r = -1;
        set_msg(L"新关卡开始");
    } else if (key == 'S') {
        if (controller_save(&g, "gem_save.txt")) set_msg(L"进度已保存到 gem_save.txt");
        else set_msg(L"保存失败");
    } else if (key == 'L') {
        if (controller_load(&g, "gem_save.txt")) {
            anim_stop();
            g_sel_r = g_sel_c = -1;
            g_hint_a.r = g_hint_b.r = -1;
            set_msg(L"已从 gem_save.txt 读取进度");
        } else {
            set_msg(L"读取失败，未找到有效存档");
        }
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        g_hwnd = hwnd;
        g_fTitle  = CreateFontW(-34, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
        g_fBig    = CreateFontW(-38, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
        g_fMid    = CreateFontW(-20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
        g_fSmall  = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
        g_fLetter = CreateFontW(-26, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_fFx     = CreateFontW(-24, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
        g_brBg    = CreateSolidBrush(RGB(244, 247, 250));
        g_brPanel = CreateSolidBrush(RGB(228, 234, 240));
        for (int i = 0; i < GEM_KIND_NUM; ++i) {
            g_brGem[i] = CreateSolidBrush(GEM_COLOR[i]);
            g_brGemTrail[i] = CreateSolidBrush(gem_trail_color(GEM_COLOR[i]));
        }
        game_new(&g, 0, (unsigned)GetTickCount());
        anim_stop();
        SetTimer(hwnd, TIMER_ANIM, 16, NULL);   /* 常开：拖动箭头和炸弹金光需要持续重绘 */
        return 0;
    }
    case WM_LBUTTONDOWN:
        on_click((short)LOWORD(lp), (short)HIWORD(lp));
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_KEYDOWN:
        on_key(wp);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_TIMER:
        if (wp == TIMER_ANIM) {
            anim_tick();
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, WIN_W, WIN_H);
        HGDIOBJ old = SelectObject(mem, bmp);
        paint(mem);
        BitBlt(hdc, 0, 0, WIN_W, WIN_H, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_ANIM);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI ui_run(void)
{
    WNDCLASSW wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"GemMatch3Wnd";
    RegisterClassW(&wc);

    RECT rc = { 0, 0, WIN_W, WIN_H };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rc, style, FALSE);

    HWND hwnd = CreateWindowW(L"GemMatch3Wnd", L"宝石消消乐 v0.5.3 · 数据结构综合实训",
                              style, CW_USEDEFAULT, CW_USEDEFAULT,
                              rc.right - rc.left, rc.bottom - rc.top, NULL, NULL,
                              wc.hInstance, NULL);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return (int)m.wParam;
}
