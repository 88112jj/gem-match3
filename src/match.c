#include <string.h>
#include "match.h"

/* ================================================================
 * match.c —— B 模块实现：扫描 / 级联 / 特殊宝石 / 提示
 * ----------------------------------------------------------------
 * 建议阅读顺序：
 *   1) queue_*                 —— 环形队列，BFS 与级联共用的基础工具；
 *   2) cellset_add / mark_special —— 内部小工具（位图置位、特殊宝石登记）；
 *   3) match_scan              —— 核心 1：扫描连续同色段，产出待消除格子与特殊宝石；
 *   4) match_resolve           —— 核心 2：级联主循环（消 → 落 → 补 → 再消）；
 *   5) match_trigger_special   —— 核心 3：三类特殊宝石的触发效果；
 *   6) match_find_hint         —— 核心 4：穷举相邻交换找可行走法。
 *
 * 贯穿全文的设计要点：
 *   - 不用递归：BFS 借助环形队列，级联借助 for 循环 + MAX_CASCADE 上限；
 *   - 位图负责集合运算（去重 / 并 / 交 / 差），数组负责按顺序遍历；
 *   - 特殊宝石所在格“原地变身”而不消失，所以要从 cleared 中剔除。
 * ================================================================ */

/* 特殊宝石开关：v0.3 起启用（C 已接入触发）。
   界面层还没有接入 match_trigger_special，开启会生成不会触发的“死子”，
   所以初版让 5 连按普通消除处理。第 15 周扩展项做好触发后改为 1。 */
#ifndef MATCH_ENABLE_SPECIAL
#define MATCH_ENABLE_SPECIAL 1
#endif

/* ========== 环形队列：先进先出，满/空都要判断 ==========
 * 数据结构：定长数组实现的循环队列。head/tail 对 MAX_CELLS 取模绕回，
 * 用 size 显式记录长度来区分“满”(size==MAX_CELLS) 与“空”(size==0)，
 * 因此不需要牺牲一个存储位置。入队 / 出队均为 O(1)。 */

void queue_init(queue_t* q)
{
    q->head = 0;
    q->tail = 0;
    q->size = 0;
}

int queue_push(queue_t* q, int v)
{
    if (q->size == MAX_CELLS) return 0;              /* 满了，压不进去 */
    q->buf[q->tail] = v;                             /* 写到 tail 指向的空位 */
    q->tail = (q->tail + 1) % MAX_CELLS;             /* 环形：到头绕回 0 */
    q->size++;                                       /* 长度 +1 */
    return 1;
}

int queue_pop(queue_t* q, int* v)
{
    if (q->size == 0) return 0;                      /* 空了，弹不出来 */
    *v = q->buf[q->head];                            /* 取队首元素 */
    q->head = (q->head + 1) % MAX_CELLS;             /* 队首后移一位（环形） */
    q->size--;                                       /* 长度 -1 */
    return 1;
}

/* 内部小工具：把一个坐标写进集合
 * id = r*BOARD_COLS + c 把二维坐标压成一维编号（0..63）；
 * bits |= 1ULL<<id 置位，若该位已是 1 则保持不变 → 天然去重；
 * 同时把坐标追加到 cells[]，count 记录个数，供后续顺序遍历。 */
static void cellset_add(cellset_t* s, cell_t p)
{
    int id = p.r * BOARD_COLS + p.c;
    s->bits |= 1ULL << id;
    s->cells[s->count++] = p;
}

/* 内部小工具：登记 / 升级特殊宝石
 * 若同一格已被登记过（例如既是 4 连又是交叉格），则把它升级为
 * GEM_CROSS（十字，效果最强）；否则在数组末尾追加一条新记录。
 * 特殊宝石数量很少，线性查找 special_count 的 O(n) 开销可忽略。 */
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

/* ========== 核心 1：扫描，找横≥3 / 竖≥3 的段 ==========
 * 算法：对每一行做“行程扫描”（run-length scan），用 color 记录当前段颜色，
 *       内循环一直走到颜色变化，得到段长 len；len≥3 即合格。
 *       对每一列重复同样的过程。整体时间复杂度 O(行数×列数)=O(64)，
 *       空间复杂度 O(1)（只用了若干局部变量与输出位图）。
 * 产物：
 *   - row_bits / col_bits：合格段的格子位图；
 *   - cells：两者按位或后展开的待消除集合（重复格只算一次）；
 *   - 交叉格 = row_bits & col_bits，生成十字宝石；
 *   - 4 连及以上段的中点生成行 / 列宝石。 */

