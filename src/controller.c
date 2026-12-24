#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "controller.h"

/* ============================================================
   关卡配置：要改难度只改这张表
   ============================================================ */
typedef struct {
    goal_kind_t goal;
    int         moves;
    int         target_score;
    gem_t       gem;
    int         count;
} level_cfg_t;

static const level_cfg_t LEVELS[] = {
    /* 第 1 关：得分目标 */
    { GOAL_SCORE,   20, 500, GEM_EMPTY, 0 },
    /* 第 2 关：得分目标 */
    { GOAL_SCORE,   20, 800, GEM_EMPTY, 0 },
    /* 第 3 关：得分目标 */
    { GOAL_SCORE,   20, 1000, GEM_EMPTY, 0 },
    /* 第 4 关：得分目标 */
    { GOAL_SCORE,   22, 1300, GEM_EMPTY, 0 },
    /* 第 5 关：得分目标 */
    { GOAL_SCORE,   22, 1400, GEM_EMPTY, 0 },
    /* 第 6 关：得分目标 */
    { GOAL_SCORE,   24, 1600, GEM_EMPTY, 0 },
    /* 第 7 关：得分目标 */
    { GOAL_SCORE,   24, 1700, GEM_EMPTY, 0 },
    /* 第 8 关：得分目标 */
    { GOAL_SCORE,   26, 2000, GEM_EMPTY, 0 },
    /* 第 9 关：得分目标 */
    { GOAL_SCORE,   26, 2100, GEM_EMPTY, 0 },
    /* 第 10 关：得分目标 */
    { GOAL_SCORE,   28, 2400, GEM_EMPTY, 0 },
};
#define LEVEL_COUNT ((int)(sizeof LEVELS / sizeof LEVELS[0]))

/* ============================================================
   状态迁移：所有跳转都走这里，非法迁移立刻暴露
   ============================================================ */
static void go(game_t *g, state_t to)
{
    assert(state_can_go(g->state, to) && "非法状态迁移");
    if (!state_can_go(g->state, to)) {
        log_append(&g->log, EV_SYSTEM, "非法状态迁移，已忽略", 0);
        return;
    }
    g->state = to;
}

static void set_msg(turn_result_t *out, const char *s)
{
    snprintf(out->message, sizeof out->message, "%s", s);
}


/* 把 src 集合里不在 dst 中的格子合并进 dst（位图去重） */
static void cellset_merge(cellset_t *dst, const cellset_t *src)
{
    for (int i = 0; i < src->count; ++i) {
        cell_t p = src->cells[i];
        uint64_t bit = 1ULL << (p.r * BOARD_COLS + p.c);
        if (!(dst->bits & bit)) {
            dst->bits |= bit;
            dst->cells[dst->count++] = p;
        }
    }
}

/* ============================================================
   计分：基础分由 B 给，C 只负责乘级联倍率
   ============================================================ */
int score_for_round(const round_t *rd, int cascade_no)
{
    int mult = cascade_no < 1 ? 1 : cascade_no;
    if (mult > CASCADE_MAX_MULT) mult = CASCADE_MAX_MULT;
    return rd->score * mult;
}

/* ============================================================
   新开一局
   ============================================================ */
void game_new_with_board(game_t *g, int level, unsigned seed, const board_t *init)
{
    memset(g, 0, sizeof *g);

    /* 重开 / 切关时清空 B 模块的特效旁路表，避免上一局特效残留到新局 */
    match_reset();

    if (level < 0 || level >= LEVEL_COUNT) level = 0;
    const level_cfg_t *cfg = &LEVELS[level];

    g->level        = level;
    g->moves_left   = cfg->moves;
    g->goal         = cfg->goal;
    g->target_score = cfg->target_score;
    g->target_gem   = cfg->gem;
    g->target_count = cfg->count;
    g->seed         = seed;
    g->state        = ST_WAIT;
    g->hint_left    = HINT_USE_LIMIT;   /* 每局 3 次提示 */
    g->undo_left    = UNDO_USE_LIMIT;   /* 每局 3 次撤销 */

    undo_init(&g->undo);
    log_clear(&g->log);

    if (init) {
        g->b = *init;                 /* 测试用：指定棋盘 */
    } else {
        /* A 的开局：满盘、无三连、只用 1..5 普通宝石 */
        board_init_random(&g->b, &g->seed);
        if (!board_has_move(&g->b)) { /* 极小概率开局无解 → 用 A 的洗牌 */
            board_shuffle(&g->b, &g->seed);
        }
    }

    log_append(&g->log, EV_SYSTEM, "新关卡开始", 0);
}

