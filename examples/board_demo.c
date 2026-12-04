#include <stdio.h>
#include "../src/board.h"

/* static表示只供本文件使用，是演示工具，不是board模块接口。 */
static void print_board(const board_t *b)
{
    const char symbols[] = ".RGYPB";
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            printf("%c ", symbols[b->grid[r][c]]);
        }
        puts("");
    }
}

int main(void)
{
    board_t board;
    /* 固定演示数据，不是正式随机初始化。每次运行都一样，方便复现。
       取余的结果为0..4，加1后为1..5，不产生空格或非法种类。 */
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            board.grid[r][c] = (gem_t)((r + c) % 5 + 1);
        }
    }
    puts("Board demo v0.1: rows and columns are numbered 0..7.");
    print_board(&board);
    puts("Enter r1 c1 r2 c2, for example: 0 0 0 1");
    cell_t a, b;
    /* scanf需要写入地址，所以int成员前面加&。返回4表示读到了4个整数。 */
    if (scanf("%d%d%d%d", &a.r, &a.c, &b.r, &b.c) != 4) {
        puts("INVALID INPUT: four integers are required.");
        return 1;
    }
    if (!board_in_bounds(a.r, a.c) || !board_in_bounds(b.r, b.c)) {
        puts("OUT OF BOUNDS: board unchanged.");
        return 0;
    }
    if (!board_adjacent(a, b)) {
        puts("NOT ADJACENT: board unchanged.");
        return 0;
    }
    /* &board把原棋盘的地址交给函数，a和b则直接按值传入。 */
    board_swap(&board, a, b);
    puts("AFTER SWAP (match validation is not implemented in v0.1):");
    print_board(&board);
    return 0;
}
