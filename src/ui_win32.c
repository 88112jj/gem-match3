#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <string.h>
#include "controller.h"

/* ============================================================
   ui_win32.c  ——  D 模块第一版（最小可玩）
   窗口 + 8x8 棋盘 + 鼠标点击交换 + HUD + 撤销/提示/重开
   动画（帧队列）留到 v0.2，这一版先保证“能打开、能玩一局”。
   ============================================================ */

#define WIN_W 980
#define WIN_H 740
#define BOARD_X 30
#define BOARD_Y 96
#define CELL    74
#define PAD     3

static game_t g;
static int g_sel_r = -1, g_sel_c = -1;
static wchar_t g_msg[160] = L"点击两颗相邻的宝石交换";
static HFONT g_fTitle, g_fBig, g_fMid, g_fSmall;
static HFONT g_fLetter;
static HBRUSH g_brGem[GEM_KIND_NUM];
static HBRUSH g_brBg, g_brPanel;

static const COLORREF GEM_COLOR[GEM_KIND_NUM] = {
    0,
    RGB(214,  69,  65),   /* R 红 */
    RGB( 45, 138,  86),   /* G 绿 */
    RGB(230, 168,  25),   /* Y 黄 */
    RGB(124,  92, 180),   /* P 紫 */
    RGB( 38, 120, 200),   /* B 蓝 */
    RGB(230, 120,  20),   /* CROSS 橙 */
    RGB( 20, 150, 150),   /* ROW 青 */
    RGB(110,  70, 160)    /* COL 靛 */
};

static const wchar_t *GEM_GLYPH[GEM_KIND_NUM] = {
    L"", L"R", L"G", L"Y", L"P", L"B", L"十", L"横", L"竖"
};

static void set_msg(const wchar_t *s)
{
    wcsncpy(g_msg, s, 159);
    g_msg[159] = 0;
}

static void set_msg_utf8(const char *utf8)
{
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, g_msg, 159);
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

static void paint(HDC hdc)
{
    wchar_t buf[160];
    SelectObject(hdc, g_brBg);
    PatBlt(hdc, 0, 0, WIN_W, WIN_H, PATCOPY);

    draw_text(hdc, L"宝石消消乐", BOARD_X, 24, 400, 50, g_fTitle, RGB(11, 59, 111), DT_LEFT | DT_VCENTER);
    draw_text(hdc, L"数据结构综合实训 · 专题 06", BOARD_X + 320, 40, 420, 30, g_fSmall,
              RGB(90, 110, 120), DT_RIGHT | DT_VCENTER);

    /* 棋盘底板 */
    draw_round_rect(hdc, BOARD_X - 8, BOARD_Y - 8, CELL * BOARD_COLS + 16, CELL * BOARD_ROWS + 16,
                    g_brPanel);

    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            gem_t gem = g.b.grid[r][c];
            int x, y;
            cell_to_xy(r, c, &x, &y);
            HBRUSH br = g_brGem[(gem >= 0 && gem < GEM_KIND_NUM) ? gem : GEM_EMPTY];
            if (gem == GEM_EMPTY) br = (HBRUSH)GetStockObject(DC_BRUSH);
            if (gem == GEM_EMPTY) SetDCBrushColor(hdc, RGB(235, 238, 242));
            draw_round_rect(hdc, x + PAD, y + PAD, CELL - 2 * PAD, CELL - 2 * PAD, br);

            if (gem != GEM_EMPTY) {
                COLORREF tc = (gem == GEM_Y) ? RGB(80, 55, 0) : RGB(255, 255, 255);
                draw_text(hdc, GEM_GLYPH[gem], x, y, CELL, CELL, g_fLetter, tc,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }

            if (r == g_sel_r && c == g_sel_c) {
                HPEN pen = CreatePen(PS_SOLID, 4, RGB(11, 59, 111));
                HGDIOBJ oldPen = SelectObject(hdc, pen);
                HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
                RoundRect(hdc, x + 1, y + 1, x + CELL - 1, y + CELL - 1, 14, 14);
                SelectObject(hdc, oldBr);
                SelectObject(hdc, oldPen);
                DeleteObject(pen);
            }
        }
    }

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

    /* 进度条 */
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
    py += 34;
    draw_text(hdc, L"无解判负：步数用完仍未达标", px, py, pw, 22, g_fSmall, RGB(130, 140, 150), DT_LEFT);

    draw_text(hdc, L"v0.2.1", BOARD_X, WIN_H - 26, 120, 20, g_fSmall, RGB(150, 160, 170), DT_LEFT | DT_VCENTER);

    /* ---- 结束遮罩 ---- */
    if (g.state == ST_OVER) {
        RECT all = { BOARD_X - 8, BOARD_Y - 8, BOARD_X + CELL * BOARD_COLS + 8, BOARD_Y + CELL * BOARD_ROWS + 8 };
        HBRUSH dim = CreateSolidBrush(RGB(30, 40, 50));
        FillRect(hdc, &all, dim);
        DeleteObject(dim);
        int win = (g.score >= g.target_score && g.goal == GOAL_SCORE) || (g.collected >= g.target_count && g.goal == GOAL_COLLECT);
        draw_text(hdc, win ? L"过关！" : L"本局结束", BOARD_X, BOARD_Y + 190, CELL * BOARD_COLS, 70,
                  g_fBig, win ? RGB(255, 220, 120) : RGB(255, 255, 255), DT_CENTER | DT_VCENTER);
        draw_text(hdc, L"按 R 重新开始", BOARD_X, BOARD_Y + 270, CELL * BOARD_COLS, 40,
                  g_fMid, RGB(230, 235, 240), DT_CENTER | DT_VCENTER);
    }
}