void game_new(game_t *g, int level, unsigned seed)
{
    game_new_with_board(g, level, seed, 0);
}

/* ============================================================
   一回合：玩家点两个格子，这里走完全流程
   ============================================================ */
int controller_attempt_swap(game_t *g, cell_t a, cell_t b, turn_result_t *out)
{
    memset(out, 0, sizeof *out);
    out->status = STATUS_PLAYING;

    /* ---- ① 前置检查：动画没播完 / 坐标非法 / 不相邻，一律不消耗步数 ---- */
    if (g->state != ST_WAIT) {
        set_msg(out, "动画播放中，请稍候");
        return 0;
    }
    if (!board_in_bounds(a.r, a.c) || !board_in_bounds(b.r, b.c)) {
        set_msg(out, "坐标越界");
        log_append(&g->log, EV_INVALID, "坐标越界", 0);
        return 0;
    }
    if (!board_adjacent(a, b)) {
        set_msg(out, "只能交换相邻的两个宝石");
        log_append(&g->log, EV_INVALID, "尝试交换不相邻的格子", 0);
        return 0;
    }

    /* ---- ② 快照入栈 → 交换 → 扣步数 ---- */
    undo_push(&g->undo, g);
    go(g, ST_SWAP);

    /* 特效元数据要和宝石一起交换。两个特效互换时 grid 两边都还是特效标记，
       match_sync() 无法凭位置猜出“谁是谁”（尤其不同方向、不同底色）；
       这里显式把 a、b 两格的旁路表条目也交换（用 B 现有的 snapshot/restore）。 */
    match_fx_entry_t fx_before[BOARD_ROWS][BOARD_COLS];
    match_fx_entry_t fx_after[BOARD_ROWS][BOARD_COLS];
    match_fx_snapshot(&g->b, fx_before);
    board_swap(&g->b, a, b);
    memcpy(fx_after, fx_before, sizeof fx_after);
    {
        match_fx_entry_t tmp = fx_after[a.r][a.c];
        fx_after[a.r][a.c] = fx_after[b.r][b.c];
        fx_after[b.r][b.c] = tmp;
    }
    if (!match_fx_restore(&g->b, fx_after))
        match_sync(&g->b);        /* 兜底；正常交换（含双特效）不会失败 */
    g->moves_left--;

    go(g, ST_VALIDATE);
    go(g, ST_SCAN);

    /* ---- ③ 特殊宝石：交换后，落点是特殊宝石就直接触发 ----
       B 的 match_trigger_special 只负责算出“要清哪些格”（整行 / 整列 / 十字），
       清格、下落、补充、计分由 C 在这里完成。 */
    cellset_t blast;
    memset(&blast, 0, sizeof blast);
    int triggered = 0;
    {
        cell_t spots[2];
        spots[0] = a;
        spots[1] = b;
        for (int k = 0; k < 2; ++k) {
            gem_t here = g->b.grid[spots[k].r][spots[k].c];
            if (here >= GEM_CROSS) {
                cell_t other = spots[1 - k];
                gem_t partner_color = g->b.grid[other.r][other.c];
                cellset_t tmp;
                if (match_trigger_special(&g->b, spots[k], partner_color, &tmp) > 0) {
                    cellset_merge(&blast, &tmp);
                    triggered = 1;
                }
            }
        }
    }

    /* ---- ④ 试消：既没触发特殊宝石、也没有匹配 → 换回去 ---- */
    if (!triggered) {
        match_result_t probe;
        match_scan(&g->b, &probe);
        if (probe.cells.count == 0) {
            board_swap(&g->b, a, b);
            g->moves_left++;
            undo_pop(&g->undo, g);        /* 同时把棋盘、种子、特效旁路表恢复到交换前 */
            go(g, ST_WAIT);
            out->valid = 0;
            set_msg(out, "这次交换没有形成消除");
            log_append(&g->log, EV_INVALID, "无效交换，已恢复原状", 0);
            return 0;
        }
    }

    /* ---- ⑤ 消除 + 级联：级联循环仍由 B 的 match_resolve 完成 ---- */
    go(g, ST_CLEAR);
    int n = 0;
    if (triggered) {
        /* 第 1 轮：特殊宝石爆破（整行 / 整列 / 十字）。
           注意：触发轮是 C 自己构造的 round_t，之后的级联才由 B 写入。 */
        round_t *rd = &out->rounds[0];
        fall_t falls[MAX_CELLS];
        memset(rd, 0, sizeof *rd);
        rd->index = 1;
        rd->before = g->b;
        match_fx_snapshot_codes(&g->b, rd->fx_before);
        rd->cleared = blast;
        for (int i = 0; i < blast.count; ++i) {
            cell_t p = blast.cells[i];
            g->b.grid[p.r][p.c] = GEM_EMPTY;
        }
        rd->score = blast.count * 10;

        /* 把特殊触发轮的下落记录也补齐，和 B 模块 match_resolve 产出的轮次保持一致 */
        int nfall = board_gravity(&g->b, falls, MAX_CELLS);
        if (nfall > 0 && nfall <= MAX_CELLS) {
            memcpy(rd->falls, falls, (size_t)nfall * sizeof(fall_t));
            rd->fall_count = nfall;
        }
        match_fx_after_gravity(&blast, falls, rd->fall_count);

        /* v0.5.1：refilled 必须在 board_gravity 之后统计。
           之前写在 gravity 之前，把“会被下落宝石填上的格子”也算成了补充，
           FALL 动画里整片格子都被当成“从上方掉入的新宝石”先不画 → 空白。 */
        rd->refilled = 0;
        for (int rr = 0; rr < BOARD_ROWS; ++rr) {
            for (int cc = 0; cc < BOARD_COLS; ++cc) {
                if (g->b.grid[rr][cc] == GEM_EMPTY)
                    rd->refilled |= 1ULL << (rr * BOARD_COLS + cc);
            }
        }
        board_refill(&g->b, &g->seed);
        rd->after = g->b;
        match_fx_snapshot_codes(&g->b, rd->fx_after);
        n = 1;
    }
    if (n < MAX_CASCADE) {
        n += match_resolve(&g->b, &g->seed, out->rounds + n, MAX_CASCADE - n);
    }
    /* 触发轮后面的级联重新编号，倍率按 1,2,3… 连续计算 */
    for (int i = 0; i < n; ++i) out->rounds[i].index = i + 1;

    out->valid = 1;
    out->round_count = n;
    out->max_cascade = n;

    /* ---- ⑤ 计分 + 收集统计 ---- */
    int gained = 0;
    for (int i = 0; i < n; ++i) {
        round_t *rd = &out->rounds[i];
        int add = score_for_round(rd, rd->index);
        gained += add;

        if (g->goal == GOAL_COLLECT) {
            for (int k = 0; k < rd->cleared.count; ++k) {
                cell_t p = rd->cleared.cells[k];
                if (rd->before.grid[p.r][p.c] == g->target_gem) g->collected++;
            }
        }

        char buf[72];
        snprintf(buf, sizeof buf, "第 %d 轮消除 %d 格，+%d 分",
                 rd->index, rd->cleared.count, add);
        log_append(&g->log, EV_CLEAR, buf, add);
    }
    g->score += gained;
    out->score_gained = gained;

    /* ---- ⑥ 状态收尾：下落 → 再扫 → 结算 ---- */
    go(g, ST_FALL);
    go(g, ST_RESCAN);
    go(g, ST_SETTLE);

    int cur = 0, need = 0;
    controller_progress(g, &cur, &need);
    int win  = (need > 0 && cur >= need);
    int lose = (!win && g->moves_left <= 0);

    if (win) {
        out->status = STATUS_WIN;
        go(g, ST_OVER);
        set_msg(out, "过关！");
        log_append(&g->log, EV_LEVEL, "过关", 0);
    } else if (lose) {
        out->status = STATUS_LOSE;
        go(g, ST_OVER);
        set_msg(out, "步数用尽，本局失败");
        log_append(&g->log, EV_LEVEL, "步数用尽，本局失败", 0);
    } else {
        go(g, ST_WAIT);
        set_msg(out, n > 1 ? "连锁！" : "消除成功");

        /* A 提供：无可行交换时自动重排（保留各色数量；多次失败则重建可走棋盘） */
        if (!board_has_move(&g->b)) {
            board_shuffle(&g->b, &g->seed);
            set_msg(out, "无可行步，已自动重排棋盘");
            log_append(&g->log, EV_SYSTEM, "无可行步，已自动重排棋盘", 0);
        }
    }
    return 1;
}

