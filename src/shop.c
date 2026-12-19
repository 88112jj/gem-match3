#include "shop.h"

/* ============================================================
   静态查找表：下标 == item_id，查价格、扣果、库存加一都直接定位，
   不需要循环查找。界面也直接遍历这张表绘制，加商品只改这里。
   ============================================================ */
const shop_item_t SHOP_ITEMS[SHOP_ITEM_KINDS] = {
    { 0, "提示券", 1 },
    { 1, "锤子",   3 },
    { 2, "洗牌券", 2 }
};

int shop_price(int item_id)
{
    /* 先检查下标范围，非法 id 不访问数组。 */
    if (item_id < 0 || item_id >= SHOP_ITEM_KINDS) return -1;
    return SHOP_ITEMS[item_id].price;
}

int shop_can_buy(const profile_t *p, int item_id)
{
    int price;
    if (p == 0) return 0;
    price = shop_price(item_id);
    if (price < 0) return 0;
    return p->berries >= price;
}

int shop_buy(profile_t *p, int item_id)
{
    int price;
    if (p == 0) return 0;
    /* 先验证再修改：买不起或 id 非法时在两次写入之前就返回，不留下半笔交易。 */
    if (!shop_can_buy(p, item_id)) return 0;
    price = shop_price(item_id);
    p->berries -= price;
    p->items[item_id]++;
    return 1;
}

int shop_use_item(profile_t *p, int item_id)
{
    if (p == 0) return 0;
    if (item_id < 0 || item_id >= SHOP_ITEM_KINDS) return 0;
    if (p->items[item_id] <= 0) return 0;
    p->items[item_id]--;
    return 1;
}
