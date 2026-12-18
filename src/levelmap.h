#ifndef LEVELMAP_H
#define LEVELMAP_H

/* ============================================================
   levelmap.h —— B 模块拓展：关卡图 + 解锁
   ------------------------------------------------------------
   只描述关卡之间的先后关系，不碰棋盘、积分和界面：
     · level_node_t：关卡节点（id / 名字 / 两个后继分支）
     · levelmap_init：把静态节点表拷给调用方，供地图页绘制
     · levelmap_on_clear：通关后解锁当前节点的后继关卡
   玩家进度 profile_t 由 C 的 meta.h 提供，解锁状态存在
   profile.levels[id].unlocked 中。
   ============================================================ */

#include "meta.h"   /* profile_t / MAX_LEVELS */

/* 当前实际开放的关卡数（与 controller.c 的 LEVELS 表一致） */
#define LEVELMAP_NODE_COUNT 10
/* 节点表缓冲上限，留到 MAX_LEVELS，方便后续扩关 */
#define LEVELMAP_MAX_NODES  MAX_LEVELS

typedef struct {
    int  id;            /* 关卡编号，0 表示第 1 关 */
    char name[32];      /* UTF-8 关卡名，D 模块负责显示 */
    int  next[2];       /* 后继关卡 id；-1 表示没有该分支 */
} level_node_t;

/* 返回节点数；out 为空或容量不足返回 0 */
int  levelmap_init(level_node_t out[], int cap);
/* 节点数量，方便 D 模块循环绘制地图 */
int  levelmap_count(void);
/* 查询关卡名；非法 id 返回空字符串 */
const char *levelmap_name(int id);
/* 查询第 branch 个后继；非法 id/branch 返回 -1 */
int  levelmap_next(int id, int branch);

/* 通关 cleared_level 后解锁它的后继关卡。
   返回本次新解锁的关卡数（0/1/2）；参数非法返回 0，且不修改 profile。 */
int  levelmap_on_clear(profile_t *profile, int cleared_level);

#endif