/* ============================================================
   道具效果 ① 锤子：清掉一格普通宝石（不扣步数）
   ------------------------------------------------------------
   流程和一次正常交换一样：造第 1 轮 round_t → 下落/补位 → 级联 →
   逐轮计分 → 判胜负。区别只是第 1 轮是“单格清除”。
   只允许敲普通宝石 GEM_R..GEM_B；特效宝石涉及爆破规则，先不支持。
   ============================================================ */
int controller_use_hammer(game_t *g, cell_t p, turn_result_t *out)
{
    if (g == 0 || out == 0) return 0;
    memset(out, 0, sizeof *out);
    out->status = STATUS_PLAYING;

    if (g->state != ST_WAIT) { set_msg(out, "动画播放中，请稍候"); return 0; }
    if (!board_in_bounds(p.r, p.c)) { set_msg(out, "坐标越界"); return 0; }

    gem_t target = g->b.grid[p.r][p.c];
    if (target < GEM_R || target > GEM_B) {
        set_msg(out, "锤子只能敲普通宝石");
        return 0;
    }

    undo_push(&g->undo, g);
    go(g, ST_SWAP);
    go(g, ST_VALIDATE);
    go(g, ST_SCAN);
    go(g, ST_CLEAR);

    round_t *rd = &out->rounds[0];
    fall_t falls[MAX_CELLS];
    memset(rd, 0, sizeof *rd);
    rd->index = 1;
    rd->before = g->b;
    match_fx_snapshot_codes(&g->b, rd->fx_before);
    rd->cleared.bits = 1ULL << (p.r * BOARD_COLS + p.c);
    rd->cleared.cells[0] = p;
    rd->cleared.count = 1;
    g->b.grid[p.r][p.c] = GEM_EMPTY;
    rd->score = 10;

    int nfall = board_gravity(&g->b, falls, MAX_CELLS);
    if (nfall > 0 && nfall <= MAX_CELLS) {
        memcpy(rd->falls, falls, (size_t)nfall * sizeof(fall_t));
        rd->fall_count = nfall;
    }
    match_fx_after_gravity(&rd->cleared, falls, rd->fall_count);

    rd->refilled = 0;
    for (int rr = 0; rr < BOARD_ROWS; ++rr) {
        for (int cc = 0; cc < BOARD_COLS; ++cc) {
            if (g->b.grid[rr][cc] == GEM_EMPTY)
                rd->refilled |= 1ULL << (rr * BOARD_COLS + cc);
        }
    }
    board_refill(&g->b, &g->seed);
    rd->after = g->b;
    match_fx_snapshot_codes(&g->b, rd->fx_after);

    int n = 1;
    if (n < MAX_CASCADE) {
        n += match_resolve(&g->b, &g->seed, out->rounds + n, MAX_CASCADE - n);
    }
    for (int i = 0; i < n; ++i) out->rounds[i].index = i + 1;

    out->valid = 1;
    out->round_count = n;
    out->max_cascade = n;
    log_append(&g->log, EV_SYSTEM, "使用锤子（不扣步数）", 0);

    /* 计分 + 收集统计：和 attempt_swap 的同一套 */
    int gained = 0;
    for (int i = 0; i < n; ++i) {
        round_t *r = &out->rounds[i];
        int add = score_for_round(r, r->index);
        gained += add;

        if (g->goal == GOAL_COLLECT) {
            for (int k = 0; k < r->cleared.count; ++k) {
                cell_t q = r->cleared.cells[k];
                if (r->before.grid[q.r][q.c] == g->target_gem) g->collected++;
            }
        }

        char buf[72];
        snprintf(buf, sizeof buf, "锤子：第 %d 轮消除 %d 格，+%d 分",
                 r->index, r->cleared.count, add);
        log_append(&g->log, EV_CLEAR, buf, add);
    }
    g->score += gained;
    out->score_gained = gained;

    go(g, ST_FALL);
    go(g, ST_RESCAN);
    go(g, ST_SETTLE);

    int cur = 0, need = 0;
    controller_progress(g, &cur, &need);
    int win  = (need > 0 && cur >= need);
    int lose = (!win && g->moves_left <= 0);

    if (win) {
        out->status = STATUS_WIN;
        go(g, ST_OVER);
        set_msg(out, "过关！");
        log_append(&g->log, EV_LEVEL, "过关", 0);
    } else if (lose) {
        out->status = STATUS_LOSE;
        go(g, ST_OVER);
        set_msg(out, "步数用尽，本局失败");
        log_append(&g->log, EV_LEVEL, "步数用尽，本局失败", 0);
    } else {
        go(g, ST_WAIT);
        set_msg(out, n > 1 ? "连锁！" : "锤子消除了 1 颗宝石");
        if (!board_has_move(&g->b)) {
            board_shuffle(&g->b, &g->seed);
            set_msg(out, "无可行步，已自动重排棋盘");
            log_append(&g->log, EV_SYSTEM, "无可行步，已自动重排棋盘", 0);
        }
    }
    return 1;
}