static void on_click(int x, int y)
{
    int r, c;
    if (g.state != ST_WAIT) { set_msg(L"本局已结束，按 R 重开"); return; }
    if (!xy_to_cell(x, y, &r, &c)) return;

    if (g_sel_r < 0) { g_sel_r = r; g_sel_c = c; set_msg(L"已选中，再点相邻的一颗"); return; }
    if (g_sel_r == r && g_sel_c == c) { g_sel_r = g_sel_c = -1; set_msg(L"已取消选择"); return; }

    cell_t a = { g_sel_r, g_sel_c };
    cell_t b = { r, c };

    if (!board_adjacent(a, b)) {
        g_sel_r = r; g_sel_c = c;
        set_msg(L"只能交换相邻的两颗，已改选");
        return;
    }

    turn_result_t tr;
    int ok = controller_attempt_swap(&g, a, b, &tr);
    g_sel_r = g_sel_c = -1;

    if (!ok) {
        set_msg_utf8(tr.message);
    } else {
        wchar_t buf[160];
        if (tr.status == STATUS_WIN)      set_msg(L"过关！按 R 可以再玩一局");
        else if (tr.status == STATUS_LOSE) set_msg(L"步数用尽，本局结束");
        else if (tr.round_count > 1) { swprintf(buf, 160, L"连锁 ×%d！本回合 +%d 分", tr.round_count, tr.score_gained); set_msg(buf); }
        else { swprintf(buf, 160, L"消除成功，+%d 分", tr.score_gained); set_msg(buf); }
    }
}

static void on_key(WPARAM key)
{
    if (key == 'Z') {
        if (controller_can_undo(&g) && controller_undo(&g)) set_msg(L"已撤销一步");
        else set_msg(L"没有可以撤销的步骤");
    } else if (key == 'H') {
        cell_t a, b;
        if (controller_hint(&g, &a, &b)) {
            g_sel_r = a.r; g_sel_c = a.c;
            set_msg(L"提示：试试高亮的两颗宝石");
        } else {
            set_msg(L"当前没有可行的交换");
        }
    } else if (key == 'R') {
        game_new(&g, g.level, (unsigned)GetTickCount());
        g_sel_r = g_sel_c = -1;
        set_msg(L"点击两颗相邻的宝石交换");
    } else if (key == '1' || key == '2' || key == '3') {
        game_new(&g, (int)(key - '1'), (unsigned)GetTickCount());
        g_sel_r = g_sel_c = -1;
        set_msg(L"新关卡开始");
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        g_fTitle  = CreateFontW(-34, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
        g_fBig    = CreateFontW(-38, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
        g_fMid    = CreateFontW(-20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
        g_fSmall  = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft YaHei");
        g_fLetter = CreateFontW(-26, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        g_brBg    = CreateSolidBrush(RGB(244, 247, 250));
        g_brPanel = CreateSolidBrush(RGB(228, 234, 240));
        for (int i = 0; i < GEM_KIND_NUM; ++i) g_brGem[i] = CreateSolidBrush(GEM_COLOR[i]);
        game_new(&g, 0, (unsigned)GetTickCount());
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

    HWND hwnd = CreateWindowW(L"GemMatch3Wnd", L"宝石消消乐 v0.2.1 · 数据结构综合实训",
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
