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
        int ids_ok = 1;
        CHECK(levelmap_count() == 10, "当前有 10 个关卡节点");
        CHECK(levelmap_init(0, LEVELMAP_MAX_NODES) == 0, "空目标返回 0");
        CHECK(levelmap_init(nodes, 9) == 0, "容量不足返回 0");
        CHECK(levelmap_init(nodes, LEVELMAP_MAX_NODES) == 10, "正常初始化返回 10");
        for (int i = 0; i < 10; ++i) {
            if (nodes[i].id != i) ids_ok = 0;
        }
        CHECK(ids_ok, "节点 id 为 0..9 且连续");
        CHECK(strstr(nodes[0].name, "第一关") != 0, "首节点名可读");
        CHECK(strstr(nodes[9].name, "第十关") != 0, "末节点名可读");
        CHECK(nodes[0].next[0] == 1 && nodes[0].next[1] == 2,
              "第 1 关后继是第 2、3 关");
        CHECK(nodes[1].next[0] == 4 && nodes[1].next[1] == -1,
              "第 2 关后继是第 5 关");
        CHECK(nodes[2].next[0] == 3 && nodes[2].next[1] == 6,
              "第 3 关后继是第 4、7 关");
        CHECK(nodes[3].next[0] == 4 && nodes[3].next[1] == 5,
              "第 4 关后继是第 5、6 关");
        CHECK(nodes[4].next[0] == 5 && nodes[4].next[1] == -1,
              "第 5 关后继是第 6 关");
        CHECK(nodes[5].next[0] == 9 && nodes[5].next[1] == -1,
              "第 6 关后继是第 10 关");
        CHECK(nodes[6].next[0] == 8 && nodes[6].next[1] == -1,
              "第 7 关后继是第 9 关");
        CHECK(nodes[7].next[0] == 5 && nodes[7].next[1] == -1,
              "第 8 关后继是第 6 关");
        CHECK(nodes[8].next[0] == 7 && nodes[8].next[1] == -1,
              "第 9 关后继是第 8 关");
        CHECK(nodes[9].next[0] == -1 && nodes[9].next[1] == -1,
              "最后一关没有后继");
        CHECK(strcmp(levelmap_name(0), "第一关 · 入门") == 0, "按 id 查首关名字");
        CHECK(strcmp(levelmap_name(9), "第十关 · 终关") == 0, "按 id 查末关名字");
        CHECK(strcmp(levelmap_name(99), "") == 0, "非法 id 返回空名字");
        CHECK(levelmap_next(0, 0) == 1 && levelmap_next(0, 1) == 2,
              "按 id 查后继");
        CHECK(levelmap_next(0, 2) == -1 && levelmap_next(99, 0) == -1,
              "非法查询返回 -1");
    }

    printf("== 2. 初始解锁状态 ========\n");
    {
        profile_t p;
        int rest_locked = 1;
        meta_profile_init(&p);
        CHECK(p.levels[0].unlocked == 1, "第 1 关初始解锁");
        for (int i = 1; i < 10; ++i) {
            if (p.levels[i].unlocked) rest_locked = 0;
        }
        CHECK(rest_locked, "第 2~10 关初始锁定");
    }

    printf("== 3. 通关各关解锁后继 ========\n");
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, 0) == 2, "通关第 1 关新解锁 2 关");
        CHECK(p.levels[1].unlocked == 1 && p.levels[2].unlocked == 1,
              "第 2、3 关已解锁");
    }
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, 2) == 2, "通关第 3 关新解锁 2 关");
        CHECK(p.levels[3].unlocked == 1 && p.levels[6].unlocked == 1,
              "第 4、7 关已解锁");
    }
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, 3) == 2, "通关第 4 关新解锁 2 关");
        CHECK(p.levels[4].unlocked == 1 && p.levels[5].unlocked == 1,
              "第 5、6 关已解锁");
    }
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, 4) == 1, "通关第 5 关新解锁 1 关");
        CHECK(p.levels[5].unlocked == 1, "第 6 关已解锁");
    }
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, 5) == 1, "通关第 6 关新解锁 1 关");
        CHECK(p.levels[9].unlocked == 1, "第 10 关已解锁");
    }
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, 6) == 1, "通关第 7 关新解锁 1 关");
        CHECK(p.levels[8].unlocked == 1, "第 9 关已解锁");
    }
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, 7) == 1, "通关第 8 关新解锁 1 关");
        CHECK(p.levels[5].unlocked == 1, "第 6 关已解锁");
    }
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, 8) == 1, "通关第 9 关新解锁 1 关");
        CHECK(p.levels[7].unlocked == 1, "第 8 关已解锁");
    }
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, 9) == 0, "通关第 10 关无后继可解锁");
    }

    printf("== 4. 重复通关不重复解锁 ========\n");
    {
        profile_t p;
        meta_profile_init(&p);
        levelmap_on_clear(&p, 0);
        CHECK(levelmap_on_clear(&p, 0) == 0, "重复通关返回 0");
        CHECK(p.levels[1].unlocked == 1 && p.levels[2].unlocked == 1,
              "已解锁状态保持不变");
    }

    printf("== 5. 非法参数不动数据 ========\n");
    {
        profile_t p;
        int rest_locked = 1;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(0, 0) == 0, "空 profile 返回 0");
        CHECK(levelmap_on_clear(&p, -1) == 0, "负关卡返回 0");
        CHECK(levelmap_on_clear(&p, 10) == 0, "不存在的节点 id=10 返回 0");
        CHECK(levelmap_on_clear(&p, 99) == 0, "越界关卡返回 0");
        for (int i = 1; i < 10; ++i) {
            if (p.levels[i].unlocked) rest_locked = 0;
        }
        CHECK(rest_locked, "非法调用不改变解锁状态");
    }

    printf("== 6. 不碰星数与小红果 ========\n");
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