/* ============================================================
   道具效果 ② 洗牌券：把普通宝石重排成“无三连、有可行步”的盘面
   ------------------------------------------------------------
   注意不能用 A 的 board_shuffle()：它开头 if (board_has_move(b)) return;
   是给死局自动重排用的。这里做真正洗牌（Fisher–Yates）：
     · 收集全部普通宝石的颜色，整盘随机重排后再写回这些普通格；
       特效宝石不参加、位置不动（s_fx 旁路表按坐标存，不能乱）
     · 拒绝同色互换 / 没变化的排列（与洗牌前至少 2 个位置不同）
     · match_scan 无三连 且 board_has_move 为真 → 才算成功
   用 g->seed 做随机序列；成功后的种子保留，失败则恢复原种子。
   ============================================================ */
static unsigned item_shuffle_next(unsigned *s)
{
    *s = *s * 1103515245u + 12345u;
    return (*s >> 16) & 0x7FFFu;
}

int controller_use_shuffle(game_t *g)
{
    if (g == 0 || g->state != ST_WAIT) return 0;

    board_t orig = g->b;
    unsigned saved_seed = g->seed;
    int pos[MAX_CELLS];
    gem_t colors[MAX_CELLS];
    int n = 0;

    /* 只收集普通宝石（GEM_R..GEM_B）；特效格不参加重排，s_fx 旁路表因此不动。 */
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            gem_t v = g->b.grid[r][c];
            if (v >= GEM_R && v <= GEM_B) {
                pos[n] = r * BOARD_COLS + c;
                colors[n] = v;
                ++n;
            }
        }
    }
    if (n < 2) { g->seed = saved_seed; return 0; }

    /* 真正重排：把全部普通宝石的颜色做 Fisher–Yates 洗牌，再写回同样这些普通格。
       不是随手换一对就算成功。每次候选都必须同时满足：
         · 与洗牌前至少有 2 个位置不同（同色互换 / 没变化的结果被拒绝）
         · match_scan 无现成三连
         · board_has_move 为真（洗出新盘面仍然有解）
       最多尝试 1024 次；失败回到原盘和原 seed。 */
    for (int tries = 0; tries < 1024; ++tries) {
        for (int i = n - 1; i > 0; --i) {
            int j = (int)(item_shuffle_next(&g->seed) % (unsigned)(i + 1));
            if (i != j) {
                gem_t tmp = colors[i];
                colors[i] = colors[j];
                colors[j] = tmp;
            }
        }
        for (int i = 0; i < n; ++i)
            g->b.grid[pos[i] / BOARD_COLS][pos[i] % BOARD_COLS] = colors[i];

        int changed = 0;
        for (int r = 0; r < BOARD_ROWS; ++r)
            for (int c = 0; c < BOARD_COLS; ++c)
                if (g->b.grid[r][c] != orig.grid[r][c]) ++changed;

        match_result_t scan;
        match_scan(&g->b, &scan);
        if (changed >= 2 && scan.cells.count == 0 && board_has_move(&g->b)) {
            log_append(&g->log, EV_SYSTEM, "使用洗牌券：重排棋盘（不扣步数）", 0);
            return 1;
        }

        /* 本次候选不合格：恢复原盘和原颜色数组，重新整盘洗。 */
        g->b = orig;
        for (int i = 0; i < n; ++i)
            colors[i] = orig.grid[pos[i] / BOARD_COLS][pos[i] % BOARD_COLS];
    }
    g->b = orig;
    g->seed = saved_seed;
    return 0;
}

