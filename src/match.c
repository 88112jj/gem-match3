#include <string.h>
#include "match.h"

/* 特殊宝石开关：v0.3 起启用（C 已接入触发）。
   界面层还没有接入 match_trigger_special，开启会生成不会触发的“死子”，
   所以初版让 5 连按普通消除处理。第 15 周扩展项做好触发后改为 1。 */
#ifndef MATCH_ENABLE_SPECIAL
#define MATCH_ENABLE_SPECIAL 1
#endif

/* ========== 环形队列：先进先出，满/空都要判断 ========== */

void queue_init(queue_t* q)
{
    q->head = 0;
    q->tail = 0;
    q->size = 0;
}

int queue_push(queue_t* q, int v)
{
    if (q->size == MAX_CELLS) return 0;              /* 满了，压不进去 */
    q->buf[q->tail] = v;
    q->tail = (q->tail + 1) % MAX_CELLS;             /* 环形：到头绕回 */
    q->size++;
    return 1;
}

int queue_pop(queue_t* q, int* v)
{
    if (q->size == 0) return 0;                      /* 空了，弹不出来 */
    *v = q->buf[q->head];
    q->head = (q->head + 1) % MAX_CELLS;
    q->size--;
    return 1;
}

/* 内部小工具：把一个坐标写进集合（位图直接置位，天然去重） */
static void cellset_add(cellset_t* s, cell_t p)
{
    int id = p.r * BOARD_COLS + p.c;
    s->bits |= 1ULL << id;
    s->cells[s->count++] = p;
}

/* 内部小工具：判断某位置是否已记录特殊宝石，有则升级为十字 */
static void mark_special(match_result_t* out, cell_t p, int kind)
{
    for (int i = 0; i < out->special_count; ++i) {
        if (out->special_pos[i].r == p.r && out->special_pos[i].c == p.c) {
            out->special_kind[i] = kind;   /* 同一格既是5连又是交叉 → 升级为十字（更强） */
            return;
        }
    }
    out->special_pos[out->special_count] = p;
    out->special_kind[out->special_count++] = kind;
}

/* ========== 核心 1：扫描，找横≥3 / 竖≥3 的段 ========== */

void match_scan(const board_t* b, match_result_t* out)
{
    out->cells.count = 0;
    out->cells.bits = 0;
    out->runs = 0;
    out->crossed = 0;
    out->special_count = 0;
    out->row_bits = 0;
    out->col_bits = 0;

    /* ---- 横向扫描 ---- */
    for (int r = 0; r < BOARD_ROWS; ++r) {
        int c = 0;
        while (c < BOARD_COLS) {
            gem_t color = b->grid[r][c];
            /* 空位和特殊宝石都不参与普通匹配 */
            if (color == GEM_EMPTY || color >= GEM_CROSS) { ++c; continue; }

            int start = c;
            while (c < BOARD_COLS && b->grid[r][c] == color) ++c;
            int len = c - start;

            if (len >= 3) {
                ++out->runs;
                for (int k = start; k < c; ++k)
                    out->row_bits |= 1ULL << (r * BOARD_COLS + k);

                /* 横 4 连及以上 → 记录生成横向宝石（消整行）。v0.3.1 起阈值由 5 降为 4 */
                if (len >= 4) {
                    int mid = start + len / 2;
#if MATCH_ENABLE_SPECIAL
                    mark_special(out, (cell_t) { r, mid }, GEM_ROW);
#endif
                }
            }
        }
    }

    /* ---- 纵向扫描 ---- */
    for (int c = 0; c < BOARD_COLS; ++c) {
        int r = 0;
        while (r < BOARD_ROWS) {
            gem_t color = b->grid[r][c];
            if (color == GEM_EMPTY || color >= GEM_CROSS) { ++r; continue; }

            int start = r;
            while (r < BOARD_ROWS && b->grid[r][c] == color) ++r;
            int len = r - start;

            if (len >= 3) {
                ++out->runs;
                for (int k = start; k < r; ++k)
                    out->col_bits |= 1ULL << (k * BOARD_COLS + c);

                /* 竖 4 连及以上 → 记录生成竖向宝石（消整列）。v0.3.1 起阈值由 5 降为 4 */
                if (len >= 4) {
                    int mid = start + len / 2;
#if MATCH_ENABLE_SPECIAL
                    mark_special(out, (cell_t) { mid, c }, GEM_COL);
#endif
                }
            }
        }
    }

    /* ---- 合并 + 位图去重 + 交叉统计 ---- */
    out->cells.bits = out->row_bits | out->col_bits;
    for (int id = 0; id < MAX_CELLS; ++id) {
        if (out->cells.bits & (1ULL << id))
            out->cells.cells[out->cells.count++] = (cell_t){ id / BOARD_COLS, id % BOARD_COLS };
    }

    /* 交叉格：同时属于横≥3段和竖≥3段 → 生成十字宝石（消整行+整列） */
    uint64_t cross = out->row_bits & out->col_bits;
    for (int id = 0; id < MAX_CELLS; ++id) {
        if (cross & (1ULL << id)) {
            ++out->crossed;
#if MATCH_ENABLE_SPECIAL
            mark_special(out, (cell_t) { id / BOARD_COLS, id% BOARD_COLS }, GEM_CROSS);
#endif
        }
    }
}

