#include <stdio.h>
#include <assert.h>
#include "src/board.h"
#include "src/match.h"

/* 逐格比较棋盘的逻辑内容，不依赖结构体可能存在的填充字节。 */
static int same_board(const board_t *a, const board_t *b)
{
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            if (a->grid[r][c] != b->grid[r][c]) return 0;
    return 1;
}

/* 枚举每列256种空位分布，用“先收集、后填入”构造独立预期结果。 */
static void test_v02(void)
{
    for (int col=0; col<8; ++col) for (int mask=0; mask<256; ++mask) {
        board_t b={0}, expected={0};
        gem_t kept[8]; int n=0, moves=0;
        fall_t out[64];
        for (int r=0;r<8;++r) if (mask & (1<<r)) {
            b.grid[r][col]=(gem_t)(r%5+1);
            kept[n++]=b.grid[r][col];
        }
        for (int j=0;j<n;++j) expected.grid[8-n+j][col]=kept[j];
        int target=8-n;
        for (int r=0;r<8;++r) if (b.grid[r][col]!=GEM_EMPTY) {
            if (r!=target) ++moves;
            ++target;
        }
        board_t before=b;
        int got=board_gravity(&b,out,64);
        assert(got==moves && same_board(&b,&expected));
        int used[8]={0};
        for (int j=0;j<got;++j) {
            fall_t f=out[j];
            assert(f.from.c==col && f.to.c==col && f.col==col);
            assert(f.from.r>=0 && f.to.r<8 && f.from.r<f.to.r);
            assert(!used[f.to.r]); used[f.to.r]=1;
            assert(before.grid[f.from.r][col]!=GEM_EMPTY);
            assert(before.grid[f.from.r][col]==b.grid[f.to.r][col]);
        }
        assert(board_gravity(&b,out,64)==0);
    }
    puts("PASS: 2048 column patterns, order, movement records, repeat gravity");
    board_t b={0},before; fall_t out[64];
    b.grid[0][0]=GEM_R; before=b;
    out[0].col=123;
    assert(board_gravity(&b,out,0)==-1 && same_board(&b,&before));
    assert(out[0].col==123);
    assert(board_gravity(&b,0,64)==-1);
    assert(board_gravity(0,out,64)==-1);
    assert(board_gravity(&b,out,-1)==-1);
    assert(board_gravity(&b,out,1)==1); /* 恰好够一条记录。 */
    board_clone(&b,&before); b.grid[7][0]=GEM_B;
    assert(before.grid[7][0]==GEM_R);
    board_clone(&b,&b); assert(b.grid[7][0]==GEM_B);
    board_clone(0,&b); board_clone(&b,0);
    unsigned seed=42, other=42;
    board_t copy=b;
    assert(board_refill(&b,&seed)==63);
    assert(board_refill(&copy,&other)==63);
    assert(same_board(&b,&copy) && seed==other);
    assert(b.grid[7][0]==GEM_B);
    for(int r=0;r<8;++r) for(int c=0;c<8;++c)
        assert(b.grid[r][c]>=GEM_R && b.grid[r][c]<=GEM_NORMAL_COUNT);
    other=seed;
    assert(board_refill(&b,&seed)==0 && seed==other);
    assert(board_refill(&b,0)==-1 && same_board(&b,&copy));
    assert(board_refill(0,&seed)==-1 && seed==other);
    b.grid[0][0]=GEM_KIND_NUM; before=b;
    assert(board_refill(&b,&seed)==-1 && seed==other && same_board(&b,&before));
    assert(board_gravity(&b,out,64)==-1 && same_board(&b,&before));
    board_t empty={0}; seed=0;
    assert(board_refill(&empty,&seed)==64);
    /* 八列同时移动，检查总记录数量。 */
    for(int r=0;r<8;++r) for(int c=0;c<8;++c)
        empty.grid[r][c]=r==7 ? GEM_EMPTY : GEM_R;
    assert(board_gravity(&empty,out,64)==56);
    assert(board_gravity(&empty,out,64)==0);
    puts("PASS: capacity, clone independence, refill, seed replay, invalid inputs");
}

