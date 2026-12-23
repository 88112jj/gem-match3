#include <string.h>
#include "match.h"

/* 特殊宝石开关：保留原设计（默认启用）。 */
#ifndef MATCH_ENABLE_SPECIAL
#define MATCH_ENABLE_SPECIAL 1
#endif

/* ================================================================
 * B 模块内部：特效旁路表
 * ----------------------------------------------------------------
 * 为什么需要它：A 的 gems.h 只提供 6/7/8 三个特殊取值，不足以表达
 * “直线 / 彩虹 / 炸弹”四种特效，也不能改 A 去加字段。于是：
 *   - grid 里仍然只放 GEM_CROSS(6)/GEM_ROW(7)/GEM_COL(8) 标记，
 *     让 A 的 board_values_valid、C 的交换判断、D 的绘制都不受影响；
 *   - 特效的真实种类与底色放在本文件的 s_fx 表中（按格子坐标索引）。
 * sync_fx_table() 负责把这张表与 grid 对齐：交换、C 的直接清除、
 * 下落都会让两者短暂不一致，每次进入 B 的核心函数前先同步一次。
 * ================================================================ */
typedef struct {
    int   kind;    /* fx_kind_t */
    gem_t color;   /* 变身前的底色，保留给 D 将来画对应颜色 */
} fx_slot_t;

static fx_slot_t s_fx[BOARD_ROWS][BOARD_COLS];

/* grid 值 → 兜底特效种类：7=横、8=竖、6 默认当炸弹；
   彩虹无法只靠 grid 值区分，必须由旁路表记录，见 sync_fx_table。 */
static int fx_kind_from_grid(gem_t g)
{
    if (g == GEM_ROW)   return FX_ROW;
    if (g == GEM_COL)   return FX_COL;
    if (g == GEM_CROSS) return FX_BOMB;
    return FX_NONE;
}

/* 把旁路表与当前棋盘对齐。
   典型场景：C 交换了两格（grid 变、表没变）、C 的彩虹触发直接清了格、
   board_shuffle 重排了棋盘。做法是收集“表有标记但 grid 已普通”的条目，
   再分配给“grid 是特效但表没标记”的格子。 */
static void sync_fx_table(const board_t* b)
{
    fx_slot_t lost[MAX_CELLS];
    int missing[MAX_CELLS];
    int n_lost = 0, n_missing = 0;

    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            gem_t g = b->grid[r][c];
            int id = r * BOARD_COLS + c;
            if (g < GEM_CROSS && s_fx[r][c].kind != FX_NONE) {
                lost[n_lost++] = s_fx[r][c];              /* 标记已失效，暂存 */
                s_fx[r][c].kind = FX_NONE;
                s_fx[r][c].color = GEM_EMPTY;
            } else if (g >= GEM_CROSS && s_fx[r][c].kind == FX_NONE) {
                missing[n_missing++] = id;                /* 有特效标记但缺元数据 */
            }
        }
    }
    for (int i = 0; i < n_missing; ++i) {
        int id = missing[i];
        int r = id / BOARD_COLS, c = id % BOARD_COLS;
        int guess = fx_kind_from_grid(b->grid[r][c]);
        if (i < n_lost) {                                 /* 优先用刚失效的条目（交换场景） */
            s_fx[r][c].kind  = lost[i].kind;
            s_fx[r][c].color = lost[i].color;
        } else {
            s_fx[r][c].kind  = guess;                     /* 否则按 grid 值兜底 */
            s_fx[r][c].color = GEM_EMPTY;
        }
    }
}

/* 公开包装：只做 s_fx 与 grid 的对齐，不产生匹配/消除等其它副作用。
   C 在无效交换换回、撤销等“棋盘回滚”场景后调用，避免留下幽灵特效。 */
void match_sync(const board_t* b)
{
    if (b) sync_fx_table(b);
}

/* 特效强度：彩虹 > 炸弹 > 直线。同一格生成多种特效时取最强的。 */
static int fx_rank(int k)
{
    if (k == FX_RAINBOW) return 3;
    if (k == FX_BOMB)    return 2;
    if (k == FX_ROW || k == FX_COL) return 1;
    return 0;
}

