#include <stdio.h>
#include <string.h>
#include "src/meta.h"
#include "src/shop.h"
#include "src/controller.h"

static int fails = 0;

#define CHECK(cond, msg) do {                         \
    if (cond) printf("  PASS  %s\n", msg);             \
    else { printf("  FAIL  %s\n", msg); fails++; }     \
} while (0)

static void quiet_board(board_t *b)
{
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            b->grid[r][c] = (gem_t)((r + 2 * c) % 5 + 1);
}

/* 摆一个第 0 行 RRR 的盘：交换 (0,1)<->(1,1) 生效 */
static void crafted_board(board_t *b)
{
    quiet_board(b);
    b->grid[0][0] = GEM_R;
    b->grid[0][2] = GEM_R;
    b->grid[0][1] = GEM_G;
    b->grid[1][1] = GEM_R;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    printf("== 1. 评级 meta_rate ======================\n");
    {
        CHECK(meta_rate(10, 20) == 3, "20 步用 10 步（剩 50%）→ 3 星");
        CHECK(meta_rate(9, 20) == 2,  "剩 45% → 2 星");
        CHECK(meta_rate(5, 20) == 2,  "剩 25% → 2 星");
        CHECK(meta_rate(4, 20) == 1,  "剩 20% → 1 星");
        CHECK(meta_rate(0, 20) == 1,  "压线过关（剩 0 步）→ 1 星");
        CHECK(meta_rate(-3, 20) == 1, "异常负剩余步数 → 1 星");
        CHECK(meta_rate(30, 20) == 3, "剩余超过总数 → 封顶 3 星");
        CHECK(meta_rate(0, 0) == 1,   "总步数非法 → 保守 1 星");
        CHECK(meta_rate(13, 25) == 3, "25 步剩 13 → 3 星（13*100 >= 25*50）");
        CHECK(meta_rate(7, 25) == 2,  "25 步剩 7 → 2 星");
    }

    printf("== 2. 奖励 meta_reward（星 = 小红果）=====\n");
    {
        CHECK(meta_reward(1) == 1 && meta_reward(2) == 2 && meta_reward(3) == 3, "1/2/3 星 → 1/2/3 颗果");
        CHECK(meta_reward(0) == 0, "0 星不发果");
        CHECK(meta_reward(99) == 3, "星数封顶 3");
    }

    printf("== 3. 档案初始化 meta_profile_init =========\n");
    {
        profile_t p;
        memset(&p, 0x5A, sizeof p);           /* 先弄脏，看 init 有没有清干净 */
        meta_profile_init(&p);
        CHECK(p.levels[0].unlocked == 1, "第 1 关默认解锁");
        CHECK(p.levels[1].unlocked == 0, "第 2 关默认锁定");
        CHECK(p.berries == 0, "小红果从 0 开始");
        CHECK(p.items[0] == 0 && p.items[1] == 0 && p.items[2] == 0, "道具从 0 开始");
        CHECK(p.levels[0].best_stars == 0, "星数记录从 0 开始");
    }

    printf("== 4. 通关发果 meta_finish_level ===========\n");
    {
        profile_t p; meta_profile_init(&p);
        int got = meta_finish_level(&p, 0, 2);
        CHECK(got == 2, "2 星 → 发 2 颗小红果");
        CHECK(p.berries == 2, "余额 = 2");
        CHECK(p.levels[0].best_stars == 2, "记录最好成绩 2 星");

        got = meta_finish_level(&p, 0, 1);
        CHECK(got == 1 && p.berries == 3, "再打一次拿 1 星：也发 1 果（可刷但不影响）");
        CHECK(p.levels[0].best_stars == 2, "best_stars 取较大值，不会被 1 星覆盖");

        got = meta_finish_level(&p, 0, 3);
        CHECK(got == 3 && p.levels[0].best_stars == 3, "3 星：更新最好成绩");
        CHECK(p.berries == 6, "余额 = 3 + 3");

        CHECK(meta_finish_level(&p, -1, 2) == 0 && p.berries == 6, "非法关卡不发果");
        CHECK(meta_finish_level(&p, MAX_LEVELS, 2) == 0, "越界关卡不发果");
        CHECK(meta_finish_level(&p, 1, 0) == 0 && p.berries == 6, "0 星（未过关）不发果");
        CHECK(meta_finish_level(0, 0, 3) == 0, "空指针安全");
    }

    printf("== 5. 小红果入账 meta_add_berries ==========\n");
    {
        profile_t p; meta_profile_init(&p);
        CHECK(meta_add_berries(&p, 5) == 5, "加 5 果 → 余额 5");
        CHECK(meta_add_berries(&p, -2) == 5, "负数不扣果（忽略）");
        CHECK(meta_add_berries(0, 3) == 0, "空指针安全");
    }

    printf("== 6. 商店：价格与能否购买 ================\n");
    {
        profile_t p; meta_profile_init(&p);
        CHECK(shop_price(0) == 1 && shop_price(1) == 3 && shop_price(2) == 2, "三种商品价格：1 / 3 / 2");
        CHECK(shop_price(-1) == -1 && shop_price(99) == -1, "非法商品 id → -1");
        CHECK(shop_can_buy(&p, 0) == 0, "果为 0 时买不起任何东西");
        p.berries = 1;
        CHECK(shop_can_buy(&p, 0) == 1, "1 果：买得起提示券（1 果）");
        CHECK(shop_can_buy(&p, 1) == 0, "1 果：买不起锤子（3 果）");
        CHECK(shop_can_buy(&p, 99) == 0, "非法商品 id 不能买");
        CHECK(shop_can_buy(0, 0) == 0, "空指针安全");
    }

    printf("== 7. 商店：购买 / 使用 ====================\n");
    {
        profile_t p; meta_profile_init(&p);
        p.berries = 5;
        CHECK(shop_buy(&p, 1) == 1, "5 果买锤子（3 果）成功");
        CHECK(p.berries == 2 && p.items[1] == 1, "余额 2、锤子数 1");
        CHECK(shop_buy(&p, 1) == 0, "余额 2 再买锤子（3 果）→ 失败");
        CHECK(p.berries == 2 && p.items[1] == 1, "失败时不扣果、不加道具");
        CHECK(shop_buy(&p, 0) == 1 && p.berries == 1 && p.items[0] == 1, "再买提示券（1 果）成功，余额 1");
        CHECK(shop_buy(&p, 99) == 0, "非法商品 id 购买失败");
        CHECK(shop_buy(0, 0) == 0, "空指针购买安全");

        CHECK(shop_use_item(&p, 1) == 1, "用掉一个锤子成功");
        CHECK(p.items[1] == 0, "锤子数量 1 → 0");
        CHECK(shop_use_item(&p, 1) == 0, "锤子为 0 时再用失败");
        CHECK(shop_use_item(&p, 5) == 0, "非法道具 id 使用失败");
    }

    printf("== 8. controller_result：把本局结果交给结算 ===\n");
    {
        board_t init; crafted_board(&init);
        game_t g; game_new_with_board(&g, 0, 7u, &init);
        cell_t a = {0, 1}, b = {1, 1};
        turn_result_t tr;
        controller_attempt_swap(&g, a, b, &tr);

        level_result_t r;
        memset(&r, 0x5A, sizeof r);
        controller_result(&g, &r);
        CHECK(r.level == 0, "关卡号 = 0");
        CHECK(r.moves_left == 19 && r.moves_total == 20, "剩余 19 / 总步数 20");
        CHECK(r.score == g.score && r.score > 0, "得分与 game_t 一致");
        CHECK(r.win == 0, "未达标：win = 0");

        g.score = 800;
        controller_result(&g, &r);
        CHECK(r.win == 1, "达到目标分 800：win = 1");

        int stars = meta_rate(r.moves_left, r.moves_total);   /* 19/20 → 3 星 */
        CHECK(stars == 3, "剩 19/20 步 → 3 星");
        profile_t p; meta_profile_init(&p);
        int got = meta_finish_level(&p, r.level, stars);
        CHECK(got == 3 && p.levels[0].best_stars == 3, "结算：记 3 星 + 发 3 颗小红果");
        CHECK(shop_buy(&p, 1) == 1 && p.items[1] == 1 && p.berries == 0, "3 颗果正好买一把锤子");
    }

    printf("== 9. controller_result：收集类关卡 ========\n");
    {
        game_t g; game_new(&g, 2, 123u);            /* 10 关表里第 3 关是收集类 */
        level_result_t r;
        controller_result(&g, &r);
        CHECK(r.level == 2 && r.moves_total == 20, "第 3 关（收集）：总步数 20");
        CHECK(r.win == 0, "初始未达标");
        g.collected = g.target_count;               /* 收集满 */
        controller_result(&g, &r);
        CHECK(r.win == 1 && r.collected == r.target_count, "收集满 → win = 1");
        controller_result(0, &r);                   /* 空指针：直接返回，不崩 */
        controller_result(&g, 0);
        CHECK(1, "空指针不崩（调用被忽略）");
    }

    printf("\n%s（失败 %d 项）\n", fails ? ">>> 有用例失败" : ">>> 全部通过", fails);
    return fails != 0;
}
