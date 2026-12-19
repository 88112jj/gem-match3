#ifndef SHOP_H
#define SHOP_H

/* ============================================================
   shop.h —— D 模块：小红果商店的规则
   ------------------------------------------------------------
   商品表是静态查找表：数组下标就是 item_id，所以查价格是 O(1)。
   持有数量放在 meta.h 的 profile_t.items[] 里，本模块只管加减，
   不复制玩家档案，也不碰棋盘、关卡或界面。
   ============================================================ */

/* meta.h 的 profile_t.items[] 也按这个长度定长；先定义再包含它，
   这样 meta.h 即使不再写商店常量，shop.h 仍然能独立使用。 */
#ifndef SHOP_ITEM_KINDS
#define SHOP_ITEM_KINDS 3
#endif

#include "meta.h"

typedef struct {
    int         id;      /* 商品编号，同时就是 SHOP_ITEMS[] 的下标 */
    const char *name;    /* UTF-8 文本，界面层负责显示 */
    int         price;   /* 小红果价格 */
} shop_item_t;

/* 提示券 1 / 锤子 3 / 洗牌券 2，顺序固定，不能调换。 */
extern const shop_item_t SHOP_ITEMS[SHOP_ITEM_KINDS];

int shop_price(int item_id);                       /* 非法 id 返回 -1 */
int shop_can_buy(const profile_t *p, int item_id); /* 1 = 买得起 */
int shop_buy(profile_t *p, int item_id);           /* 1 = 扣果 + 库存 +1 */
int shop_use_item(profile_t *p, int item_id);      /* 1 = 库存 -1 */

#endif
