#include <stdio.h>
#include "../src/board.h"

/* static表示只供本文件使用，是演示工具，不是board模块接口。 */
static void print_board(const board_t *b)
{
    const char symbols[] = ".RGYPB+-|";
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            printf("%c ", symbols[b->grid[r][c]]);
        }
        puts("");
    }
}

static int swap_demo(void)
{
    board_t board;
    /* 固定演示数据，不是正式随机初始化。每次运行都一样，方便复现。
       取余的结果为0..4，加1后为1..5，不产生空格或非法种类。 */
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            board.grid[r][c] = (gem_t)((r + c) % 5 + 1);
        }
    }
    puts("Board swap demo v0.2: rows and columns are numbered 0..7.");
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

/* 第二版演示：输入1演示交换，输入2演示下落和补充。 */
int main(void)
{
    int mode;
    puts("v0.4: enter 1 for swap, 2 for gravity/refill/clone, 3 for random start, 4 for shuffle:");
    if (scanf("%d",&mode)!=1) return 1;
    if (mode==1) return swap_demo();
    if (mode == 3) {
        board_t start;
        unsigned initial;
        puts("Enter seed (0 to 999999999):");
        char line[64];
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) { } /* 跳过模式行剩余内容 */
        if (!fgets(line, sizeof line, stdin)) return 1;
        initial = 0;
        int i = 0;
        /* 最多九位，避免把超大数字读进 unsigned 后溢出。 */
        while (i < 9 && line[i] >= '0' && line[i] <= '9') {
            initial = initial * 10 + (line[i] - '0');
            ++i;
        }
        if (i == 0 || (line[i] != '\n' && line[i] != '\0')) {
            puts("INVALID SEED");
            return 1;
        }
        /* 用副本继续生成随机数，保留原始种子方便复现这一盘。 */
        unsigned state = initial;
        board_init_random(&start, &state);
        printf("START seed=%u\n", initial);
        print_board(&start);
        return 0;
    }
    if (mode == 4) {
        board_t dead;
        unsigned seed = 42;
        /* 每行错开一种颜色，任何相邻交换都无法凑成三连。 */
        for (int r = 0; r < BOARD_ROWS; ++r)
            for (int c = 0; c < BOARD_COLS; ++c)
                dead.grid[r][c] = (gem_t)((r+c) % GEM_NORMAL_COUNT + 1);
        printf("BEFORE has_move=%d\n", board_has_move(&dead));
        print_board(&dead);
        board_shuffle(&dead, &seed);
        printf("AFTER has_move=%d\n", board_has_move(&dead));
        print_board(&dead);
        return 0;
    }
    if (mode!=2) { puts("INVALID MODE"); return 1; }
    board_t board, backup;
    for(int r=0;r<8;++r) for(int c=0;c<8;++c)
        board.grid[r][c]=(gem_t)((r+c)%5+1);
    /* 人为挖空只用于模拟B消除后的棋盘，不是实际匹配算法。 */
    for(int c=0;c<8;++c) board.grid[5][c]=GEM_EMPTY;
    board.grid[2][0]=GEM_EMPTY;
    board_clone(&board,&backup);
    puts("BEFORE:"); print_board(&board);
    fall_t falls[64];
    int count=board_gravity(&board,falls,64);
    if(count<0) return 1;
    printf("MOVED=%d\n",count);
    puts("AFTER GRAVITY:"); print_board(&board);
    for(int i=0;i<count;++i)
        printf("(%d,%d) -> (%d,%d)\n",falls[i].from.r,falls[i].from.c,
               falls[i].to.r,falls[i].to.c);
    printf("SECOND GRAVITY=%d\n",board_gravity(&board,falls,64));
    unsigned seed=42;
    printf("REFILLED=%d\n",board_refill(&board,&seed));
    puts("AFTER REFILL:"); print_board(&board);
    puts("BACKUP (unchanged):"); print_board(&backup);
    return 0;
}
