#include "board.h"
#include "match.h" /* 彩虹和炸弹共用编号，真实类型在 B 的特效表 */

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

/* 本文件内部检查，不作为公共接口。先检查完整棋盘，避免改到一半报错。 */
static int board_values_valid(const board_t *b)
{
    if (b == 0) return 0;
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            if (b->grid[r][c] < GEM_EMPTY || b->grid[r][c] >= GEM_KIND_NUM)
                return 0;
    return 1;
}

void board_clone(const board_t *src, board_t *dst)
{
    if (src == 0 || dst == 0) return;
    /* 结构体可以整体赋值，其中的数组内容也会一起复制。
       这不是复制一个指向同一数组的指针，两份棋盘互相独立。 */
    *dst = *src;
}

int board_gravity(board_t *b, fall_t out[], int cap)
{
    if (!board_values_valid(b) || out == 0 || cap < 0) return -1;

    /* 先在副本中计算。记录空间不够时，可以保持原棋盘不变。 */
    board_t next = *b;
    fall_t records[BOARD_ROWS * BOARD_COLS];
    int count = 0;
    for (int c = 0; c < BOARD_COLS; ++c) {
        /* write是下一个宝石应放入的行号，不是C语言指针变量。 */
        int write = BOARD_ROWS - 1;
        for (int read = BOARD_ROWS - 1; read >= 0; --read) {
            gem_t value = next.grid[read][c];
            if (value == GEM_EMPTY) continue;  /* 空格不占用目标位置。 */
            if (read != write) {
                next.grid[write][c] = value;
                records[count].from = (cell_t){read, c};
                records[count].to = (cell_t){write, c};
                records[count].col = c;
                ++count;
            }
            /* 不论有没有实际移动，这颗宝石都占好了一个位置。 */
            --write;
        }
        /* 非空宝石已经排到底部，顶部残留的旧内容统一清零。 */
        while (write >= 0) {
            next.grid[write][c] = GEM_EMPTY;
            --write;
        }
    }
    if (count > cap) return -1;
    /* 空间够才提交结果；输出顺序是列号递增，每列从下向上。 */
    *b = next;
    for (int i = 0; i < count; ++i) out[i] = records[i];
    return count;
}

/* 使用自己传入的随机状态，不调用srand，不改变全局随机状态。
   这里是简单的32位线性同余发生器，用于游戏补充，不用于安全用途。 */
static unsigned next_random(unsigned *seed)
{
    /* Windows目标平台unsigned为32位，无符号溢出按模2^32计算。 */
    *seed = *seed * 1664525u + 1013904223u;
    return *seed;
}

/* 开局逐行填写，每一格只从不会形成三连的颜色中选。
   整盘都会重写，所以调用前不用清空。任一指针为空时不操作。 */
void board_init_random(board_t *b, unsigned *seed)
{
    if (b == 0 || seed == 0) return;

    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            /* 每换一个格子，就重新收集能用的颜色。0 是空格，特殊宝石不能随机生成。 */
            gem_t choices[GEM_NORMAL_COUNT];
            int count = 0;
            for (int k = 1; k <= GEM_NORMAL_COUNT; ++k) {
                gem_t color = (gem_t)k;
                /* c 从 0 开始。到第 3 列才有左边两格。
                   && 从左向右判断，c < 2 时不会访问负下标。 */
                if (c >= 2 && b->grid[r][c-1] == color &&
                              b->grid[r][c-2] == color) {
                    continue;  /* 跳过这个颜色，继续试下一个 k */
                }
                /* 上面两格也已经填好，竖着检查时只改变行号。 */
                if (r >= 2 && b->grid[r-1][c] == color &&
                              b->grid[r-2][c] == color) {
                    continue;
                }
                choices[count] = color;
                ++count;
            }
            /* 横、竖最多各排除一种，5 种里至少剩 3 种。
               取随机数的高位再求余，得到 0 到 count-1 的数组下标。 */
            unsigned index = (next_random(seed) >> 16) % count;
            b->grid[r][c] = choices[index];
        }
    }
}

/* 消除后的补充可以触发下一轮连消，所以不使用开局的限制。 */
int board_refill(board_t *b, unsigned *seed)
{
    if (!board_values_valid(b) || seed == 0) return -1;
    int count = 0;
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            if (b->grid[r][c] == GEM_EMPTY) {
                unsigned value = next_random(seed);
                /* 只能补普通宝石：值域 1..GEM_NORMAL_COUNT（=5）。
                   不能用 GEM_KIND_NUM-1：枚举加入特殊宝石后那是 8，会随机补出十字/横/竖。 */
                b->grid[r][c] = (gem_t)(value % GEM_NORMAL_COUNT + 1);
                ++count;
            }
        }
    }
    return count;
}

/* 检查一个位置参与的三连。dr、dc 是每走一格的行、列变化量。
   横向传 (0,1)，纵向传 (1,0)。从中心向两边各看至多两格。 */