/* 登记本次要生成的特效（同格取强度最高者，低强度直接忽略） */
static void mark_special(match_result_t* out, cell_t p, int kind, gem_t color)
{
    for (int i = 0; i < out->special_count; ++i) {
        if (out->special_pos[i].r == p.r && out->special_pos[i].c == p.c) {
            if (fx_rank(kind) > fx_rank(out->special_kind[i])) {
                out->special_kind[i]  = kind;
                out->special_color[i] = color;
            }
            return;
        }
    }
    out->special_pos[out->special_count]   = p;
    out->special_kind[out->special_count]  = kind;
    out->special_color[out->special_count] = color;
    out->special_count++;
}

/* ========== 环形队列：先进先出，满/空都要判断 ==========
 * 定长数组实现，head/tail 对 MAX_CELLS 取模绕回，size 区分满 / 空。
 * 特效激活的连锁也用它做 BFS，避免递归。 */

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

/* 清空 / 查询特效旁路表（供开局与 D 查询） */
void match_reset(void)
{
    memset(s_fx, 0, sizeof s_fx);
}

int match_fx_kind(cell_t p)
{
    if (p.r < 0 || p.r >= BOARD_ROWS || p.c < 0 || p.c >= BOARD_COLS) return FX_NONE;
    return s_fx[p.r][p.c].kind;
}

/* 查询特效宝石的原底色：D 绘制时“颜色不变 + 叠金色荧光”要用。
   普通格 / 越界返回 GEM_EMPTY；彩虹的底色保留为生成时的颜色。 */
gem_t match_fx_color(cell_t p)
{
    if (p.r < 0 || p.r >= BOARD_ROWS || p.c < 0 || p.c >= BOARD_COLS) return GEM_EMPTY;
    if (s_fx[p.r][p.c].kind == FX_NONE) return GEM_EMPTY;
    return s_fx[p.r][p.c].color;
}

/* 旧存档只留下 grid 标记，无法知道直线宝石原来属于哪一种颜色。
   给一个主题色兜底，至少读档后仍显示正确的宝石插画并能正常参与游戏；
   新存档会完整记录原底色，不会走这里。 */
static gem_t legacy_fx_color(int kind)
{
    if (kind == FX_ROW) return GEM_B;
    if (kind == FX_COL) return GEM_P;
    return GEM_R;
}

static void repair_missing_fx_colors(void)
{
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            if (s_fx[r][c].kind == FX_NONE) continue;
            if (s_fx[r][c].color >= GEM_R && s_fx[r][c].color <= GEM_B) continue;
            s_fx[r][c].color = legacy_fx_color(s_fx[r][c].kind);
        }
    }
}

void match_fx_snapshot(const board_t* b, match_fx_entry_t out[BOARD_ROWS][BOARD_COLS])
{
    if (out == 0) return;
    if (b != 0) {
        sync_fx_table(b);
        repair_missing_fx_colors();
    }
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            out[r][c].kind = s_fx[r][c].kind;
            out[r][c].color = s_fx[r][c].color;
        }
    }
}

void match_fx_snapshot_codes(const board_t* b, unsigned char out[MAX_CELLS])
{
    if (out == 0) return;
    if (b != 0) {
        sync_fx_table(b);
        repair_missing_fx_colors();
    }
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            out[r * BOARD_COLS + c] = (unsigned char)((s_fx[r][c].kind << 4)
                                                      | ((int)s_fx[r][c].color & 15));
        }
    }
}

int match_fx_restore(const board_t* b, const match_fx_entry_t in[BOARD_ROWS][BOARD_COLS])
{
    fx_slot_t tmp[BOARD_ROWS][BOARD_COLS];
    if (b == 0 || in == 0) return 0;
    memset(tmp, 0, sizeof tmp);
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            gem_t g = b->grid[r][c];
            int kind = in[r][c].kind;
            gem_t color = in[r][c].color;
            if (g < GEM_CROSS) {
                if (kind != FX_NONE || color != GEM_EMPTY) return 0;
                continue;
            }
            if (kind != FX_ROW && kind != FX_COL && kind != FX_RAINBOW && kind != FX_BOMB)
                return 0;
            if (color < GEM_R || color > GEM_B) return 0;
            if (kind == FX_ROW && g != GEM_ROW) return 0;
            if (kind == FX_COL && g != GEM_COL) return 0;
            if ((kind == FX_RAINBOW || kind == FX_BOMB) && g != GEM_CROSS) return 0;
            tmp[r][c].kind = kind;
            tmp[r][c].color = color;
        }
    }
    memcpy(s_fx, tmp, sizeof s_fx);
    return 1;
}

