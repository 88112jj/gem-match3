#ifndef SAVE_H
#define SAVE_H
#include "board.h"

#include "meta.h"  /* 全组共用同一个 profile_t，不重复定义玩家档案。 */

#define PROFILE_SAVE_PATH "gem_profile.dat"
#define BOARD_SAVE_PATH   "gem_board.dat"

/* 返回 1 表示成功，0 表示失败。读失败时调用者原来的数据不变。
   棋盘快照和长期进度分文件保存，不能覆盖 controller 的文本存档。 */
int board_save(const board_t *b, const char *path);
int board_load(board_t *b, const char *path);
int profile_save(const profile_t *p, const char *path);
int profile_load(profile_t *p, const char *path);
#endif
