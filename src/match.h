#ifndef MATCH_H
#define MATCH_H

/* ================================================================
 * match.h —— B 模块（匹配 / 消除逻辑）对外接口与数据结构定义
 * ----------------------------------------------------------------
 * 本模块职责：
 *   扫描棋盘上连续同色段 → 判定可消除格子 → 执行级联消除 →
 *   生成 / 触发特殊宝石 → 为玩家提供“可行走法”提示。
 * 依赖边界：
 *   只依赖 A 模块的 board.h（棋盘数据结构与基础操作），
 *   不直接调用计分（C）和界面（D）；而是通过 round_t 快照
 *   把每轮的“消除前 / 消除后 / 得分”交给上层消费。
 *
 * 涉及的经典数据结构知识点：
 *   - 二维数组 board_t.grid[r][c]：棋盘的标准存储，按下标 O(1) 访问；
 *   - 位图（bitset）cellset_t.bits：一个 uint64_t 的 64 位恰好映射 8×8
 *     共 64 格，用位运算实现 O(1) 判重、并集、交集、差集；
 *   - 顺序表 cells[] + count：与位图配套，按格子编号递增展开坐标，
 *     便于按顺序遍历（位图本身不适合按顺序枚举）；
 *   - 环形队列 queue_t：定长数组 + head/tail 取模，先进先出，
 *     供 BFS 和级联共用，避免递归带来的栈开销；
 *   - 结构体快照 match_result_t / round_t：模块之间的数据契约。
 * ================================================================ */

#include <stdint.h>

#include "board.h"   /* A 提供：board_t / cell_t / gem_t / BOARD_ROWS / BOARD_COLS / fall_t */

/* 棋盘格子总数的宏：行数 × 列数 = 8×8 = 64，用作数组长度和位图位数 */
#define MAX_CELLS   (BOARD_ROWS * BOARD_COLS)   /* 64 格 */
/* 级联轮次上限：一次玩家操作最多连锁 12 轮，防止极端情况下死循环 */
#define MAX_CASCADE 12                          /* 级联上限，防止死循环 */

/* ----------------------------------------------------------------
 * cellset_t：位图集合（格子集合）
 * 设计思想：把“某格是否在集合中”编码为 uint64_t 的第 (r*列数+c) 位。
 *   - 插入 / 判重：bits |= (1ULL << id)，重复插入同一格位图不变 → 天然去重；
 *   - 查询：bits & (1ULL << id)；
 *   - 集合并 / 交 / 差：| / & / &~，都是一条位运算指令，极快。
 * 同时用 cells[] 按 id 递增保存坐标，供需要“逐个格子处理”的场景遍历。
 * ---------------------------------------------------------------- */
typedef struct {
    uint64_t bits;                 /* 第 r*8+c 位为 1 表示该格已入集合 */
    cell_t   cells[MAX_CELLS];     /* 展开的格子坐标，便于遍历 */
    int      count;                /* 集合中实际格子数量 */
} cellset_t;

/* ----------------------------------------------------------------
 * queue_t：环形队列（先进先出）
 * 用定长数组 buf[] 存数据，head 指向队首、tail 指向下一个可写位置，
 * 两者都对 MAX_CELLS 取模形成“环”，size 单独记录长度以区分满 / 空：
 *   - 入队：buf[tail]=v; tail=(tail+1)%MAX_CELLS; size++；
 *   - 出队：v=buf[head]; head=(head+1)%MAX_CELLS; size--。
 * 避免数组整体搬移，入队出队都是 O(1)。
 * ---------------------------------------------------------------- */
typedef struct {
    int buf[MAX_CELLS];            /* 存的是格子编号 id = r*列数+c */
    int head, tail, size;          /* 队首下标 / 队尾后一位 / 当前元素个数 */
} queue_t;

/* ----------------------------------------------------------------
 * round_t：一轮级联的快照
 * 每消除一轮就记录一次“当时棋盘长什么样、消了哪些格、得多少分”，
 * 供 C 模块计分、D 模块播放动画。before/after 都是完整棋盘副本。
 * ---------------------------------------------------------------- */
typedef struct {
    int       index;
    cellset_t cleared;   /* 本轮实际消除的格子（已剔除原地变身的格子） */
    board_t   before;    /* 消除前快照 */
    board_t   after;     /* 下落补充后快照 */
    int       score;     /* B 填基础分，C 可在此之上乘倍率 */
} round_t;

/* ----------------------------------------------------------------
 * match_result_t：一次 match_scan() 的输出
 * cells 是最终要消除的格子集合；row_bits / col_bits 分别记录
 * “属于横向≥3段”和“属于纵向≥3段”的格子，二者按位与即得交叉格。
 * special_pos[] / special_kind[] / special_count 记录本次要原地
 * 变身的特殊宝石（4 连生成行/列宝石，交叉生成十字宝石）。
 * ---------------------------------------------------------------- */
typedef struct {
    cellset_t cells;                       /* 要消除的格子（横≥3 或 竖≥3） */
    uint64_t  row_bits;                    /* 属于横≥3 段的格子（内部用） */
    uint64_t  col_bits;                    /* 属于竖≥3 段的格子（内部用） */
    int       runs;                        /* 合格段数（横≥3 段 + 竖≥3 段） */
    int       crossed;                     /* 交叉格个数（同属横段和竖段） */

    /* 特殊宝石生成信息：本次消除后原地变身，不消失 */
    cell_t    special_pos[MAX_CELLS];      /* 生成位置 */
    int       special_kind[MAX_CELLS];     /* GEM_CROSS / GEM_ROW / GEM_COL */
    int       special_count;               /* 本次生成的特殊宝石数量 */
} match_result_t;

/* 环形队列操作：init 初始化为空；push 成功返回 1、满返回 0；
   pop 成功返回 1 并通过 v 带回队首、空返回 0 */
void queue_init(queue_t* q);
int  queue_push(queue_t* q, int v);
int  queue_pop(queue_t* q, int* v);

/* 核心接口：
   match_scan     —— 扫描棋盘，找出所有可消除段与待生成特殊宝石；
   match_resolve  —— 级联主循环，返回实际发生的轮数（写入 rounds[0..n-1]）；
   match_find_hint—— 穷举相邻交换，找到第一步可行走法则填 a/b2 并返回 1；
   match_trigger_special —— 触发 pos 处特殊宝石，输出受影响格子并返回数量 */
void match_scan(const board_t* b, match_result_t* out);   /* 扫哪里能消 */
int  match_resolve(board_t* b, unsigned* seed, round_t rounds[], int cap);  /* 级联主循环 */
int  match_find_hint(const board_t* b, cell_t* a, cell_t* b2);  /* 找一对能消的（提示用） */
int  match_trigger_special(const board_t* b, cell_t pos, cellset_t* out);   /* 触发特殊宝石，返回要消的格子数 */

#endif