void match_fx_restore_legacy(const board_t* b)
{
    if (b == 0) return;
    sync_fx_table(b);
    repair_missing_fx_colors();
}

void match_fx_after_gravity(const cellset_t* cleared, const fall_t* falls, int fall_count)
{
    fx_slot_t moved[BOARD_ROWS][BOARD_COLS];
    if (cleared != 0) {
        for (int i = 0; i < cleared->count; ++i) {
            cell_t p = cleared->cells[i];
            if (p.r < 0 || p.r >= BOARD_ROWS || p.c < 0 || p.c >= BOARD_COLS) continue;
            s_fx[p.r][p.c].kind = FX_NONE;
            s_fx[p.r][p.c].color = GEM_EMPTY;
        }
    }
    if (fall_count <= 0 || falls == 0) return;
    memset(moved, 0, sizeof moved);
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            if (s_fx[r][c].kind == FX_NONE) continue;
            cell_t to = { r, c };
            for (int i = 0; i < fall_count; ++i) {
                if (falls[i].from.r == r && falls[i].from.c == c) {
                    to = falls[i].to;
                    break;
                }
            }
            moved[to.r][to.c] = s_fx[r][c];
        }
    }
    memcpy(s_fx, moved, sizeof s_fx);
}

/* ========== 核心 1：扫描，找横≥3 / 竖≥3 的段 ==========
 * 特效格不再当万能色。grid 里的 6/7/8 只是“这里有特效”的标记，
 * 真实底色在 s_fx 旁路表里；只有底色为 1..5 且与普通宝石同色时，
 * 特效格才能一起计入 3/4 段。底色缺失的特效格不参与成段，
 * 避免 R [特效] R 这种相邻交换把特效误消掉。
 * 生成规则：横/竖 4 连 → 直线；≥5 连 → 彩虹；横≥3 与竖≥3 交叉 → 炸弹。
 * 复杂度 O(行数×列数)=O(64)。 */

/* 取格子能参与的“底色”：普通宝石用自己的值；特效只有在旁路表
   明确记录了 1..5 的原底色时才算同色格。返回 0 表示该格不成段。 */
static int cell_run_color(const board_t* b, int r, int c, gem_t* color)
{
    gem_t g = b->grid[r][c];

    if (g > GEM_EMPTY && g < GEM_CROSS) {
        *color = g;
        return 1;
    }
    if (g >= GEM_CROSS && s_fx[r][c].kind != FX_NONE &&
        s_fx[r][c].color > GEM_EMPTY && s_fx[r][c].color < GEM_CROSS) {
        *color = s_fx[r][c].color;
        return 1;
    }
    return 0;
}

