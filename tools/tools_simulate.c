#include <stdio.h>
#include "board.h"
#include "match.h"

/* 批量模拟 1000 局：随机找一个能消的交换，跑完整级联，统计平均轮数和得分 */
int main(void)
{
    unsigned seed = 20261204;
    int total_rounds = 0;
    int total_score = 0;
    int valid_games = 0;

    for (int game = 0; game < 1000; ++game) {
        board_t b;
        board_init_random(&b, &seed);        /* 调 A 的接口，开局保证无三连 */

        cell_t a, b2;
        if (!match_find_hint(&b, &a, &b2)) continue;   /* 无解跳过 */

        board_swap(&b, a, b2);               /* 执行提示的交换 */
        round_t rounds[MAX_CASCADE];
        int n = match_resolve(&b, &seed, rounds, MAX_CASCADE);

        total_rounds += n;
        for (int i = 0; i < n; ++i) total_score += rounds[i].score;
        valid_games++;
    }

    printf("模拟局数: %d\n", valid_games);
    printf("平均级联轮数: %.2f\n", (double)total_rounds / valid_games);
    printf("平均得分: %.2f\n", (double)total_score / valid_games);
    return 0;
}
