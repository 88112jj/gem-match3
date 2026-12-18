#ifndef BOARD_H
#define BOARD_H
#include "gems.h"

#define BOARD_ROWS 8
#define BOARD_COLS 8

/* 一个坐标变量同时保存行、列。这里全部从0开始编号。 */
typedef struct { int r, c; } cell_t;

/* 棋盘是一个结构体，里面有一个二维数组。
   每个数组元素保存宝石种类，不是结点，也不需要next。 */
typedef struct {
    gem_t grid[BOARD_ROWS][BOARD_COLS];
} board_t;

/* .h只声明对外函数，函数体写在board.c。
   调用者传入棋盘和种子的地址，函数直接更新这两个变量。 */
void board_init_random(board_t *b, unsigned *seed); /* 满盘，无横竖三连 */
int board_in_bounds(int r, int c);
int board_adjacent(cell_t a, cell_t b);

/* 交换合法坐标中的值，直接修改调用者的棋盘。
   空指针或越界坐标：直接返回，棋盘不改变。
   不限制相邻、不检查能否消除、不扣步数，这些由调用方决定。 */
void board_swap(board_t *b, cell_t a, cell_t c);
/* 一条实际移动。col表示列号，不是颜色；等于from.c和to.c。 */
typedef struct { cell_t from, to; int col; } fall_t;

/* 成功返回实际移动条数，未移动返回0。
   b/out为空、棋盘种类非法、cap不足时返回-1，棋盘及out均不变。
   out必须指向至少cap个fall_t的空间，建议预留64条。 */
int board_gravity(board_t *b, fall_t out[], int cap);

/* 只补空格，成功返回填充数量；参数或棋盘非法返回-1且不修改。
   seed保存随机状态，每补一个格子就更新。允许补出三连。
   调用方保证seed不与棋盘内存重叠。 */
int board_refill(board_t *b, unsigned *seed);

/* 复制完整棋盘；空指针直接返回，自身复制允许。 */
void board_clone(const board_t *src, board_t *dst);
/* 只在连消结束、棋盘填满后调用。可走返回1，无解或参数非法返回0。 */
int board_has_move(const board_t *b);
/* 只处理满盘死局。优先保留各色数量，重排多次仍失败则重建可走棋盘。 */
void board_shuffle(board_t *b, unsigned *seed);
#endif