void match_scan(const board_t* b, match_result_t* out)
{
    gem_t row_color[MAX_CELLS], col_color[MAX_CELLS];

    out->cells.count = 0;
    out->cells.bits = 0;
    out->runs = 0;
    out->crossed = 0;
    out->special_count = 0;
    out->row_bits = 0;
    out->col_bits = 0;
    memset(row_color, 0, sizeof row_color);
    memset(col_color, 0, sizeof col_color);

    /* ---- 横向扫描：逐行找连续同色段（特效按旁路表底色参与） ---- */
    for (int r = 0; r < BOARD_ROWS; ++r) {
        int c = 0;
        while (c < BOARD_COLS) {
            gem_t color;
            if (!cell_run_color(b, r, c, &color)) { ++c; continue; }

            int start = c;
            int end = c + 1;
            while (end < BOARD_COLS) {
                gem_t next_color;
                if (cell_run_color(b, r, end, &next_color) && next_color == color) ++end;
                else break;
            }
            int len = end - start;

            if (len >= 3) {
                ++out->runs;
                for (int k = start; k < end; ++k) {
                    int id = r * BOARD_COLS + k;
                    out->row_bits |= 1ULL << id;
                    row_color[id] = color;   /* 炸弹取色用同段普通宝石的底色 */
                }

#if MATCH_ENABLE_SPECIAL
                if (len >= 5) {
                    int mid = start + len / 2;
                    mark_special(out, (cell_t){ r, mid }, FX_RAINBOW, color);
                } else if (len == 4) {
                    int mid = start + len / 2;
                    mark_special(out, (cell_t){ r, mid }, FX_ROW, color);
                }
#endif
            }
            c = end;
        }
    }

    /* ---- 纵向扫描：逐列，逻辑与横向对称 ---- */
    for (int c = 0; c < BOARD_COLS; ++c) {
        int r = 0;
        while (r < BOARD_ROWS) {
            gem_t color;
            if (!cell_run_color(b, r, c, &color)) { ++r; continue; }

            int start = r;
            int end = r + 1;
            while (end < BOARD_ROWS) {
                gem_t next_color;
                if (cell_run_color(b, end, c, &next_color) && next_color == color) ++end;
                else break;
            }
            int len = end - start;

            if (len >= 3) {
                ++out->runs;
                for (int k = start; k < end; ++k) {
                    int id = k * BOARD_COLS + c;
                    out->col_bits |= 1ULL << id;
                    col_color[id] = color;   /* 炸弹取色用同段普通宝石的底色 */
                }

#if MATCH_ENABLE_SPECIAL
                if (len >= 5) {
                    int mid = start + len / 2;
                    mark_special(out, (cell_t){ mid, c }, FX_RAINBOW, color);
                } else if (len == 4) {
                    int mid = start + len / 2;
                    mark_special(out, (cell_t){ mid, c }, FX_COL, color);
                }
#endif
            }
            r = end;
        }
    }

    /* ---- 合并 + 位图去重 + 展开为坐标数组 ---- */
    out->cells.bits = out->row_bits | out->col_bits;
    for (int id = 0; id < MAX_CELLS; ++id) {
        if (out->cells.bits & (1ULL << id))
            out->cells.cells[out->cells.count++] = (cell_t){ id / BOARD_COLS, id % BOARD_COLS };
    }

    /* ---- T/L 型：横≥3 段与竖≥3 段的交叉格 → 炸弹（强度高于直线） ----
       颜色取同段普通宝石的底色，不能取 grid 里的 6/7/8 特效标记，
       否则 D 的 gem_visual 只认 1..5，会画成纯色方块。 */
    uint64_t cross = out->row_bits & out->col_bits;
    for (int id = 0; id < MAX_CELLS; ++id) {
        if (cross & (1ULL << id)) {
            ++out->crossed;
#if MATCH_ENABLE_SPECIAL
            cell_t p = (cell_t){ id / BOARD_COLS, id % BOARD_COLS };
            gem_t color = row_color[id] != GEM_EMPTY ? row_color[id] : col_color[id];
            if (color == GEM_EMPTY && s_fx[p.r][p.c].kind != FX_NONE)
                color = s_fx[p.r][p.c].color;
            if (color >= GEM_CROSS) color = GEM_EMPTY;   /* 兜底：绝不把特效标记当颜色 */
            mark_special(out, p, FX_BOMB, color);
#endif
        }
    }
}

/* ---- 特效激活：算某个特效格被消除时要追加清空的范围 ----
 * ROW 整行、COL 整列、BOMB 上下左右+自身；彩虹靠交换激活，这里不处理。
 * 结果写进 mask，位图天然去重。 */
static void fx_blast_mask(const board_t* b, cell_t p, uint64_t* mask)
{
    int kind = s_fx[p.r][p.c].kind;
    if (kind == FX_ROW) {
        for (int c = 0; c < BOARD_COLS; ++c) *mask |= 1ULL << (p.r * BOARD_COLS + c);
    } else if (kind == FX_COL) {
        for (int r = 0; r < BOARD_ROWS; ++r) *mask |= 1ULL << (r * BOARD_COLS + p.c);
    } else if (kind == FX_BOMB) {
        static const int dr[4] = { -1, 1, 0, 0 };
        static const int dc[4] = {  0, 0,-1, 1 };
        *mask |= 1ULL << (p.r * BOARD_COLS + p.c);            /* 自身 */
        for (int k = 0; k < 4; ++k) {
            int nr = p.r + dr[k], nc = p.c + dc[k];
            if (nr < 0 || nr >= BOARD_ROWS || nc < 0 || nc >= BOARD_COLS) continue;
            *mask |= 1ULL << (nr * BOARD_COLS + nc);
        }
    }
    (void)b;
}

/* ========== 核心 2：级联主循环 ==========
 * 每轮：扫描 → 记快照 → 剔除原地变身格 → 特效激活 BFS（连锁）→
 * 真正清空 → 写入新特效 → 计分 → 下落 + 补充 → 记 after 快照。
 * 特效激活用环形队列做 BFS：被波及的格子里若还有特效，继续入队，
 * 于是“炸弹炸到直线、直线又消一整行”这类连锁能自然完成。 */

