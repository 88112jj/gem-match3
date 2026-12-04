#include "board.h"

/* &&表示“并且”，四个条件必须同时满足。
   C的比较表达式结果是真时1、假时0，因此可以直接return。 */
int board_in_bounds(int r, int c)
{
    return r >= 0 && r < BOARD_ROWS && c >= 0 && c < BOARD_COLS;
}

int board_adjacent(cell_t a, cell_t b)
{
    /* 先验证两个坐标，再判断位置关系。越界坐标不能算棋盘中的邻居。 */
    if (!board_in_bounds(a.r, a.c) || !board_in_bounds(b.r, b.c)) {
        return 0;
    }

    /* 同一行，列号相差1：左右相邻。
       a是结构体变量，取成员用点号。 */
    if (a.r == b.r && (a.c == b.c + 1 || b.c == a.c + 1)) {
        return 1;
    }

    /* 同一列，行号相差1：上下相邻。 */
    if (a.c == b.c && (a.r == b.r + 1 || b.r == a.r + 1)) {
        return 1;
    }
    return 0;  /* 同一格、斜角或距离太远，都不相邻。 */
}

void board_swap(board_t *b, cell_t a, cell_t c)
{
    /* 0可表示空指针。必须在使用b->grid之前检查，不能先访问再检查。
       return;结束void函数，不需要返回一个值。 */
    if (b == 0) {
        return;
    }
    if (!board_in_bounds(a.r, a.c) || !board_in_bounds(c.r, c.c)) {
        return;
    }

    /* b是指向棋盘的指针，所以用->访问其中的grid成员。
       b->grid与(*b).grid含义相同。
       temp保存第一个格子的旧值，避免覆盖后找不回来。 */
    gem_t temp = b->grid[a.r][a.c];
    b->grid[a.r][a.c] = b->grid[c.r][c.c];
    b->grid[c.r][c.c] = temp;

    /* 修改的是b所指向的原棋盘，不是b这个地址变量本身。
       因此不必返回棋盘，也不需要二级指针。 */
}
