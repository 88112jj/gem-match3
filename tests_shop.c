/* ============================================================
   tests_shop.c —— D 模块商店规则的单测
   只链接 src/shop.c，不依赖棋盘和控制器，也不需要 meta.c。
   编译运行：build_shop.bat
   ============================================================ */
#include <stdio.h>
#include <string.h>
#include "src/shop.h"

static int fails = 0;

#define CHECK(cond, msg) do {                         \
    if (cond) printf("  PASS  %s\n", msg);            \
    else { printf("  FAIL  %s\n", msg); fails++; }    \
} while (0)

static void empty_profile(profile_t *p)
{
    memset(p, 0, sizeof *p);
}

int main(void)
{
    profile_t p, before;
    int i;

    setvbuf(stdout, NULL, _IONBF, 0);

    printf("== 1. 商品表与 shop_price ====================\n");
    CHECK(SHOP_ITEM_KINDS == 3, "商品种类数 = 3");
    CHECK(strcmp(SHOP_ITEMS[0].name, "提示券") == 0 && SHOP_ITEMS[0].price == 1,
          "0 号商品：提示券，1 果");
    CHECK(strcmp(SHOP_ITEMS[1].name, "锤子") == 0 && SHOP_ITEMS[1].price == 3,
          "1 号商品：锤子，3 果");
    CHECK(strcmp(SHOP_ITEMS[2].name, "洗牌券") == 0 && SHOP_ITEMS[2].price == 2,
          "2 号商品：洗牌券，2 果");
    CHECK(SHOP_ITEMS[0].id == 0 && SHOP_ITEMS[1].id == 1 && SHOP_ITEMS[2].id == 2,
          "表项 id 与数组下标一一对应");
    for (i = 0; i < SHOP_ITEM_KINDS; ++i)
        CHECK(shop_price(i) == SHOP_ITEMS[i].price, "shop_price(i) 与静态表价格一致");
    CHECK(shop_price(-1) == -1 && shop_price(-99) == -1, "负 id 返回 -1");
    CHECK(shop_price(SHOP_ITEM_KINDS) == -1 && shop_price(99) == -1,
          "越界 id 返回 -1");

    printf("== 2. shop_can_buy ============================\n");
    empty_profile(&p);
    CHECK(shop_can_buy(NULL, 0) == 0, "空档案不能购买");
    CHECK(shop_can_buy(&p, 0) == 0 && shop_can_buy(&p, 1) == 0 &&
          shop_can_buy(&p, 2) == 0, "0 果买不起任何商品");
    p.berries = 1;
    CHECK(shop_can_buy(&p, 0) == 1 && shop_can_buy(&p, 1) == 0 &&
          shop_can_buy(&p, 2) == 0, "1 果只买得起提示券");
    p.berries = 2;
    CHECK(shop_can_buy(&p, 0) == 1 && shop_can_buy(&p, 1) == 0 &&
          shop_can_buy(&p, 2) == 1, "2 果买得起提示券和洗牌券，买不起锤子");
    p.berries = 3;
    CHECK(shop_can_buy(&p, 0) == 1 && shop_can_buy(&p, 1) == 1 &&
          shop_can_buy(&p, 2) == 1, "3 果三种商品都买得起");
    p.berries = 999;
    CHECK(shop_can_buy(&p, -1) == 0 && shop_can_buy(&p, SHOP_ITEM_KINDS) == 0 &&
          shop_can_buy(&p, 99) == 0, "余额再多，非法 id 也不能买");

    printf("== 3. shop_buy：成功时扣果、库存 +1 ===========\n");
    empty_profile(&p); p.berries = 5;
    CHECK(shop_buy(&p, 0) == 1 && p.berries == 4 && p.items[0] == 1 &&
          p.items[1] == 0 && p.items[2] == 0, "买提示券：5→4 果，items[0] 0→1");
    empty_profile(&p); p.berries = 5;
    CHECK(shop_buy(&p, 1) == 1 && p.berries == 2 && p.items[1] == 1 &&
          p.items[0] == 0 && p.items[2] == 0, "买锤子：5→2 果，items[1] 0→1");
    empty_profile(&p); p.berries = 5;
    CHECK(shop_buy(&p, 2) == 1 && p.berries == 3 && p.items[2] == 1 &&
          p.items[0] == 0 && p.items[1] == 0, "买洗牌券：5→3 果，items[2] 0→1");
    empty_profile(&p); p.berries = 1;
    CHECK(shop_buy(&p, 0) == 1 && p.berries == 0 && p.items[0] == 1,
          "余额刚好等于价格：可以买，余额变 0");
    empty_profile(&p); p.berries = 5;
    CHECK(shop_buy(&p, 0) == 1 && shop_buy(&p, 0) == 1 &&
          p.berries == 3 && p.items[0] == 2, "同一商品可以连续购买，库存累加");

    printf("== 4. shop_buy：失败时不能改任何数据 ===========\n");
    empty_profile(&p); p.berries = 2; p.items[0] = 7;
    before = p;
    CHECK(shop_buy(&p, 1) == 0, "2 果买 3 果的锤子失败");
    CHECK(memcmp(&p, &before, sizeof p) == 0, "余额不足：整个档案不变");
    empty_profile(&p); p.berries = 0; p.items[2] = 4;
    before = p;
    CHECK(shop_buy(&p, 2) == 0 && memcmp(&p, &before, sizeof p) == 0,
          "0 果买洗牌券失败且不改数据");
    empty_profile(&p); p.berries = 99; p.items[0] = 3; p.items[1] = 2; p.items[2] = 1;
    before = p;
    CHECK(shop_buy(&p, -1) == 0 && shop_buy(&p, SHOP_ITEM_KINDS) == 0 &&
          shop_buy(&p, 99) == 0, "非法 id 购买返回 0");
    CHECK(memcmp(&p, &before, sizeof p) == 0, "非法 id：余额和三种库存都不变");
    CHECK(shop_buy(NULL, 0) == 0, "空档案购买返回 0");

    printf("== 5. shop_use_item ============================\n");
    empty_profile(&p); p.berries = 8;
    p.items[0] = 1; p.items[1] = 2; p.items[2] = 1;
    before = p;
    CHECK(shop_use_item(&p, 0) == 1 && p.items[0] == 0, "用提示券：库存 1→0");
    CHECK(shop_use_item(&p, 1) == 1 && p.items[1] == 1, "用锤子：库存 2→1");
    CHECK(shop_use_item(&p, 2) == 1 && p.items[2] == 0, "用洗牌券：库存 1→0");
    CHECK(p.berries == before.berries, "使用道具不改变小红果余额");
    before = p;
    CHECK(shop_use_item(&p, 0) == 0, "提示券为 0 时再用失败");
    CHECK(shop_use_item(&p, 2) == 0, "洗牌券为 0 时再用失败");
    CHECK(memcmp(&p, &before, sizeof p) == 0, "用完失败：整个档案不变");
    empty_profile(&p); p.items[0] = p.items[1] = p.items[2] = 5;
    before = p;
    CHECK(shop_use_item(&p, -1) == 0 && shop_use_item(&p, SHOP_ITEM_KINDS) == 0 &&
          shop_use_item(&p, 99) == 0, "非法 id 使用道具返回 0");
    CHECK(memcmp(&p, &before, sizeof p) == 0, "非法 id：任何库存都不减少");
    CHECK(shop_use_item(NULL, 0) == 0, "空档案使用道具返回 0");

    printf("\n%s（失败 %d 项）\n", fails ? ">>> 有用例失败" : ">>> 全部通过", fails);
    return fails != 0;
}
