#ifndef GEMS_H
#define GEMS_H

/* 枚举给整数起名字。EMPTY是0，后面的五种宝石依次是1至5。
   GEM_KIND_NUM是6，用于表示枚举范围的终点，不是一种宝石。
   enum不保证只占1字节，所以不能说整个棋盘一定只有64字节。 */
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

#endif
