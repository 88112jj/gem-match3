#include <stdio.h>
#include <assert.h>
#include "src/board.h"

/* 逐格比较棋盘的逻辑内容，不依赖结构体可能存在的填充字节。 */
static int same_board(const board_t *a, const board_t *b)
{
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            if (a->grid[r][c] != b->grid[r][c]) return 0;
    return 1;
}

int main(void)
{
    /* 对边界附近的所有坐标进行检查。 */
    for (int r = -1; r <= 8; ++r)
        for (int c = -1; c <= 8; ++c)
            assert(board_in_bounds(r,c) == (r>=0 && r<8 && c>=0 && c<8));
    puts("PASS: 100 boundary cases");

    /* 枚举合法棋盘上的所有坐标对，用行列距离之和验证相邻关系。 */
    for (int r1=0; r1<8; ++r1) for (int c1=0; c1<8; ++c1)
        for (int r2=0; r2<8; ++r2) for (int c2=0; c2<8; ++c2) {
            cell_t a={r1,c1}, b={r2,c2};
            int dr=r1-r2, dc=c1-c2;
            if (dr<0) dr=-dr;
            if (dc<0) dc=-dc;
            assert(board_adjacent(a,b) == (dr+dc==1));
        }
    assert(!board_adjacent((cell_t){-1,0},(cell_t){0,0}));
    assert(!board_adjacent((cell_t){7,7},(cell_t){8,7}));
    puts("PASS: 4096 in-board pairs and 2 invalid pairs");

    board_t original;
    for (int r=0;r<8;++r) for(int c=0;c<8;++c)
        original.grid[r][c]=(gem_t)((r+c)%5+1);
    for (int r1=0; r1<8; ++r1) for (int c1=0; c1<8; ++c1)
        for (int r2=0; r2<8; ++r2) for (int c2=0; c2<8; ++c2) {
            board_t actual=original, expected=original;
            cell_t a={r1,c1}, b={r2,c2};
            expected.grid[r1][c1]=original.grid[r2][c2];
            expected.grid[r2][c2]=original.grid[r1][c1];
            board_swap(&actual,a,b);
            assert(same_board(&actual,&expected));
            board_swap(&actual,a,b);
            assert(same_board(&actual,&original));
        }
    puts("PASS: 4096 swaps, unchanged other cells, and double-swap restoration");
    board_t actual=original;
    board_swap(&actual,(cell_t){-1,0},(cell_t){0,0});
    board_swap(&actual,(cell_t){0,0},(cell_t){8,7});
    assert(same_board(&actual,&original));
    board_swap(0,(cell_t){0,0},(cell_t){0,1});
    puts("PASS: invalid coordinates and null pointer");
    puts("ALL TESTS PASSED");
    return 0;
}
