#ifndef CONTROLLER_H
#define CONTROLLER_H

#include <stdint.h>
#include "board.h"
#include "match.h"
#include "state.h"

#define UNDO_DEPTH 10
#define LOG_CAP    256
#define CASCADE_MAX_MULT 5
#define HINT_USE_LIMIT 3   /* 每局最多提示 3 次 */
#define UNDO_USE_LIMIT 3   /* 每局最多撤销 3 次 */

/* ---------- 事件日志：顺序表，按时间追加 ---------- */
typedef enum {
    EV_SWAP = 0, EV_INVALID, EV_CLEAR, EV_UNDO, EV_LEVEL, EV_SYSTEM
} event_kind_t;

typedef struct {
    event_kind_t kind;
    int  score_delta;
    char text[72];
} event_t;

typedef struct {
    event_t buf[LOG_CAP];
    int     len;
} event_log_t;

/* ---------- 撤销栈：存整盘快照，不存反向操作 ---------- */
typedef struct {
    board_t snap[UNDO_DEPTH];
    int     score[UNDO_DEPTH];
    int     moves[UNDO_DEPTH];
    int     collected[UNDO_DEPTH];
    unsigned seed[UNDO_DEPTH];       /* 必须存：否则撤销后重走同一步，补出的宝石不一样 */
    unsigned char fx[UNDO_DEPTH][MAX_CELLS]; /* 特效旁路表快照（高4位kind 低4位color，每格1字节） */
    int     sp;                      /* 栈顶，0 表示空栈 */
} undo_stack_t;

/* ---------- 回合结果：D 只需要这一个结构 ---------- */
typedef enum { STATUS_PLAYING = 0, STATUS_WIN = 1, STATUS_LOSE = -1 } turn_status_t;

typedef struct {
    int              valid;          /* 交换是否有效 */
    int              score_gained;
    int              round_count;    /* 级联轮数 */
    int              max_cascade;    /* 同 round_count，便于 UI 飘字 */
    round_t          rounds[MAX_CASCADE];
    turn_status_t    status;
    char             message[64];
} turn_result_t;

/* ---------- 本局结果（给结算界面 / meta 评级用） ---------- */
typedef struct {
    int level;          /* 第几关 */
    int score;          /* 最终得分 */
    int moves_left;     /* 剩余步数 */
    int moves_total;    /* 本关总步数（来自关卡表） */
    int win;            /* 1 = 已达标过关 */
    int collected;      /* 收集类关卡：已收集数 */
    int target_count;   /* 收集类关卡：目标数 */
} level_result_t;

/* ---------- 关卡 ---------- */
typedef enum { GOAL_SCORE = 0, GOAL_COLLECT } goal_kind_t;

typedef struct {
    board_t b;                       /* 唯一棋盘状态源（A 负责结构，C 负责持有） */
    int score, moves_left, level;
    int hint_left;                   /* 本局还剩几次提示（初始 HINT_USE_LIMIT） */
    int undo_left;                   /* 本局还剩几次撤销（初始 UNDO_USE_LIMIT） */
    goal_kind_t goal;
    int  target_score;
    gem_t target_gem;
    int  target_count, collected;
    state_t state;
    unsigned seed;
    undo_stack_t undo;
    event_log_t  log;
} game_t;

/* 撤销栈操作（undo.c） */
void undo_init(undo_stack_t *u);
int  undo_push(undo_stack_t *u, const game_t *g);
int  undo_pop(undo_stack_t *u, game_t *g);

/* ---------- 对外接口 ---------- */
void game_new(game_t *g, int level, unsigned seed);
void game_new_with_board(game_t *g, int level, unsigned seed, const board_t *init);

int  controller_attempt_swap(game_t *g, cell_t a, cell_t b, turn_result_t *out);
int  controller_undo(game_t *g);
int  controller_can_undo(const game_t *g);
int  controller_hint(const game_t *g, cell_t *a, cell_t *b);
int  controller_use_hint(game_t *g, cell_t *a, cell_t *b);   /* 用一次提示：成功才扣 hint_left（初始3） */
void controller_progress(const game_t *g, int *cur, int *need);
void controller_result(const game_t *g, level_result_t *out);

/* ---- 道具效果（界面在成功后调用 shop_use_item 扣库存 + profile_save） ---- */
int  controller_use_hammer(game_t *g, cell_t p, turn_result_t *out);  /* 锤子：清一格（普通宝石），不扣步数 */
int  controller_use_shuffle(game_t *g);                              /* 洗牌券：强制重排（普通宝石），不扣步数 */
int  controller_save(const game_t *g, const char *path);
int  controller_load(game_t *g, const char *path);

/* 计分：基础分来自 B 的 rd->score，C 负责乘级联倍率（上限 5 倍） */
int  score_for_round(const round_t *rd, int cascade_no);

/* 日志 */
void log_append(event_log_t *l, event_kind_t kind, const char *text, int delta);
void log_clear(event_log_t *l);
int  log_export(const event_log_t *l, const char *path);

#endif
