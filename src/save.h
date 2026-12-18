#ifndef SAVE_H
#define SAVE_H
#include "board.h"

/* 数组按关卡/道具编号访问。这里是容量，实际开放数量由 B、C 决定。 */
#define PROFILE_LEVEL_CAP 32
#define PROFILE_ITEM_CAP 8
typedef struct {
    int unlocked[PROFILE_LEVEL_CAP]; /* 分支地图必须逐关记录，0 锁定，1 解锁 */
    int stars[PROFILE_LEVEL_CAP];    /* 0 未获星，1~3 表示最佳星数 */
    int fruit;                       /* 小红果余额 */
    int items[PROFILE_ITEM_CAP];     /* 每种道具的持有数 */
} profile_t;

/* 返回 1 表示成功，0 表示失败。读失败时调用者原来的数据不变。
   棋盘快照和长期进度分文件保存，不能覆盖 controller 的文本存档。 */
int board_save(const board_t *b, const char *path);
int board_load(board_t *b, const char *path);
int profile_save(const profile_t *p, const char *path);
int profile_load(profile_t *p, const char *path);
#endif
