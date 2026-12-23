#ifndef MATCH_H
#define MATCH_H

/* ================================================================
 * match.h —— B 模块（匹配 / 消除逻辑）对外接口与数据结构定义
 * ----------------------------------------------------------------
 * 本模块职责：
 *   扫描棋盘上连续同色段 → 判定可消除格子 → 执行级联消除 →
 *   生成 / 触发特效宝石 → 为玩家提供“可行走法”提示。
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
 *
 * 特效宝石机制（对齐“开心消消乐”，v0.5）：
 *   - 横 4 / 竖 4 → 直线特效（ROW / COL），生成后留在棋盘，不立即触发；
 *   - 5 连及以上 → 彩虹（RAINBOW），交换时消全屏同色；
 *   - T / L 型（横≥3 与竖≥3 交叉） → 炸弹（BOMB），
 *     激活时炸自身与上下左右共 5 格，并连锁范围内其它特效。
 *   关键：特效只在“自己被消除”时激活（彩虹例外，靠交换激活）。
 *   特效不能再当万能色：只有旁路表中记录的底色与普通宝石一致时，
 *   才能和同色普通宝石一起计入 3/4 段；底色缺失的特效不参与成段。
 *   由于不能改 A 的 board_t，特效的“种类 + 底色”由 B 模块内部的
 *   旁路表保存，grid 中仍只放 GEM_CROSS/GEM_ROW/GEM_COL 标记。
 * ================================================================ */

#include <stdint.h>

#include "board.h"   /* A 提供：board_t / cell_t / gem_t / BOARD_ROWS / BOARD_COLS / fall_t */

/* 棋盘格子总数的宏：行数 × 列数 = 8×8 = 64，用作数组长度和位图位数 */
#define MAX_CELLS   (BOARD_ROWS * BOARD_COLS)   /* 64 格 */
/* 级联轮次上限：一次玩家操作最多连锁 12 轮，防止极端情况下死循环 */
#define MAX_CASCADE 12                          /* 级联上限，防止死循环 */

/* ----------------------------------------------------------------
 * fx_kind_t：特效宝石的真实种类
 * 说明：gem_t 只有 6/7/8 三个特殊取值（A 的 gems.h 不能改），
 *       不足以区分“直线 / 彩虹 / 炸弹”四种特效，故在 B 内部
 *       另设种类枚举，grid 只负责放一个 >= GEM_CROSS 的标记。
 * ---------------------------------------------------------------- */
typedef enum {
    FX_NONE = 0,   /* 普通宝石，无特效 */
    FX_ROW,        /* 横特效：激活时消整行 */
    FX_COL,        /* 竖特效：激活时消整列 */
    FX_RAINBOW,    /* 彩虹：交换时消全屏同色（唯一靠交换激活的特效） */
    FX_BOMB        /* 炸弹：激活时炸上下左右 + 自身，共 5 格 */
} fx_kind_t;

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
 * 避免数组整体搬移，入队出队都是 O(1)。特效激活的连锁也用它做 BFS。
 * ---------------------------------------------------------------- */
typedef struct {
    int buf[MAX_CELLS];            /* 存的是格子编号 id = r*列数+c */
    int head, tail, size;          /* 队首下标 / 队尾后一位 / 当前元素个数 */
} queue_t;

/* 特效旁路表的一格：grid 只存 GEM_ROW/GEM_COL/GEM_CROSS，
   真实的特效种类（尤其彩虹/炸弹都存成 GEM_CROSS）和原底色放在这里。 */
typedef struct {
    int   kind;    /* fx_kind_t */
    gem_t color;   /* 原有的普通宝石底色 */
} match_fx_entry_t;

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

    /* ---- 动画数据（B 填，D 播）----
     * falls      —— board_gravity 的实际移动记录，D 据此播“上方宝石落下来”；
     * fall_count —— falls 的有效条数；
     * refilled   —— 本轮 board_refill 新填入格子的位图，D 让它们从棋盘上方掉入。
     * 注：C 自己构造的轮次（特殊宝石触发轮）可能把这些字段留 0，
     *     D 播放时要能处理 fall_count==0 的情况（直接 before→after 淡入淡出）。 */
    fall_t   falls[MAX_CELLS];
    int      fall_count;
    uint64_t refilled;
    /* 和 before / after 棋盘逐格对应的紧凑特效快照（每格 1 字节：
       高 4 位 kind，低 4 位 color）。D 在动画的 CLEAR/FALL 阶段分别用它
       们画图，避免拿最终盘面的旁路表去画中途盘面而让直线宝石暂时消失。 */
    unsigned char fx_before[MAX_CELLS];
    unsigned char fx_after[MAX_CELLS];
} round_t;

