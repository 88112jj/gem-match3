#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <string.h>
#include "controller.h"
#include "shop.h"
#include "levelmap.h"
#include "save.h"

#pragma comment(lib, "msimg32.lib")

/* ============================================================
   ui_win32.c —— D 模块 v1.6.1
   Win32 GDI：8x8 棋盘 + 鼠标交换 + HUD + 撤销/提示/重开
   关卡图：读 levelmap 节点/解锁 + profile 最佳星数
   商店：读 shop 的静态商品表，购买成功写 profile 存档
   动画：交换滑动、消除闪烁、下落/补位、坠地抖动
   ============================================================ */

#define WIN_W 980
#define WIN_H 740
#define BOARD_X 30
#define BOARD_Y 96
#define CELL    74
#define PAD     3

/* 新版对局主界面：8×8 仍用原棋盘数据，只把可见格子排成参考图的竖长圆角格。
   X/Y 表项是格子的逻辑坐标左上角；原图经轻度重排后每列/每行间距并非严格等距。 */
#define CELL_W 59
#define CELL_H 68
/* 参考图弹窗统一缩到原来的 85%，居中覆盖在实时界面上。 */
#define DIALOG_SKIN_X 73
#define DIALOG_SKIN_Y 55
#define DIALOG_SKIN_W 833
#define DIALOG_SKIN_H 629
static const int PLAY_CELL_X[BOARD_COLS] = { 71, 134, 193, 254, 311, 371, 427, 486 };
static const int PLAY_CELL_Y[BOARD_ROWS] = { 137, 206, 272, 341, 410, 478, 546, 618 };

/* 关卡图页：图片保持 644:456 的宽高比，节点坐标按原图像素位置等比例换算。 */
#define MAP_X   0
#define MAP_Y   0
#define MAP_W   WIN_W
#define MAP_H   WIN_H

/* 商店页：三张商品卡由 SHOP_ITEMS[] 循环绘制，不写死每件商品。 */
#define SHOP_CARD_W 286
#define SHOP_CARD_H 460
#define SHOP_CARD_GAP 20
#define SHOP_CARD_Y 126
#define SHOP_CARD_X0 42

/* 购买确认弹窗 */
#define SHOP_CONFIRM_X 230
#define SHOP_CONFIRM_Y 162
#define SHOP_CONFIRM_W 520
#define SHOP_CONFIRM_H 372
#define SHOP_CONFIRM_CANCEL_X 278
#define SHOP_CONFIRM_OK_X 532
#define SHOP_CONFIRM_BTN_Y 444
#define SHOP_CONFIRM_BTN_W 170
#define SHOP_CONFIRM_BTN_H 50

#define SHOP_BACK_X 620
#define SHOP_BACK_Y 23
#define SHOP_BACK_W 114
#define SHOP_BACK_H 40

#define MAP_SHOP_X 835
#define MAP_SHOP_Y 35
#define MAP_SHOP_W 68
#define MAP_SHOP_H 68
#define MAP_RULES_X 756
#define MAP_RULES_Y 35
#define MAP_RULES_W 68
#define MAP_RULES_H 68

#define MAP_BERRY_X 836
#define MAP_BERRY_Y 7
#define MAP_BERRY_W 122
#define MAP_BERRY_H 48

#define RULES_BACK_X 786
#define RULES_BACK_Y 22
#define RULES_BACK_W 150
#define RULES_BACK_H 42

#define RUN_SAVE_PATH "gem_save.txt"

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
static wchar_t g_msg[160] = L"";
static HFONT g_fTitle, g_fBig, g_fMid, g_fSmall;
static HFONT g_fLetter, g_fFx;
static HFONT g_fNotice;
static HFONT g_fBadge;
static HFONT g_fLoseScore, g_fLoseScoreSmall, g_fLoseTarget;
static HBRUSH g_brGem[GEM_KIND_NUM];
static HBRUSH g_brGemTrail[GEM_KIND_NUM];   /* 下落拖影用的浅色宝石笔刷 */
static HBRUSH g_brBg, g_brPanel;
static HFONT g_fStar, g_fStarBig;
static HBITMAP g_map_bmp = NULL;
static HBITMAP g_bg_bmp = NULL;
static HBITMAP g_map_help_bmp = NULL;
static HBITMAP g_map_shop_bmp = NULL;
static HBITMAP g_map_berry_bmp = NULL;
static HBITMAP g_play_bg_bmp = NULL;   /* 新版 8×8 对局主界面底图 */
static HBITMAP g_play_badge_bmp[3] = { NULL, NULL, NULL };  /* 1/2/3 位库存角标 */
static HBITMAP g_title_digits_bmp = NULL;  /* 标题数字 0–9 的预乘 BGRA 高清贴图 */
static HBITMAP g_special_bmp[2] = { NULL, NULL };  /* 彩虹、炸弹：截图里的艺术字图 */
static HBITMAP g_bomb_color_bmp[GEM_NORMAL_COUNT] = { NULL }; /* 炸弹星色按原底色：红/绿/黄/紫/蓝 */
static HBITMAP g_settings_dialog_skin_bmp = NULL; /* 参考图版设置弹窗（预乘透明 BGRA） */
static HBITMAP g_win_skin_bmp[3][3]; /* [本次星级-1][最佳星级-1]：1–3 星过关图（预乘透明 BGRA） */
static HBITMAP g_rules_page_bmp = NULL; /* 新版玩法说明整页界面（含补图与关闭按钮） */
static HBITMAP g_welcome_popup_bmp = NULL; /* 启动欢迎弹窗（预乘透明 BGRA） */
static HBITMAP g_lose_skin_bmp = NULL;     /* 新版挑战失败结算弹窗（预乘透明 BGRA） */
static HBITMAP g_all_clear_button_bmp = NULL; /* 最后一关的新金色“全部关卡通关！”按钮 */
static HBITMAP g_all_clear_bmp = NULL;     /* 提供的 3 星完整通关结算插画（原图自带保存提示） */
static HBITMAP g_shop_bg_bmp = NULL;
static HBITMAP g_shop_detail_bmp[SHOP_ITEM_KINDS] = { NULL, NULL, NULL };
static HBITMAP g_shop_detail_disabled_bmp[SHOP_ITEM_KINDS] = { NULL, NULL, NULL };
static HBITMAP g_shop_success_bmp[SHOP_ITEM_KINDS] = { NULL, NULL, NULL };
static HBITMAP g_shop_label_bmp = NULL;   /* 主界面“小红果”原字，透明贴图 */
static HBITMAP g_berry_digits_bmp = NULL;
static HBITMAP g_berry_digits_large_bmp = NULL;   /* 详情页大号拥有量：高清字模，避免放大发糊 */
static HBITMAP g_gem_bmp[GEM_KIND_NUM] = { 0 };
static HBITMAP g_shop_icon_bmp[SHOP_ITEM_KINDS] = { 0 };
static HDC g_sprite_dc = NULL;

/* ---------- 界面页与玩家档案 ---------- */
typedef enum { SCR_MAP = 0, SCR_PLAY, SCR_SHOP, SCR_RULES } screen_t;
static screen_t g_screen = SCR_MAP;
static screen_t g_shop_return = SCR_MAP;
static screen_t g_rules_return = SCR_MAP;
static profile_t g_profile;
static level_node_t g_level_nodes[LEVELMAP_MAX_NODES];
static int g_level_node_count = 0;
static wchar_t g_shop_msg[160] = L"点击道具查看详情并购买吧！";
static int g_hover_shop_entry = 0;
static int g_hover_rules_btn = 0;
static int g_hover_back = 0;
static int g_hover_buy = -1;
static int g_shop_confirm = -1;   /* 正在确认购买的道具 id；-1 表示没有弹窗 */
static int g_hover_confirm = 0;   /* 0 无，1 取消，2 确认购买 */
static int g_shop_success = -1;   /* 购买成功页对应的道具 id；-1 表示未显示 */
static int g_settings_open = 0;   /* 对局主界面右上角齿轮打开的设置浮层 */
static int g_hover_play_btn = 0;  /* 0 无，1 撤销，2 提示，3 商店，4 设置 */
static int g_hover_item = -1;      /* 对局库存道具的悬停项：0 提示券，1 锤子，2 洗牌券 */
static int g_item_mode = 0;        /* 0 普通操作；1 锤子已选中，等待点一颗普通宝石 */
static int g_start_popup = 0;      /* 启动时叠在当前界面上的欢迎弹窗 */
static int g_hover_settings_item = -1;
static int g_hover_result_next = 0; /* 结算弹窗“下一关”按钮悬停 */
static int g_hover_result_retry = 0; /* 结算弹窗“再玩一次”按钮悬停 */
static int g_hover_result_map = 0;   /* 结算弹窗“返回关卡图”按钮悬停 */

/* 一次结算只发一次奖：动画播完后由 settle_if_finished() 写入档案。 */
static int g_result_handled = 0;
static int g_last_stars = 0;
static int g_last_reward = 0;
static int g_last_best_before = 0;
static int g_last_saved = 1;
static int g_last_unlock_count = 0;
static int g_last_unlocked[2] = { -1, -1 };

static void paint_page_bg(HDC hdc)
{
    if (g_bg_bmp && g_sprite_dc) {
        HGDIOBJ old = SelectObject(g_sprite_dc, g_bg_bmp);
        SetStretchBltMode(hdc, HALFTONE);
        StretchBlt(hdc, 0, 0, WIN_W, WIN_H, g_sprite_dc, 0, 0, 1470, 1110, SRCCOPY);
        SelectObject(g_sprite_dc, old);
    } else {
        SelectObject(hdc, g_brBg);
        PatBlt(hdc, 0, 0, WIN_W, WIN_H, PATCOPY);
    }
}
static int g_dpi = 96;
static int g_out_w = WIN_W;
static int g_out_h = WIN_H;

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

static const wchar_t *GEM_NAME[GEM_KIND_NUM] = {
    L"空白", L"红宝石", L"绿宝石", L"黄宝石", L"紫宝石", L"蓝宝石",
    L"彩虹", L"横特效", L"竖特效"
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
    unsigned char before_swap_fx[MAX_CELLS];
    cell_t       a, b;
    int          round;
} anim_t;

static anim_t g_anim;
/* 动画期间按当前帧的棋盘使用对应的紧凑特效快照；静止时为 NULL，查询 B 的实时表。 */
static const unsigned char *g_fx_view = NULL;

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

static void set_shop_msg(const wchar_t *s)
{
    wcsncpy(g_shop_msg, s, 159);
    g_shop_msg[159] = 0;
}

/* B 的关卡名用 UTF-8，Win32 的 DrawTextW 要 UTF-16，在两者之间转换。 */
static void utf8_to_wide(const char *utf8, wchar_t *out, int cap)
{
    if (!out || cap <= 0) return;
    out[0] = 0;
    if (!utf8 || !*utf8) return;
    if (MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, cap) <= 0) out[0] = 0;
    out[cap - 1] = 0;
}

static void cell_to_xy(int r, int c, int *x, int *y)
{
    *x = PLAY_CELL_X[c];
    *y = PLAY_CELL_Y[r];
}

static int xy_to_cell(int x, int y, int *r, int *c)
{
    for (int rr = 0; rr < BOARD_ROWS; ++rr) {
        for (int cc = 0; cc < BOARD_COLS; ++cc) {
            if (x >= PLAY_CELL_X[cc] && x < PLAY_CELL_X[cc] + CELL_W
                && y >= PLAY_CELL_Y[rr] && y < PLAY_CELL_Y[rr] + CELL_H) {
                *r = rr;
                *c = cc;
                return 1;
            }
        }
    }
    return 0;
}

static void draw_round_rect(HDC hdc, int x, int y, int w, int h, HBRUSH brush)
{
    HGDIOBJ old = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    RoundRect(hdc, x, y, x + w, y + h, 14, 14);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, old);
}

/* 半透明实色铺底：用 1×1 预乘 BGRA 位图 AlphaBlend 铺满矩形。
   结算时把整个对局界面压暗，而不是用不透明色把原界面盖掉。 */
static void fill_rect_alpha(HDC hdc, int x, int y, int w, int h, COLORREF color, BYTE alpha)
{
    BITMAPINFO bmi;
    unsigned char *px = NULL;
    HDC mem;
    HBITMAP bmp, old;
    if (alpha == 0 || w <= 0 || h <= 0) return;
    memset(&bmi, 0, sizeof bmi);
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = 1;
    bmi.bmiHeader.biHeight = -1;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    bmp = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void **)&px, NULL, 0);
    if (!bmp || !px) {
        if (bmp) DeleteObject(bmp);
        return;
    }
    px[0] = (unsigned char)(GetBValue(color) * alpha / 255);
    px[1] = (unsigned char)(GetGValue(color) * alpha / 255);
    px[2] = (unsigned char)(GetRValue(color) * alpha / 255);
    px[3] = alpha;
    mem = CreateCompatibleDC(hdc);
    old = SelectObject(mem, bmp);
    {
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        AlphaBlend(hdc, x, y, w, h, mem, 0, 0, 1, 1, blend);
    }
    SelectObject(mem, old);
    DeleteDC(mem);
    DeleteObject(bmp);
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

/* 详情页大号拥有量使用 36×45 的预乘 BGRA 高清字模。
   大号字形在 150% 缩放时正好 1:1 贴到屏幕像素，并用 AlphaBlend 保留柔和边缘，
   不再把 24×30 的低分辨率字模临时放大 / 抠色。 */