static int line_three(const board_t *b, cell_t p, int dr, int dc)
{
    gem_t x = b->grid[p.r][p.c];
    int count = 1;  /* 先算上中心格 */
    for (int side = -1; side <= 1; side += 2) {
        for (int step = 1; step <= 2; ++step) {
            int r = p.r + side * step * dr;
            int c = p.c + side * step * dc;
            if (!board_in_bounds(r, c) || b->grid[r][c] != x) break;
            ++count;
        }
    }
    return count >= 3;
}

static int in_triple(const board_t *b, cell_t p)
{
    return line_three(b, p, 0, 1) || line_three(b, p, 1, 0);
}

/* 拿副本试走。只有两个格子变了，新三连必定经过其中之一。 */
static int try_pair(board_t *copy, cell_t a, cell_t b)
{
    if (copy->grid[a.r][a.c] == copy->grid[b.r][b.c]) return 0;
    board_swap(copy, a, b);
    int ok = in_triple(copy, a) || in_triple(copy, b);
    board_swap(copy, a, b);  /* 复原，下一对仍从原局面开始试 */
    return ok;
}

/* 正在下落、有空格或还有三连时，先让回合模块处理完。 */
static int ready(const board_t *b)
{
    if (!board_values_valid(b)) return 0;
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            if (b->grid[r][c] == GEM_EMPTY ||
                (b->grid[r][c] < GEM_CROSS && in_triple(b, (cell_t){r,c})))
                return 0;
    return 1;
}

/* 特效作为通配符的匹配规则由 B 维护。这里只读真实类型，
   不触发消除，也不把普通炸弹误当作可以交换激活的彩虹。 */
static int special_move(const board_t *b)
{
    cell_t a, z;
    match_result_t result;
    match_scan(b, &result);
    if (result.cells.count) return 0; /* 还有待处理的消除 */
    if (match_find_hint(b, &a, &z)) return 1;
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            if (b->grid[r][c] != GEM_CROSS ||
                match_fx_kind((cell_t){r,c}) != FX_RAINBOW) continue;
            /* 彩虹只有与普通邻居交换才算这里的有效提示。 */
            if ((r > 0 && b->grid[r-1][c] < GEM_CROSS) ||
                (c > 0 && b->grid[r][c-1] < GEM_CROSS) ||
                (r+1 < BOARD_ROWS && b->grid[r+1][c] < GEM_CROSS) ||
                (c+1 < BOARD_COLS && b->grid[r][c+1] < GEM_CROSS)) return 1;
        }
    }
    return 0;
}

int board_has_move(const board_t *b)
{
    if (!ready(b)) return 0;
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            if (b->grid[r][c] >= GEM_CROSS) return special_move(b);

    board_t copy = *b; /* 整个结构体复制一次，原盘只读 */
    for (int r = 0; r < BOARD_ROWS; ++r) {
        for (int c = 0; c < BOARD_COLS; ++c) {
            cell_t here = {r,c};
            /* 左右交换是同一对，上下也一样，只试右、下就不会重复。 */
            if (c+1 < BOARD_COLS && try_pair(&copy, here, (cell_t){r,c+1})) return 1;
            if (r+1 < BOARD_ROWS && try_pair(&copy, here, (cell_t){r+1,c})) return 1;
        }
    }
    return 0;
}

void board_shuffle(board_t *b, unsigned *seed)
{
    if (!seed || !ready(b) || board_has_move(b)) return;

    match_result_t scan;
    match_scan(b, &scan);
    if (scan.cells.count) return; /* 包括通配符形成的待消除段 */

    /* 每次随机交换两格。保留没有三连的变化，直到出现可行交换。
       直接交换原有宝石，不会改变各种颜色的数量。 */
    for (int i = 0; i < 256; ++i) {
        int a = (next_random(seed) >> 16) % (BOARD_ROWS * BOARD_COLS);
        int z = (next_random(seed) >> 16) % (BOARD_ROWS * BOARD_COLS);
        /* 编号除以列数得到行号，余数就是列号，例如 19 对应 (2,3)。 */
        cell_t p = {a / BOARD_COLS, a % BOARD_COLS};
        cell_t q = {z / BOARD_COLS, z % BOARD_COLS};
        /* 特效表按坐标记录，重排时固定特效位置，只换普通宝石。 */
        if (b->grid[p.r][p.c] >= GEM_CROSS || b->grid[q.r][q.c] >= GEM_CROSS)
            continue;
        board_swap(b, p, q);
        match_scan(b, &scan);
        if (scan.cells.count) {
            board_swap(b, p, q);
        } else if (board_has_move(b)) {
            return;
        }
    }
    /* 防止一直随机重试。极端情况下重建棋盘，颜色数量可能变化。
       首行 R G R，下一行中间 R，上下交换中间两颗即可得到 R R R。 */
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            b->grid[r][c] = (gem_t)((r+c) % GEM_NORMAL_COUNT + 1);
    b->grid[0][2] = GEM_R;
    b->grid[1][1] = GEM_R;
}