int match_resolve(board_t* b, unsigned* seed, round_t rounds[], int cap)
{
    int n = 0;
    fall_t falls[MAX_CELLS];

    for (int iter = 0; iter < MAX_CASCADE && n < cap; ++iter) {
        sync_fx_table(b);                 /* 先让旁路表与棋盘一致 */

        match_result_t res;
        match_scan(b, &res);
        if (res.cells.count == 0) break;  /* 没得消了，终止 */

        round_t* rd = &rounds[n++];
        rd->index = iter + 1;
        rd->cleared = res.cells;          /* 先整份复制 */
        board_clone(b, &rd->before);
        match_fx_snapshot_codes(b, rd->fx_before);

        /* 要变身为特效的格子从 cleared 剔除：它们不消失，只变身 */
        uint64_t gen_mask = 0;
        for (int i = 0; i < res.special_count; ++i) {
            cell_t p = res.special_pos[i];
            uint64_t bit = 1ULL << (p.r * BOARD_COLS + p.c);
            rd->cleared.bits &= ~bit;
            gen_mask |= bit;
        }

        /* ---- 特效激活的 BFS 连锁 ---- */
        queue_t q;
        queue_init(&q);
        uint64_t processed = 0;
        for (int id = 0; id < MAX_CELLS; ++id) {
            if (rd->cleared.bits & (1ULL << id)) {
                int r = id / BOARD_COLS, c = id % BOARD_COLS;
                if (b->grid[r][c] >= GEM_CROSS) queue_push(&q, id);
            }
        }
        while (q.size > 0) {
            int id;
            queue_pop(&q, &id);
            if (processed & (1ULL << id)) continue;
            processed |= 1ULL << id;
            cell_t p = (cell_t){ id / BOARD_COLS, id % BOARD_COLS };
            uint64_t blast = 0;
            fx_blast_mask(b, p, &blast);
            if (blast == 0) continue;
            for (int k = 0; k < MAX_CELLS; ++k) {
                if (!(blast & (1ULL << k))) continue;
                rd->cleared.bits |= 1ULL << k;
                int rr = k / BOARD_COLS, cc = k % BOARD_COLS;
                if (b->grid[rr][cc] >= GEM_CROSS && !(processed & (1ULL << k)))
                    queue_push(&q, k);    /* 波及到其它特效 → 连锁 */
            }
        }
        /* 新生成的特效格始终保留（不参与本次清空） */
        rd->cleared.bits &= ~gen_mask;

        /* 按位图重建 cleared.cells */
        int k = 0;
        for (int id = 0; id < MAX_CELLS; ++id) {
            if (rd->cleared.bits & (1ULL << id))
                rd->cleared.cells[k++] = (cell_t){ id / BOARD_COLS, id % BOARD_COLS };
        }
        rd->cleared.count = k;

        /* 真正清空格子，并清掉对应特效元数据 */
        for (int i = 0; i < rd->cleared.count; ++i) {
            cell_t p = rd->cleared.cells[i];
            b->grid[p.r][p.c] = GEM_EMPTY;
            s_fx[p.r][p.c].kind = FX_NONE;
            s_fx[p.r][p.c].color = GEM_EMPTY;
        }

        /* 原地生成特效：grid 放标记，旁路表放真实种类与底色 */
        for (int i = 0; i < res.special_count; ++i) {
            cell_t p = res.special_pos[i];
            int kind = res.special_kind[i];
            gem_t mark = (kind == FX_ROW) ? GEM_ROW :
                         (kind == FX_COL) ? GEM_COL : GEM_CROSS;
            b->grid[p.r][p.c] = (gem_t)mark;
            s_fx[p.r][p.c].kind  = kind;
            s_fx[p.r][p.c].color = res.special_color[i];
        }

        /* 基础分：普通消除每格 10 分，新生成特效每个 50 分 */
        rd->score = rd->cleared.count * 10 + res.special_count * 50;

        /* 下落 + 补充（调 A 的接口），并把特效元数据跟着 fall 记录搬家 */
        int nfall = board_gravity(b, falls, MAX_CELLS);
        if (nfall < 0) nfall = 0;   /* A 出错时按“没有移动”处理 */
        if (nfall > 0) {
            fx_slot_t moved[MAX_CELLS];
            memset(moved, 0, sizeof moved);
            for (int id = 0; id < MAX_CELLS; ++id) {
                int r = id / BOARD_COLS, c = id % BOARD_COLS;
                int dest = id;

                /* 只搬运真正带着特效的源格。
                   若把空表项也写进 moved，晚于源 id 被遍历到的目标格
                   （例如彩虹从 (0,2) 掉到 (1,2)）会被重新清零，
                   之后 GEM_CROSS 只能兜底成炸弹，彩虹类型和底色都丢失。 */
                if (s_fx[r][c].kind == FX_NONE) continue;

                for (int i = 0; i < nfall; ++i) {
                    if (falls[i].from.r == r && falls[i].from.c == c) {
                        dest = falls[i].to.r * BOARD_COLS + falls[i].to.c;
                        break;
                    }
                }
                moved[dest] = s_fx[r][c];
            }
            memcpy(s_fx, moved, sizeof s_fx);
        }

        /* 把下落记录透传给 D：D 据 falls 播“上方宝石落下来 + 坠地抖动” */
        rd->fall_count = nfall;
        if (nfall > 0) memcpy(rd->falls, falls, (size_t)nfall * sizeof(fall_t));

        /* refill 前先记下空格位图：这些格子将由 board_refill 填入，
           D 让它们从棋盘上方掉入。 */
        uint64_t empty_before_refill = 0;
        for (int id = 0; id < MAX_CELLS; ++id) {
            int r = id / BOARD_COLS, c = id % BOARD_COLS;
            if (b->grid[r][c] == GEM_EMPTY) empty_before_refill |= 1ULL << id;
        }
        board_refill(b, seed);
        rd->refilled = empty_before_refill;
        board_clone(b, &rd->after);
        match_fx_snapshot_codes(b, rd->fx_after);
    }
    return n;
}

