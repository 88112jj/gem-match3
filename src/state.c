#include "state.h"

static const char *const NAMES[ST_COUNT] = {
    "WAIT", "SWAP", "VALIDATE", "SCAN", "CLEAR", "FALL", "RESCAN", "SETTLE", "OVER"
};

const char *state_name(state_t s)
{
    if (s < 0 || s >= ST_COUNT) return "?";
    return NAMES[s];
}

/* 迁移表：allowed[from][to] = 1 表示合法。
   手写这张表的好处是“哪些状态能到哪些状态”一眼可读，也方便画进答辩 PPT。 */
static const unsigned char ALLOWED[ST_COUNT][ST_COUNT] = {
    /* from\to  WAIT SWAP VAL SCAN CLEAR FALL RESCAN SETTLE OVER */
    /* WAIT  */ { 0,  1,   0,  0,   0,   0,   0,    0,    0 },
    /* SWAP  */ { 0,  0,   1,  0,   0,   0,   0,    0,    0 },
    /* VALID */ { 1,  0,   0,  1,   0,   0,   0,    0,    0 },  /* 非法交换回 WAIT */
    /* SCAN  */ { 1,  0,   0,  0,   1,   0,   0,    1,    0 },  /* 无匹配回 WAIT；有匹配去 CLEAR */
    /* CLEAR */ { 0,  0,   0,  0,   0,   1,   0,    0,    0 },
    /* FALL  */ { 0,  0,   0,  0,   0,   0,   1,    0,    0 },
    /* RESCAN*/ { 0,  0,   0,  0,   1,   0,   0,    1,    0 },  /* 有新匹配→继续，否则结算 */
    /* SETTLE*/ { 1,  0,   0,  0,   0,   0,   0,    0,    1 },  /* 继续 / 结束 */
    /* OVER  */ { 1,  0,   0,  0,   0,   0,   0,    0,    0 }   /* 新开一局 */
};

int state_can_go(state_t from, state_t to)
{
    if (from < 0 || from >= ST_COUNT || to < 0 || to >= ST_COUNT) return 0;
    return ALLOWED[from][to] != 0;
}
