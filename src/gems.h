#ifndef GEMS_H
#define GEMS_H

/* 枚举给整数起名字。EMPTY 是 0；普通宝石 1-5 依次是 R/G/Y/P/B；
   特殊宝石 6-8（CROSS/ROW/COL）。GEM_KIND_NUM = 9，是枚举范围终点，不是宝石。
   enum 不保证只占 1 字节，所以不能说整个棋盘一定只有 64 字节。 */
typedef enum {
    GEM_EMPTY = 0,
    GEM_R,
    GEM_G,
    GEM_Y,
    GEM_P,
    GEM_B,
    GEM_CROSS,
    GEM_ROW,
    GEM_COL,
    GEM_KIND_NUM
} gem_t;

/* 普通宝石的种类数（GEM_R..GEM_B 共 5 种）。
   随机补充只能从这里取值：如果写成 GEM_KIND_NUM-1 就会把特殊宝石也随机补进来。 */
#define GEM_NORMAL_COUNT 5

#endif