/* ============================================================
   撤销：只能在等待输入时做，栈空则失败
   ============================================================ */
int controller_undo(game_t *g)
{
    if (g->state != ST_WAIT) return 0;
    if (g->undo_left <= 0) return 0;       /* 每局最多撤销 3 次：次数用完就不能再撤 */
    if (!undo_pop(&g->undo, g)) return 0;
    g->undo_left--;                        /* 成功撤销才扣次数 */
    match_sync(&g->b);                /* 撤销后棋盘回到快照，旁路表同步对齐 */
    log_append(&g->log, EV_UNDO, "撤销一步", 0);
    return 1;
}

int controller_can_undo(const game_t *g)
{
    return g->state == ST_WAIT && g->undo.sp > 0 && g->undo_left > 0;
}

/* 用一次提示：有次数 且 真找到可交换 → 扣 1 次并返回 1。
   没找到可行交换不扣次数；controller_hint 本身仍是“纯查询”（不扣次数）。 */
int controller_use_hint(game_t *g, cell_t *a, cell_t *b)
{
    if (g == 0 || a == 0 || b == 0) return 0;
    if (g->hint_left <= 0) return 0;
    if (!controller_hint(g, a, b)) return 0;
    g->hint_left--;
    return 1;
}

/* ============================================================
   提示：优先提示特殊宝石的触发交换，其次借 B 的 find_hint
   ============================================================ */
