#include <string.h>
#include "meta.h"

/* ============================================================
   评级：剩的步数越多，说明解得越漂亮
     剩余步数 ≥ 总步数 50%  → 3 星（3 颗小红果）
     剩余步数 ≥ 总步数 25%  → 2 星
     其余（过关了，至少）     → 1 星
   全部用整数比较，避免浮点误差。
   ============================================================ */
int meta_rate(int moves_left, int moves_total)
{
    if (moves_total <= 0) return 1;        /* 数据异常：保守给 1 星 */
    if (moves_left < 0) moves_left = 0;
    if (moves_left > moves_total) moves_left = moves_total;
    if (moves_left * 100 >= moves_total * 50) return 3;
    if (moves_left * 100 >= moves_total * 25) return 2;
    return 1;
}

int meta_reward(int stars)
{
    if (stars <= 0) return 0;
    if (stars > META_MAX_STARS) stars = META_MAX_STARS;
    return stars;
}

int meta_add_berries(profile_t *p, int n)
{
    if (p == 0) return 0;
    if (n < 0) return p->berries;
    p->berries += n;
    return p->berries;
}

void meta_profile_init(profile_t *p)
{
    if (p == 0) return;
    memset(p, 0, sizeof *p);
    p->levels[0].unlocked = 1;             /* 第 1 关默认解锁 */
}

int meta_finish_level(profile_t *p, int level, int stars)
{
    if (p == 0 || level < 0 || level >= MAX_LEVELS) return 0;
    if (stars < 1) return 0;               /* 没过关不发奖 */
    if (stars > META_MAX_STARS) stars = META_MAX_STARS;

    if (stars > p->levels[level].best_stars)   /* 只记录更好的成绩 */
        p->levels[level].best_stars = stars;

    int reward = meta_reward(stars);
    meta_add_berries(p, reward);
    return reward;
}
