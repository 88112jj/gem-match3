#ifndef MATCH_H
#define MATCH_H

#include <stdint.h>

#include "board.h"   /* A 提供：board_t / cell_t / gem_t / BOARD_ROWS / BOARD_COLS / fall_t */

#define MAX_CELLS   (BOARD_ROWS * BOARD_COLS)   /* 64 格 */
#define MAX_CASCADE 12                          /* 级联上限，防止死循环 */

/* 位图集合：64 格正好装进一个 uint64_t，判重 O(1) */
typedef struct {
    uint64_t bits;                 /* 第 r*8+c 位为 1 表示该格已入集合 */
    cell_t   cells[MAX_CELLS];     /* 展开的格子坐标，便于遍历 */
    int      count;
} cellset_t;

/* 环形队列：级联轮次和 BFS 共用，不用递归 */
typedef struct {
    int buf[MAX_CELLS];
    int head, tail, size;
} queue_t;

/* 一轮级联的快照：C 计分、D 播动画都靠它 */
typedef struct {
    int       index;
    cellset_t cleared;   /* 本轮实际消除的格子（已剔除原地变身的格子） */
    board_t   before;    /* 消除前快照 */
    board_t   after;     /* 下落补充后快照 */
    int       score;     /* B 填基础分，C 可在此之上乘倍率 */
} round_t;

/* 一次 match_scan 的结果 */
typedef struct {
    cellset_t cells;                       /* 要消除的格子（横≥3 或 竖≥3） */
    uint64_t  row_bits;                    /* 属于横≥3 段的格子（内部用） */
    uint64_t  col_bits;                    /* 属于竖≥3 段的格子（内部用） */
    int       runs;                        /* 合格段数（横≥3 段 + 竖≥3 段） */
    int       crossed;                     /* 交叉格个数（同属横段和竖段） */

    /* 特殊宝石生成信息：本次消除后原地变身，不消失 */
    cell_t    special_pos[MAX_CELLS];      /* 生成位置 */
    int       special_kind[MAX_CELLS];     /* GEM_CROSS / GEM_ROW / GEM_COL */
    int       special_count;
} match_result_t;

/* 环形队列操作 */
void queue_init(queue_t* q);
int  queue_push(queue_t* q, int v);
int  queue_pop(queue_t* q, int* v);

/* 核心接口 */
void match_scan(const board_t* b, match_result_t* out);   /* 扫哪里能消 */
int  match_resolve(board_t* b, unsigned* seed, round_t rounds[], int cap);  /* 级联主循环 */
int  match_find_hint(const board_t* b, cell_t* a, cell_t* b2);  /* 找一对能消的（提示用） */
int  match_trigger_special(const board_t* b, cell_t pos, cellset_t* out);   /* 触发特殊宝石，返回要消的格子数 */

#endif
