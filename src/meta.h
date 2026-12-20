#ifndef META_H
#define META_H

/* ============================================================
   meta.h —— 拓展模块：评级（小红果）+ 商店购买规则（C 负责）
   ------------------------------------------------------------
   这一层不碰棋盘、不碰界面，只做“规则与数据”：
     · 每关进度 level_progress_t：是否解锁 + 历史最好星数
     · 玩家档案 profile_t：各关进度 + 小红果 + 持有道具数
       （由 A 的 save 模块负责写到文件里）
     · 评级：meta_rate(剩余步数, 总步数) → 1/2/3 星
     · 奖励：星数就是小红果数（meta_reward）
     · 商店规则由 shop.h / shop.c 提供（SHOP_ITEMS 与 shop_* 接口）
   ============================================================ */

#define MAX_LEVELS      10
#define META_MAX_STARS  3
#define SHOP_ITEM_KINDS 3

/* 每关的进度 */
typedef struct {
    int unlocked;      /* 1 = 已解锁，0 = 锁定（解锁时机由 B 的关卡图决定） */
    int best_stars;    /* 历史最好：0 = 未通关，1..3 = 星数 */
} level_progress_t;

/* 玩家档案 */
typedef struct {
    level_progress_t levels[MAX_LEVELS];
    int berries;                     /* 持有小红果 */
    int items[SHOP_ITEM_KINDS];      /* 持有道具数量，下标 = 商品 id */
} profile_t;

/* ---- 评级：过关时按剩余步数给 1~3 星 ---- */
int meta_rate(int moves_left, int moves_total);

/* ---- 奖励：星数 → 小红果数（1:1） ---- */
int meta_reward(int stars);

/* ---- 小红果入账，返回新的余额；负数/空指针不生效 ---- */
int meta_add_berries(profile_t *p, int n);

/* ---- 初始化档案：全零，第 1 关解锁 ---- */
void meta_profile_init(profile_t *p);

/* ---- 通关结算：记录最好星数 + 发小红果，返回本次发的果数（0=参数非法） ---- */
int meta_finish_level(profile_t *p, int level, int stars);

#endif
