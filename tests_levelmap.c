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
        int chain_ok = 1;
        CHECK(levelmap_count() == 10, "当前有 10 个关卡节点");
        CHECK(levelmap_init(0, LEVELMAP_MAX_NODES) == 0, "空目标返回 0");
        CHECK(levelmap_init(nodes, 9) == 0, "容量不足返回 0");
        CHECK(levelmap_init(nodes, LEVELMAP_MAX_NODES) == 10, "正常初始化返回 10");
        for (int i = 0; i < 10; ++i) {
            if (nodes[i].id != i) ids_ok = 0;
        }
        CHECK(ids_ok, "节点 id 为 0..9 且连续");
        for (int i = 0; i < 9; ++i) {
            if (nodes[i].next[0] != i + 1 || nodes[i].next[1] != -1) chain_ok = 0;
        }
        CHECK(chain_ok, "第 1~9 关线性指向下一关，第二分支为 -1");
        CHECK(nodes[9].next[0] == -1 && nodes[9].next[1] == -1,
              "最后一关没有后继");
        CHECK(strstr(nodes[0].name, "第一关") != 0, "首节点名可读");
        CHECK(strstr(nodes[9].name, "第十关") != 0, "末节点名可读");
        CHECK(strcmp(levelmap_name(0), "第一关 · 入门") == 0, "按 id 查首关名字");
        CHECK(strcmp(levelmap_name(9), "第十关 · 终关") == 0, "按 id 查末关名字");
        CHECK(strcmp(levelmap_name(99), "") == 0, "非法 id 返回空名字");
        CHECK(levelmap_next(0, 0) == 1 && levelmap_next(0, 1) == -1,
              "按 id 查后继");
        CHECK(levelmap_next(8, 0) == 9 && levelmap_next(9, 0) == -1,
              "链尾查询正确");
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

    printf("== 3. 逐关线性解锁 ========\n");
    for (int i = 0; i < 9; ++i) {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, i) == 1, "通关单次新解锁 1 关");
        CHECK(p.levels[i + 1].unlocked == 1, "后继关卡已解锁");
    }
    {
        profile_t p;
        meta_profile_init(&p);
        CHECK(levelmap_on_clear(&p, 9) == 0, "通关第 10 关无后继可解锁");
    }

    printf("== 4. 完整顺序链 ========\n");
    {
        profile_t p;
        int ok = 1;
        meta_profile_init(&p);
        for (int i = 0; i < 9; ++i) {
            levelmap_on_clear(&p, i);
        }
        for (int i = 0; i < 10; ++i) {
            if (!p.levels[i].unlocked) ok = 0;
        }
        CHECK(ok, "依次通关 1~9 后 10 关全部解锁");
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