/* ========== 核心 3：交换时的特效触发判定 ==========
 * C 在交换后对落点是特效的格子调用本函数：
 *   - 彩虹：返回“全场与 partner_color 同色”的格子集（含自身），C 负责清空；
 *   - 直线 / 炸弹：返回 0，于是 C 走 match_scan 流程，
 *     特效只有在后续被消除时才通过 match_resolve 激活。
 * partner_color 必须由 C 传入“交换的另一颗宝石颜色”；
 * B 不再扫描四邻，避免把上/下邻居的颜色误当成玩家交换对象。 */

int match_trigger_special(const board_t* b, cell_t pos, gem_t partner_color, cellset_t* out)
{
    out->count = 0;
    out->bits = 0;
    if (b == 0 || out == 0) return 0;
    if (pos.r < 0 || pos.r >= BOARD_ROWS || pos.c < 0 || pos.c >= BOARD_COLS) return 0;

    sync_fx_table(b);
    if (s_fx[pos.r][pos.c].kind != FX_RAINBOW) return 0;   /* 只有彩虹靠交换激活 */
    if (partner_color <= GEM_EMPTY || partner_color >= GEM_CROSS) return 0;

    /* 全场同色 + 彩虹自身（自身要被消掉，避免残留在棋盘上） */
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            if (b->grid[r][c] == partner_color)
                cellset_add(out, (cell_t){ r, c });
        }
    }
    int pid = pos.r * BOARD_COLS + pos.c;
    if (!(out->bits & (1ULL << pid))) cellset_add(out, pos);
    return out->count;
}

/* ========== 核心 4：提示，找一对能消的交换 ==========
 * 穷举向右 / 向下的相邻交换，临时交换后 match_scan 判断能否消除。
 * match_scan 不写旁路表，所以在临时棋盘上调用是安全的。 */

int match_find_hint(const board_t* b, cell_t* a, cell_t* b2)
{
    board_t tmp;
    match_result_t res;

    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            if (c + 1 < BOARD_COLS) {
                board_clone(b, &tmp);
                board_swap(&tmp, (cell_t){ r, c }, (cell_t){ r, c + 1 });
                match_scan(&tmp, &res);
                if (res.cells.count > 0) {
                    *a = (cell_t){ r, c };
                    *b2 = (cell_t){ r, c + 1 };
                    return 1;
                }
            }
            if (r + 1 < BOARD_ROWS) {
                board_clone(b, &tmp);
                board_swap(&tmp, (cell_t){ r, c }, (cell_t){ r + 1, c });
                match_scan(&tmp, &res);
                if (res.cells.count > 0) {
                    *a = (cell_t){ r, c };
                    *b2 = (cell_t){ r + 1, c };
                    return 1;
                }
            }
        }
    }
    return 0;
}