int controller_hint(const game_t *g, cell_t *a, cell_t *b)
{
    /* v0.5 新机制：直线/炸弹要“被消除”才激活，只有彩虹靠交换激活。
       B 的 match_find_hint 覆盖普通三连（含通配符），先问它。 */
    if (match_find_hint(&g->b, a, b)) return 1;

    /* 它看不到的只剩一种：彩虹 + 相邻普通宝石的交换触发。
       v0.5：B 的 match_trigger_special 需要传入“被交换的伙伴颜色”，
       这里拿相邻普通宝石的颜色当 partner_color；只有彩虹会返回 > 0。 */
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            if ((int)g->b.grid[r][c] < (int)GEM_CROSS) continue;
            cell_t p = { r, c };
            static const int dr[4] = { -1, 1, 0, 0 };
            static const int dc[4] = { 0, 0, -1, 1 };
            for (int k = 0; k < 4; ++k) {
                int nr = r + dr[k], nc = c + dc[k];
                if (nr < 0 || nr >= BOARD_ROWS || nc < 0 || nc >= BOARD_COLS) continue;
                gem_t nb = g->b.grid[nr][nc];
                if (nb <= GEM_EMPTY || nb >= GEM_CROSS) continue;
                cellset_t tmp;
                if (match_trigger_special(&g->b, p, nb, &tmp) > 0) {
                    *a = p;
                    *b = (cell_t){ nr, nc };
                    return 1;
                }
            }
        }
    }
    return 0;
}

void controller_progress(const game_t *g, int *cur, int *need)
{
    if (g->goal == GOAL_SCORE) {
        *cur = g->score;
        *need = g->target_score;
    } else {
        *cur = g->collected;
        *need = g->target_count;
    }
}

/* ============================================================
   存档 / 读档：演示用轻量文本格式，不保存撤销栈与日志
   ============================================================ */
int controller_save(const game_t *g, const char *path)
{
    if (!g || !path) return 0;
    FILE *f = fopen(path, "w");
    match_fx_entry_t fx[BOARD_ROWS][BOARD_COLS];
    if (!f) return 0;

    fprintf(f, "GEM3 1\n");
    fprintf(f, "%d %d %d %d %d %d %d %d %u\n",
            g->level, g->moves_left, g->score, (int)g->goal,
            g->target_score, (int)g->target_gem, g->target_count,
            g->collected, g->seed);
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            fprintf(f, "%d%c", (int)g->b.grid[r][c],
                    (c + 1 == BOARD_COLS) ? '\n' : ' ');
        }
    }
    /* 仍是 GEM3 1：旧版读取器读完棋盘就会忽略后面的扩展段，保持向后兼容。
       新读取器恢复真实的特效种类和原底色，尤其是同存为 GEM_CROSS 的彩虹/炸弹。 */
    match_fx_snapshot(&g->b, fx);
    fprintf(f, "FX 1\n");
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            fprintf(f, "%d %d%c", fx[r][c].kind, (int)fx[r][c].color,
                    (c + 1 == BOARD_COLS) ? '\n' : ' ');
        }
    }
    fclose(f);
    return 1;
}

