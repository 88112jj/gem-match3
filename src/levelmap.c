#include <string.h>
#include "levelmap.h"

/* ============================================================
   关卡图节点表
   当前 controller.c 只有 3 关，所以只开放 3 个节点。
   next[2] 是给后续分支关卡预留的：-1 表示没有该分支。
   第 1 关（id=0）的初始解锁由 meta_profile_init() 完成。
   ============================================================ */
static const level_node_t LEVEL_NODES[LEVELMAP_NODE_COUNT] = {
    { 0, "第一关 · 入门", { 1, -1 } },
    { 1, "第二关 · 收集", { 2, -1 } },
    { 2, "第三关 · 挑战", { -1, -1 } }
};

int levelmap_count(void)
{
    return LEVELMAP_NODE_COUNT;
}

int levelmap_init(level_node_t out[], int cap)
{
    if (out == 0 || cap < LEVELMAP_NODE_COUNT) return 0;
    memcpy(out, LEVEL_NODES, sizeof LEVEL_NODES);
    return LEVELMAP_NODE_COUNT;
}

const char *levelmap_name(int id)
{
    if (id < 0 || id >= LEVELMAP_NODE_COUNT) return "";
    return LEVEL_NODES[id].name;
}

int levelmap_next(int id, int branch)
{
    if (id < 0 || id >= LEVELMAP_NODE_COUNT) return -1;
    if (branch < 0 || branch >= 2) return -1;
    return LEVEL_NODES[id].next[branch];
}

int levelmap_on_clear(profile_t *profile, int cleared_level)
{
    int unlocked = 0;

    if (profile == 0) return 0;
    if (cleared_level < 0 || cleared_level >= LEVELMAP_NODE_COUNT) return 0;

    for (int b = 0; b < 2; ++b) {
        int next = LEVEL_NODES[cleared_level].next[b];
        if (next < 0 || next >= MAX_LEVELS) continue;
        if (profile->levels[next].unlocked) continue;   /* 已解锁不重复计数 */
        profile->levels[next].unlocked = 1;
        ++unlocked;
    }
    return unlocked;
}