/* ----------------------------------------------------------------
 * match_result_t：一次 match_scan() 的输出
 * cells 是最终要消除的格子集合；row_bits / col_bits 分别记录
 * “属于横向≥3段”和“属于纵向≥3段”的格子，二者按位与即得交叉格。
 * special_pos[] / special_kind[] / special_color[] / special_count
 * 记录本次要原地变身为特效的格子：位置、种类、原本颜色。
 * ---------------------------------------------------------------- */
typedef struct {
    cellset_t cells;                       /* 要消除的格子（横≥3 或 竖≥3） */
    uint64_t  row_bits;                    /* 属于横≥3 段的格子（内部用） */
    uint64_t  col_bits;                    /* 属于竖≥3 段的格子（内部用） */
    int       runs;                        /* 合格段数（横≥3 段 + 竖≥3 段） */
    int       crossed;                     /* 交叉格个数（同属横段和竖段） */

    /* 特效生成信息：本次消除后原地变身，不消失 */
    cell_t    special_pos[MAX_CELLS];      /* 生成位置 */
    int       special_kind[MAX_CELLS];     /* fx_kind_t：ROW/COL/RAINBOW/BOMB */
    gem_t     special_color[MAX_CELLS];    /* 变身前的底色，供彩虹匹配用 */
    int       special_count;               /* 本次生成的特效数量 */
} match_result_t;

/* 环形队列操作：init 初始化为空；push 成功返回 1、满返回 0；
   pop 成功返回 1 并通过 v 带回队首、空返回 0 */
void queue_init(queue_t* q);
int  queue_push(queue_t* q, int v);
int  queue_pop(queue_t* q, int* v);

/* B 模块内部特效状态管理：
   match_reset      —— 清空特效旁路表（开局 / 重开时可调用，非必须）；
   match_fx_kind    —— 查询某格的特效种类，返回 fx_kind_t；
   match_fx_color   —— 查询特效宝石的“原底色”（D 绘制时：颜色不变 + 叠金色荧光）。
   不调用也能工作：match_scan 会自动把旁路表与 grid 对齐。 */
void match_reset(void);
void match_sync(const board_t* b);   /* 让旁路特效表与棋盘对齐（C 在换回/撤销后调用） */
int  match_fx_kind(cell_t p);
gem_t match_fx_color(cell_t p);

/* 导出整张旁路表；会先对齐棋盘并给缺失的旧数据补默认底色。 */
void match_fx_snapshot(const board_t* b, match_fx_entry_t out[BOARD_ROWS][BOARD_COLS]);
/* 动画用的一字节紧凑快照：高 4 位 kind，低 4 位 color，按 r*COLS+c 排列。 */
void match_fx_snapshot_codes(const board_t* b, unsigned char out[MAX_CELLS]);
/* 按存档恢复整张旁路表；任一格与棋盘标记/种类/底色不一致则整次失败且不改状态。 */
int  match_fx_restore(const board_t* b, const match_fx_entry_t in[BOARD_ROWS][BOARD_COLS]);
/* 兼容没有这些字段的旧存档：只靠 grid 标记恢复直线/炸弹种类，并补一个安全的底色。 */
void match_fx_restore_legacy(const board_t* b);
/* C 的特殊宝石触发轮/锤子轮自己修改了 board 并调用 board_gravity：
   按 cleared 删除被清宝石的元数据，再按 falls 把仍存活的特效随下落搬家。 */
void match_fx_after_gravity(const cellset_t* cleared, const fall_t* falls, int fall_count);

/* 核心接口：
   match_scan     —— 扫描棋盘，找出所有可消除段与待生成特效；
   match_resolve  —— 级联主循环，返回实际发生的轮数（写入 rounds[0..n-1]）；
   match_find_hint—— 穷举相邻交换，找到第一步可行走法则填 a/b2 并返回 1；
   match_trigger_special —— 交换时的特效触发判定：只有彩虹返回消除集，
                            直线 / 炸弹返回 0（它们必须靠消除激活）。
                            partner_color 必须由调用方传入“交换的另一颗宝石颜色”，
                            B 不再从四邻猜测，避免消错颜色。 */
void match_scan(const board_t* b, match_result_t* out);   /* 扫哪里能消 */
int  match_resolve(board_t* b, unsigned* seed, round_t rounds[], int cap);  /* 级联主循环 */
int  match_find_hint(const board_t* b, cell_t* a, cell_t* b2);  /* 找一对能消的（提示用） */
int  match_trigger_special(const board_t* b, cell_t pos, gem_t partner_color, cellset_t* out); /* 交换触发，返回要消的格子数 */

#endif