int controller_load(game_t *g, const char *path)
{
    char tag[8];
    unsigned ver = 0;
    FILE *f;
    game_t tmp;
    match_fx_entry_t fx[BOARD_ROWS][BOARD_COLS];
    int has_fx = 0;

    if (!g || !path) return 0;
    f = fopen(path, "r");
    if (!f) return 0;

    if (fscanf(f, "%7s %u", tag, &ver) != 2 || strcmp(tag, "GEM3") != 0 || ver != 1)
        goto load_fail;

    memset(&tmp, 0, sizeof tmp);
    {
        int goal = 0, target_gem = 0;
        if (fscanf(f, "%d %d %d %d %d %d %d %d %u",
                   &tmp.level, &tmp.moves_left, &tmp.score, &goal,
                   &tmp.target_score, &target_gem, &tmp.target_count,
                   &tmp.collected, &tmp.seed) != 9)
            goto load_fail;
        if (goal != GOAL_SCORE && goal != GOAL_COLLECT) goto load_fail;
        if (target_gem < 0 || target_gem >= GEM_KIND_NUM) goto load_fail;
        tmp.goal = (goal_kind_t)goal;
        tmp.target_gem = (gem_t)target_gem;
    }
    if (tmp.level < 0 || tmp.level >= LEVEL_COUNT) goto load_fail;

    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            int v;
            if (fscanf(f, "%d", &v) != 1 || v < 0 || v >= GEM_KIND_NUM) goto load_fail;
            tmp.b.grid[r][c] = (gem_t)v;
        }
    }
    memset(fx, 0, sizeof fx);
    if (fscanf(f, "%7s", tag) == 1) {
        unsigned fx_ver = 0;
        if (strcmp(tag, "FX") != 0 || fscanf(f, "%u", &fx_ver) != 1 || fx_ver != 1)
            goto load_fail;
        for (int r = 0; r < BOARD_ROWS; ++r) {
            for (int c = 0; c < BOARD_COLS; ++c) {
                int kind, color;
                if (fscanf(f, "%d %d", &kind, &color) != 2) goto load_fail;
                fx[r][c].kind = kind;
                fx[r][c].color = (gem_t)color;
            }
        }
        has_fx = 1;
    }
    fclose(f);

    tmp.state = ST_WAIT;
    tmp.hint_left = HINT_USE_LIMIT;
    tmp.undo_left = UNDO_USE_LIMIT;
    undo_init(&tmp.undo);
    log_clear(&tmp.log);
    if (has_fx) {
        /* 校验失败时不会改调用者或 B 的状态。 */
        if (!match_fx_restore(&tmp.b, fx)) return 0;
    } else {
        /* 旧存档只有 grid 标记：恢复直线/炸弹，并给缺失底色一个安全的默认值。 */
        match_reset();
        match_fx_restore_legacy(&tmp.b);
    }
    *g = tmp;
    log_append(&g->log, EV_SYSTEM, "读档成功", 0);
    return 1;

load_fail:
    fclose(f);
    return 0;
}

/* ============================================================
   本局结果打包：结算界面拿它去评级 / 发小红果
   ============================================================ */
void controller_result(const game_t *g, level_result_t *out)
{
    if (g == 0 || out == 0) return;

    memset(out, 0, sizeof *out);
    out->level = g->level;
    out->score = g->score;
    out->moves_left = g->moves_left;
    out->moves_total = (g->level >= 0 && g->level < LEVEL_COUNT) ? LEVELS[g->level].moves : 0;

    int cur = 0, need = 0;
    controller_progress(g, &cur, &need);
    out->win = (need > 0 && cur >= need) ? 1 : 0;
    out->collected = g->collected;
    out->target_count = g->target_count;
}