static HBITMAP load_berry_digits_large(void)
{
    BITMAPINFO bmi;
    unsigned char *bits = NULL;
    HBITMAP bmp;
    FILE *fp = fopen("assets\\berry_digits_large.bgra", "rb");
    if (!fp) return NULL;
    memset(&bmi, 0, sizeof bmi);
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = 360;
    bmi.bmiHeader.biHeight = -45;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    bmp = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (!bmp || fread(bits, 1, 360u * 45u * 4u, fp) != 360u * 45u * 4u) {
        if (bmp) DeleteObject(bmp);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    return bmp;
}

/* 对局页道具库存角标高亮底图：宽 60/78/96、高 60 的预乘 BGRA，分别容纳 1/2/3 位数字。
   比原来的红圈略大一圈，给抗锯齿边缘留出余量，避免旧边框从底下透出来。 */
static HBITMAP load_play_badge(const char *path, int w, int h)
{
    BITMAPINFO bmi;
    unsigned char *bits = NULL;
    HBITMAP bmp;
    size_t bytes = (size_t)w * (size_t)h * 4u;
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    memset(&bmi, 0, sizeof bmi);
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    bmp = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (!bmp || fread(bits, 1, bytes, fp) != bytes) {
        if (bmp) DeleteObject(bmp);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    return bmp;
}

/* 参考图同款 0–9 水彩字形。小额余额仍用原 24×30 字模；详情页大号拥有量用高清字模。 */
static void draw_berry_digits_sized(HDC hdc, int value, int x, int y, int cw, int ch)
{
    wchar_t buf[16];
    int n = swprintf(buf, 16, L"%d", value);
    if (n <= 0) return;
    int use_large = cw >= 24 && g_berry_digits_large_bmp != NULL;
    HBITMAP digits_bmp = use_large ? g_berry_digits_large_bmp : g_berry_digits_bmp;
    if (digits_bmp && g_sprite_dc) {
        HGDIOBJ old = SelectObject(g_sprite_dc, digits_bmp);
        int sw = use_large ? 36 : 24;
        int sh = use_large ? 45 : 30;
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        if (!use_large) SetStretchBltMode(hdc, HALFTONE);
        for (int i = 0; i < n; ++i) {
            int d = buf[i] - L'0';
            if (d < 0 || d > 9) continue;
            if (use_large)
                AlphaBlend(hdc, x + i * cw, y, cw, ch, g_sprite_dc,
                           d * sw, 0, sw, sh, blend);
            else
                TransparentBlt(hdc, x + i * cw, y, cw, ch, g_sprite_dc,
                               d * sw, 0, sw, sh, RGB(255, 0, 255));
        }
        SelectObject(g_sprite_dc, old);
    } else {
        draw_text(hdc, buf, x, y, n * cw, ch, g_fMid,
                  RGB(121, 66, 43), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

/* 余额用的紧凑数字：x/y 是数字串左上角，便于在标签后左对齐。 */
static void draw_berry_digits_at(HDC hdc, int value, int x, int y)
{
    draw_berry_digits_sized(hdc, value, x, y, 16, 20);
}

/* 居中版本：cx/cy 是整串数字（不是单个数字格）的中心。 */
static void draw_berry_number(HDC hdc, int value, int cx, int cy)
{
    wchar_t buf[16];
    int n = swprintf(buf, 16, L"%d", value);
    const int cw = 16, ch = 20;
    if (n <= 0) return;
    draw_berry_digits_at(hdc, value, cx - n * cw / 2, cy - ch / 2);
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
    if (pct <= 82) return;
    {
        int t = pct - 82;
        *dy += -(18 - t) * 6 / 18;                 /* 在插值位置上叠加上扬回弹 */
        if (t > 9) *dx += ((t / 5) & 1) ? 2 : -2;  /* 落地横向小抖动 */
    }
}

static void gem_visual(cell_t p, gem_t marker, gem_t *base, fx_kind_t *fx, const wchar_t **glyph)
{
    int k = FX_NONE;
    gem_t c = GEM_EMPTY;
    if (g_fx_view != NULL) {
        if (p.r >= 0 && p.r < BOARD_ROWS && p.c >= 0 && p.c < BOARD_COLS) {
            unsigned char code = g_fx_view[p.r * BOARD_COLS + p.c];
            k = code >> 4;
            c = (gem_t)(code & 15);
        }
    } else {
        k = match_fx_kind(p);
        c = match_fx_color(p);
    }
    *fx = (fx_kind_t)k;
    *base = marker;

    /* 特殊宝石不写字：横/竖靠抖动箭头，炸弹靠全身金光，彩虹靠彩环。 */
    if (k > FX_NONE || marker >= GEM_CROSS) {
        *glyph = L"";
    } else {
        *glyph = GEM_GLYPH[(marker >= 0 && marker < GEM_KIND_NUM) ? marker : GEM_EMPTY];
    }

    if (k > FX_NONE && c >= GEM_R && c <= GEM_B) *base = c;   /* 特殊宝石保留原色 */
}

static void draw_gold_glow(HDC hdc, int x, int y, int inset)
{
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    HPEN p1 = CreatePen(PS_SOLID, 4, RGB(255, 196, 0));
    HPEN p2 = CreatePen(PS_SOLID, 2, RGB(255, 246, 160));
    HGDIOBJ oldPen = SelectObject(hdc, p1);

    RoundRect(hdc, x + inset - 2, y + inset - 2,
              x + CELL_W - inset + 2, y + CELL_H - inset + 2, 16, 16);
    SelectObject(hdc, p2);
    RoundRect(hdc, x + inset + 3, y + inset + 3,
              x + CELL_W - inset - 3, y + CELL_H - inset - 3, 12, 12);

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
        int cy = y + CELL_H / 2;
        int left  = x + inset - 2 + dx;
        int right = x + CELL_W - inset + 2 + dx;
        chevron_path_h(hdc, left, right, cy, 10);
        SelectObject(hdc, lit);
        chevron_path_h(hdc, left, right, cy, 10);
    } else {
        int cx = x + CELL_W / 2;
        int top    = y + inset - 2 + dy;
        int bottom = y + CELL_H - inset + 2 + dy;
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
    int cx = x + CELL_W / 2;
    int cy = y + CELL_H / 2;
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
              x + CELL_W - inset + 7 + lift2 / 3, y + CELL_H - inset + 8 - lift2,
              21, 21);
    SelectObject(hdc, halo1);
    RoundRect(hdc, x + inset - 5 - lift1 / 3, y + inset - 6 - lift1,
              x + CELL_W - inset + 5 + lift1 / 3, y + CELL_H - inset + 6 - lift1,
              19, 19);

    SelectObject(hdc, edge1);
    RoundRect(hdc, x + inset - 4, y + inset - 4,
              x + CELL_W - inset + 4, y + CELL_H - inset + 4, 18, 18);
    SelectObject(hdc, edge2);
    RoundRect(hdc, x + inset, y + inset,
              x + CELL_W - inset, y + CELL_H - inset, 15, 15);
    SelectObject(hdc, edge3);
    RoundRect(hdc, x + inset + 3, y + inset + 3,
              x + CELL_W - inset - 3, y + CELL_H - inset - 3, 12, 12);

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
                  x + CELL_W - inset + 4 - i, y + CELL_H - inset + 4 - i,
                  18 - i, 18 - i);
    }

    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    for (int i = 0; i < 5; ++i) DeleteObject(pens[i]);
}

/* 五颗普通宝石的切面图（assets/gem_*.bmp），底色调成和棋盘底板一致，
   这样缩放、下落、裁剪时不用额外处理透明通道。 */
static void draw_gem_sprite(HDC hdc, int base, int x, int y, int size)
{
    HGDIOBJ old;
    if (!g_sprite_dc || base < GEM_R || base > GEM_B || !g_gem_bmp[base]) return;
    if (size < 8) size = 8;
    old = SelectObject(g_sprite_dc, g_gem_bmp[base]);
    SetStretchBltMode(hdc, HALFTONE);
    StretchBlt(hdc, x, y, size, size, g_sprite_dc, 0, 0, 111, 111, SRCCOPY);
    SelectObject(g_sprite_dc, old);
}

static void draw_special_sprite(HDC hdc, int which, int x, int y, int size)
{
    HGDIOBJ old;
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    if (!g_sprite_dc || which < 0 || which > 1 || !g_special_bmp[which]) return;
    old = SelectObject(g_sprite_dc, g_special_bmp[which]);
    AlphaBlend(hdc, x, y, size, size, g_sprite_dc, 0, 0, 111, 111, blend);
    SelectObject(g_sprite_dc, old);
}

static void draw_special_bitmap(HDC hdc, HBITMAP bmp, int x, int y, int size)
{
    HGDIOBJ old;
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    if (!g_sprite_dc || !bmp) return;
    old = SelectObject(g_sprite_dc, bmp);
    AlphaBlend(hdc, x, y, size, size, g_sprite_dc, 0, 0, 111, 111, blend);
    SelectObject(g_sprite_dc, old);
}

static void draw_gem_at(HDC hdc, cell_t pos, gem_t marker, int x, int y,
                        int shrink, int force_glow)
{
    gem_t base;
    fx_kind_t fx;
    const wchar_t *glyph;
    int idx, inset, has_sprite = 0, custom_fx = 0;
    int bomb_fx;
    HBRUSH br;

    gem_visual(pos, marker, &base, &fx, &glyph);
    bomb_fx = (fx == FX_BOMB) || (fx == FX_NONE && marker == GEM_CROSS);
    idx = (base >= 0 && base < GEM_KIND_NUM) ? base : GEM_EMPTY;
    inset = PAD + shrink;
    if (inset > CELL_W / 2 - 5) inset = CELL_W / 2 - 5;
    if (fx == FX_RAINBOW && g_special_bmp[0] && g_sprite_dc) {
        draw_special_sprite(hdc, 0, x + shrink,
                            y + (CELL_H - CELL_W) / 2 + shrink,
                            CELL_W - 2 * shrink);
        has_sprite = 1;
        custom_fx = 1;
    } else if (bomb_fx && g_special_bmp[1] && g_sprite_dc) {
        HBITMAP bombArt = g_special_bmp[1];
        if (fx == FX_BOMB && base >= GEM_R && base <= GEM_B && g_bomb_color_bmp[base - GEM_R])
            bombArt = g_bomb_color_bmp[base - GEM_R];
        draw_special_bitmap(hdc, bombArt, x + shrink,
                            y + (CELL_H - CELL_W) / 2 + shrink,
                            CELL_W - 2 * shrink);
        has_sprite = 1;
        custom_fx = 1;
    } else if (base >= GEM_R && base <= GEM_B && g_gem_bmp[base] && g_sprite_dc) {
        draw_gem_sprite(hdc, (int)base, x + shrink,
                        y + (CELL_H - CELL_W) / 2 + shrink, CELL_W - 2 * shrink);
        has_sprite = 1;
    } else {
        br = g_brGem[idx];
        if (base == GEM_EMPTY) {
            br = (HBRUSH)GetStockObject(DC_BRUSH);
            SetDCBrushColor(hdc, RGB(246, 238, 221));
        }
        draw_round_rect(hdc, x + inset, y + inset,
                        CELL_W - 2 * inset, CELL_H - 2 * inset, br);
    }

    if (fx != FX_NONE || marker >= GEM_CROSS || force_glow) {
        int row_fx  = (fx == FX_ROW) || (fx == FX_NONE && marker == GEM_ROW);
        int col_fx  = (fx == FX_COL) || (fx == FX_NONE && marker == GEM_COL);
        if (force_glow) {
            draw_gold_glow(hdc, x, y, inset);
        } else if (bomb_fx && !custom_fx) {
            draw_bomb_glow(hdc, x, y, inset);
        } else if (fx == FX_RAINBOW && !custom_fx) {
            draw_rainbow_glow(hdc, x, y, inset);
        }

        if (row_fx)      draw_fx_chevrons(hdc, x, y, inset, 1);
        else if (col_fx) draw_fx_chevrons(hdc, x, y, inset, 0);
        SelectObject(hdc, g_fFx);
    } else if (!has_sprite) {
        SelectObject(hdc, g_fLetter);
    }

    if (!has_sprite && shrink < 18) {
        COLORREF tc = (base == GEM_Y) ? RGB(80, 55, 0) : RGB(255, 255, 255);
        if (force_glow) tc = RGB(255, 240, 120);
        draw_text(hdc, glyph, x, y, CELL_W, CELL_H,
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
    /* 普通宝石改用切面图后，旧版的纯色拖影会显得格格不入，直接不画。 */
    if (base >= GEM_R && base <= GEM_B && g_gem_bmp[base]) return;
    inset = PAD + 10 + level * 5;
    if (inset > CELL_W / 2 - 6) inset = CELL_W / 2 - 6;

    oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    oldBrush = SelectObject(hdc, g_brGemTrail[idx]);
    RoundRect(hdc, x + inset, y + inset,
              x + CELL_W - inset, y + CELL_H - inset, 12, 12);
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
    RoundRect(hdc, x + inset, y + inset, x + CELL_W - inset, y + CELL_H - inset, 14, 14);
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
        cx = x + CELL_W / 2;
        cy = y + CELL_H / 2;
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
        draw_text(hdc, buf, PLAY_CELL_X[0], PLAY_CELL_Y[0] + 100 - pct * 70,
                  PLAY_CELL_X[BOARD_COLS - 1] + CELL_W - PLAY_CELL_X[0], 60,
                  g_fBig, RGB(255, 196, 0),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static void draw_current_board(HDC hdc)
{
    int skip[BOARD_ROWS][BOARD_COLS];
    memset(skip, 0, sizeof skip);
    g_fx_view = NULL;

    if (g_anim.kind == ANIM_NONE) {
        draw_board(hdc, &g_view, NULL, NULL, 0);
    } else if (g_anim.kind == ANIM_SWAP) {
        g_fx_view = g_anim.before_swap_fx;
        int p = phase_percent(SWAP_MS);
        int e = ease100(p);
        int ax, ay, bx, by;
        int horizontal = (g_anim.a.r == g_anim.b.r);
        int arc = e * (100 - e) * 4 * 24 / 10000;
        if ((horizontal && (g_anim.a.r == 0 || g_anim.a.r == BOARD_ROWS - 1))
            || (!horizontal && (g_anim.a.c == 0 || g_anim.a.c == BOARD_COLS - 1)))
            arc = arc * 3 / 4;                       /* 边缘格减小弧度，避免压到边框 */
        skip[g_anim.a.r][g_anim.a.c] = 1;
        skip[g_anim.b.r][g_anim.b.c] = 1;
        draw_board(hdc, &g_anim.before_swap, skip, NULL, 0);

        cell_to_xy(g_anim.a.r, g_anim.a.c, &ax, &ay);
        cell_to_xy(g_anim.b.r, g_anim.b.c, &bx, &by);
        /* 两颗交换的宝石走方向相反的轻微弧线，不在中点完全重叠。
           原来直线相向移动，后画的一颗会把先画的（尤其直线特效）整个遮住。 */
        int adx = 0, ady = 0, bdx = 0, bdy = 0;
        if (horizontal) {
            ady = -arc;
            bdy = arc;
        } else {
            adx = -arc;
            bdx = arc;
        }
        draw_gem_at(hdc, g_anim.a, g_anim.before_swap.grid[g_anim.a.r][g_anim.a.c],
                    lerp_int(ax, bx, e) + adx, lerp_int(ay, by, e) + ady, 0, 0);
        draw_gem_at(hdc, g_anim.b, g_anim.before_swap.grid[g_anim.b.r][g_anim.b.c],
                    lerp_int(bx, ax, e) + bdx, lerp_int(by, ay, e) + bdy, 0, 0);
    } else if (g_anim.kind == ANIM_CLEAR) {
        round_t *rd = &g_anim.tr.rounds[g_anim.round];
        g_fx_view = rd->fx_before;
        int p = phase_percent(CLEAR_MS);
        draw_board(hdc, &rd->before, NULL, &rd->cleared, p);
        draw_clear_effects(hdc, rd, p);
    } else if (g_anim.kind == ANIM_FALL) {
        round_t *rd = &g_anim.tr.rounds[g_anim.round];
        g_fx_view = rd->fx_after;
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
        IntersectClipRect(hdc, PLAY_CELL_X[0], PLAY_CELL_Y[0],
                          PLAY_CELL_X[BOARD_COLS - 1] + CELL_W,
                          PLAY_CELL_Y[BOARD_ROWS - 1] + CELL_H);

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
                start_y = PLAY_CELL_Y[0] - CELL_W;   /* 从棋盘上沿外一格进入 */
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
    g_fx_view = NULL;

    if (g_sel_r >= 0 && g_sel_c >= 0)
        draw_frame(hdc, g_sel_r, g_sel_c, RGB(94, 67, 158), 4, 1);

    /* 提示的两颗宝石同步闪烁；600ms 一亮一灭，节奏比原来的 180ms 慢。 */
    if (g_hint_a.r >= 0 && g_hint_b.r >= 0 && ((GetTickCount() / 600) & 1)) {
        COLORREF hc = RGB(255, 170, 0);
        draw_frame(hdc, g_hint_a.r, g_hint_a.c, hc, 4, 2);
        draw_frame(hdc, g_hint_b.r, g_hint_b.c, hc, 4, 2);
    }
}

/* ============================================================
   关卡图页（v0.8）
   节点顺序、后继关系、名字全部从 B 的 levelmap 接口读取；
   解锁状态、最佳成绩、小红果全部从 C 的 profile_t 读取。
   UI 只保存“节点画在底图的哪里”，不复制关卡规则。
   ============================================================ */
static int g_hover_level = -1;

static void map_node_xy(int id, int *x, int *y)
{
    /* 按校园地图参考图上 10 个地标的相对位置换算，千分比避免浮点。 */
    static const int px[LEVELMAP_NODE_COUNT] = {
        136, 269, 403, 551, 708, 667, 637, 779, 787, 913
    };
    static const int py[LEVELMAP_NODE_COUNT] = {
        419, 320, 408, 514, 227, 589, 723, 647, 766, 715
    };
    *x = MAP_X + MAP_W * px[id] / 1000;
    *y = MAP_Y + MAP_H * py[id] / 1000;
}

static int hit_map_node(int x, int y)
{
    for (int id = 0; id < g_level_node_count; ++id) {
        int nx, ny, dx, dy;
        map_node_xy(id, &nx, &ny);
        dx = x - nx;
        dy = y - ny;
        if (dx * dx + dy * dy <= 33 * 33) return id;
    }
    return -1;
}

/* 未解锁关卡的小锁标记：奶白小圆牌上画一把棕色小挂锁。 */
static void draw_lock_badge(HDC hdc, int cx, int cy)
{
    const int r = 15;
    HPEN edge = CreatePen(PS_SOLID, 3, RGB(96, 64, 46));
    HPEN shackle_pen = CreatePen(PS_SOLID, 3, RGB(96, 64, 46));
    HBRUSH cream = CreateSolidBrush(RGB(255, 246, 222));
    HBRUSH body_brush = CreateSolidBrush(RGB(116, 78, 54));
    HBRUSH keyhole_brush = CreateSolidBrush(RGB(255, 243, 212));
    HGDIOBJ old_brush = SelectObject(hdc, cream);
    HGDIOBJ old_pen = SelectObject(hdc, edge);

    Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);

    /* 锁梁 */
    SelectObject(hdc, GetStockObject(NULL_BRUSH));
    SelectObject(hdc, shackle_pen);
    RoundRect(hdc, cx - 7, cy - 12, cx + 7, cy + 2, 12, 12);

    /* 锁身 */
    SelectObject(hdc, body_brush);
    SelectObject(hdc, GetStockObject(NULL_PEN));
    RoundRect(hdc, cx - 10, cy - 3, cx + 10, cy + 10, 5, 5);

    /* 钥匙孔 */
    SelectObject(hdc, keyhole_brush);
    Ellipse(hdc, cx - 2, cy + 1, cx + 2, cy + 5);

    SelectObject(hdc, old_pen);
    SelectObject(hdc, old_brush);
    DeleteObject(keyhole_brush);
    DeleteObject(body_brush);
    DeleteObject(cream);
    DeleteObject(shackle_pen);
    DeleteObject(edge);
}

static void draw_map_node(HDC hdc, int id, int hovered)
{
    int x = 0, y = 0;
    int unlocked = g_profile.levels[id].unlocked != 0;
    int best = g_profile.levels[id].best_stars;
    map_node_xy(id, &x, &y);

    /* 十关全部用同一套圆牌：同尺寸、同配色、同棕色描边，只显示数字。 */
    if (unlocked && (best == 0 || hovered)) {
        int rx = 35, ry = 35;
        if (best == 0) {
            /* 16ms 定时器在重绘：让当前可挑战关卡的描边轻轻呼吸。 */
            DWORD phase = GetTickCount() % 1400;
            int beat = (int)(phase < 700 ? phase : 1400 - phase);
            rx += beat * 2 / 700;
            ry += beat * 2 / 700;
        }
        HPEN edge = CreatePen(PS_SOLID, hovered ? 6 : 5, RGB(255, 252, 224));
        HPEN core = CreatePen(PS_SOLID, hovered ? 3 : 2, RGB(255, 188, 40));
        HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        HGDIOBJ oldPen = SelectObject(hdc, edge);
        Ellipse(hdc, x - rx, y - ry, x + rx, y + ry);
        SelectObject(hdc, core);
        Ellipse(hdc, x - rx + 2, y - ry + 2, x + rx - 2, y + ry - 2);
        SelectObject(hdc, oldPen);
        SelectObject(hdc, oldBrush);
        DeleteObject(core);
        DeleteObject(edge);
    }

    {
        HBRUSH outer = CreateSolidBrush(RGB(255, 248, 229));
        HPEN outer_pen = CreatePen(PS_SOLID, 3, RGB(96, 64, 46));
        HBRUSH fill = CreateSolidBrush(unlocked ? RGB(250, 203, 87) : RGB(215, 205, 189));
        HBRUSH inner = CreateSolidBrush(unlocked ? RGB(255, 224, 119) : RGB(230, 221, 207));
        HGDIOBJ old_brush = SelectObject(hdc, outer);
        HGDIOBJ old_pen = SelectObject(hdc, outer_pen);
        Ellipse(hdc, x - 33, y - 33, x + 33, y + 33);
        SelectObject(hdc, GetStockObject(NULL_PEN));
        SelectObject(hdc, fill);
        Ellipse(hdc, x - 28, y - 28, x + 28, y + 28);
        SelectObject(hdc, inner);
        Ellipse(hdc, x - 24, y - 24, x + 24, y + 24);
        SelectObject(hdc, old_pen);
        SelectObject(hdc, old_brush);
        DeleteObject(inner);
        DeleteObject(fill);
        DeleteObject(outer_pen);
        DeleteObject(outer);
    }
    {
        wchar_t number[8];
        swprintf(number, 8, L"%d", id + 1);
        draw_text(hdc, number, x - 24, y - 24, 48, 48, g_fBig,
                  unlocked ? RGB(96, 64, 46) : RGB(126, 114, 100),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    if (!unlocked) {
        /* 锁着的关卡用同款灰化圆牌，并在右下角叠一个小锁。 */
        draw_lock_badge(hdc, x + 22, y + 22);
        return;
    }

    if (unlocked && best >= 1 && best <= META_MAX_STARS) {
        HBRUSH star_pill = CreateSolidBrush(RGB(255, 249, 225));
        HPEN star_edge = CreatePen(PS_SOLID, 2, RGB(153, 106, 51));
        HGDIOBJ old_brush = SelectObject(hdc, star_pill);
        HGDIOBJ old_pen = SelectObject(hdc, star_edge);
        RoundRect(hdc, x - 36, y + 27, x + 36, y + 54, 16, 16);
        SelectObject(hdc, old_pen);
        SelectObject(hdc, old_brush);
        DeleteObject(star_edge);
        DeleteObject(star_pill);
        for (int i = 0; i < META_MAX_STARS; ++i) {
            int sx = x - 24 + i * 24;
            if (i < best) {
                /* 已得到的星：亮黄色，带棕色描边，奶白底上更醒目。 */
                for (int oy = -1; oy <= 1; ++oy) {
                    for (int ox = -1; ox <= 1; ++ox) {
                        if (ox == 0 && oy == 0) continue;
                        draw_text(hdc, L"★", sx - 12 + ox, y + 28 + oy, 24, 24,
                                  g_fStar, RGB(128, 78, 28),
                                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    }
                }
                draw_text(hdc, L"★", sx - 12, y + 28, 24, 24, g_fStar,
                          RGB(255, 199, 48), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else {
                /* 没拿到的星：保留原来的棕色，表示空位。 */
                draw_text(hdc, L"★", sx - 12, y + 28, 24, 24, g_fStar,
                          RGB(124, 65, 12), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        }
    }
}

static void paint_map(HDC hdc)
{
    wchar_t buf[240], name[80];

    paint_page_bg(hdc);

    if (g_map_bmp) {
        BITMAP bm;
        HDC src = CreateCompatibleDC(hdc);
        HGDIOBJ old = SelectObject(src, g_map_bmp);
        if (GetObjectW(g_map_bmp, sizeof bm, &bm) != 0) {
            SetStretchBltMode(hdc, HALFTONE);
            SetBrushOrgEx(hdc, 0, 0, NULL);
            StretchBlt(hdc, MAP_X, MAP_Y, MAP_W, MAP_H, src, 0, 0,
                       bm.bmWidth, bm.bmHeight, SRCCOPY);
        }
        SelectObject(src, old);
        DeleteDC(src);
    } else {
        draw_round_rect(hdc, MAP_X, MAP_Y, MAP_W, MAP_H, g_brPanel);
        draw_text(hdc, L"没有找到 assets\\campus_map.bmp", MAP_X, MAP_Y + 280,
                  MAP_W, 40, g_fMid, RGB(120, 40, 70),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    {
        int saved = SaveDC(hdc);
        IntersectClipRect(hdc, MAP_X, MAP_Y, MAP_X + MAP_W, MAP_Y + MAP_H);
        for (int id = 0; id < g_level_node_count; ++id)
            draw_map_node(hdc, id, id == g_hover_level);
        RestoreDC(hdc, saved);
    }

    /* 新主界面已经画好标题、?, 商店袋和小红果框；这里只叠实时余额和悬停描边。 */
    {
        if (g_hover_rules_btn) {
            HPEN glow = CreatePen(PS_SOLID, 3, RGB(255, 205, 82));
            HGDIOBJ oldPen = SelectObject(hdc, glow);
            HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Ellipse(hdc, MAP_RULES_X - 4, MAP_RULES_Y - 4,
                    MAP_RULES_X + MAP_RULES_W + 4, MAP_RULES_Y + MAP_RULES_H + 4);
            SelectObject(hdc, oldBrush);
            SelectObject(hdc, oldPen);
            DeleteObject(glow);
        }
        if (g_hover_shop_entry) {
            HPEN glow = CreatePen(PS_SOLID, 3, RGB(255, 205, 82));
            HGDIOBJ oldPen = SelectObject(hdc, glow);
            HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Ellipse(hdc, MAP_SHOP_X - 4, MAP_SHOP_Y - 4,
                    MAP_SHOP_X + MAP_SHOP_W + 4, MAP_SHOP_Y + MAP_SHOP_H + 4);
            SelectObject(hdc, oldBrush);
            SelectObject(hdc, oldPen);
            DeleteObject(glow);
        }
        draw_berry_number(hdc, g_profile.berries, 718, 70);
    }

    /* 没有动态消息时保留生成图自带的底部提示；只有关卡返回等结果才临时盖一层。 */
    if (g_msg[0] != 0) {
        int tx = 252, ty = 633;
        int tw = 448, th = 62;
        HBRUSH tip = CreateSolidBrush(RGB(255, 250, 232));
        draw_round_rect(hdc, tx, ty, tw, th, tip);
        draw_text(hdc, g_msg, tx + 8, ty, tw - 16, th, g_fMid, RGB(85, 72, 58),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DeleteObject(tip);
    }
    draw_text(hdc, L"v1.6.1", WIN_W - 205, WIN_H - 22, 180, 18, g_fSmall,
              RGB(150, 140, 96), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

/* ============================================================
   商店页（v1.6.1）
   商品信息全部来自 shop.h 的 SHOP_ITEMS[] 和 shop_can_buy()；
   界面只负责排版、点击和购买成功后的存档。商品表加项后本循环自动绘制。
   ============================================================ */
static int hit_map_shop_entry(int x, int y)
{
    return x >= MAP_SHOP_X && x < MAP_SHOP_X + MAP_SHOP_W
        && y >= MAP_SHOP_Y && y < MAP_SHOP_Y + MAP_SHOP_H;
}

static int hit_map_rules_button(int x, int y)
{
    return x >= MAP_RULES_X && x < MAP_RULES_X + MAP_RULES_W
        && y >= MAP_RULES_Y && y < MAP_RULES_Y + MAP_RULES_H;
}

static int hit_rules_back_button(int x, int y)
{
    /* 玩法说明按原图比例居中适配窗口：右上角金色圆形 X 换算成逻辑坐标。 */
    return x >= 803 && x < 888 && y >= 31 && y < 106;
}

static int hit_shop_back_button(int x, int y)
{
    if (g_shop_bg_bmp)
        return x >= 818 && x < 978 && y >= 24 && y < 120;
    return x >= SHOP_BACK_X && x < SHOP_BACK_X + SHOP_BACK_W
        && y >= SHOP_BACK_Y && y < SHOP_BACK_Y + SHOP_BACK_H;
}

static int hit_shop_buy_button(int x, int y)
{
    if (g_shop_bg_bmp) {
        static const int centers[SHOP_ITEM_KINDS] = { 255, 490, 705 };
        for (int id = 0; id < SHOP_ITEM_KINDS; ++id)
            if (x >= centers[id] - 105 && x < centers[id] + 105
                && y >= 260 && y < 500)
                return id;
        return -1;
    }
    for (int id = 0; id < SHOP_ITEM_KINDS; ++id) {
        int cx = SHOP_CARD_X0 + id * (SHOP_CARD_W + SHOP_CARD_GAP);
        if (x >= cx && x < cx + SHOP_CARD_W
            && y >= SHOP_CARD_Y && y < SHOP_CARD_Y + 350)
            return id;
    }
    return -1;
}

static int hit_shop_confirm_button(int x, int y, int which)
{
    int bx = (which == 1) ? SHOP_CONFIRM_CANCEL_X : SHOP_CONFIRM_OK_X;
    return x >= bx && x < bx + SHOP_CONFIRM_BTN_W
        && y >= SHOP_CONFIRM_BTN_Y && y < SHOP_CONFIRM_BTN_Y + SHOP_CONFIRM_BTN_H;
}

static int hit_shop_detail_back(int x, int y)
{
    return x >= 815 && x < 975 && y >= 48 && y < 128;
}

static int hit_shop_detail_buy(int x, int y)
{
    return x >= 690 && x < 930 && y >= 445 && y < 535;
}

/* 三张成功图的“确定”按钮都在底部中间，取三者并集并留一点描边余量。 */
static int hit_shop_success_confirm(int x, int y)
{
    return x >= 345 && x < 645 && y >= 540 && y < 660;
}

/* ---------------- 新版对局主界面：可点击控件 ---------------- */
static int hit_play_undo_button(int x, int y)
{
    return x >= 600 && x < 770 && y >= 575 && y < 690;
}

static int hit_play_hint_button(int x, int y)
{
    return x >= 770 && x < 945 && y >= 575 && y < 690;
}

/* 右侧三张库存道具卡片的可点击区域。 */
static void play_item_rect(int id, int *x, int *y, int *w, int *h)
{
    /* 锤子/洗牌券的区域一直覆盖到各自右上角的库存角标，点数字也能使用。 */
    static const int bx[SHOP_ITEM_KINDS] = { 610, 725, 838 };
    static const int bw[SHOP_ITEM_KINDS] = { 115, 113, 116 };
    if (id < 0 || id >= SHOP_ITEM_KINDS) return;
    *x = bx[id];
    *y = 425;
    *w = bw[id];
    *h = 132;
}

/* 描边比点击区略宽松，完整包住图标和角标；相邻两张卡各自的描边可以轻微重叠。 */
static void play_item_draw_rect(int id, int *x, int *y, int *w, int *h)
{
    static const int bx[SHOP_ITEM_KINDS] = { 610, 725, 830 };
    static const int bw[SHOP_ITEM_KINDS] = { 117, 116, 125 };
    if (id < 0 || id >= SHOP_ITEM_KINDS) return;
    *x = bx[id];
    *y = 425;
    *w = bw[id];
    *h = 132;
}

static int hit_play_item(int x, int y)
{
    for (int i = 0; i < SHOP_ITEM_KINDS; ++i) {
        int bx, by, bw, bh;
        play_item_rect(i, &bx, &by, &bw, &bh);
        if (x >= bx && x < bx + bw && y >= by && y < by + bh) return i;
    }
    return -1;
}

static int hit_play_shop_button(int x, int y)
{
    return x >= 816 && x < 890 && y >= 20 && y < 94;
}

static int hit_play_settings_button(int x, int y)
{
    return x >= 890 && x < 967 && y >= 20 && y < 94;
}

/* 启动欢迎弹窗中的“确定”按钮（按等比缩放后的位置换算成逻辑坐标）。 */
static int hit_welcome_ok(int x, int y)
{
    return x >= 325 && x < 650 && y >= 468 && y < 596;
}

/* 设置浮层：玩法 / 重开 / 保存 / 读取 / 返回地图 / 关闭 */
#define SETTINGS_ITEM_COUNT 6
static int settings_item_rect(int id, int *x, int *y, int *w, int *h)
{
    static const int bx[SETTINGS_ITEM_COUNT] = { 250, 500, 250, 500, 250, 380 };
    static const int by[SETTINGS_ITEM_COUNT] = { 196, 196, 282, 282, 368, 486 };
    static const int bw[SETTINGS_ITEM_COUNT] = { 230, 230, 230, 230, 480, 220 };
    static const int bh[SETTINGS_ITEM_COUNT] = { 64, 64, 64, 64, 64, 56 };
    if (id < 0 || id >= SETTINGS_ITEM_COUNT) return 0;
    if (x) *x = bx[id];
    if (y) *y = by[id];
    if (w) *w = bw[id];
    if (h) *h = bh[id];
    return 1;
}

static int hit_settings_item(int x, int y)
{
    /* 参考图版设置的点击区域：继续/重开、回地图/玩法、存档/读档、右上角 X。
       弹窗缩到 85% 并居中，先把坐标还原回未缩放时的逻辑坐标再命中。 */
    static const int bx[6] = { 148, 491, 148, 491, 148, 491 };
    static const int by[6] = { 193, 193, 306, 306, 416, 416 };
    static const int bw[6] = { 329, 330, 329, 330, 329, 330 };
    static const int bh[6] = { 99, 100, 99, 98, 100, 100 };
    int ux, uy;
    if (x < DIALOG_SKIN_X || x >= DIALOG_SKIN_X + DIALOG_SKIN_W
        || y < DIALOG_SKIN_Y || y >= DIALOG_SKIN_Y + DIALOG_SKIN_H) return -1;
    ux = (x - DIALOG_SKIN_X) * 100 / 85;
    uy = (y - DIALOG_SKIN_Y) * 100 / 85;
    for (int id = 0; id < 6; ++id)
        if (ux >= bx[id] && ux < bx[id] + bw[id] && uy >= by[id] && uy < by[id] + bh[id]) return id;
    /* 底部“关闭设置”已从图里删除；仅保留右上角 X。 */
    if (ux >= 802 && ux < 890 && uy >= 45 && uy < 134) return 6;
    return -1;
}

/* 过关且下一关已经解锁时，结算弹窗才出现“下一关”按钮。 */
static int result_can_go_next(void)
{
    level_result_t rr;
    int next = g.level + 1;
    if (g.state != ST_OVER || g_anim.kind != ANIM_NONE) return 0;
    if (next < 0 || next >= LEVELMAP_NODE_COUNT || next >= g_level_node_count) return 0;
    controller_result(&g, &rr);
    return rr.win && g_profile.levels[next].unlocked;
}

/* 参考图版结算按本次星级和最佳成绩选图：1–3 星各有对应的金星数量和
   +1/+2/+3 奖励，不把参考图里的“三星/+3”写死。
   最后一关没有下一关可去，同样用新版插画，只把其中的“下一关”换成通关徽章。 */
static HBITMAP win_skin_for_result(void)
{
    int stars = g_last_stars;
    int best;
    if (g.state != ST_OVER || g_anim.kind != ANIM_NONE || !g_last_saved) return NULL;
    if (g_last_reward != stars) return NULL;
    if (stars < 1 || stars > META_MAX_STARS) return NULL;
    best = g_profile.levels[g.level].best_stars;
    if (best < stars || best > META_MAX_STARS) return NULL;
    if ((g.level + 1 >= g_level_node_count || g.level + 1 >= LEVELMAP_NODE_COUNT)
        && stars == 3 && best == 3 && g_all_clear_bmp)
        return g_all_clear_bmp;
    return g_win_skin_bmp[stars - 1][best - 1];
}

static int win_skin_active(void)
{
    return win_skin_for_result() != NULL;
}

static void result_next_button_rect(int *x, int *y, int *w, int *h)
{
    if (win_skin_active()) {
        if (x) *x = DIALOG_SKIN_X + 295 * 85 / 100;
        if (y) *y = DIALOG_SKIN_Y + 449 * 85 / 100;
        if (w) *w = 355 * 85 / 100;
        if (h) *h = 90 * 85 / 100;
        return;
    }
    if (x) *x = 228;
    if (y) *y = 466;
    if (w) *w = 196;
    if (h) *h = 46;
}

static int hit_result_next_button(int x, int y)
{
    int bx, by, bw, bh;
    if (!result_can_go_next()) return 0;
    result_next_button_rect(&bx, &by, &bw, &bh);
    return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

/* 新版“挑战失败”插画：步数耗尽且未过关时显示，不等同于胜利星级图。 */
static int lose_skin_active(void)
{
    return g_lose_skin_bmp != NULL && g.state == ST_OVER && g_anim.kind == ANIM_NONE
           && g_last_stars == 0;
}

/* 结算弹窗的两个次要按键：有“下一关”时放在其下方，否则占原来的底部快捷键行。 */
static void result_secondary_button_rect(int which, int *x, int *y, int *w, int *h)
{
    if (win_skin_active()) {
        if (which == 0) {
            if (x) *x = DIALOG_SKIN_X + 244 * 85 / 100;
            if (y) *y = DIALOG_SKIN_Y + 546 * 85 / 100;
            if (w) *w = 224 * 85 / 100;
            if (h) *h = 80 * 85 / 100;
        } else {
            if (x) *x = DIALOG_SKIN_X + 485 * 85 / 100;
            if (y) *y = DIALOG_SKIN_Y + 546 * 85 / 100;
            if (w) *w = 228 * 85 / 100;
            if (h) *h = 80 * 85 / 100;
        }
        return;
    }
    if (lose_skin_active()) {
        /* 新版失败插画里两枚按钮的命中框（源图 1448×1086 等比放到 1470×1110）。 */
        if (which == 0) {
            if (x) *x = 168;
            if (y) *y = 468;
            if (w) *w = 315;
            if (h) *h = 106;
        } else {
            if (x) *x = 495;
            if (y) *y = 468;
            if (w) *w = 328;
            if (h) *h = 106;
        }
        return;
    }
    int row_y = result_can_go_next() ? 520 : 482;
    if (x) *x = 99 + which * 232;
    if (y) *y = row_y;
    if (w) *w = 222;
    if (h) *h = 40;
}

static int hit_result_secondary_button(int x, int y, int which)
{
    int bx, by, bw, bh;
    if (g.state != ST_OVER || g_anim.kind != ANIM_NONE) return 0;
    result_secondary_button_rect(which, &bx, &by, &bw, &bh);
    return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

static void play_open_settings(void)
{
    if (g_screen != SCR_PLAY || g.state != ST_WAIT || g_anim.kind != ANIM_NONE)
        return;
    g_item_mode = 0;
    g_settings_open = 1;
    g_hover_play_btn = 0;
    g_hover_settings_item = -1;
}

static void play_close_settings(void)
{
    g_settings_open = 0;
    g_hover_play_btn = 0;
    g_hover_settings_item = -1;
}

static void draw_berry_icon(HDC hdc, int cx, int cy, int r)
{
    if (g_map_berry_bmp && g_sprite_dc) {
        HGDIOBJ old = SelectObject(g_sprite_dc, g_map_berry_bmp);
        SetStretchBltMode(hdc, HALFTONE);
        StretchBlt(hdc, cx - r, cy - r, r * 2, r * 2,
                   g_sprite_dc, 0, 0, 72, 72, SRCCOPY);
        SelectObject(g_sprite_dc, old);
        return;
    }
    HBRUSH red = CreateSolidBrush(RGB(222, 68, 82));
    HBRUSH shine = CreateSolidBrush(RGB(255, 190, 185));
    HGDIOBJ oldBrush = SelectObject(hdc, red);
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(hdc, shine);
    Ellipse(hdc, cx - r * 3 / 5, cy - r * 3 / 5,
            cx - r / 5, cy - r / 5);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(shine);
    DeleteObject(red);
}

/* 商店里的木质货架：道具图标坐在层板上，下面有小托架。 */
static void draw_shop_shelf(HDC hdc, int x, int y, int w)
{
    RECT r;
    HBRUSH brush;

    brush = CreateSolidBrush(RGB(245, 211, 151));
    SetRect(&r, x, y, x + w, y + 5);
    FillRect(hdc, &r, brush);
    DeleteObject(brush);

    brush = CreateSolidBrush(RGB(217, 163, 91));
    SetRect(&r, x, y + 5, x + w, y + 16);
    FillRect(hdc, &r, brush);
    DeleteObject(brush);

    brush = CreateSolidBrush(RGB(158, 105, 56));
    SetRect(&r, x, y + 16, x + w, y + 21);
    FillRect(hdc, &r, brush);
    DeleteObject(brush);

    brush = CreateSolidBrush(RGB(190, 128, 68));
    SetRect(&r, x + 18, y + 21, x + 34, y + 31);
    FillRect(hdc, &r, brush);
    SetRect(&r, x + w - 34, y + 21, x + w - 18, y + 31);
    FillRect(hdc, &r, brush);
    DeleteObject(brush);
}

/* 点击货架上的道具后，弹出的购买确认框。 */
static void draw_shop_confirm(HDC hdc)
{
    int id = g_shop_confirm;
    wchar_t name[80], buf[200];
    int x = SHOP_CONFIRM_X, y = SHOP_CONFIRM_Y;
    int cx;
    if (id < 0 || id >= SHOP_ITEM_KINDS) return;

    HBRUSH shadow = CreateSolidBrush(RGB(183, 158, 120));
    HBRUSH frame = CreateSolidBrush(RGB(100, 66, 43));
    HBRUSH panel = CreateSolidBrush(RGB(255, 251, 239));
    draw_round_rect(hdc, x + 7, y + 8, SHOP_CONFIRM_W, SHOP_CONFIRM_H, shadow);
    draw_round_rect(hdc, x, y, SHOP_CONFIRM_W, SHOP_CONFIRM_H, frame);
    draw_round_rect(hdc, x + 4, y + 4, SHOP_CONFIRM_W - 8, SHOP_CONFIRM_H - 8, panel);
    DeleteObject(shadow);
    DeleteObject(frame);
    DeleteObject(panel);

    draw_text(hdc, L"确认购买", x, y + 14, SHOP_CONFIRM_W, 54, g_fBig,
              RGB(76, 53, 39), DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (g_shop_icon_bmp[id] && g_sprite_dc) {
        HGDIOBJ old = SelectObject(g_sprite_dc, g_shop_icon_bmp[id]);
        SetStretchBltMode(hdc, HALFTONE);
        StretchBlt(hdc, x + 48, y + 80, 118, 118,
                   g_sprite_dc, 0, 0, 204, 204, SRCCOPY);
        SelectObject(g_sprite_dc, old);
    }

    utf8_to_wide(SHOP_ITEMS[id].name, name, 80);
    draw_text(hdc, name, x + 180, y + 80, 290, 48, g_fBig, RGB(71, 48, 115),
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    swprintf(buf, 200, L"需要 %d 颗小红果", SHOP_ITEMS[id].price);
    draw_text(hdc, buf, x + 182, y + 132, 290, 36, g_fMid, RGB(104, 82, 57),
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    swprintf(buf, 200, L"现有 %d 颗，买完剩 %d 颗", g_profile.berries,
             g_profile.berries - SHOP_ITEMS[id].price);
    draw_text(hdc, buf, x + 182, y + 168, 300, 34, g_fSmall, RGB(133, 110, 78),
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    {
        HBRUSH cancel = CreateSolidBrush(g_hover_confirm == 1
            ? RGB(248, 228, 170) : RGB(236, 222, 190));
        draw_round_rect(hdc, SHOP_CONFIRM_CANCEL_X, SHOP_CONFIRM_BTN_Y,
                        SHOP_CONFIRM_BTN_W, SHOP_CONFIRM_BTN_H, cancel);
        DeleteObject(cancel);
        draw_text(hdc, L"取消", SHOP_CONFIRM_CANCEL_X, SHOP_CONFIRM_BTN_Y,
                  SHOP_CONFIRM_BTN_W, SHOP_CONFIRM_BTN_H, g_fMid, RGB(104, 80, 52),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    {
        HBRUSH ok = CreateSolidBrush(g_hover_confirm == 2
            ? RGB(74, 162, 104) : RGB(55, 127, 83));
        draw_round_rect(hdc, SHOP_CONFIRM_OK_X, SHOP_CONFIRM_BTN_Y,
                        SHOP_CONFIRM_BTN_W, SHOP_CONFIRM_BTN_H, ok);
        DeleteObject(ok);
        draw_text(hdc, L"确定购买", SHOP_CONFIRM_OK_X, SHOP_CONFIRM_BTN_Y,
                  SHOP_CONFIRM_BTN_W, SHOP_CONFIRM_BTN_H, g_fMid, RGB(255, 255, 245),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

/* 商品详情页：整张图沿用新商店插图，只填当前拥有数量、余额和购买反馈。 */
static void paint_shop_detail(HDC hdc)
{
    int id = g_shop_confirm;
    HGDIOBJ old;
    if (id < 0 || id >= SHOP_ITEM_KINDS) return;
    int cannot_buy = !shop_can_buy(&g_profile, id);
    HBITMAP detail_art = cannot_buy && g_shop_detail_disabled_bmp[id]
        ? g_shop_detail_disabled_bmp[id] : g_shop_detail_bmp[id];
    if (!detail_art || !g_sprite_dc) {
        draw_shop_confirm(hdc);
        return;
    }
    old = SelectObject(g_sprite_dc, detail_art);
    SetStretchBltMode(hdc, HALFTONE);
    StretchBlt(hdc, 0, 0, WIN_W, WIN_H, g_sprite_dc, 0, 0, 1470, 1110, SRCCOPY);
    SelectObject(g_sprite_dc, old);

    /* 可购买用原图；余额不足时改用灰色“购买”和提示语的底图。
       两套图的胶囊框/拥有量位置略有差异，分别按各自的原数字位置对齐。 */
    static const int wallet_value_y[SHOP_ITEM_KINDS] = { 94, 86, 90 };
    static const int wallet_value_y_disabled[SHOP_ITEM_KINDS] = { 96, 85, 90 };
    static const int wallet_value_x_disabled[SHOP_ITEM_KINDS] = { 756, 762, 761 };
    draw_berry_number(hdc, g_profile.berries,
                      cannot_buy ? wallet_value_x_disabled[id] : 760,
                      cannot_buy ? wallet_value_y_disabled[id] : wallet_value_y[id]);

    /* 三张详情底图中“当前拥有：”的位置略有差异，数字从各自冒号后方左对齐落下。 */
    {
        static const int own_x[SHOP_ITEM_KINDS] = { 744, 734, 740 };
        static const int own_cy[SHOP_ITEM_KINDS] = { 381, 382, 386 };
        static const int own_x_disabled[SHOP_ITEM_KINDS] = { 741, 735, 739 };
        static const int own_cy_disabled[SHOP_ITEM_KINDS] = { 386, 385, 388 };
        draw_berry_digits_sized(hdc, g_profile.items[id],
                                cannot_buy ? own_x_disabled[id] : own_x[id],
                                (cannot_buy ? own_cy_disabled[id] : own_cy[id]) - 15,
                                24, 30);
    }

    /* 默认保留详情图自带的提示条。余额不足等失败提示沿用原图的圆角底框、
       警示图标和文字区；成功购买不在这里叠字，直接用整张成功页展示。 */
    if (wcscmp(g_shop_msg, L"点击道具查看详情并购买吧！") != 0
        && !(cannot_buy && wcscmp(g_shop_msg, L"小红果不够哦，加油闯关吧！") == 0)) {
        static const COLORREF notice_bg[SHOP_ITEM_KINDS] = {
            RGB(253, 235, 198), RGB(254, 232, 198), RGB(253, 229, 195)
        };
        static const COLORREF notice_ink[SHOP_ITEM_KINDS] = {
            RGB(171, 104, 60), RGB(187, 112, 70), RGB(190, 120, 76)
        };
        HBRUSH bar = CreateSolidBrush(notice_bg[id]);
        draw_round_rect(hdc, 282, 580, 444, 48, bar);
        DeleteObject(bar);
        /* 文字框比清字底块宽，长句（“洗牌券 +1 · 剩 N 颗 · 已保存”）也能完整显示。 */
        draw_text(hdc, g_shop_msg, 240, 580, 540, 48, g_fNotice, notice_ink[id],
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

/* 购买成功页：整张使用提供的三张结果图，文字已在图里，不再改写或叠加。 */
static void paint_shop_success(HDC hdc)
{
    int id = g_shop_success;
    HGDIOBJ old;
    if (id < 0 || id >= SHOP_ITEM_KINDS || !g_shop_success_bmp[id] || !g_sprite_dc) return;
    old = SelectObject(g_sprite_dc, g_shop_success_bmp[id]);
    SetStretchBltMode(hdc, HALFTONE);
    StretchBlt(hdc, 0, 0, WIN_W, WIN_H, g_sprite_dc, 0, 0, 1470, 1110, SRCCOPY);
    SelectObject(g_sprite_dc, old);
}

/* 新版商店：用生成的整页货架图做底，叠回游戏自己的道具图标和实时数据。 */
static void paint_shop_ai(HDC hdc)
{
    if (g_shop_confirm >= 0) {
        paint_shop_detail(hdc);
        return;
    }
    wchar_t buf[40];
    HGDIOBJ old = SelectObject(g_sprite_dc, g_shop_bg_bmp);
    SetStretchBltMode(hdc, HALFTONE);
    StretchBlt(hdc, 0, 0, WIN_W, WIN_H, g_sprite_dc, 0, 0, 1470, 1110, SRCCOPY);
    SelectObject(g_sprite_dc, old);

    /* 整张生成图原样使用，只在「小红果」后面的留白里写玩家余额。 */
    /* 高清主界面底图已去掉固定的“23”，余额按新图原数字的位置实时绘制。 */
    draw_berry_number(hdc, g_profile.berries, 763, 98);

    /* 默认提示直接用生成图里的文字；只有购买/余额不足等动态结果才盖一条提示。 */
    if (wcscmp(g_shop_msg, L"点击道具查看详情并购买吧！") != 0) {
        HBRUSH bar = CreateSolidBrush(RGB(255, 249, 230));
        draw_round_rect(hdc, 258, 640, 464, 56, bar);
        DeleteObject(bar);
        draw_text(hdc, g_shop_msg, 268, 640, 444, 56, g_fMid,
                  RGB(100, 75, 20),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

}

static void paint_shop(HDC hdc)
{
    if (g_shop_success >= 0) {
        paint_shop_success(hdc);
        return;
    }
    if (g_shop_bg_bmp && g_sprite_dc) {
        paint_shop_ai(hdc);
        return;
    }
    static const COLORREF card_bg[SHOP_ITEM_KINDS] = {
        RGB(235, 246, 252), RGB(255, 243, 222), RGB(244, 238, 252)
    };
    static const COLORREF accent[SHOP_ITEM_KINDS] = {
        RGB(57, 139, 184), RGB(210, 124, 35), RGB(120, 91, 177)
    };
    wchar_t buf[240], name[80], glyph[2];

    paint_page_bg(hdc);

    /* 顶部：标题、说明、返回按钮、钱包 */
    draw_text(hdc, L"小红果商店", 40, 15, 290, 56, g_fBig,
              RGB(42, 86, 52), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw_text(hdc, L"通关攒果 · 兑换道具", 294, 30, 310, 32, g_fSmall,
              RGB(112, 108, 82), DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    {
        wchar_t *label = (g_shop_return == SCR_MAP) ? L"← 返回地图" : L"← 返回游戏";
        HBRUSH back = CreateSolidBrush(g_hover_back ? RGB(229, 239, 217) : RGB(240, 242, 226));
        draw_round_rect(hdc, SHOP_BACK_X, SHOP_BACK_Y, SHOP_BACK_W, SHOP_BACK_H, back);
        DeleteObject(back);
        draw_text(hdc, label, SHOP_BACK_X, SHOP_BACK_Y,
                  SHOP_BACK_W, SHOP_BACK_H, g_fMid, RGB(66, 96, 62),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    {
        int bx = 752, by = 23, bw = 188, bh = 40;
        HBRUSH pill = CreateSolidBrush(RGB(255, 250, 234));
        draw_round_rect(hdc, bx, by, bw, bh, pill);
        DeleteObject(pill);
        draw_berry_icon(hdc, bx + 22, by + 20, 16);
        swprintf(buf, 240, L"小红果  %d", g_profile.berries);
        draw_text(hdc, buf, bx + 44, by, bw - 48, bh, g_fMid,
                  RGB(124, 48, 30), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    {
        HBRUSH line = CreateSolidBrush(RGB(208, 184, 112));
        RECT lr = { 40, 96, WIN_W - 40, 98 };
        FillRect(hdc, &lr, line);
        DeleteObject(line);
    }

    /* 整页是一座共同的木质货架：三件道具摆在同一条层板上。 */
    {
        HBRUSH shadow = CreateSolidBrush(RGB(201, 184, 149));
        HBRUSH frame = CreateSolidBrush(RGB(108, 72, 45));
        HBRUSH panel = CreateSolidBrush(RGB(255, 247, 228));
        draw_round_rect(hdc, 46, 112, 900, 474, shadow);
        draw_round_rect(hdc, 36, 102, 912, 474, frame);
        draw_round_rect(hdc, 48, 114, 888, 450, panel);
        DeleteObject(shadow);
        DeleteObject(frame);
        DeleteObject(panel);
        HBRUSH rim = CreateSolidBrush(RGB(224, 197, 142));
        RECT rr = { 68, 140, WIN_W - 68, 143 };
        FillRect(hdc, &rr, rim);
        DeleteObject(rim);
    }

    /* 货架上的三件道具：点击整件道具会弹确认框，不再直接购买。 */
    for (int id = 0; id < SHOP_ITEM_KINDS; ++id) {
        int x = SHOP_CARD_X0 + id * (SHOP_CARD_W + SHOP_CARD_GAP);
        int y = SHOP_CARD_Y;
        int cx = x + SHOP_CARD_W / 2;
        int cy = y + 78;
        HGDIOBJ oldBrush, oldPen;

        if (g_hover_buy == id && g_shop_confirm < 0) {
            HBRUSH glow = CreateSolidBrush(RGB(255, 236, 178));
            draw_round_rect(hdc, x + 18, y + 8, SHOP_CARD_W - 36, 142, glow);
            DeleteObject(glow);
        }

        utf8_to_wide(SHOP_ITEMS[id].name, name, 80);
        glyph[0] = name[0];
        glyph[1] = 0;
        if (g_shop_icon_bmp[id] && g_sprite_dc) {
            oldBrush = SelectObject(g_sprite_dc, g_shop_icon_bmp[id]);
            SetStretchBltMode(hdc, HALFTONE);
            StretchBlt(hdc, cx - 68, cy - 68, 136, 136,
                       g_sprite_dc, 0, 0, 204, 204, SRCCOPY);
            SelectObject(g_sprite_dc, oldBrush);
        } else {
            oldBrush = SelectObject(hdc, accent[id]);
            oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
            Ellipse(hdc, cx - 46, cy - 46, cx + 46, cy + 46);
            SelectObject(hdc, oldPen);
            SelectObject(hdc, oldBrush);
            draw_text(hdc, glyph, cx - 42, cy - 43, 84, 86, g_fBig, RGB(255, 255, 255),
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    draw_shop_shelf(hdc, 66, SHOP_CARD_Y + 150, WIN_W - 132);

    for (int id = 0; id < SHOP_ITEM_KINDS; ++id) {
        int x = SHOP_CARD_X0 + id * (SHOP_CARD_W + SHOP_CARD_GAP);
        int y = SHOP_CARD_Y;
        utf8_to_wide(SHOP_ITEMS[id].name, name, 80);
        draw_text(hdc, name, x + 12, y + 171, SHOP_CARD_W - 24, 44, g_fBig,
                  RGB(75, 58, 45), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        swprintf(buf, 240, L"%d 小红果", SHOP_ITEMS[id].price);
        draw_text(hdc, buf, x + 20, y + 222, SHOP_CARD_W - 40, 42, g_fBig,
                  accent[id], DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        swprintf(buf, 240, L"已有  ×%d", g_profile.items[id]);
        draw_text(hdc, buf, x + 20, y + 286, SHOP_CARD_W - 40, 34, g_fMid,
                  RGB(83, 80, 67), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    /* 底部提示条 */
    {
        HBRUSH msg_bg = CreateSolidBrush(RGB(252, 238, 195));
        draw_round_rect(hdc, 40, 604, WIN_W - 80, 54, msg_bg);
        DeleteObject(msg_bg);
        draw_text(hdc, g_shop_msg, 60, 604, WIN_W - 120, 54, g_fMid,
                  RGB(100, 75, 20),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    draw_text(hdc, L"v1.6.1", WIN_W - 110, WIN_H - 30, 70, 20,
              g_fSmall, RGB(150, 140, 100), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    if (g_shop_confirm >= 0) draw_shop_confirm(hdc);
}

/* ============================================================
   玩法页：把规则集中到一张独立的“校内公告板”，游戏页和商店页不再贴长说明。
   ============================================================ */
static void paint_rules(HDC hdc)
{
    if (g_rules_page_bmp && g_sprite_dc) {
        /* 先绘制实时主地图作为背景，再把透明的说明面板按原比例叠上去。
           临时隐藏旧提示，避免从对局打开说明时把对局文案带到地图背景上。 */
        wchar_t saved_msg[160];
        wcsncpy(saved_msg, g_msg, 160);
        saved_msg[159] = 0;
        g_msg[0] = 0;
        paint_map(hdc);
        wcsncpy(g_msg, saved_msg, 160);
        g_msg[159] = 0;

        BLENDFUNCTION rulesBlend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        HGDIOBJ oldRules = SelectObject(g_sprite_dc, g_rules_page_bmp);
        AlphaBlend(hdc, 0, 0, WIN_W, WIN_H, g_sprite_dc, 0, 0, 1470, 1110, rulesBlend);
        SelectObject(g_sprite_dc, oldRules);
        if (g_hover_back) {
            HPEN ring = CreatePen(PS_SOLID, 3, RGB(255, 242, 177));
            HGDIOBJ oldPen = SelectObject(hdc, ring);
            HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Ellipse(hdc, 802, 29, 889, 107);
            SelectObject(hdc, oldBrush);
            SelectObject(hdc, oldPen);
            DeleteObject(ring);
        }
        return;
    }
    static const COLORREF tone[4] = {
        RGB(223, 146, 52), RGB(68, 147, 102), RGB(121, 91, 185), RGB(60, 143, 180)
    };
    static const wchar_t *titles[4] = {
        L"换一换", L"连出大招", L"闯关得星", L"赚果换道具"
    };
    static const wchar_t *lines[4] = {
        L"点两颗相邻宝石\n凑成三连",
        L"四连出直线\n五连出彩虹",
        L"剩步越多星越多\n最多三颗星",
        L"星星换小红果\n小红果逛商店"
    };

    paint_page_bg(hdc);
    draw_text(hdc, L"怎么玩？", 52, 16, 420, 60, g_fTitle, RGB(69, 48, 115),
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw_text(hdc, L"看四张卡片就懂啦", 330, 32, 420, 32, g_fSmall, RGB(124, 113, 94),
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    {
        HBRUSH back = CreateSolidBrush(g_hover_back ? RGB(255, 232, 172) : RGB(250, 239, 211));
        draw_round_rect(hdc, RULES_BACK_X, RULES_BACK_Y, RULES_BACK_W, RULES_BACK_H, back);
        DeleteObject(back);
        draw_text(hdc, L"← 返回", RULES_BACK_X, RULES_BACK_Y, RULES_BACK_W, RULES_BACK_H,
                  g_fMid, RGB(92, 73, 125), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    for (int id = 0; id < 4; ++id) {
        int x = 44 + (id % 2) * 458;
        int y = 104 + (id / 2) * 236;
        int cw = 434, ch = 214;
        HBRUSH shadow = CreateSolidBrush(RGB(214, 203, 175));
        HBRUSH border = CreateSolidBrush(tone[id]);
        draw_round_rect(hdc, x + 4, y + 6, cw, ch, shadow);
        DeleteObject(shadow);
        draw_round_rect(hdc, x - 2, y - 2, cw + 4, ch + 4, border);
        draw_round_rect(hdc, x, y, cw, ch, g_brPanel);
        DeleteObject(border);

        if (id == 0) {
            draw_gem_sprite(hdc, GEM_B, x + 12, y + 71, 78);
            draw_gem_sprite(hdc, GEM_Y, x + 52, y + 67, 82);
        } else if (id == 1) {
            draw_gem_sprite(hdc, GEM_P, x + 23, y + 52, 108);
        } else if (id == 2) {
            draw_text(hdc, L"★", x + 38, y + 46, 112, 112, g_fStarBig,
                      RGB(232, 155, 24), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            HBRUSH icon_bg = CreateSolidBrush(RGB(255, 250, 234));
            draw_round_rect(hdc, x + 34, y + 62, 96, 96, icon_bg);
            DeleteObject(icon_bg);
            draw_berry_icon(hdc, x + 80, y + 104, 38);
        }

        draw_text(hdc, titles[id], x + 160, y + 32, cw - 180, 48, g_fBig,
                  RGB(69, 48, 115), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        draw_text(hdc, lines[id], x + 162, y + 90, cw - 184, 96, g_fMid,
                  RGB(100, 86, 67), DT_LEFT | DT_TOP | DT_WORDBREAK);
    }

    {
        HBRUSH keys = CreateSolidBrush(RGB(255, 250, 234));
        draw_round_rect(hdc, 66, 594, WIN_W - 132, 48, keys);
        DeleteObject(keys);
        draw_text(hdc, L"Z 撤销 · H 提示 · R 重开 · Esc 返回/关闭",
                  84, 594, WIN_W - 168, 48, g_fSmall, RGB(103, 91, 121),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    draw_text(hdc, L"v1.6.1", WIN_W - 100, WIN_H - 30, 60, 20,
              g_fSmall, RGB(150, 140, 100), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

/* 新版对局主界面：装饰底图 + 实时棋盘 + 实时分数/步数/目标/库存。 */
static void paint_play_redesign(HDC hdc)
{
    static const COLORREF ink = RGB(105, 61, 34);
    wchar_t buf[64];
    HGDIOBJ old;
    int cur = 0, need = 0;

    old = SelectObject(g_sprite_dc, g_play_bg_bmp);
    SetStretchBltMode(hdc, HALFTONE);
    StretchBlt(hdc, 0, 0, WIN_W, WIN_H, g_sprite_dc, 0, 0, 1470, 1110, SRCCOPY);
    SelectObject(g_sprite_dc, old);

    /* 顶部关卡牌：第/关沿用标题字体；数字用之前指定的手写字形（重着色成白字棕边）。 */
    {
        COLORREF outline = RGB(130, 78, 48);
        wchar_t digits[16];
        int n = swprintf(digits, 16, L"%d", g.level + 1);
        int left_c = 467 - (n - 1) * 14;
        int right_c = 535 + (n - 1) * 14;
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                if (dx || dy) {
                    draw_text(hdc, L"第", left_c - 35 + dx, 14 + dy, 70, 62,
                              g_fTitle, outline, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    draw_text(hdc, L"关", right_c - 35 + dx, 14 + dy, 70, 62,
                              g_fTitle, outline, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
            }
        }
        draw_text(hdc, L"第", left_c - 35, 14, 70, 62, g_fTitle, RGB(255, 252, 239),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        draw_text(hdc, L"关", right_c - 35, 14, 70, 62, g_fTitle, RGB(255, 252, 239),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (g_title_digits_bmp && g_sprite_dc) {
            BLENDFUNCTION title_blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            HGDIOBJ oldTitle = SelectObject(g_sprite_dc, g_title_digits_bmp);
            /* 数字白字比两侧汉字略窄，整组标题中心应略向右，平衡左右留白。 */
            int digit_x = 501 - n * 14;
            for (int i = 0; i < n; ++i) {
                int d = digits[i] - L'0';
                if (d >= 0 && d <= 9)
                    AlphaBlend(hdc, digit_x + i * 28, 26, 28, 36, g_sprite_dc,
                               d * 42, 0, 42, 54, title_blend);
            }
            SelectObject(g_sprite_dc, oldTitle);
        }
    }

    /* 右侧实时数值：覆盖参考图里的 0 / 20 / 500 占位数字。 */
    swprintf(buf, 64, L"%d", g.score);
    draw_text(hdc, buf, 615, 180, 190, 54, g_fBig, ink,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    swprintf(buf, 64, L"%d", g.moves_left);
    draw_text(hdc, buf, 800, 180, 145, 54, g_fBig, ink,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    controller_progress(&g, &cur, &need);
    swprintf(buf, 64, L"%d", need);
    draw_text(hdc, buf, 605, 302, 190, 54, g_fBig, ink,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    /* 进度条：原图占位条已清理，按当前进度画黄色填充。 */
    {
        int bx = 635, by = 356, bw = 274, bh = 18;
        int ratio = need > 0 ? cur * 100 / need : 0;
        HBRUSH track = CreateSolidBrush(RGB(235, 202, 169));
        draw_round_rect(hdc, bx, by, bw, bh, track);
        DeleteObject(track);
        if (ratio > 100) ratio = 100;
        if (ratio < 0) ratio = 0;
        if (ratio > 0) {
            int fillw = bw * ratio / 100;
            int saved = SaveDC(hdc);
            HBRUSH fill = CreateSolidBrush(RGB(250, 211, 67));
            HBRUSH hi = CreateSolidBrush(RGB(255, 235, 137));
            IntersectClipRect(hdc, bx, by, bx + fillw, by + bh);
            draw_round_rect(hdc, bx, by, bw, bh, fill);
            draw_round_rect(hdc, bx + 3, by + 3, bw - 6, 6, hi);
            RestoreDC(hdc, saved);
            DeleteObject(hi);
            DeleteObject(fill);
        }
    }

    /* 本局限次：和局内状态同源，使用后下次重绘立即更新；与可用提示券的额外次数区分。 */
    swprintf(buf, 64, L"免费提示 %d/%d 次", g.hint_left, HINT_USE_LIMIT);
    draw_text(hdc, buf, 600, 382, 146, 30, g_fSmall, RGB(126, 86, 52),
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    swprintf(buf, 64, L"撤销 %d/%d 次", g.undo_left, UNDO_USE_LIMIT);
    draw_text(hdc, buf, 746, 382, 146, 30, g_fSmall, RGB(126, 86, 52),
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    /* 三种道具库存角标：按位数使用 1/2/3 位宽的红底徽章，再把粗体数量写进去。 */
    {
        static const int badge_cx[SHOP_ITEM_KINDS] = { 705, 811, 919 };
        static const int badge_w[3] = { 40, 52, 64 };
        static const int badge_px[3] = { 60, 78, 96 };
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        for (int i = 0; i < SHOP_ITEM_KINDS; ++i) {
            int n = swprintf(buf, 32, L"%d", g_profile.items[i]);
            int kind = n <= 1 ? 0 : (n == 2 ? 1 : 2);
            if (g_play_badge_bmp[kind] && g_sprite_dc) {
                HGDIOBJ oldBmp = SelectObject(g_sprite_dc, g_play_badge_bmp[kind]);
                AlphaBlend(hdc, badge_cx[i] - badge_w[kind] / 2, 433,
                           badge_w[kind], 40, g_sprite_dc, 0, 0, badge_px[kind], 60, blend);
                SelectObject(g_sprite_dc, oldBmp);
            }
            draw_text(hdc, buf, badge_cx[i] - 30, 433, 60, 40, g_fBadge,
                      RGB(255, 248, 238), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    /* 库存道具悬停描边；锤子进入选目标状态后保持橙色描边，提示当前正在用哪件道具。 */
    for (int i = 0; i < SHOP_ITEM_KINDS; ++i) {
        int armed = g_item_mode == 1 && i == 1;
        if (g_hover_item != i && !armed) continue;
        int bx, by, bw, bh;
        play_item_draw_rect(i, &bx, &by, &bw, &bh);
        HPEN pen = CreatePen(PS_SOLID, armed ? 4 : 3,
                             armed ? RGB(243, 145, 38) : RGB(255, 222, 143));
        HGDIOBJ oldPen = SelectObject(hdc, pen);
        HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        RoundRect(hdc, bx, by, bx + bw, by + bh, 22, 22);
        SelectObject(hdc, oldBrush);
        SelectObject(hdc, oldPen);
        DeleteObject(pen);
    }

    draw_current_board(hdc);

    /* 新版界面没有旧的右侧说明框，操作反馈以底部轻提示条显示。 */
    if (g_msg[0]) {
        HBRUSH toast = CreateSolidBrush(RGB(255, 247, 224));
        draw_round_rect(hdc, 240, 693, 500, 34, toast);
        DeleteObject(toast);
        draw_text(hdc, g_msg, 252, 693, 476, 34, g_fSmall, RGB(103, 69, 43),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    if (g_settings_open) {
        if (g_settings_dialog_skin_bmp && g_sprite_dc) {
            BLENDFUNCTION settingsBlend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            HGDIOBJ oldSettings = SelectObject(g_sprite_dc, g_settings_dialog_skin_bmp);
            fill_rect_alpha(hdc, 0, 0, WIN_W, WIN_H, RGB(36, 30, 54), 135);
            AlphaBlend(hdc, DIALOG_SKIN_X, DIALOG_SKIN_Y, DIALOG_SKIN_W, DIALOG_SKIN_H,
                       g_sprite_dc, 0, 0, 1470, 1110, settingsBlend);
            SelectObject(g_sprite_dc, oldSettings);
            return;
        }
        int px = 210, py = 82, pw = 560, phh = 552;
        static const COLORREF item_color[SETTINGS_ITEM_COUNT] = {
            RGB(74, 146, 197), RGB(66, 155, 100), RGB(49, 144, 147),
            RGB(130, 97, 180), RGB(198, 113, 57), RGB(143, 119, 110)
        };
        /* 和结算弹窗一致：半透明压暗，直接覆盖在仍可见的对局界面上。 */
        fill_rect_alpha(hdc, 0, 0, WIN_W, WIN_H, RGB(36, 30, 54), 135);

        HBRUSH shade = CreateSolidBrush(RGB(91, 68, 55));
        HBRUSH edge = CreateSolidBrush(RGB(203, 160, 82));
        HBRUSH paper = CreateSolidBrush(RGB(255, 246, 224));
        draw_round_rect(hdc, px + 4, py + 5, pw, phh, shade);
        draw_round_rect(hdc, px - 4, py - 4, pw + 8, phh + 8, edge);
        draw_round_rect(hdc, px, py, pw, phh, paper);
        DeleteObject(shade);
        DeleteObject(edge);
        DeleteObject(paper);
        draw_text(hdc, L"设  置", px, py + 16, pw, 54, g_fTitle,
                  RGB(109, 67, 40), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        draw_text(hdc, L"点击按钮使用对应功能，按 Esc 可关闭", px, py + 72,
                  pw, 28, g_fSmall, RGB(141, 109, 82),
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        for (int id = 0; id < SETTINGS_ITEM_COUNT; ++id) {
            static const wchar_t *label[SETTINGS_ITEM_COUNT] = {
                L"玩法说明", L"重新开始", L"保存进度", L"读取进度",
                L"返回关卡地图", L"关闭设置"
            };
            int ix, iy, iw, ih;
            COLORREF c = item_color[id];
            settings_item_rect(id, &ix, &iy, &iw, &ih);
            if (g_hover_settings_item == id) {
                int r = GetRValue(c) + 22; if (r > 255) r = 255;
                int gch = GetGValue(c) + 22; if (gch > 255) gch = 255;
                int b = GetBValue(c) + 22; if (b > 255) b = 255;
                c = RGB(r, gch, b);
            }
            HBRUSH sh = CreateSolidBrush(RGB(83, 66, 51));
            HBRUSH bg = CreateSolidBrush(c);
            draw_round_rect(hdc, ix + 2, iy + 3, iw, ih, sh);
            draw_round_rect(hdc, ix, iy, iw, ih, bg);
            DeleteObject(sh);
            DeleteObject(bg);
            draw_text(hdc, label[id], ix, iy, iw, ih, g_fMid, RGB(255, 248, 230),
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }
}

/* 启动欢迎弹窗：背景压暗，保留当前界面（首次启动是地图，有存档时是续上的对局）。 */
static void paint_welcome_popup(HDC hdc)
{
    if (!g_welcome_popup_bmp || !g_sprite_dc) return;
    fill_rect_alpha(hdc, 0, 0, WIN_W, WIN_H, RGB(28, 24, 44), 150);
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    HGDIOBJ oldBmp = SelectObject(g_sprite_dc, g_welcome_popup_bmp);
    AlphaBlend(hdc, 0, 0, WIN_W, WIN_H, g_sprite_dc, 0, 0, 1470, 1110, blend);
    SelectObject(g_sprite_dc, oldBmp);
}

static void paint(HDC hdc)
{
    wchar_t buf[160];

    if (g_screen == SCR_MAP) {
        paint_map(hdc);
        return;
    }
    if (g_screen == SCR_SHOP) {
        paint_shop(hdc);
        return;
    }
    if (g_screen == SCR_RULES) {
        paint_rules(hdc);
        return;
    }

    if (g_play_bg_bmp && g_sprite_dc) {
        paint_play_redesign(hdc);
    } else {
    paint_page_bg(hdc);

    draw_text(hdc, L"宝石消消乐", BOARD_X, 24, 400, 50, g_fTitle, RGB(69, 48, 115), DT_LEFT | DT_VCENTER);
    draw_text(hdc, L"校园宝石大冒险", BOARD_X + 430, 40, 310, 30, g_fMid,
              RGB(124, 103, 150), DT_RIGHT | DT_VCENTER);

    {
        HBRUSH frame = CreateSolidBrush(RGB(214, 169, 83));
        draw_round_rect(hdc, BOARD_X - 11, BOARD_Y - 11,
                        CELL * BOARD_COLS + 22, CELL * BOARD_ROWS + 22, frame);
        DeleteObject(frame);
    }
    draw_round_rect(hdc, BOARD_X - 8, BOARD_Y - 8, CELL * BOARD_COLS + 16, CELL * BOARD_ROWS + 16,
                    g_brPanel);
    draw_current_board(hdc);

    /* ---- 右侧面板 ---- */
    int px = BOARD_X + CELL * BOARD_COLS + 30;
    int py = BOARD_Y;
    int pw = WIN_W - px - 24;

    {
        HBRUSH edge = CreateSolidBrush(RGB(214, 169, 83));
        draw_round_rect(hdc, px - 16, py - 12, pw + 32, 638, edge);
        DeleteObject(edge);
        draw_round_rect(hdc, px - 12, py - 8, pw + 24, 630, g_brPanel);
        py += 8;
    }
    draw_text(hdc, L"得分", px, py, 150, 22, g_fSmall, RGB(126, 114, 94), DT_LEFT);
    swprintf(buf, 160, L"%d", g.score);
    draw_text(hdc, buf, px, py + 18, 150, 48, g_fBig, RGB(106, 73, 166),
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw_text(hdc, L"步数", px + 160, py, pw - 160, 22, g_fSmall, RGB(126, 114, 94), DT_LEFT);
    swprintf(buf, 160, L"%d", g.moves_left);
    draw_text(hdc, buf, px + 160, py + 18, pw - 160, 48, g_fBig, RGB(54, 118, 82),
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    py += 82;
    int cur = 0, need = 0;
    controller_progress(&g, &cur, &need);
    if (g.goal == GOAL_COLLECT) swprintf(buf, 160, L"收集 %ls × %d", GEM_NAME[g.target_gem], need);
    else swprintf(buf, 160, L"得分目标 %d", need);
    draw_text(hdc, buf, px, py, pw - 100, 26, g_fMid, RGB(94, 80, 64),
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    swprintf(buf, 160, L"%d / %d", cur, need);
    draw_text(hdc, buf, px + pw - 110, py, 110, 26, g_fSmall, RGB(126, 114, 94),
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    int ratio = need > 0 ? (cur * 100 / need) : 0;
    if (ratio > 100) ratio = 100;
    if (ratio < 0) ratio = 0;
    {
        HBRUSH track = CreateSolidBrush(RGB(228, 218, 198));
        draw_round_rect(hdc, px, py + 32, pw, 16, track);
        DeleteObject(track);
        if (ratio > 0) {
            int saved = SaveDC(hdc);
            int fw = pw * ratio / 100;
            HBRUSH bfill = CreateSolidBrush(RGB(119, 91, 186));
            IntersectClipRect(hdc, px, py + 30, px + fw, py + 50);
            draw_round_rect(hdc, px, py + 32, pw, 16, bfill);
            RestoreDC(hdc, saved);
            DeleteObject(bfill);
        }
    }

    py += 76;
    {
        HBRUSH bmsg = CreateSolidBrush(RGB(237, 246, 229));
        draw_round_rect(hdc, px - 6, py, pw + 12, 58, bmsg);
        DeleteObject(bmsg);
        draw_text(hdc, g_msg, px + 2, py, pw - 4, 58, g_fMid, RGB(48, 78, 55),
                  DT_LEFT | DT_VCENTER | DT_WORDBREAK);
    }

    /* 留白处放一颗大紫星；说明改成三行短句，不再堆一大段操作手册。 */
    draw_gem_sprite(hdc, GEM_P, px + pw / 2 - 53, py + 72, 106);

    {
        /* 快捷键做成九宫格糖果键帽：每格一个完整动作，颜色区分，不再排成说明文。 */
        static const struct { const wchar_t *text; COLORREF color; } keys[5] = {
            { L"Z  撤销",   RGB(126, 94, 186) },
            { L"H  提示",   RGB(208, 132, 42) },
            { L"R  重开",   RGB(54, 137, 95) },
            { L"Esc 地图",  RGB(58, 135, 174) },
            { L"F1 玩法",   RGB(101, 106, 181) }
        };
        int cw = 97, ch = 31, gap = 6;
        int hx = px, hy = BOARD_Y + CELL * BOARD_ROWS - 114;
        for (int i = 0; i < 5; ++i) {
            int x = hx + (i % 3) * (cw + gap);
            int y = hy + (i / 3) * (ch + 5);
            HBRUSH shade = CreateSolidBrush(RGB(214, 202, 174));
            HBRUSH bg = CreateSolidBrush(keys[i].color);
            draw_round_rect(hdc, x + 1, y + 2, cw, ch, shade);
            draw_round_rect(hdc, x, y, cw, ch, bg);
            DeleteObject(shade);
            DeleteObject(bg);
            draw_text(hdc, keys[i].text, x, y, cw, ch, g_fSmall,
                      RGB(255, 252, 240), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    draw_text(hdc, L"v1.6.1", BOARD_X, WIN_H - 26, 240, 20, g_fSmall, RGB(152, 140, 112), DT_LEFT | DT_VCENTER);
    }

    if (g.state == ST_OVER && g_anim.kind == ANIM_NONE) {
        HBITMAP winSkin = win_skin_for_result();
        if (winSkin) {
            BLENDFUNCTION skin_blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            HGDIOBJ oldSkin;
            fill_rect_alpha(hdc, 0, 0, WIN_W, WIN_H, RGB(36, 30, 54), 135);
            oldSkin = SelectObject(g_sprite_dc, winSkin);
            AlphaBlend(hdc, DIALOG_SKIN_X, DIALOG_SKIN_Y, DIALOG_SKIN_W, DIALOG_SKIN_H,
                       g_sprite_dc, 0, 0, 1470, 1110, skin_blend);
            SelectObject(g_sprite_dc, oldSkin);
            if (!result_can_go_next() && winSkin != g_all_clear_bmp) {
                /* 旧版“下一关”位置：最后一关没有下一关，用暖金通关徽章覆盖。
                   位置按 1470×1110 的插画等比换算到 980×740 逻辑坐标。 */
                int is_final_level = g.level + 1 >= g_level_node_count
                                     || g.level + 1 >= LEVELMAP_NODE_COUNT;
                if (is_final_level && g_all_clear_button_bmp
                    && !(g_last_stars == 3 && g_profile.levels[g.level].best_stars == 3)) {
                    /* 原胜利插画已正确烘焙本次星级/最佳成绩/奖励；只把最后一关
                       原先占位的绿色“下一关”盖成新金色“全部关卡通关！”按钮。 */
                    HGDIOBJ oldBadge = SelectObject(g_sprite_dc, g_all_clear_button_bmp);
                    AlphaBlend(hdc, 321, 423, 304, 84, g_sprite_dc, 0, 0, 1200, 336, skin_blend);
                    SelectObject(g_sprite_dc, oldBadge);
                } else {
                    const int bx = 326, by = 420, bw = 298, bh = 88;
                    HBRUSH rim = CreateSolidBrush(RGB(214, 150, 58));
                    HBRUSH fill = CreateSolidBrush(RGB(255, 216, 113));
                    HBRUSH gloss = CreateSolidBrush(RGB(255, 238, 173));
                    HGDIOBJ oldBrush = SelectObject(hdc, rim);
                    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
                    RoundRect(hdc, bx, by, bx + bw, by + bh, 38, 38);
                    SelectObject(hdc, fill);
                    RoundRect(hdc, bx + 3, by + 3, bx + bw - 3, by + bh - 3, 32, 32);
                    SelectObject(hdc, gloss);
                    RoundRect(hdc, bx + 18, by + 8, bx + bw - 18, by + 19, 12, 12);
                    SelectObject(hdc, oldPen);
                    SelectObject(hdc, oldBrush);
                    DeleteObject(gloss);
                    DeleteObject(fill);
                    DeleteObject(rim);
                    draw_text(hdc, is_final_level ? L"全部关卡通关！" : L"关卡通关！",
                              bx, by + 2, bw, bh, g_fNotice, RGB(111, 62, 18),
                              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
            }
            return;
        }
        level_result_t rr;
        int has_next;
        int px = 76, py = 156, pw = 500, ph = 408;
        HBRUSH edge = CreateSolidBrush(RGB(215, 170, 72));
        HBRUSH paper = CreateSolidBrush(RGB(255, 251, 235));
        controller_result(&g, &rr);
        if (!rr.win && lose_skin_active()) {
            /* 新版失败结算插画：扣题前的原图已经清掉示例数字，在这里实时填回
               本局得分与本关目标分，和为动画计的数值完全同源。 */
            BLENDFUNCTION skin_blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            HGDIOBJ oldSkin;
            DeleteObject(paper);
            DeleteObject(edge);
            fill_rect_alpha(hdc, 0, 0, WIN_W, WIN_H, RGB(36, 30, 54), 135);
            oldSkin = SelectObject(g_sprite_dc, g_lose_skin_bmp);
            AlphaBlend(hdc, 0, 0, WIN_W, WIN_H, g_sprite_dc, 0, 0, 1470, 1110, skin_blend);
            SelectObject(g_sprite_dc, oldSkin);
            swprintf(buf, 160, L"%d", g.score);
            draw_text(hdc, buf, 478, 307, 240, 90,
                      g.score >= 10000 ? g_fLoseScoreSmall : g_fLoseScore,
                      RGB(11, 99, 181), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            swprintf(buf, 160, L"%d", g.target_score);
            draw_text(hdc, buf, 488, 382, 160, 64, g_fLoseTarget,
                      RGB(159, 98, 72), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return;
        }
        has_next = result_can_go_next();
        if (has_next) ph = 448;
        /* 透出并压暗原对局界面，结果卡片直接盖在其上。 */
        fill_rect_alpha(hdc, 0, 0, WIN_W, WIN_H, RGB(36, 30, 54), 135);
        draw_round_rect(hdc, px - 4, py - 4, pw + 8, ph + 8, edge);
        draw_round_rect(hdc, px, py, pw, ph, paper);
        DeleteObject(paper);
        DeleteObject(edge);

        if (rr.win) {
            draw_text(hdc, L"过 关 ！", px, py + 16, pw, 66, g_fBig,
                      RGB(42, 101, 65), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            for (int i = 0; i < META_MAX_STARS; ++i) {
                draw_text(hdc, i < g_last_stars ? L"★" : L"☆",
                          px + pw / 2 - 105 + i * 70, py + 84, 70, 66, g_fStarBig,
                          i < g_last_stars ? RGB(235, 155, 22) : RGB(214, 204, 183),
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            if (g_last_stars > g_last_best_before && g_last_best_before > 0)
                swprintf(buf, 160, L"新纪录！最佳成绩 %d 星", g_profile.levels[g.level].best_stars);
            else
                swprintf(buf, 160, L"最佳成绩 %d 星", g_profile.levels[g.level].best_stars);
            draw_text(hdc, buf, px, py + 152, pw, 30, g_fMid, RGB(102, 92, 70),
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            swprintf(buf, 160, L"获得小红果  +%d", g_last_reward);
            draw_text(hdc, buf, px, py + 190, pw, 50, g_fBig, RGB(188, 78, 42),
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            if (g_last_unlock_count > 0) {
                wchar_t names[200] = L"";
                for (int i = 0; i < g_last_unlock_count; ++i) {
                    wchar_t nm[48];
                    utf8_to_wide(levelmap_name(g_last_unlocked[i]), nm, 48);
                    if (i > 0) wcsncat(names, L"、", 199 - wcslen(names));
                    wcsncat(names, nm, 199 - wcslen(names));
                }
                swprintf(buf, 220, L"新关卡解锁：%ls", names);
                draw_text(hdc, buf, px + 12, py + 242, pw - 24, 34, g_fMid,
                          RGB(46, 104, 104), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            if (!g_last_saved) {
                draw_text(hdc, L"存档失败：本次星级与小红果仅在当前运行有效",
                          px + 12, py + 278, pw - 24, 26, g_fSmall, RGB(176, 62, 52),
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else {
                draw_text(hdc, L"星级、小红果和解锁进度已保存",
                          px + 12, py + 278, pw - 24, 26, g_fSmall, RGB(88, 126, 85),
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        } else {
            draw_text(hdc, L"挑战失败", px, py + 34, pw, 66, g_fBig,
                      RGB(146, 65, 58), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            draw_text(hdc, L"步数用尽，再试一次吧", px, py + 112, pw, 40, g_fMid,
                      RGB(105, 94, 76), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            swprintf(buf, 160, L"本局得分  %d", g.score);
            draw_text(hdc, buf, px, py + 180, pw, 56, g_fBig, RGB(48, 88, 106),
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            {
                int cur = 0, need = 0;
                controller_progress(&g, &cur, &need);
                if (g.goal == GOAL_COLLECT)
                    swprintf(buf, 160, L"收集进度  %d / %d", cur, need);
                else
                    swprintf(buf, 160, L"目标得分  %d", need);
                draw_text(hdc, buf, px, py + 240, pw, 34, g_fMid, RGB(105, 94, 76),
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
        }
        if (has_next) {
            int bx, by, bw, bh;
            result_next_button_rect(&bx, &by, &bw, &bh);
            HBRUSH shadow = CreateSolidBrush(RGB(35, 101, 68));
            HBRUSH fill = CreateSolidBrush(g_hover_result_next ? RGB(91, 186, 132) : RGB(65, 159, 111));
            HBRUSH rim = CreateSolidBrush(RGB(205, 239, 210));
            draw_round_rect(hdc, bx + 2, by + 3, bw, bh, shadow);
            draw_round_rect(hdc, bx, by, bw, bh, rim);
            draw_round_rect(hdc, bx + 2, by + 2, bw - 4, bh - 4, fill);
            DeleteObject(rim);
            DeleteObject(fill);
            DeleteObject(shadow);
            draw_text(hdc, L"下一关 →", bx, by, bw, bh, g_fNotice, RGB(255, 252, 238),
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        for (int i = 0; i < 2; ++i) {
            int bx, by, bw, bh;
            int hov = i == 0 ? g_hover_result_retry : g_hover_result_map;
            HBRUSH shadow, rim, fill;
            COLORREF tc;
            result_secondary_button_rect(i, &bx, &by, &bw, &bh);
            if (i == 0) {
                shadow = CreateSolidBrush(RGB(165, 116, 50));
                rim = CreateSolidBrush(RGB(205, 153, 67));
                fill = CreateSolidBrush(hov ? RGB(255, 238, 184) : RGB(255, 224, 145));
                tc = RGB(108, 70, 28);
            } else {
                shadow = CreateSolidBrush(RGB(78, 123, 126));
                rim = CreateSolidBrush(RGB(100, 158, 158));
                fill = CreateSolidBrush(hov ? RGB(229, 248, 243) : RGB(208, 235, 232));
                tc = RGB(40, 92, 94);
            }
            draw_round_rect(hdc, bx, by + 2, bw, bh, shadow);
            draw_round_rect(hdc, bx - 1, by - 1, bw + 2, bh + 2, rim);
            draw_round_rect(hdc, bx + 1, by + 1, bw - 2, bh - 2, fill);
            DeleteObject(fill);
            DeleteObject(rim);
            DeleteObject(shadow);
            draw_text(hdc, i == 0 ? L"R 再玩一次" : L"Esc 返回关卡图",
                      bx, by, bw, bh, g_fMid, tc,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }
}

/* ---------------- 动画推进 ---------------- */
static void anim_stop(void)
{
    memset(&g_anim, 0, sizeof g_anim);
    g_fx_view = NULL;
    g_view = g.b;
}

static void anim_begin(cell_t a, cell_t b, const board_t *before,
                       const unsigned char before_fx[MAX_CELLS],
                       const turn_result_t *tr)
{
    anim_stop();
    if (!tr->valid || tr->round_count <= 0) {
        g_view = g.b;
        return;
    }

    g_anim.tr = *tr;
    g_anim.before_swap = *before;
    memcpy(g_anim.before_swap_fx, before_fx, sizeof g_anim.before_swap_fx);
    g_anim.a = a;
    g_anim.b = b;
    g_anim.round = 0;
    g_view = *before;
    g_anim.kind = ANIM_SWAP;
    g_anim.start = GetTickCount();
}

/* 锤子没有交换阶段：直接从第一轮的 CLEAR 开始播放大招。 */
static void anim_begin_clear(const turn_result_t *tr)
{
    anim_stop();
    if (!tr->valid || tr->round_count <= 0) {
        g_view = g.b;
        return;
    }
    g_anim.tr = *tr;
    g_anim.round = 0;
    g_view = tr->rounds[0].before;
    g_anim.kind = ANIM_CLEAR;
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

static void reset_result_state(void)
{
    g_result_handled = 0;
    g_hover_result_next = 0;
    g_hover_result_retry = 0;
    g_hover_result_map = 0;
    g_last_stars = 0;
    g_last_reward = 0;
    g_last_best_before = 0;
    g_last_saved = 1;
    g_last_unlock_count = 0;
    g_last_unlocked[0] = g_last_unlocked[1] = -1;
}

/* A 的棋盘快照 + C 的完整对局文本一起保存；两把钥匙各管一半。 */
static int save_run(void)
{
    if (g.state != ST_WAIT) return 0;
    if (!controller_save(&g, RUN_SAVE_PATH)) return 0;
    if (!board_save(&g.b, BOARD_SAVE_PATH)) return 0;
    return 1;
}

static int load_run(void)
{
    game_t tmp;
    board_t snap;
    if (!controller_load(&tmp, RUN_SAVE_PATH)) return 0;
    /* 仅有一半的旧文件、或者两个文件不是同一步，都当作没有有效存档。 */
    if (!board_load(&snap, BOARD_SAVE_PATH)) return 0;
    if (memcmp(&tmp.b, &snap, sizeof snap) != 0) return 0;
    g = tmp;
    anim_stop();
    g_sel_r = g_sel_c = -1;
    g_hint_a.r = g_hint_b.r = -1;
    g_item_mode = 0;
    g_hover_level = -1;
    g_hover_shop_entry = 0;
    g_hover_back = 0;
    g_hover_buy = -1;
    g_screen = SCR_PLAY;
    reset_result_state();
    return 1;
}

static void remove_run_save(void)
{
    remove(RUN_SAVE_PATH);
    remove(BOARD_SAVE_PATH);
}

/* 动画真正播完后，才用 controller_result 结算评级、发果并解锁。 */
static void settle_if_finished(void)
{
    level_result_t r;
    profile_t old_profile;
    int stars, reward, saved;
    wchar_t buf[200];

    if (g_screen != SCR_PLAY || g.state != ST_OVER || g_anim.kind != ANIM_NONE
        || g_result_handled)
        return;
    g_result_handled = 1;
    g_last_unlocked[0] = g_last_unlocked[1] = -1;
    g_last_unlock_count = 0;
    controller_result(&g, &r);
    if (!r.win) {
        g_last_stars = 0;
        g_last_reward = 0;
        g_last_saved = 1;
        remove_run_save();
        set_msg(L"步数用尽啦，按 R 再来一次");
        return;
    }

    old_profile = g_profile;
    stars = meta_rate(r.moves_left, r.moves_total);
    reward = meta_finish_level(&g_profile, r.level, stars);
    levelmap_on_clear(&g_profile, r.level);
    saved = profile_save(&g_profile, PROFILE_SAVE_PATH);
    g_last_stars = stars;
    g_last_reward = reward;
    g_last_best_before = old_profile.levels[r.level].best_stars;
    g_last_saved = saved;
    for (int id = 0; id < LEVELMAP_NODE_COUNT && g_last_unlock_count < 2; ++id) {
        if (!old_profile.levels[id].unlocked && g_profile.levels[id].unlocked)
            g_last_unlocked[g_last_unlock_count++] = id;
    }
    remove_run_save();
    if (saved)
        swprintf(buf, 200, L"过关！获得 %d 颗小红果", reward);
    else
        swprintf(buf, 200, L"过关！获得 %d 颗小红果，但进度存档失败", reward);
    set_msg(buf);
    MessageBeep(MB_ICONASTERISK);
}

static void begin_level(int level)
{
    if (level < 0 || level >= LEVELMAP_NODE_COUNT) return;
    if (!g_profile.levels[level].unlocked) return;
    game_new(&g, level, (unsigned)GetTickCount());
    anim_stop();
    g_sel_r = g_sel_c = -1;
    g_hint_a.r = g_hint_b.r = -1;
    g_item_mode = 0;
    g_hover_level = -1;
    play_close_settings();
    g_screen = SCR_PLAY;
    reset_result_state();
    set_msg(L"点两颗相邻宝石交换");
    if (!save_run()) set_msg(L"自动存档失败，请检查文件夹");
}

/* 锤子：先记下使用前快照；只有控制器成功后才扣库存并保存档案。
   若库存落盘失败，把对局和档案一起回滚，保证“没扣成”就不是真的用了。 */
static void use_hammer_item_at(cell_t target)
{
    game_t old_game;
    profile_t old_profile;
    turn_result_t tr;
    wchar_t buf[160];

    if (g.state != ST_WAIT || g_anim.kind != ANIM_NONE) {
        set_msg(L"动画播放中，请稍候");
        return;
    }
    if (g_profile.items[1] <= 0) {
        g_item_mode = 0;
        set_msg(L"锤子库存不足，请到商店购买");
        return;
    }

    old_game = g;
    old_profile = g_profile;
    if (!controller_use_hammer(&g, target, &tr)) {
        set_msg_utf8(tr.message);
        MessageBeep(MB_ICONHAND);
        return;
    }
    if (!shop_use_item(&g_profile, 1)
        || !profile_save(&g_profile, PROFILE_SAVE_PATH)) {
        g = old_game;
        g_profile = old_profile;
        match_sync(&g.b);
        g_view = g.b;
        g_item_mode = 0;
        set_msg(L"库存保存失败，锤子未使用");
        MessageBeep(MB_ICONHAND);
        return;
    }

    g_item_mode = 0;
    g_sel_r = g_sel_c = -1;
    g_hint_a.r = g_hint_b.r = -1;
    g_hover_item = -1;
    if (tr.status == STATUS_WIN)          set_msg(L"锤子过关！按 R 可以再玩一局");
    else if (tr.status == STATUS_LOSE)    set_msg(L"步数用完啦，按 R 再来");
    else if (tr.round_count > 1) {
        swprintf(buf, 160, L"连锁 ×%d！锤子本次 +%d 分", tr.round_count, tr.score_gained);
        set_msg(buf);
    } else {
        swprintf(buf, 160, L"锤子消除了 1 颗宝石，+%d 分", tr.score_gained);
        set_msg(buf);
    }
    if (tr.status == STATUS_WIN) MessageBeep(MB_ICONASTERISK);
    else if (tr.status == STATUS_LOSE) MessageBeep(MB_ICONHAND);
    else MessageBeep(MB_OK);
    anim_begin_clear(&tr);
}

/* 洗牌券：成功重排后才扣库存；档案写失败时回滚棋盘。 */
static void use_shuffle_item(void)
{
    game_t old_game;
    profile_t old_profile;

    if (g.state != ST_WAIT || g_anim.kind != ANIM_NONE) {
        set_msg(L"动画播放中，请稍候");
        return;
    }
    g_item_mode = 0;
    if (g_profile.items[2] <= 0) {
        set_msg(L"洗牌券库存不足，请到商店购买");
        return;
    }

    old_game = g;
    old_profile = g_profile;
    if (!controller_use_shuffle(&g)) {
        g = old_game;
        match_sync(&g.b);
        set_msg(L"这次洗牌没有成功，未消耗洗牌券");
        MessageBeep(MB_ICONHAND);
        return;
    }
    if (!shop_use_item(&g_profile, 2)
        || !profile_save(&g_profile, PROFILE_SAVE_PATH)) {
        g = old_game;
        g_profile = old_profile;
        match_sync(&g.b);
        g_view = g.b;
        set_msg(L"库存保存失败，洗牌未使用");
        MessageBeep(MB_ICONHAND);
        return;
    }

    g_view = g.b;
    g_sel_r = g_sel_c = -1;
    g_hint_a.r = g_hint_b.r = -1;
    g_hover_item = -1;
    set_msg(L"洗牌成功！宝石已重新排列");
    MessageBeep(MB_OK);
    if (!save_run()) set_msg(L"洗牌成功，但自动存档失败");
}

/* 直接使用一张提示券：不占用每局的 3 次免费提示，没找到可行交换也不扣券。 */
static int use_hint_ticket(void)
{
    cell_t a, b;
    profile_t old_profile;
    wchar_t buf[96];

    g_hint_a.r = g_hint_b.r = -1;
    if (g.state != ST_WAIT) {
        set_msg(L"本局已经结束");
        return 0;
    }
    if (g_profile.items[0] <= 0) {
        set_msg(L"提示券不足，请到商店购买");
        MessageBeep(MB_ICONHAND);
        return 0;
    }
    if (!controller_hint(&g, &a, &b)) {
        set_msg(L"当前没有可行交换，不消耗提示券");
        return 0;
    }
    old_profile = g_profile;
    if (!shop_use_item(&g_profile, 0)
        || !profile_save(&g_profile, PROFILE_SAVE_PATH)) {
        g_profile = old_profile;
        set_msg(L"提示券保存失败，本次提示未使用");
        MessageBeep(MB_ICONHAND);
        return 0;
    }
    g_hint_a = a;
    g_hint_b = b;
    g_sel_r = g_sel_c = -1;
    swprintf(buf, 96, L"已用 1 张提示券，还剩 %d 张", g_profile.items[0]);
    set_msg(buf);
    return 1;
}

static void on_map_click(int x, int y)
{
    if (hit_map_rules_button(x, y)) {
        g_rules_return = SCR_MAP;
        g_screen = SCR_RULES;
        g_hover_rules_btn = 0;
        g_hover_back = 0;
        return;
    }
    if (hit_map_shop_entry(x, y)) {
        g_shop_return = SCR_MAP;
        g_screen = SCR_SHOP;
        g_hover_shop_entry = 0;
        g_hover_buy = -1;
        g_hover_back = 0;
        g_shop_confirm = -1;
        g_shop_success = -1;
        g_hover_confirm = 0;
        set_shop_msg(L"点击道具查看详情并购买吧！");
        return;
    }
    int id = hit_map_node(x, y);
    if (id < 0) return;
    if (!g_profile.levels[id].unlocked) {
        set_msg(L"这一关还没有解锁，先通过前面的关卡");
        return;
    }
    begin_level(id);
}

static void open_shop_from(screen_t from)
{
    play_close_settings();
    g_item_mode = 0;
    g_shop_return = from;
    g_screen = SCR_SHOP;
    g_hover_shop_entry = 0;
    g_hover_buy = -1;
    g_hover_back = 0;
    g_shop_confirm = -1;
    g_shop_success = -1;
    g_hover_confirm = 0;
    set_shop_msg(L"点击道具查看详情并购买吧！");
}

static void close_shop(void)
{
    g_screen = g_shop_return;
    g_hover_buy = -1;
    g_hover_back = 0;
    g_hover_level = -1;
    g_shop_confirm = -1;
    g_shop_success = -1;
    g_hover_confirm = 0;
}

static void buy_shop_item(int id)
{
    profile_t before = g_profile;

    if (id < 0 || id >= SHOP_ITEM_KINDS) return;
    if (!shop_can_buy(&g_profile, id) || !shop_buy(&g_profile, id)) {
        set_shop_msg(L"小红果不够哦，加油闯关吧！");
        MessageBeep(MB_ICONHAND);
        return;
    }
    if (!profile_save(&g_profile, PROFILE_SAVE_PATH)) {
        g_profile = before;   /* 存档失败就回滚，保证界面与磁盘上的档案一致 */
        set_shop_msg(L"存档失败，这次没买成");
        MessageBeep(MB_ICONHAND);
        return;
    }
    /* 购买结果由成功页完整展示；返回详情后仍显示底图原有提示，不再叠另一条购买提示。 */
    set_shop_msg(L"点击道具查看详情并购买吧！");
    g_shop_success = id;
    MessageBeep(MB_OK);
}

static void on_shop_click(int x, int y)
{
    if (g_shop_success >= 0) {
        if (hit_shop_success_confirm(x, y)) {
            g_shop_success = -1;
            g_hover_confirm = 0;
        }
        return;
    }
    if (g_shop_confirm >= 0) {
        if (hit_shop_detail_back(x, y)) {
            g_shop_confirm = -1;
            g_hover_confirm = 0;
            set_shop_msg(L"点击道具查看详情并购买吧！");
        } else if (hit_shop_detail_buy(x, y)
                   && shop_can_buy(&g_profile, g_shop_confirm)) {
            buy_shop_item(g_shop_confirm);
        }
        return;
    }
    if (hit_shop_back_button(x, y)) {
        close_shop();
        return;
    }
    int id = hit_shop_buy_button(x, y);
    if (id >= 0) {
        g_shop_confirm = id;
        g_hover_confirm = 0;
        g_hover_buy = -1;
        set_shop_msg(L"点击道具查看详情并购买吧！");
    }
}

static void on_rules_click(int x, int y)
{
    if (hit_rules_back_button(x, y)) {
        g_screen = g_rules_return;
        g_hover_back = 0;
    }
}

static void on_key(WPARAM key);

static void on_mouse_move(int x, int y)
{
    if (g_start_popup) return;             /* 欢迎弹窗是模态，不触发底下的悬停 */
    int old_level = g_hover_level;
    int old_entry = g_hover_shop_entry;
    int old_rules = g_hover_rules_btn;
    int old_back = g_hover_back;
    int old_buy = g_hover_buy;
    int old_confirm = g_hover_confirm;
    int old_play = g_hover_play_btn;
    int old_item = g_hover_item;
    int old_settings = g_hover_settings_item;
    int old_result_next = g_hover_result_next;
    int old_result_retry = g_hover_result_retry;
    int old_result_map = g_hover_result_map;

    g_hover_level = (g_screen == SCR_MAP) ? hit_map_node(x, y) : -1;
    g_hover_shop_entry = (g_screen == SCR_MAP) ? hit_map_shop_entry(x, y) : 0;
    g_hover_rules_btn = (g_screen == SCR_MAP) ? hit_map_rules_button(x, y) : 0;
    if (g_screen == SCR_SHOP)
        g_hover_back = hit_shop_back_button(x, y);
    else if (g_screen == SCR_RULES)
        g_hover_back = hit_rules_back_button(x, y);
    else
        g_hover_back = 0;
    if (g_screen == SCR_SHOP && g_shop_success >= 0) {
        g_hover_buy = -1;
        g_hover_back = 0;
        g_hover_confirm = 0;
    } else if (g_screen == SCR_SHOP && g_shop_confirm >= 0) {
        g_hover_buy = -1;
        g_hover_back = 0;
        g_hover_confirm = hit_shop_detail_back(x, y) ? 1
            : (shop_can_buy(&g_profile, g_shop_confirm)
               && hit_shop_detail_buy(x, y) ? 2 : 0);
    } else {
        g_hover_confirm = 0;
        g_hover_buy = (g_screen == SCR_SHOP) ? hit_shop_buy_button(x, y) : -1;
    }
    if (g_screen == SCR_MAP && g_hover_level != old_level && g_msg[0] != 0)
        g_msg[0] = 0;   /* 地图上的提示只是小浮条，鼠标一移动就收起来 */

    g_hover_play_btn = 0;
    g_hover_item = -1;
    g_hover_settings_item = -1;
    g_hover_result_next = 0;
    g_hover_result_retry = 0;
    g_hover_result_map = 0;
    if (g_screen == SCR_PLAY && g_anim.kind == ANIM_NONE) {
        if (g_settings_open) {
            g_hover_settings_item = hit_settings_item(x, y);
        } else if (g.state == ST_OVER) {
            g_hover_result_next = hit_result_next_button(x, y);
            g_hover_result_retry = hit_result_secondary_button(x, y, 0);
            g_hover_result_map = hit_result_secondary_button(x, y, 1);
        } else if (g.state == ST_WAIT) {
            g_hover_item = hit_play_item(x, y);
            if (hit_play_undo_button(x, y)) g_hover_play_btn = 1;
            else if (hit_play_hint_button(x, y)) g_hover_play_btn = 2;
            else if (hit_play_shop_button(x, y)) g_hover_play_btn = 3;
            else if (hit_play_settings_button(x, y)) g_hover_play_btn = 4;
        }
    }

    if (g_hover_level != old_level || g_hover_shop_entry != old_entry
        || g_hover_rules_btn != old_rules
        || g_hover_back != old_back || g_hover_buy != old_buy
        || g_hover_confirm != old_confirm || g_hover_play_btn != old_play
        || g_hover_item != old_item
        || g_hover_settings_item != old_settings || g_hover_result_next != old_result_next
        || g_hover_result_retry != old_result_retry || g_hover_result_map != old_result_map)
        InvalidateRect(g_hwnd, NULL, FALSE);
}

static void on_click(int x, int y)
{
    int r, c;
    board_t before;
    unsigned char before_fx[MAX_CELLS];

    if (g_settings_open) {
        int id = hit_settings_item(x, y);
        if (id == 0) {
            play_close_settings();                 /* 继续游戏 */
        } else if (id == 1) {
            play_close_settings();
            on_key('R');                           /* 重新开始 */
        } else if (id == 2) {
            play_close_settings();
            on_key(VK_ESCAPE);                     /* 返回主地图 */
        } else if (id == 3) {
            play_close_settings();
            g_rules_return = SCR_PLAY;
            g_screen = SCR_RULES;                  /* 玩法说明 */
        } else if (id == 4) {
            play_close_settings();
            on_key('S');                           /* 存档 */
        } else if (id == 5) {
            play_close_settings();
            on_key('L');                           /* 读档 */
        } else if (id == 6) {
            play_close_settings();
        }
        return;
    }
    if (g_anim.kind != ANIM_NONE) { set_msg(L"动画播放中，请稍候"); return; }
    if (g.state != ST_OVER && g.state != ST_WAIT) { set_msg(L"正在结算，请稍候"); return; }
    if (g.state == ST_OVER) {
        if (hit_result_next_button(x, y)) {
            g_hover_result_next = 0;
            begin_level(g.level + 1);
            return;
        }
        if (hit_result_secondary_button(x, y, 0)) {
            on_key('R');
            return;
        }
        if (hit_result_secondary_button(x, y, 1)) {
            on_key(VK_ESCAPE);
            return;
        }
        if (result_can_go_next())
            set_msg(L"按 R 再玩一次，或点下一关继续");
        else if (g_last_stars > 0)
            set_msg(L"全部关卡通关啦！可重新开始或返回主地图");
        else
            set_msg(L"本局结束啦，按 R 重开");
        return;
    }
    if (hit_play_shop_button(x, y)) {
        open_shop_from(SCR_PLAY);
        return;
    }
    if (hit_play_settings_button(x, y)) {
        play_open_settings();
        return;
    }
    if (hit_play_undo_button(x, y)) { g_item_mode = 0; on_key('Z'); return; }
    if (hit_play_hint_button(x, y)) { g_item_mode = 0; on_key('H'); return; }
    {
        int item = hit_play_item(x, y);
        if (item == 0) {
            g_item_mode = 0;
            use_hint_ticket();                     /* 点提示券卡直接扣 1 张，不占免费次数 */
            return;
        }
        if (item == 1) {
            if (g_item_mode == 1) {
                g_item_mode = 0;
                set_msg(L"已取消锤子");
            } else if (g_profile.items[1] <= 0) {
                set_msg(L"锤子库存不足，请到商店购买");
            } else {
                g_item_mode = 1;
                g_sel_r = g_sel_c = -1;
                g_hint_a.r = g_hint_b.r = -1;
                set_msg(L"锤子已选中：点一颗普通宝石（Esc 取消）");
            }
            return;
        }
        if (item == 2) {
            use_shuffle_item();
            return;
        }
    }
    if (g_item_mode == 1) {
        if (!xy_to_cell(x, y, &r, &c)) return;
        {
            cell_t target = { r, c };
            use_hammer_item_at(target);
        }
        return;
    }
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
            set_msg(L"要选相邻的宝石哦，已改选");
            return;
        }

        board_clone(&g.b, &before);
        match_fx_snapshot_codes(&g.b, before_fx);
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
            else if (tr.status == STATUS_LOSE) set_msg(L"步数用完啦，按 R 再来");
            else if (tr.round_count > 1) { swprintf(buf, 160, L"连锁 ×%d！本回合 +%d 分", tr.round_count, tr.score_gained); set_msg(buf); }
            else { swprintf(buf, 160, L"消除成功，+%d 分", tr.score_gained); set_msg(buf); }
        }
        if (tr.status == STATUS_WIN) MessageBeep(MB_ICONASTERISK);
        else if (tr.status == STATUS_LOSE) MessageBeep(MB_ICONHAND);
        else if (tr.score_gained > 0) MessageBeep(MB_OK);
        anim_begin(a, b, &before, before_fx, &tr);
    }
}

static void on_key(WPARAM key)
{
    settle_if_finished();
    if (g_start_popup) {
        if (key == VK_RETURN || key == VK_SPACE || key == VK_ESCAPE)
            g_start_popup = 0;
        return;
    }
    if (g_shop_success >= 0) {
        if (key == VK_RETURN || key == VK_SPACE || key == VK_ESCAPE) g_shop_success = -1;
        return;
    }
    if (g_settings_open) {
        if (key == VK_ESCAPE) {
            play_close_settings();
        } else if (key == VK_F1) {
            play_close_settings();
            g_rules_return = SCR_PLAY;
            g_screen = SCR_RULES;
        }
        return;
    }
    if (key == VK_F1 && g_anim.kind == ANIM_NONE) {
        if (g_screen == SCR_RULES) {
            g_screen = g_rules_return;
            g_hover_back = 0;
        } else {
            g_item_mode = 0;
            g_rules_return = g_screen;
            g_screen = SCR_RULES;
            g_hover_rules_btn = 0;
            g_hover_back = 0;
        }
        return;
    }
    if (key == VK_ESCAPE) {
        if (g_anim.kind != ANIM_NONE) return;
        if (g_screen == SCR_PLAY && g_item_mode == 1) {
            g_item_mode = 0;
            set_msg(L"已取消锤子");
            return;
        }
        if (g_screen == SCR_RULES) {
            g_screen = g_rules_return;
            g_hover_back = 0;
            return;
        }
        if (g_screen == SCR_SHOP) {
            if (g_shop_confirm >= 0) {
                g_shop_confirm = -1;
                g_hover_confirm = 0;
                set_shop_msg(L"点击道具查看详情并购买吧！");
                return;
            }
            close_shop();
            return;
        }
        if (g_screen == SCR_PLAY) {
            int saved = 1;
            if (g.state == ST_WAIT) saved = save_run();
            g_screen = SCR_MAP;
            g_hover_level = -1;
            g_sel_r = g_sel_c = -1;
            g_hint_a.r = g_hint_b.r = -1;
            g_item_mode = 0;
            set_msg(saved ? L"已返回关卡图" : L"已返回关卡图（未存档）");
        }
        return;
    }
    if (key == 'B' && g_anim.kind == ANIM_NONE
        && (g_screen == SCR_MAP || g_screen == SCR_PLAY)) {
        open_shop_from(g_screen);
        return;
    }
    if (g_screen != SCR_PLAY) return;
    if (g_anim.kind != ANIM_NONE) return;
    g_item_mode = 0;

    if (key == 'Z') {
        if (controller_can_undo(&g) && controller_undo(&g)) {
            g_view = g.b;
            set_msg(save_run() ? L"已撤销一步" : L"已撤销，但存档失败");
        } else if (g.undo_left <= 0) {
            set_msg(L"本局撤销次数用完");
        } else {
            set_msg(L"没有可以撤销的步骤");
        }
    } else if (key == 'H') {
        cell_t a, b;
        g_hint_a.r = g_hint_b.r = -1;
        if (g.state != ST_WAIT) {
            set_msg(L"本局已经结束");
            return;
        }
        if (controller_use_hint(&g, &a, &b)) {
            /* 每局前 3 次提示免费：只扣本局次数，不扣商店提示券。 */
            g_hint_a = a;
            g_hint_b = b;
            /* 提示是两颗一起亮；不要再用紫色选中框单独圈住第一颗。 */
            g_sel_r = g_sel_c = -1;
            set_msg(L"免费提示：高亮的两颗宝石可以交换");
        } else if (g.hint_left <= 0) {
            /* 免费次数用完后，再点底部的提示按钮才把提示券当作额外提示。 */
            use_hint_ticket();
        } else {
            set_msg(L"当前没有可行交换");
        }
    } else if (key == 'R') {
        game_new(&g, g.level, (unsigned)GetTickCount());
        anim_stop();
        g_sel_r = g_sel_c = -1;
        g_hint_a.r = g_hint_b.r = -1;
        g_item_mode = 0;
        reset_result_state();
        set_msg(L"点两颗相邻宝石交换");
        if (!save_run()) set_msg(L"自动存档失败，请检查文件夹");
    } else if (key == 'S') {
        if (profile_save(&g_profile, PROFILE_SAVE_PATH) && save_run())
            set_msg(L"进度已保存：档案、对局和棋盘快照");
        else
            set_msg(L"保存失败：无法写入存档文件");
    } else if (key == 'L') {
        if (load_run()) {
            set_msg(L"已读取上次保存的对局进度");
        } else {
            set_msg(L"读取失败：没有完整匹配的对局存档");
        }
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        g_hwnd = hwnd;
        g_fTitle  = CreateFontW(-34, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"STHUPO");
        g_fBig    = CreateFontW(-36, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"STHUPO");
        g_fMid    = CreateFontW(-20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"YouYuan");
        g_fSmall  = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"YouYuan");
        g_fLetter = CreateFontW(-26, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"YouYuan");
        g_fFx     = CreateFontW(-24, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"YouYuan");
        g_fNotice = CreateFontW(-28, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"YouYuan");
        g_fBadge  = CreateFontW(-20, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"YouYuan");
        g_fLoseScore      = CreateFontW(-64, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Arial Rounded MT Bold");
        g_fLoseScoreSmall = CreateFontW(-46, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Arial Rounded MT Bold");
        g_fLoseTarget     = CreateFontW(-34, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Arial Rounded MT Bold");
        g_fStar   = CreateFontW(-22, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI Symbol");
        g_fStarBig = CreateFontW(-56, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI Symbol");
        g_brBg    = CreateSolidBrush(RGB(255, 250, 239));
        g_brPanel = CreateSolidBrush(RGB(246, 238, 221));
        for (int i = 0; i < GEM_KIND_NUM; ++i) {
            g_brGem[i] = CreateSolidBrush(GEM_COLOR[i]);
            g_brGemTrail[i] = CreateSolidBrush(gem_trail_color(GEM_COLOR[i]));
        }
        meta_profile_init(&g_profile);
        g_level_node_count = levelmap_init(g_level_nodes, LEVELMAP_MAX_NODES);
        if (g_level_node_count <= 0) g_level_node_count = LEVELMAP_NODE_COUNT;
        g_msg[0] = 0;
        if (!profile_load(&g_profile, PROFILE_SAVE_PATH)
            && GetFileAttributesW(L"gem_profile.dat") != INVALID_FILE_ATTRIBUTES) {
            set_msg(L"存档损坏，已从新档案开始");
        }
        g_map_bmp = (HBITMAP)LoadImageW(NULL, L"assets\\campus_map.bmp", IMAGE_BITMAP,
                                        0, 0, LR_LOADFROMFILE);
        g_bg_bmp = (HBITMAP)LoadImageW(NULL, L"assets\\ui_bg.bmp", IMAGE_BITMAP,
                                       0, 0, LR_LOADFROMFILE);
        g_map_help_bmp = (HBITMAP)LoadImageW(NULL, L"assets\\map_help.bmp", IMAGE_BITMAP,
                                             0, 0, LR_LOADFROMFILE);
        g_map_shop_bmp = (HBITMAP)LoadImageW(NULL, L"assets\\map_shop.bmp", IMAGE_BITMAP,
                                             0, 0, LR_LOADFROMFILE);
        g_map_berry_bmp = (HBITMAP)LoadImageW(NULL, L"assets\\map_berry.bmp", IMAGE_BITMAP,
                                              0, 0, LR_LOADFROMFILE);
        g_play_bg_bmp = (HBITMAP)LoadImageW(NULL, L"assets\\play_bg.bmp", IMAGE_BITMAP,
                                            0, 0, LR_LOADFROMFILE);
        g_settings_dialog_skin_bmp = load_play_badge("assets\\settings_dialog_skin.bgra", 1470, 1110);
        g_rules_page_bmp = load_play_badge("assets\\rules_panel.bgra", 1470, 1110);
        g_welcome_popup_bmp = load_play_badge("assets\\welcome_popup.bgra", 1470, 1110);
        g_lose_skin_bmp = load_play_badge("assets\\lose_skin.bgra", 1470, 1110);
        g_all_clear_button_bmp = load_play_badge("assets\\all_clear_button.bgra", 1200, 336);
        g_all_clear_bmp = load_play_badge("assets\\win_all_clear.bgra", 1470, 1110);
        for (int s = 1; s <= 3; ++s) {
            for (int b = s; b <= 3; ++b) {
                char skin_file[64];
                sprintf(skin_file, "assets\\win_skin_%d_%d.bgra", s, b);
                g_win_skin_bmp[s - 1][b - 1] = load_play_badge(skin_file, 1470, 1110);
            }
        }
        g_title_digits_bmp = load_play_badge("assets\\title_digits.bgra", 420, 54);
        g_special_bmp[0] = load_play_badge("assets\\special_rainbow.bgra", 111, 111);
        g_special_bmp[1] = load_play_badge("assets\\special_bomb.bgra", 111, 111);
        {
            static const char *bomb_file[GEM_NORMAL_COUNT] = {
                "assets\\special_bomb_r.bgra", "assets\\special_bomb_g.bgra",
                "assets\\special_bomb_y.bgra", "assets\\special_bomb_p.bgra",
                "assets\\special_bomb_b.bgra"
            };
            for (int i = 0; i < GEM_NORMAL_COUNT; ++i)
                g_bomb_color_bmp[i] = load_play_badge(bomb_file[i], 111, 111);
        }
        {
            static const char *badge_file[3] = {
                "assets\\play_badge_1.bgra", "assets\\play_badge_2.bgra",
                "assets\\play_badge_3.bgra"
            };
            static const int badge_w[3] = { 60, 78, 96 };
            for (int i = 0; i < 3; ++i)
                g_play_badge_bmp[i] = load_play_badge(badge_file[i], badge_w[i], 60);
        }
        g_shop_bg_bmp = (HBITMAP)LoadImageW(NULL, L"assets\\shop_bg.bmp", IMAGE_BITMAP,
                                            0, 0, LR_LOADFROMFILE);
        g_shop_label_bmp = (HBITMAP)LoadImageW(NULL, L"assets\\shop_berry_label.bmp", IMAGE_BITMAP,
                                              0, 0, LR_LOADFROMFILE);
        {
            static const wchar_t *detail_file[SHOP_ITEM_KINDS] = {
                L"assets\\shop_detail_0.bmp", L"assets\\shop_detail_1.bmp",
                L"assets\\shop_detail_2.bmp"
            };
            for (int i = 0; i < SHOP_ITEM_KINDS; ++i)
                g_shop_detail_bmp[i] = (HBITMAP)LoadImageW(NULL, detail_file[i], IMAGE_BITMAP,
                                                            0, 0, LR_LOADFROMFILE);
            static const wchar_t *detail_disabled_file[SHOP_ITEM_KINDS] = {
                L"assets\\shop_detail_disabled_0.bmp", L"assets\\shop_detail_disabled_1.bmp",
                L"assets\\shop_detail_disabled_2.bmp"
            };
            for (int i = 0; i < SHOP_ITEM_KINDS; ++i)
                g_shop_detail_disabled_bmp[i] = (HBITMAP)LoadImageW(
                    NULL, detail_disabled_file[i], IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE);
        }
        {
            static const wchar_t *success_file[SHOP_ITEM_KINDS] = {
                L"assets\\shop_success_0.bmp", L"assets\\shop_success_1.bmp",
                L"assets\\shop_success_2.bmp"
            };
            for (int i = 0; i < SHOP_ITEM_KINDS; ++i)
                g_shop_success_bmp[i] = (HBITMAP)LoadImageW(NULL, success_file[i], IMAGE_BITMAP,
                                                             0, 0, LR_LOADFROMFILE);
        }
        g_berry_digits_bmp = (HBITMAP)LoadImageW(NULL, L"assets\\berry_digits.bmp", IMAGE_BITMAP,
                                                 0, 0, LR_LOADFROMFILE);
        g_berry_digits_large_bmp = load_berry_digits_large();
        g_sprite_dc = CreateCompatibleDC(NULL);
        {
            static const wchar_t *gem_file[GEM_KIND_NUM] = {
                NULL, L"assets\\gem_r.bmp", L"assets\\gem_g.bmp",
                L"assets\\gem_y.bmp", L"assets\\gem_p.bmp", L"assets\\gem_b.bmp"
            };
            for (int i = GEM_R; i <= GEM_B; ++i)
                g_gem_bmp[i] = (HBITMAP)LoadImageW(NULL, gem_file[i], IMAGE_BITMAP,
                                                   0, 0, LR_LOADFROMFILE);
        }
        {
            static const wchar_t *shop_file[SHOP_ITEM_KINDS] = {
                L"assets\\shop_hint.bmp", L"assets\\shop_hammer.bmp",
                L"assets\\shop_shuffle.bmp"
            };
            for (int i = 0; i < SHOP_ITEM_KINDS; ++i)
                g_shop_icon_bmp[i] = (HBITMAP)LoadImageW(NULL, shop_file[i], IMAGE_BITMAP,
                                                         0, 0, LR_LOADFROMFILE);
        }
        g_screen = SCR_MAP;
        game_new(&g, 0, (unsigned)GetTickCount());
        anim_stop();
        reset_result_state();
        /* 上次有完整的一份“对局文本 + 棋盘快照”时直接续上；Esc 随时回关卡图。 */
        if (load_run())
            set_msg(L"已续上上次对局，Esc 回地图");
        g_start_popup = (g_welcome_popup_bmp != NULL);
        SetTimer(hwnd, TIMER_ANIM, 16, NULL);   /* 常开：拖动箭头和炸弹金光需要持续重绘 */
        return 0;
    }
    case WM_MOUSEMOVE: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        x = MulDiv(x, WIN_W, g_out_w);
        y = MulDiv(y, WIN_H, g_out_h);
        on_mouse_move(x, y);
        return 0;
    }
    case WM_LBUTTONDOWN:
    {
        int x = MulDiv((short)LOWORD(lp), WIN_W, g_out_w);
        int y = MulDiv((short)HIWORD(lp), WIN_H, g_out_h);
        if (g_start_popup) {
            if (hit_welcome_ok(x, y)) g_start_popup = 0;
        } else if (g_screen == SCR_MAP)
            on_map_click(x, y);
        else if (g_screen == SCR_SHOP)
            on_shop_click(x, y);
        else if (g_screen == SCR_RULES)
            on_rules_click(x, y);
        else
            on_click(x, y);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        /* B/S/L 不再作为键盘快捷键；设置面板里的“存档/读档”等按钮仍调用同一套动作。 */
        if (wp == 'B' || wp == 'S' || wp == 'L') return 0;
        on_key(wp);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_TIMER:
        if (wp == TIMER_ANIM) {
            anim_kind_t before = g_anim.kind;
            anim_tick();
            if (before != ANIM_NONE && g_anim.kind == ANIM_NONE && g_screen == SCR_PLAY) {
                if (g.state == ST_OVER) {
                    settle_if_finished();
                } else if (g.state == ST_WAIT) {
                    if (!save_run()) set_msg(L"自动存档失败，请检查文件夹");
                }
            }
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, g_out_w, g_out_h);
        HGDIOBJ old = SelectObject(mem, bmp);
        /* 所有绘制代码继续用 980×740 逻辑坐标；映射到本机 DPI 的原生像素。 */
        SetMapMode(mem, MM_ANISOTROPIC);
        SetWindowExtEx(mem, WIN_W, WIN_H, NULL);
        SetViewportExtEx(mem, g_out_w, g_out_h, NULL);
        paint(mem);
        if (g_start_popup) paint_welcome_popup(mem);
        SetMapMode(mem, MM_TEXT);
        BitBlt(hdc, 0, 0, g_out_w, g_out_h, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_ANIM);
        if (g_map_bmp) {
            DeleteObject(g_map_bmp);
            g_map_bmp = NULL;
        }
        if (g_bg_bmp) {
            DeleteObject(g_bg_bmp);
            g_bg_bmp = NULL;
        }
        if (g_map_help_bmp) {
            DeleteObject(g_map_help_bmp);
            g_map_help_bmp = NULL;
        }
        if (g_map_shop_bmp) {
            DeleteObject(g_map_shop_bmp);
            g_map_shop_bmp = NULL;
        }
        if (g_map_berry_bmp) {
            DeleteObject(g_map_berry_bmp);
            g_map_berry_bmp = NULL;
        }
        if (g_shop_bg_bmp) {
            DeleteObject(g_shop_bg_bmp);
            g_shop_bg_bmp = NULL;
        }
        if (g_play_bg_bmp) {
            DeleteObject(g_play_bg_bmp);
            g_play_bg_bmp = NULL;
        }
        if (g_shop_label_bmp) {
            DeleteObject(g_shop_label_bmp);
            g_shop_label_bmp = NULL;
        }
        for (int i = 0; i < SHOP_ITEM_KINDS; ++i) {
            if (g_shop_detail_bmp[i]) {
                DeleteObject(g_shop_detail_bmp[i]);
                g_shop_detail_bmp[i] = NULL;
            }
            if (g_shop_detail_disabled_bmp[i]) {
                DeleteObject(g_shop_detail_disabled_bmp[i]);
                g_shop_detail_disabled_bmp[i] = NULL;
            }
            if (g_shop_success_bmp[i]) {
                DeleteObject(g_shop_success_bmp[i]);
                g_shop_success_bmp[i] = NULL;
            }
        }
        if (g_berry_digits_bmp) {
            DeleteObject(g_berry_digits_bmp);
            g_berry_digits_bmp = NULL;
        }
        if (g_berry_digits_large_bmp) {
            DeleteObject(g_berry_digits_large_bmp);
            g_berry_digits_large_bmp = NULL;
        }
        for (int i = 0; i < 3; ++i) {
            if (g_play_badge_bmp[i]) {
                DeleteObject(g_play_badge_bmp[i]);
                g_play_badge_bmp[i] = NULL;
            }
        }
        if (g_title_digits_bmp) {
            DeleteObject(g_title_digits_bmp);
            g_title_digits_bmp = NULL;
        }
        if (g_settings_dialog_skin_bmp) {
            DeleteObject(g_settings_dialog_skin_bmp);
            g_settings_dialog_skin_bmp = NULL;
        }
        if (g_rules_page_bmp) {
            DeleteObject(g_rules_page_bmp);
            g_rules_page_bmp = NULL;
        }
        if (g_welcome_popup_bmp) {
            DeleteObject(g_welcome_popup_bmp);
            g_welcome_popup_bmp = NULL;
        }
        if (g_lose_skin_bmp) {
            DeleteObject(g_lose_skin_bmp);
            g_lose_skin_bmp = NULL;
        }
        if (g_all_clear_button_bmp) {
            DeleteObject(g_all_clear_button_bmp);
            g_all_clear_button_bmp = NULL;
        }
        if (g_all_clear_bmp) {
            DeleteObject(g_all_clear_bmp);
            g_all_clear_bmp = NULL;
        }
        for (int s = 0; s < 3; ++s) {
            for (int b = 0; b < 3; ++b) {
                if (g_win_skin_bmp[s][b]) {
                    DeleteObject(g_win_skin_bmp[s][b]);
                    g_win_skin_bmp[s][b] = NULL;
                }
            }
        }
        for (int i = 0; i < 2; ++i) {
            if (g_special_bmp[i]) {
                DeleteObject(g_special_bmp[i]);
                g_special_bmp[i] = NULL;
            }
        }
        for (int i = 0; i < GEM_NORMAL_COUNT; ++i) {
            if (g_bomb_color_bmp[i]) {
                DeleteObject(g_bomb_color_bmp[i]);
                g_bomb_color_bmp[i] = NULL;
            }
        }
        if (g_sprite_dc) {
            DeleteDC(g_sprite_dc);
            g_sprite_dc = NULL;
        }
        for (int i = 0; i < GEM_KIND_NUM; ++i) {
            if (g_gem_bmp[i]) {
                DeleteObject(g_gem_bmp[i]);
                g_gem_bmp[i] = NULL;
            }
        }
        for (int i = 0; i < SHOP_ITEM_KINDS; ++i) {
            if (g_shop_icon_bmp[i]) {
                DeleteObject(g_shop_icon_bmp[i]);
                g_shop_icon_bmp[i] = NULL;
            }
        }
        if (g_fStar) {
            DeleteObject(g_fStar);
            g_fStar = NULL;
        }
        if (g_fStarBig) {
            DeleteObject(g_fStarBig);
            g_fStarBig = NULL;
        }
        if (g_fNotice) {
            DeleteObject(g_fNotice);
            g_fNotice = NULL;
        }
        if (g_fBadge) {
            DeleteObject(g_fBadge);
            g_fBadge = NULL;
        }
        if (g_fLoseScore) { DeleteObject(g_fLoseScore); g_fLoseScore = NULL; }
        if (g_fLoseScoreSmall) { DeleteObject(g_fLoseScoreSmall); g_fLoseScoreSmall = NULL; }
        if (g_fLoseTarget) { DeleteObject(g_fLoseTarget); g_fLoseTarget = NULL; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI ui_run(void)
{
    WNDCLASSW wc;
    wchar_t exe[MAX_PATH];
    HDC screen;
    int dpi;

    /* 默认的 DPI 虚拟化会让 Windows 把整个窗口放大 150% 再显示，字和图都发虚。
       声明 DPI 感知后按真实像素创建窗口，下面再用映射模式放大绘制内容。 */
    SetProcessDPIAware();
    screen = GetDC(NULL);
    dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(NULL, screen);
    if (dpi < 96) dpi = 96;
    g_dpi = dpi;
    g_out_w = MulDiv(WIN_W, g_dpi, 96);
    g_out_h = MulDiv(WIN_H, g_dpi, 96);

    DWORD exe_len = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (exe_len > 0 && exe_len < MAX_PATH) {
        wchar_t *slash = wcsrchr(exe, L'\\');
        if (slash) {
            *slash = 0;
            SetCurrentDirectoryW(exe);  /* 资源与存档都以 game.exe 所在目录为准 */
        }
    }
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"GemMatch3Wnd";
    RegisterClassW(&wc);

    RECT rc = { 0, 0, g_out_w, g_out_h };
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rc, style, FALSE);

    HWND hwnd = CreateWindowW(L"GemMatch3Wnd", L"宝石消消乐 v1.6.1",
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
