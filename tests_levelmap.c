#include <stdio.h>
#include <string.h>
#include "src/levelmap.h"

static int fails = 0;

#define CHECK(cond, msg) do {                         \
    if (cond) printf("  PASS  %s\n", msg);             \
    else { printf("  FAIL  %s\n", msg); ++fails; }     \
} while (0)

int main(void)
{
    printf("== 1. 节点表 ========\n");
    {
        level_node_t nodes[LEVELMAP_MAX_NODES];
        CHECK(levelmap_count() == 3, "当前有 3 个关卡节点");
        CHECK(levelmap_init(0, LEVELMAP_MAX_NODES) == 0, "空目标返回 0");
        CHECK(levelmap_init(nodes, 2) == 0, "容量不足返回 0");
        CHECK(levelmap_init(nodes, LEVELMAP_MAX_NODES) == 3, "正常初始化返回 3");
        CHECK(nodes[0].id == 0 && nodes[1].id == 1 && nodes[2].id == 2,
              "节点 id 连续");
        CHECK(strstr(nodes[0].name, "第一关") != 0, "节点名可读");
        CHECK(nodes[0].next[0] == 1 && nodes[0].next[1] == -1,
              "第 1 关后继是第 2 关");
        CHECK(nodes[2].next[0] == -1 && nodes[2].next[1] == -1,
              "最后一关没有后继");
        CHECK(strcmp(levelmap_name(0), "第一关 · 入门") == 0, "按 id 查名字");
        CHECK(strcmp(levelmap_name(99), "") == 0, "非法 id 返回空名字");
        CHECK(levelmap_next(0, 0) == 1 && levelmap_next(0, 1) == -1,
              "按 id 查后继");
        CHECK(levelmap_next(0, 2) == -1 && levelmap_next(99, 0) == -1,
              "非法查询返回 -1");
    }

    printf("== 2. 初始解锁状态 ========\n");
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(p.levels[0].unlocked == 1, "第 1 关初始解锁");
        CHECK(p.levels[1].unlocked == 0 && p.levels[2].unlocked == 0,
              "后续关卡初始锁定");
    }

    printf("== 3. 通关第 1 关解锁第 2 关 ========\n");
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, 0) == 1, "新解锁 1 关");
        CHECK(p.levels[1].unlocked == 1, "第 2 关已解锁");
        CHECK(p.levels[2].unlocked == 0, "第 3 关仍锁定");
    }

    printf("== 4. 通关第 2 关解锁第 3 关 ========\n");
    {
        profile_t p;
        meta_profile_init(&p);
        levelmap_on_clear(&p, 0);
        CHECK(levelmap_on_clear(&p, 1) == 1, "新解锁 1 关");
        CHECK(p.levels[2].unlocked == 1, "第 3 关已解锁");
    }

    printf("== 5. 重复通关不重复解锁 ========\n");
    {
        profile_t p;
        meta_profile_init(&p);
        levelmap_on_clear(&p, 0);
        CHECK(levelmap_on_clear(&p, 0) == 0, "重复通关返回 0");
        CHECK(p.levels[1].unlocked == 1, "已解锁状态保持不变");
    }

    printf("== 6. 非法参数不动数据 ========\n");
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(0, 0) == 0, "空 profile 返回 0");
        CHECK(levelmap_on_clear(&p, -1) == 0, "负关卡返回 0");
        CHECK(levelmap_on_clear(&p, 3) == 0, "不存在的节点返回 0");
        CHECK(levelmap_on_clear(&p, 99) == 0, "越界关卡返回 0");
        CHECK(p.levels[1].unlocked == 0 && p.levels[2].unlocked == 0,
              "非法调用不改变解锁状态");
    }

    printf("== 7. 不碰星数与小红果 ========\n");
    {
        profile_t p;
        meta_profile_init(&p);
        meta_finish_level(&p, 0, 2);
        {
            int berries = p.berries;
            int stars = p.levels[0].best_stars;
            levelmap_on_clear(&p, 0);
            CHECK(p.berries == berries, "解锁不改小红果");
            CHECK(p.levels[0].best_stars == stars, "解锁不改历史星数");
        }
    }

    printf("\n%s（失败 %d 项）\n", fails ? ">>> 有用例失败" : ">>> 全部通过", fails);
    return fails ? 1 : 0;
}