void match_scan(const board_t* b, match_result_t* out)
{
    /* 清空上一次的输出，保证同一结构体被多次调用时结果互不干扰 */
    out->cells.count = 0;
    out->cells.bits = 0;
    out->runs = 0;
    out->crossed = 0;
    out->special_count = 0;
    out->row_bits = 0;
    out->col_bits = 0;

    /* ---- 横向扫描：逐行找连续同色段 ---- */
    for (int r = 0; r < BOARD_ROWS; ++r) {
        int c = 0;
        while (c < BOARD_COLS) {
            gem_t color = b->grid[r][c];
            /* 空位和特殊宝石都不参与普通匹配，直接跳过该格 */
            if (color == GEM_EMPTY || color >= GEM_CROSS) { ++c; continue; }

            int start = c;
            while (c < BOARD_COLS && b->grid[r][c] == color) ++c;  /* 走到段尾 */
            int len = c - start;                                   /* 段长 */

            if (len >= 3) {
                ++out->runs;
                /* 把整段每一格在 row_bits 中置位 */
                for (int k = start; k < c; ++k)
                    out->row_bits |= 1ULL << (r * BOARD_COLS + k);

                /* 横 4 连及以上 → 记录生成横向宝石（消整行）。v0.3.1 起阈值由 5 降为 4 */
                if (len >= 4) {
                    int mid = start + len / 2;   /* 取段中点作为变身位置 */
#if MATCH_ENABLE_SPECIAL
                    mark_special(out, (cell_t) { r, mid }, GEM_ROW);
#endif
                }
            }
        }
    }

    /* ---- 纵向扫描：逐列找连续同色段（与横向完全对称） ---- */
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
                /* 把整段每一格在 col_bits 中置位 */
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

    /* ---- 合并 + 位图去重 + 展开为坐标数组 ----
     * 横段位图与竖段位图取并集，重叠格只有一位 → 自动去重；
     * 再逐位检查，把置位的格子按 id 递增顺序展开到 cells[]。 */
    out->cells.bits = out->row_bits | out->col_bits;
    for (int id = 0; id < MAX_CELLS; ++id) {
        if (out->cells.bits & (1ULL << id))
            out->cells.cells[out->cells.count++] = (cell_t){ id / BOARD_COLS, id % BOARD_COLS };
    }

    /* ---- 交叉格：横段位图 ∩ 竖段位图 → 生成十字宝石 ----
     * 交叉格既属于某横≥3段又属于某竖≥3段，位图按位与一步求出；
     * 每个交叉格登记一个 GEM_CROSS（mark_special 会自动升级重复格）。 */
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

/* ========== 核心 2：级联主循环 ==========
 * 一次操作的完整流程，循环执行直到无可消除或达到上限：
 *   ① match_scan 扫描当前棋盘；
 *   ② 记录 before 快照，并把待变身格从 cleared 中剔除（它们不消失）；
 *   ③ 清空普通格 → 在原地写入特殊宝石 → 计算基础分；
 *   ④ 调用 A 的 board_gravity（下落）与 board_refill（补充随机新宝石）；
 *   ⑤ 记录 after 快照，进入下一轮扫描。
 * 终止条件：res.cells.count==0（无消除）、iter 达到 MAX_CASCADE(12)、
 *           或快照数组写满（n==cap）。返回值 n 是实际轮数。
 * 每轮 round_t 都包含完整信息，C 计分、D 播动画只需遍历 rounds[0..n-1]。 */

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

        /* 要变特殊宝石的格子从 cleared 里剔除：它们不消失，只变身。
         * 位图差集用 &~ 一步完成。 */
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

        /* 真正清空格子（普通格子写 GEM_EMPTY） */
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

        /* 下落 + 补充（调 A 的接口）：重力让上方宝石填充空位，
         * 顶部空出的格子用 seed 伪随机补充新宝石，然后拍照记录 after。 */
        board_gravity(b, falls, MAX_CELLS);
        board_refill(b, seed);
        board_clone(b, &rd->after);                  /* 消除后拍照 */
    }

    /* 不变量：返回后棋盘不应有 GEM_EMPTY（断言写在测试里） */
    return n;
}

/* ========== 核心 3：触发特殊宝石 ==========
 * 由玩家点击特殊宝石时调用（界面层接入后）。根据宝石类型计算受影响格子：
 *   - GEM_CROSS 十字：整行 + 整列（8+8-1=15 格，交集靠位图去重）；
 *   - GEM_ROW   横向：整行 8 格；
 *   - GEM_COL   竖向：整列 8 格；
 *   - 其它（普通宝石 / 空格）：返回 0 表示触发失败。
 * 返回的 cellset_t 可直接喂给后续的消除流程。 */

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
            if (!(out->bits & (1ULL << id)))         /* 交叉点已由整行加入，跳过避免重复 */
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

/* ========== 核心 4：提示，找一对能消的交换 ==========
 * 算法：穷举所有“向右”和“向下”的相邻交换（每种约 8×8=64 次，
 *       共约 112 对，只试右/下可避免与左/上重复枚举），
 *       对每对：复制棋盘 → 试交换 → match_scan 检查是否产生消除，
 *       找到第一组可行交换就写回 a/b2 并返回 1。
 * 复杂度：O(候选交换数 × 扫描代价) = O(64×64)，对 8×8 棋盘足够快。
 * 返回 0 表示当前棋盘无可行走法，C 可据此让 A 洗牌。 */

int match_find_hint(const board_t* b, cell_t* a, cell_t* b2)
{
    board_t tmp;
    match_result_t res;

    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            /* 向右试交换（只试右邻，避免与左邻重复） */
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
            /* 向下试交换（只试下邻，避免与上邻重复） */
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
