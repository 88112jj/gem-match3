#include <string.h>
#include "controller.h"

/* 撤销栈：快照式。
   栈满时把最旧的一层挤掉（memmove 整体前移一格），
   保证“最近一步”永远能撤。 */

void undo_init(undo_stack_t *u)
{
    u->sp = 0;
}

int undo_push(undo_stack_t *u, const game_t *g)
{
    if (u->sp == UNDO_DEPTH) {
        /* 挤掉最旧的一层 */
        memmove(&u->snap[0],      &u->snap[1],      sizeof(board_t) * (UNDO_DEPTH - 1));
        memmove(&u->score[0],     &u->score[1],     sizeof(int) * (UNDO_DEPTH - 1));
        memmove(&u->moves[0],     &u->moves[1],     sizeof(int) * (UNDO_DEPTH - 1));
        memmove(&u->collected[0], &u->collected[1], sizeof(int) * (UNDO_DEPTH - 1));
        memmove(&u->seed[0],      &u->seed[1],      sizeof(unsigned) * (UNDO_DEPTH - 1));
        memmove(&u->fx[0],        &u->fx[1],        sizeof(u->fx[0]) * (UNDO_DEPTH - 1));
        u->sp = UNDO_DEPTH - 1;
    }
    u->snap[u->sp]      = g->b;          /* 结构体整体赋值 = memcpy 整盘 */
    u->score[u->sp]     = g->score;
    u->moves[u->sp]     = g->moves_left;
    u->collected[u->sp] = g->collected;
    u->seed[u->sp]      = g->seed;       /* 随机状态也是游戏状态的一部分 */
    match_fx_snapshot_codes(&g->b, u->fx[u->sp]); /* 特效种类/原底色也属于棋盘状态 */
    u->sp++;
    return 1;
}

int undo_pop(undo_stack_t *u, game_t *g)
{
    if (u->sp == 0) return 0;
    u->sp--;
    g->b         = u->snap[u->sp];
    g->score     = u->score[u->sp];
    g->moves_left = u->moves[u->sp];
    g->collected = u->collected[u->sp];
    g->seed      = u->seed[u->sp];
    {
        /* 把紧凑快照还原成 B 的 match_fx_entry_t 表，整张恢复。
           特殊宝石互换后如果只恢复 grid，旁路表会错位。 */
        match_fx_entry_t fx[BOARD_ROWS][BOARD_COLS];
        for (int r = 0; r < BOARD_ROWS; ++r)
            for (int c = 0; c < BOARD_COLS; ++c) {
                unsigned char code = u->fx[u->sp][r * BOARD_COLS + c];
                fx[r][c].kind  = (int)(code >> 4);
                fx[r][c].color = (gem_t)(code & 15);
            }
        if (!match_fx_restore(&g->b, fx))
            match_fx_restore_legacy(&g->b);   /* 理论上不会走到：快照和棋盘同源 */
    }
    return 1;
}