/* 从成品棋盘的每格往右、往下看，与生成时的检查方向相反。 */
static void test_v03(void)
{
    board_t a, b;
    for (unsigned i = 0; i < 1000; ++i) {
        unsigned first = i, second = i;
        board_init_random(&a, &first);
        board_init_random(&b, &second);
        assert(same_board(&a, &b) && first == second);
        assert(first != i); /* 确认调用者的种子确实更新了 */
        for (int r = 0; r < BOARD_ROWS; ++r) {
            for (int c = 0; c < BOARD_COLS; ++c) {
                gem_t x = a.grid[r][c];
                assert(x > GEM_EMPTY && x <= GEM_NORMAL_COUNT);
                if (c + 2 < BOARD_COLS)
                    assert(x != a.grid[r][c+1] || x != a.grid[r][c+2]);
                if (r + 2 < BOARD_ROWS)
                    assert(x != a.grid[r+1][c] || x != a.grid[r+2][c]);
            }
        }
    }
    /* 补充只能生成普通宝石，棋盘上原有的特殊宝石仍应保留。 */
    board_t holes = {0};
    holes.grid[0][0] = GEM_CROSS;
    unsigned refill_seed = 42;
    assert(board_refill(&holes, &refill_seed) == 63);
    assert(holes.grid[0][0] == GEM_CROSS);
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            if (r != 0 || c != 0)
                assert(holes.grid[r][c] >= GEM_R && holes.grid[r][c] <= GEM_NORMAL_COUNT);
    unsigned state = 42;
    board_init_random(0, &state);
    board_init_random(&a, 0);
    assert(state == 42 && same_board(&a, &b));
    puts("PASS: 1000 starts, valid gems, no triples, repeatable seeds, null checks");
}

static void test_v04(void)
{
    board_t dead;
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            dead.grid[r][c] = (gem_t)((r+c) % GEM_NORMAL_COUNT + 1);
    board_t before = dead;
    assert(!board_has_move(&dead) && same_board(&dead, &before));
    for (unsigned i = 0; i < 1000; ++i) {
        board_t b = dead;
        unsigned seed = i;
        board_shuffle(&b, &seed);
        assert(board_has_move(&b));
        /* 再洗一次，有解时应保持棋盘和种子不变。 */
        board_t saved = b;
        unsigned state = seed;
        board_shuffle(&b, &seed);
        assert(same_board(&saved, &b) && state == seed);
    }
    /* 验证兜底布局，并实际交换首行中间那一颗。 */
    board_t sample = dead;
    sample.grid[0][2] = GEM_R;
    sample.grid[1][1] = GEM_R;
    assert(board_has_move(&sample));
    board_swap(&sample, (cell_t){0,1}, (cell_t){1,1});
    assert(sample.grid[0][0] == GEM_R && sample.grid[0][1] == GEM_R &&
           sample.grid[0][2] == GEM_R);
    unsigned seed = 7;
    board_shuffle(0, &seed);
    board_shuffle(&dead, 0);
    assert(!board_has_move(0) && same_board(&dead, &before));
    /* 同一张错色死局，下标 (1,1) 放直线或炸弹都不能直接触发。
       右下角的直线则存在通配符三连走法，不能一律判为无解。 */
    for (int kind = GEM_CROSS; kind <= GEM_COL; ++kind) {
        board_t fx = dead;
        fx.grid[1][1] = (gem_t)kind;
        match_reset(); /* 此处的 GEM_CROSS 没有彩虹信息，按炸弹处理 */
        cell_t a, z;
        assert(!match_find_hint(&fx, &a, &z));
        assert(!board_has_move(&fx));
        unsigned state = 42;
        board_shuffle(&fx, &state);
        match_result_t result;
        match_scan(&fx, &result);
        assert(result.cells.count == 0 && match_find_hint(&fx, &a, &z));
        assert(board_has_move(&fx) && fx.grid[1][1] == (gem_t)kind);
    }
    dead.grid[7][7] = GEM_ROW;
    assert(board_has_move(&dead));
    dead.grid[7][7] = GEM_EMPTY;
    board_shuffle(&dead, &seed);
    assert(!board_has_move(&dead) && seed == 7 && dead.grid[7][7] == GEM_EMPTY);
    puts("PASS: dead board, 1000 reshuffles, special gem and invalid inputs");
}

/* 同一个编号 6，真实类型不同，判定结果也不同。 */
static void test_rainbow_move(void)
{
    board_t dead;
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            dead.grid[r][c] = (gem_t)((r+c) % GEM_NORMAL_COUNT + 1);
    board_t start = dead;
    /* 用 B 的真实五连生成彩虹，只结算第一轮，再把特效移到测试位置。 */
    match_reset();
    for (int c = 0; c < 5; ++c) start.grid[0][c] = GEM_R;
    start.grid[0][5] = GEM_B;
    round_t one;
    unsigned seed = 42;
    assert(match_resolve(&start, &seed, &one, 1) == 1);
    assert(match_fx_kind((cell_t){0,2}) == FX_RAINBOW);
    dead.grid[1][1] = start.grid[0][2];
    match_sync(&dead);
    assert(match_fx_kind((cell_t){1,1}) == FX_RAINBOW);
    cell_t a, z;
    assert(!match_find_hint(&dead, &a, &z)); /* 普通交换找不到三连 */
    assert(board_has_move(&dead));           /* 彩虹仍能与邻居交换 */
    board_t before = dead;
    unsigned state = seed;
    board_shuffle(&dead, &seed);
    assert(same_board(&dead, &before) && seed == state);
    match_reset();
    puts("PASS: rainbow prevents an unnecessary shuffle");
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
    test_v02();
    test_v03();
    test_v04();
    test_rainbow_move();
    puts("ALL TESTS PASSED");
    return 0;
}