/* ========== 核心 2：级联主循环 ========== */

int match_resolve(board_t* b, unsigned* seed, round_t rounds[], int cap)
{
    int n = 0;
    fall_t falls[MAX_CELLS];   /* 下落记录，给 D 播动画用（暂时只传给 A 的接口） */

    for (int iter = 0; iter < MAX_CASCADE && n < cap; ++iter) {
        match_result_t res;
        match_scan(b, &res);
        if (res.cells.count == 0) break;             /* 没得消了，终止 */

        round_t* rd = &rounds[n++];
        rd->index = iter + 1;
        rd->cleared = res.cells;                     /* 先整份复制 */
        board_clone(b, &rd->before);                 /* 消除前拍照 */

        /* 要变特殊宝石的格子从 cleared 里剔除：它们不消失，只变身 */
        for (int i = 0; i < res.special_count; ++i) {
            cell_t p = res.special_pos[i];
            rd->cleared.bits &= ~(1ULL << (p.r * BOARD_COLS + p.c));
        }
        /* 按位图重建 cleared.cells，保证动画不会显示“变身格被消掉” */
        int k = 0;
        for (int id = 0; id < MAX_CELLS; ++id) {
            if (rd->cleared.bits & (1ULL << id))
                rd->cleared.cells[k++] = (cell_t){ id / BOARD_COLS, id % BOARD_COLS };
        }
        rd->cleared.count = k;

        /* 真正清空格子（普通格子） */
        for (int i = 0; i < rd->cleared.count; ++i) {
            cell_t p = rd->cleared.cells[i];
            b->grid[p.r][p.c] = GEM_EMPTY;
        }

        /* 原地生成特殊宝石（这些位置本来就没被清空） */
        for (int i = 0; i < res.special_count; ++i) {
            cell_t p = res.special_pos[i];
            b->grid[p.r][p.c] = (gem_t)res.special_kind[i];
        }

        /* 基础分：普通消除每格 10 分，特殊宝石每个 50 分（C 可再乘倍率） */
        rd->score = rd->cleared.count * 10 + res.special_count * 50;

        /* 下落 + 补充（调 A 的接口） */
        board_gravity(b, falls, MAX_CELLS);
        board_refill(b, seed);
        board_clone(b, &rd->after);                  /* 消除后拍照 */
    }

    /* 不变量：返回后棋盘不应有 GEM_EMPTY（断言写在测试里） */
    return n;
}

/* ========== 核心 3：触发特殊宝石 ========== */

int match_trigger_special(const board_t* b, cell_t pos, cellset_t* out)
{
    gem_t g = b->grid[pos.r][pos.c];
    out->count = 0;
    out->bits = 0;

    if (g == GEM_CROSS) {
        /* 十字：整行 + 整列，交集处位图自动去重 */
        for (int c = 0; c < BOARD_COLS; ++c)
            cellset_add(out, (cell_t) { pos.r, c });
        for (int r = 0; r < BOARD_ROWS; ++r) {
            int id = r * BOARD_COLS + pos.c;
            if (!(out->bits & (1ULL << id)))
                cellset_add(out, (cell_t) { r, pos.c });
        }
    }
    else if (g == GEM_ROW) {
        /* 横向宝石：整行 */
        for (int c = 0; c < BOARD_COLS; ++c)
            cellset_add(out, (cell_t) { pos.r, c });
    }
    else if (g == GEM_COL) {
        /* 竖向宝石：整列 */
        for (int r = 0; r < BOARD_ROWS; ++r)
            cellset_add(out, (cell_t) { r, pos.c });
    }
    else {
        return 0;   /* 不是特殊宝石，触发失败 */
    }
    return out->count;
}

/* ========== 核心 4：提示，找一对能消的交换 ========== */

int match_find_hint(const board_t* b, cell_t* a, cell_t* b2)
{
    board_t tmp;
    match_result_t res;

    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            /* 向右试交换 */
            if (c + 1 < BOARD_COLS) {
                board_clone(b, &tmp);
                board_swap(&tmp, (cell_t) { r, c }, (cell_t) { r, c + 1 });
                match_scan(&tmp, &res);
                if (res.cells.count > 0) {
                    *a = (cell_t){ r, c };
                    *b2 = (cell_t){ r, c + 1 };
                    return 1;
                }
            }
            /* 向下试交换 */
            if (r + 1 < BOARD_ROWS) {
                board_clone(b, &tmp);
                board_swap(&tmp, (cell_t) { r, c }, (cell_t) { r + 1, c });
                match_scan(&tmp, &res);
                if (res.cells.count > 0) {
                    *a = (cell_t){ r, c };
                    *b2 = (cell_t){ r + 1, c };
                    return 1;
                }
            }
        }
    }
    return 0;   /* 无解，C 可据此让 A 洗牌 */
}
