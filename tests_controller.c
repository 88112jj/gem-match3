#include <stdio.h>
#include <string.h>
#include "src/controller.h"

static int fails = 0;

#define CHECK(cond, msg) do {                         \
    if (cond) printf("  PASS  %s\n", msg);             \
    else { printf("  FAIL  %s\n", msg); fails++; }     \
} while (0)

static int same_board(const board_t *a, const board_t *b)
{
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            if (a->grid[r][c] != b->grid[r][c]) return 0;
    return 1;
}

/* 安静棋盘：任何方向都不会出现三连 */
static void quiet_board(board_t *b)
{
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            b->grid[r][c] = (gem_t)((r + 2 * c) % 5 + 1);
}

/* 制造一次有效交换：把 (0,1) 与 (1,1) 换，让第 0 行变成 RRR */
static void crafted_board(board_t *b)
{
    quiet_board(b);
    b->grid[0][0] = GEM_R;
    b->grid[0][2] = GEM_R;
    b->grid[0][1] = GEM_G;
    b->grid[1][1] = GEM_R;
}

static void test_item_apis(void)
{
    printf("== 20. 道具：锤子 controller_use_hammer ======\n");
    {
        board_t init; quiet_board(&init);
        static game_t g; game_new_with_board(&g, 9, 7u, &init);
        int moves0 = g.moves_left, score0 = g.score;
        cell_t p = { 7, 0 };
        gem_t orig = g.b.grid[p.r][p.c];

        static turn_result_t tr;
        int ok = controller_use_hammer(&g, p, &tr);
        CHECK(ok == 1 && tr.valid == 1, "锤子敲 (7,0) 成功，返回 valid");
        CHECK(tr.round_count >= 1 && tr.rounds[0].index == 1, "第 1 轮存在且 index=1");
        CHECK(tr.rounds[0].cleared.count == 1 &&
              tr.rounds[0].cleared.cells[0].r == p.r && tr.rounds[0].cleared.cells[0].c == p.c,
              "第 1 轮只清掉被敲的那一格");
        CHECK(tr.rounds[0].before.grid[p.r][p.c] == orig, "第 1 轮 before 保存了被敲的宝石");
        CHECK(g.moves_left == moves0, "锤子不扣步数");
        CHECK(g.score == score0 + tr.score_gained, "得分 = 原分 + score_gained");
        {
            int sum = 0;
            for (int i = 0; i < tr.round_count; ++i)
                sum += score_for_round(&tr.rounds[i], tr.rounds[i].index);
            CHECK(sum == tr.score_gained, "score_gained = 各轮 score×轮次 之和");
        }
        {
            int full = 1;
            for (int r = 0; r < BOARD_ROWS; ++r)
                for (int c = 0; c < BOARD_COLS; ++c)
                    if (g.b.grid[r][c] == GEM_EMPTY) full = 0;
            CHECK(full, "锤子结算后棋盘没有空格（已下落补位）");
        }
        CHECK(g.state == ST_WAIT || g.state == ST_OVER, "锤子后状态合法（WAIT 或 OVER）");

        if (g.state == ST_WAIT) {
            CHECK(controller_undo(&g) == 1, "锤子后可以撤销");
            CHECK(same_board(&g.b, &init), "撤销恢复锤子前的棋盘");
            CHECK(g.score == score0 && g.moves_left == moves0, "撤销也恢复分数与步数");
        } else {
            printf("  NOTE  锤子直接过关（状态 OVER），跳过撤销断言\n");
        }

        /* 非法输入：不动数据 */
        static game_t g2; game_new_with_board(&g2, 9, 7u, &init);
        static turn_result_t bad; memset(&bad, 0x5A, sizeof bad);
        CHECK(controller_use_hammer(&g2, (cell_t){ -1, 0 }, &bad) == 0, "越界格子被拒绝");
        CHECK(controller_use_hammer(0, p, &bad) == 0, "空指针被拒绝");

        g2.b.grid[3][3] = GEM_ROW;             /* 特效格：锤子不支持 */
        CHECK(controller_use_hammer(&g2, (cell_t){ 3, 3 }, &bad) == 0, "锤子拒绝敲特效宝石");
        CHECK(g2.b.grid[3][3] == GEM_ROW && g2.moves_left == moves0, "被拒后棋盘/步数不动");

        static game_t g3; game_new_with_board(&g3, 9, 7u, &init);
        g3.state = ST_SCAN;
        CHECK(controller_use_hammer(&g3, p, &bad) == 0, "非 WAIT 状态不能使用锤子");
    }

    printf("== 21. 道具：洗牌券 controller_use_shuffle ====\n");
    {
        int ok_count = 0, bad = 0, min_changed = MAX_CELLS + 1, sum_changed = 0;
        for (unsigned seed = 1; seed <= 30; ++seed) {
            static game_t g; game_new(&g, 9, seed * 7919u + 13u);
            board_t before = g.b;
            int moves0 = g.moves_left, score0 = g.score;
            int ok = controller_use_shuffle(&g);
            if (!ok) continue;
            ok_count++;

            match_result_t scan; match_scan(&g.b, &scan);
            if (scan.cells.count != 0 || !board_has_move(&g.b) ||
                g.moves_left != moves0 || g.score != score0 || g.state != ST_WAIT) bad++;

            int cb[6] = {0}, ca[6] = {0};
            for (int r = 0; r < BOARD_ROWS; ++r) for (int c = 0; c < BOARD_COLS; ++c) {
                if ((int)before.grid[r][c] >= 1 && (int)before.grid[r][c] <= 5) cb[(int)before.grid[r][c]]++;
                if ((int)g.b.grid[r][c] >= 1 && (int)g.b.grid[r][c] <= 5) ca[(int)g.b.grid[r][c]]++;
            }
            if (memcmp(cb, ca, sizeof cb) != 0) bad++;

            int changed = 0;
            for (int r = 0; r < BOARD_ROWS; ++r)
                for (int c = 0; c < BOARD_COLS; ++c)
                    if (before.grid[r][c] != g.b.grid[r][c]) ++changed;
            if (changed < 2) bad++;   /* 同色互换 / 没有变化的结果不能算成功 */
            if (changed < min_changed) min_changed = changed;
            sum_changed += changed;
        }
        CHECK(ok_count == 30, "30 个随机开局都能用洗牌券重排成功");
        CHECK(bad == 0, "洗牌后：无三连、有可行步、不扣步、不改分、各色数量不变");
        CHECK(min_changed >= 2, "成功洗牌后至少有 2 个位置的宝石发生变化（30/30）");
        printf("  INFO  30 次成功洗牌：变化位置最少 %d 格，平均 %d 格\n", min_changed, sum_changed / 30);
        CHECK(controller_use_shuffle(0) == 0, "空指针安全");

        static game_t gx; game_new(&gx, 0, 3u); gx.state = ST_OVER;
        CHECK(controller_use_shuffle(&gx) == 0, "非 WAIT 状态不能用洗牌券");

        /* 有特效时：特效位置/种类/底色不能被洗乱 */
        {
            board_t ini; quiet_board(&ini);
            ini.grid[0][0] = GEM_R; ini.grid[0][1] = GEM_R;
            ini.grid[0][2] = GEM_G; ini.grid[0][3] = GEM_R;
            ini.grid[1][2] = GEM_R;
            int found = 0;
            for (unsigned seed = 41u; seed < 300u && !found; ++seed) {
                static game_t gg; game_new_with_board(&gg, 9, seed, &ini);
                static turn_result_t tt;
                if (controller_attempt_swap(&gg, (cell_t){0,2}, (cell_t){1,2}, &tt) == 1 &&
                    tt.status == STATUS_PLAYING) {
                    for (int r = 0; r < 8 && !found; ++r) for (int c = 0; c < 8 && !found; ++c) {
                        if ((int)gg.b.grid[r][c] >= (int)GEM_CROSS) {
                            fx_kind_t k0 = (fx_kind_t)match_fx_kind((cell_t){r,c});
                            gem_t col0 = match_fx_color((cell_t){r,c});
                            int ok2 = controller_use_shuffle(&gg);
                            CHECK(ok2 == 1, "有特效的棋盘也能洗牌");
                            CHECK((int)gg.b.grid[r][c] >= (int)GEM_CROSS &&
                                  (fx_kind_t)match_fx_kind((cell_t){r,c}) == k0 &&
                                  match_fx_color((cell_t){r,c}) == col0,
                                  "洗牌不动特效：位置/种类/底色不变");
                            found = 1;
                        }
                    }
                }
            }
            CHECK(found, "找到带特效的棋盘用于洗牌测试");
        }
    }

}

static void test_fx_save_roundtrip(void)
{
    printf("== 21. 特殊宝石存档：种类和底色不丢失 ==================\n");
    {
        board_t init;
        game_t g, loaded;
        match_fx_entry_t want[BOARD_ROWS][BOARD_COLS];
        match_fx_entry_t got[BOARD_ROWS][BOARD_COLS];
        quiet_board(&init);
        init.grid[0][0] = GEM_ROW;
        init.grid[0][2] = GEM_COL;
        init.grid[0][4] = GEM_CROSS;
        init.grid[0][6] = GEM_CROSS;
        game_new_with_board(&g, 9, 123u, &init);

        memset(want, 0, sizeof want);
        want[0][0].kind = FX_ROW;     want[0][0].color = GEM_R;
        want[0][2].kind = FX_COL;     want[0][2].color = GEM_B;
        want[0][4].kind = FX_RAINBOW; want[0][4].color = GEM_G;
        want[0][6].kind = FX_BOMB;    want[0][6].color = GEM_Y;
        CHECK(match_fx_restore(&g.b, want) == 1, "四种特效：横/竖/彩虹/炸弹及底色写入旁路表");

        match_fx_snapshot(&g.b, got);
        CHECK(memcmp(want, got, sizeof want) == 0, "快照完整保留种类与原底色");
        CHECK(controller_save(&g, "test_fx_save.txt"), "带特殊宝石的进度保存成功");

        match_reset();
        game_new_with_board(&loaded, 0, 1u, 0);
        CHECK(controller_load(&loaded, "test_fx_save.txt"), "带特殊宝石的进度读取成功");
        CHECK(same_board(&g.b, &loaded.b), "读档后棋盘逐格一致");
        CHECK(match_fx_kind((cell_t){0,0}) == FX_ROW && match_fx_color((cell_t){0,0}) == GEM_R,
              "读档后横特效仍是横，原底色红保留");
        CHECK(match_fx_kind((cell_t){0,2}) == FX_COL && match_fx_color((cell_t){0,2}) == GEM_B,
              "读档后竖特效仍是竖，原底色蓝保留");
        CHECK(match_fx_kind((cell_t){0,4}) == FX_RAINBOW && match_fx_color((cell_t){0,4}) == GEM_G,
              "读档后同样存成 GEM_CROSS 的彩虹仍是彩虹，原底色绿保留");
        CHECK(match_fx_kind((cell_t){0,6}) == FX_BOMB && match_fx_color((cell_t){0,6}) == GEM_Y,
              "读档后炸弹仍是炸弹，原底色黄保留");
        CHECK(match_fx_kind((cell_t){0,1}) == FX_NONE && match_fx_kind((cell_t){0,5}) == FX_NONE,
              "读档后普通格不会被误标成特效");

        /* 旧版存档只有前十行（没有 FX 段），仍须可读，并给直线/炸弹补上安全底色。 */
        {
            FILE *src = fopen("test_fx_save.txt", "r");
            FILE *old = fopen("test_fx_legacy.txt", "w");
            char line[512];
            int n = 0;
            CHECK(src != 0 && old != 0, "准备旧格式存档文件");
            if (src && old) {
                while (n < 10 && fgets(line, sizeof line, src)) {
                    fputs(line, old);
                    ++n;
                }
            }
            if (src) fclose(src);
            if (old) fclose(old);
            CHECK(n == 10, "旧格式只复制 GEM3 头、数值和棋盘共 10 行");
        }
        match_reset();
        game_new_with_board(&loaded, 0, 1u, 0);
        CHECK(controller_load(&loaded, "test_fx_legacy.txt"), "没有 FX 段的旧存档仍可读取");
        CHECK(same_board(&g.b, &loaded.b), "旧存档读回的棋盘仍逐格一致");
        CHECK(match_fx_kind((cell_t){0,0}) == FX_ROW
              && match_fx_color((cell_t){0,0}) == GEM_B,
              "旧存档横特效回退为蓝色宝石插画，可继续游戏");
        CHECK(match_fx_kind((cell_t){0,2}) == FX_COL
              && match_fx_color((cell_t){0,2}) == GEM_P,
              "旧存档竖特效回退为紫色宝石插画，可继续游戏");
        CHECK(match_fx_kind((cell_t){0,4}) == FX_BOMB
              && match_fx_color((cell_t){0,4}) == GEM_R,
              "旧存档 GEM_CROSS 按炸弹兼容猜测并补红底色");

        remove("test_fx_save.txt");
        remove("test_fx_legacy.txt");
    }
}

static void test_animation_fx_snapshots(void)
{
    printf("== 22. 动画逐轮快照：直线特效移动时不丢种类/底色 ==========\n");
    {
        /* B 的常规级联：下方三连消除后，上面的竖特效随重力下落一格。 */
        board_t b;
        match_fx_entry_t fx[BOARD_ROWS][BOARD_COLS];
        round_t rounds[MAX_CASCADE];
        unsigned seed = 17u;
        quiet_board(&b);
        b.grid[1][2] = b.grid[1][3] = b.grid[1][4] = GEM_R;
        b.grid[0][4] = GEM_COL;
        memset(fx, 0, sizeof fx);
        fx[0][4].kind = FX_COL;
        fx[0][4].color = GEM_Y;
        CHECK(match_fx_restore(&b, fx) == 1, "摆盘：竖特效在 (0,4)，下方(1,2..4)有三连");
        int n = match_resolve(&b, &seed, rounds, MAX_CASCADE);
        CHECK(n >= 1, "级联至少产生一轮");
        if (n >= 1) {
            unsigned char before = rounds[0].fx_before[0 * BOARD_COLS + 4];
            unsigned char after = rounds[0].fx_after[1 * BOARD_COLS + 4];
            unsigned char old = rounds[0].fx_after[0 * BOARD_COLS + 4];
            CHECK(rounds[0].before.grid[0][4] == GEM_COL &&
                  rounds[0].after.grid[1][4] == GEM_COL, "盘中竖特效从(0,4)落到(1,4)");
            CHECK((before >> 4) == FX_COL && (before & 15) == GEM_Y,
                  "CLEAR 用的 before 快照仍是竖/黄，不会拿最终盘面的空表来画");
            CHECK((after >> 4) == FX_COL && (after & 15) == GEM_Y,
                  "FALL 用的 after 快照把竖/黄元数据带到了落点");
            CHECK(old == 0, "原位置 after 快照不是残留的幽灵特效");
        }
    }
    {
        /* C 自造的锤子轮：底格被敲掉后，整列下移一格，竖特效也要移对位置。 */
        board_t init;
        match_fx_entry_t fx[BOARD_ROWS][BOARD_COLS];
        game_t g;
        turn_result_t tr;
        quiet_board(&init);
        init.grid[0][3] = GEM_ROW;
        game_new_with_board(&g, 9, 9u, &init);
        memset(fx, 0, sizeof fx);
        fx[0][3].kind = FX_ROW;
        fx[0][3].color = GEM_G;
        CHECK(match_fx_restore(&g.b, fx) == 1, "摆盘：横特效在 (0,3)");
        CHECK(controller_use_hammer(&g, (cell_t){7,3}, &tr) == 1, "锤子敲掉同列底部普通宝石");
        CHECK(tr.valid && tr.round_count >= 1, "锤子产生可播放的动画轮次");
        if (tr.valid && tr.round_count >= 1) {
            unsigned char before = tr.rounds[0].fx_before[0 * BOARD_COLS + 3];
            unsigned char after = tr.rounds[0].fx_after[1 * BOARD_COLS + 3];
            CHECK((before >> 4) == FX_ROW && (before & 15) == GEM_G,
                  "锤子轮 before 快照记录横/绿");
            CHECK((after >> 4) == FX_ROW && (after & 15) == GEM_G,
                  "锤子轮 after 快照：横/绿随下落到(1,3)");
            CHECK(tr.rounds[0].fx_after[0 * BOARD_COLS + 3] == 0,
                  "锤子轮 after 的旧位置无幽灵特效");
        }
    }
}

static void test_use_limits(void)
{
    board_t init; crafted_board(&init);
    static game_t g;
    game_new_with_board(&g, 9, 5u, &init);
    CHECK(g.hint_left == 3 && g.undo_left == 3, "新开一局：提示、撤销各 3 次");
    {
        cell_t ha, hb;
        CHECK(controller_use_hint(&g, &ha, &hb) == 1 && g.hint_left == 2, "第 1 次提示成功，剩 2 次");
        CHECK(controller_use_hint(&g, &ha, &hb) == 1 && g.hint_left == 1, "第 2 次提示成功，剩 1 次");
        CHECK(controller_use_hint(&g, &ha, &hb) == 1 && g.hint_left == 0, "第 3 次提示成功，剩 0 次");
        CHECK(controller_use_hint(&g, &ha, &hb) == 0, "第 4 次提示被拒（每局上限 3 次）");
        CHECK(controller_use_hint(0, &ha, &hb) == 0, "空指针安全");
    }

    game_new_with_board(&g, 9, 5u, &init);
    CHECK(g.hint_left == 3 && g.undo_left == 3, "重开一局后次数重置为 3");
    for (int i = 0; i < 3; ++i) {
        static turn_result_t tr;
        int ok = controller_attempt_swap(&g, (cell_t){0,1}, (cell_t){1,1}, &tr);
        CHECK(ok == 1, "做一次有效交换（用于撤销）");
        CHECK(controller_can_undo(&g) == 1, "还有撤销次数：can_undo=1");
        CHECK(controller_undo(&g) == 1 && g.undo_left == 2 - i, "撤销成功并扣 1 次");
    }
    CHECK(g.undo_left == 0, "3 次撤销用完");
    {
        static turn_result_t tr;
        int ok = controller_attempt_swap(&g, (cell_t){0,1}, (cell_t){1,1}, &tr);
        CHECK(ok == 1 && g.undo.sp > 0, "再交换一次：栈里有快照");
        CHECK(controller_can_undo(&g) == 0, "次数用完：即使栈非空 can_undo=0");
        CHECK(controller_undo(&g) == 0, "第 4 次撤销被拒（每局上限 3 次）");
    }
    game_new_with_board(&g, 9, 5u, &init);
    CHECK(g.undo_left == 3 && g.hint_left == 3, "新开一局：次数再次重置为 3");
}

static void test_minimum_testset_extra(void)
{
    printf("== 23. 最低测试集补强：交叉去重 / 末行末列边界 ====\n");
    {
        /* 横三点 (3,1)-(3,3) 与竖三点 (2,2)-(4,2) 交叉，中心是 (3,2) */
        board_t b; match_result_t scan;
        quiet_board(&b); match_reset();
        for (int c = 1; c <= 3; ++c) b.grid[3][c] = GEM_R;
        b.grid[3][4] = GEM_G;
        for (int r = 2; r <= 4; ++r) b.grid[r][2] = GEM_R;
        b.grid[1][2] = GEM_G; b.grid[5][2] = GEM_G;
        match_scan(&b, &scan);
        int center_id = 3 * BOARD_COLS + 2;
        CHECK(scan.crossed >= 1, "横三与竖三形成交叉（最低测试集）");
        CHECK((scan.row_bits & (1ULL << center_id)) != 0 &&
              (scan.col_bits & (1ULL << center_id)) != 0,
              "交叉中心同时属于横段和竖段");
        CHECK(scan.cells.count == 5, "交叉匹配去重：横3 ∪ 竖3 = 5 格（中心只算一次）");
        int hits = 0;
        for (int i = 0; i < scan.cells.count; ++i)
            if (scan.cells.cells[i].r == 3 && scan.cells.cells[i].c == 2) hits++;
        CHECK(hits == 1, "交叉中心在 cells[] 中只出现一次");
    }
    {
        /* 最后一行：交换 (7,1)<->(6,1)，让第 7 行变成 R R R */
        board_t init; match_result_t pre; static game_t g; static turn_result_t tr;
        quiet_board(&init);
        init.grid[7][0] = GEM_R; init.grid[7][1] = GEM_G;
        init.grid[7][2] = GEM_R; init.grid[6][1] = GEM_R;
        match_reset(); match_scan(&init, &pre);
        CHECK(pre.cells.count == 0, "末行测试摆盘本身没有三连");
        game_new_with_board(&g, 9, 5u, &init);
        int moves0 = g.moves_left;
        int ok = controller_attempt_swap(&g, (cell_t){7,1}, (cell_t){6,1}, &tr);
        CHECK(ok == 1, "最后一行上的相邻交换有效、不越界");
        CHECK(g.moves_left == moves0 - 1, "最后一行交换正常扣一步");
        int empty = 0;
        for (int r = 0; r < BOARD_ROWS; ++r)
            for (int c = 0; c < BOARD_COLS; ++c)
                if (g.b.grid[r][c] == GEM_EMPTY) empty++;
        CHECK(empty == 0, "最后一行交换结算后棋盘已补满");
    }
    {
        /* 最后一列：交换 (3,7)<->(3,6)，让第 7 列上方三格变成 R R R */
        board_t init; match_result_t pre; static game_t g; static turn_result_t tr;
        quiet_board(&init);
        init.grid[1][7] = GEM_R; init.grid[2][7] = GEM_R;
        init.grid[3][7] = GEM_G; init.grid[3][6] = GEM_R;
        match_reset(); match_scan(&init, &pre);
        CHECK(pre.cells.count == 0, "末列测试摆盘本身没有三连");
        game_new_with_board(&g, 9, 5u, &init);
        int moves0 = g.moves_left;
        int ok = controller_attempt_swap(&g, (cell_t){3,7}, (cell_t){3,6}, &tr);
        CHECK(ok == 1, "最后一列上的相邻交换有效、不越界");
        CHECK(g.moves_left == moves0 - 1, "最后一列交换正常扣一步");
        int empty = 0;
        for (int r = 0; r < BOARD_ROWS; ++r)
            for (int c = 0; c < BOARD_COLS; ++c)
                if (g.b.grid[r][c] == GEM_EMPTY) empty++;
        CHECK(empty == 0, "最后一列交换结算后棋盘已补满");
    }
}

static void test_special_special_swap(void)
{
    printf("== 24. 双特效互换：元数据随宝石走 + 可触发 + 撤销还原 =====\n");
    {
        /* 复现：第 5 行 3 列是红色横特效，5 行 4 列是黄色竖特效。
           互换后黄色竖特效到 (5,3)，与 (6,3)(7,3) 的黄宝石成竖三。 */
        board_t init; match_result_t pre;
        quiet_board(&init);
        init.grid[5][3] = GEM_ROW;
        init.grid[5][4] = GEM_COL;
        init.grid[6][3] = GEM_Y;
        init.grid[7][3] = GEM_Y;

        static game_t g; static turn_result_t tr;
        game_new_with_board(&g, 9, 17u, &init);   /* 注意：game_new 会 match_reset 清 FX 表 */
        {
            match_fx_entry_t fx[BOARD_ROWS][BOARD_COLS];
            memset(fx, 0, sizeof fx);
            fx[5][3].kind = FX_ROW; fx[5][3].color = GEM_R;
            fx[5][4].kind = FX_COL; fx[5][4].color = GEM_Y;
            CHECK(match_fx_restore(&g.b, fx) == 1, "构造：红横特效 + 黄竖特效的旁路表");
        }
        match_scan(&g.b, &pre);
        CHECK(pre.cells.count == 0, "互换前盘面没有现成三连");
        CHECK(match_fx_kind((cell_t){5,3}) == FX_ROW && match_fx_color((cell_t){5,3}) == GEM_R &&
              match_fx_kind((cell_t){5,4}) == FX_COL && match_fx_color((cell_t){5,4}) == GEM_Y,
              "互换前：两格的特效种类和底色正确");
        board_t before = g.b;
        int moves0 = g.moves_left;

        int ok = controller_attempt_swap(&g, (cell_t){5,3}, (cell_t){5,4}, &tr);
        CHECK(ok == 1 && tr.valid == 1, "双特效互换：黄竖移到 (5,3) 与两颗黄宝石成竖三 → 有效");
        CHECK(tr.round_count >= 1 && tr.score_gained > 0, "双特效互换触发消除并得分");
        CHECK(g.moves_left == moves0 - 1, "有效的双特效互换扣一步");
        CHECK(g.state == ST_WAIT || g.state == ST_OVER, "双特效互换后状态合法");

        if (g.state == ST_WAIT) {
            CHECK(controller_undo(&g) == 1, "双特效互换后可以撤销");
            CHECK(same_board(&g.b, &before), "撤销后棋盘回到互换前");
            CHECK(match_fx_kind((cell_t){5,3}) == FX_ROW && match_fx_color((cell_t){5,3}) == GEM_R &&
                  match_fx_kind((cell_t){5,4}) == FX_COL && match_fx_color((cell_t){5,4}) == GEM_Y,
                  "撤销后两格特效的种类、底色也回到原位（undo 快照含 FX 表）");
        } else {
            printf("  NOTE  双特效互换直接过关，跳过撤销断言\n");
        }
    }
    {
        /* 无效的双特效互换：换回后两格的种类/底色不能被 match_sync 弄错 */
        board_t init; match_result_t pre;
        quiet_board(&init);
        init.grid[5][3] = GEM_ROW;
        init.grid[5][4] = GEM_COL;
        init.grid[6][3] = GEM_G;
        init.grid[7][3] = GEM_P;
        static game_t g; static turn_result_t tr;
        game_new_with_board(&g, 9, 23u, &init);
        {
            match_fx_entry_t fx[BOARD_ROWS][BOARD_COLS];
            memset(fx, 0, sizeof fx);
            fx[5][3].kind = FX_ROW; fx[5][3].color = GEM_R;
            fx[5][4].kind = FX_COL; fx[5][4].color = GEM_Y;
            CHECK(match_fx_restore(&g.b, fx) == 1, "构造无效互换：红横特效 + 黄竖特效");
        }
        match_scan(&g.b, &pre);
        CHECK(pre.cells.count == 0, "无效互换摆盘本身没有三连");
        int ok = controller_attempt_swap(&g, (cell_t){5,3}, (cell_t){5,4}, &tr);
        CHECK(ok == 0, "互换后没有匹配：判为无效");
        CHECK(g.b.grid[5][3] == GEM_ROW && g.b.grid[5][4] == GEM_COL, "无效互换：grid 恢复原样");
        CHECK(match_fx_kind((cell_t){5,3}) == FX_ROW && match_fx_color((cell_t){5,3}) == GEM_R &&
              match_fx_kind((cell_t){5,4}) == FX_COL && match_fx_color((cell_t){5,4}) == GEM_Y,
              "无效互换退回后：两格特效的种类/底色没有错位");
        CHECK(g.state == ST_WAIT && tr.valid == 0, "无效互换回到 WAIT、valid=0");
    }
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);   /* 断言中断时不丢输出 */
    printf("== 1. 状态机 ==============================\n");
    CHECK(state_can_go(ST_WAIT, ST_SWAP) == 1, "WAIT -> SWAP 合法");
    CHECK(state_can_go(ST_WAIT, ST_CLEAR) == 0, "WAIT -> CLEAR 非法（不能跳步）");
    CHECK(state_can_go(ST_SWAP, ST_VALIDATE) == 1, "SWAP -> VALIDATE 合法");
    CHECK(state_can_go(ST_VALIDATE, ST_WAIT) == 1, "VALIDATE -> WAIT 合法（非法交换回落）");
    CHECK(state_can_go(ST_SETTLE, ST_OVER) == 1, "SETTLE -> OVER 合法");
    CHECK(strcmp(state_name(ST_RESCAN), "RESCAN") == 0, "状态名可读");

    printf("== 2. 无效交换：棋盘/步数都不能变 =========\n");
    {
        board_t init; quiet_board(&init);
        game_t g; game_new_with_board(&g, 0, 1u, &init);
        board_t before = g.b;
        int moves = g.moves_left;

        cell_t a = {3, 3}, b = {3, 4};
        turn_result_t tr;
        int ok = controller_attempt_swap(&g, a, b, &tr);

        CHECK(ok == 0 && tr.valid == 0, "无匹配的交换被判为无效");
        CHECK(same_board(&g.b, &before), "棋盘逐格恢复原状");
        CHECK(g.moves_left == moves, "步数没有扣");
        CHECK(g.state == ST_WAIT, "状态回到 WAIT");
        CHECK(g.undo.sp == 0, "撤销栈没有残留");
        CHECK(strlen(tr.message) > 0, "给了玩家一句提示");
    }

    printf("== 3. 有效交换：计分、连锁、无空格 ========\n");
    {
        board_t init; crafted_board(&init);
        game_t g; game_new_with_board(&g, 0, 2u, &init);

        match_result_t pre; match_scan(&g.b, &pre);
        CHECK(pre.cells.count == 0, "摆盘阶段本身没有三连");

        cell_t a = {0, 1}, b = {1, 1};
        turn_result_t tr;
        int ok = controller_attempt_swap(&g, a, b, &tr);

        CHECK(ok == 1 && tr.valid == 1, "形成 RRR，交换有效");
        CHECK(tr.score_gained > 0, "有得分");
        CHECK(g.score == tr.score_gained, "总分等于本回合得分");
        CHECK(g.moves_left == 19, "步数扣了 1");
        CHECK(tr.round_count >= 1 && tr.round_count <= MAX_CASCADE, "级联轮数在合法区间");

        int empty = 0;
        for (int r = 0; r < BOARD_ROWS; ++r)
            for (int c = 0; c < BOARD_COLS; ++c)
                if (g.b.grid[r][c] == GEM_EMPTY) empty++;
        CHECK(empty == 0, "回合结束后棋盘没有空格");
        CHECK(g.state == ST_WAIT, "状态回到 WAIT 等待下一次输入");
    }

    printf("== 4. 撤销：棋盘与分数同时回滚 ============\n");
    {
        board_t init; crafted_board(&init);
        game_t g; game_new_with_board(&g, 0, 3u, &init);
        board_t before = g.b;
        int score0 = g.score, moves0 = g.moves_left;

        cell_t a = {0, 1}, b = {1, 1};
        turn_result_t tr;
        controller_attempt_swap(&g, a, b, &tr);
        CHECK(g.score > score0, "交换后分数上涨");

        int undone = controller_undo(&g);
        CHECK(undone == 1, "撤销成功");
        CHECK(same_board(&g.b, &before), "棋盘与交换前逐格一致");
        CHECK(g.score == score0, "分数回到交换前");
        CHECK(g.moves_left == moves0, "步数回到交换前");

        CHECK(controller_can_undo(&g) == 0, "栈空后不能再撤销");
        CHECK(controller_undo(&g) == 0, "栈空时撤销返回 0");
    }

    printf("== 4b. 撤销后重走同一步必须完全复现（种子）====\n");
    {
        board_t init; crafted_board(&init);
        game_t g; game_new_with_board(&g, 0, 99u, &init);
        cell_t a = {0, 1}, b = {1, 1};
        turn_result_t tr;

        controller_attempt_swap(&g, a, b, &tr);
        board_t after_first  = g.b;
        int     score_first  = g.score;
        unsigned seed_first  = g.seed;

        controller_undo(&g);
        CHECK(g.seed != seed_first, "撤销把随机种子也回退了");

        controller_attempt_swap(&g, a, b, &tr);
        CHECK(same_board(&g.b, &after_first), "重走同一步，棋盘完全一致（补出的宝石相同）");
        CHECK(g.score == score_first, "重走同一步，分数一致");
        CHECK(g.seed == seed_first, "重走同一步，种子状态一致");
    }

    printf("== 5. 边界与非法输入 =====================\n");
    {
        board_t init; quiet_board(&init);
        game_t g; game_new_with_board(&g, 0, 4u, &init);
        int moves = g.moves_left;
        turn_result_t tr;

        CHECK(controller_attempt_swap(&g, (cell_t){-1, 0}, (cell_t){0, 0}, &tr) == 0, "越界坐标被拒");
        CHECK(controller_attempt_swap(&g, (cell_t){0, 0}, (cell_t){5, 5}, &tr) == 0, "不相邻被拒");
        CHECK(controller_attempt_swap(&g, (cell_t){7, 7}, (cell_t){8, 7}, &tr) == 0, "右下边界越界被拒");
        CHECK(g.moves_left == moves, "以上操作都不扣步数");
        CHECK(g.state == ST_WAIT, "状态没有被打乱");
    }

    printf("== 6. 计分倍率（长度/级联）===============\n");
    {
        round_t rd; memset(&rd, 0, sizeof rd);
        rd.cleared.count = 3;
        rd.score = 100;
        CHECK(score_for_round(&rd, 1) == 100, "第 1 轮不加成");
        CHECK(score_for_round(&rd, 3) == 300, "第 3 轮 3 倍");
        CHECK(score_for_round(&rd, 9) == 500, "倍率上限 5 倍");
        CHECK(score_for_round(&rd, 0) == 100, "异常轮次按 1 倍处理");
    }

    printf("== 7. 关卡胜负判定 =======================\n");
    {
        board_t init; crafted_board(&init);
        game_t g; game_new_with_board(&g, 0, 5u, &init);
        g.score = 799;                       /* 目标 800，差 1 分 */
        cell_t a = {0, 1}, b = {1, 1};
        turn_result_t tr;
        int ok = controller_attempt_swap(&g, a, b, &tr);
        CHECK(ok == 1 && tr.status == STATUS_WIN, "达到目标分后判胜");
        CHECK(g.state == ST_OVER, "状态转为 OVER");

        board_t init2; crafted_board(&init2);
        game_t g2; game_new_with_board(&g2, 0, 6u, &init2);
        g2.moves_left = 1;                   /* 步数只剩 1 */
        g2.target_score = 999999;            /* 目标必然达不到 */
        controller_attempt_swap(&g2, a, b, &tr);
        CHECK(tr.status == STATUS_LOSE, "步数用尽判负");
    }

    printf("== 8. 日志：顺序追加且能导出 =============\n");
    {
        board_t init; crafted_board(&init);
        game_t g; game_new_with_board(&g, 0, 7u, &init);
        cell_t a = {0, 1}, b = {1, 1};
        turn_result_t tr;
        controller_attempt_swap(&g, a, b, &tr);
        CHECK(g.log.len >= 2, "一回合至少写入 2 条日志");

        int n = log_export(&g.log, "session_log.txt");
        CHECK(n == g.log.len, "日志条数与内存一致");
        FILE *fp = fopen("session_log.txt", "r");
        CHECK(fp != NULL, "日志文件已生成");
        if (fp) fclose(fp);
    }

    printf("== 9. 特殊宝石：直线宝石不再交换即触发 ==\n");
    {
        board_t init; quiet_board(&init);
        init.grid[3][3] = GEM_ROW;            /* 放一颗「横」在 (3,3) */
        game_t g; game_new_with_board(&g, 0, 21u, &init);
        board_t before = g.b;
        int moves = g.moves_left;

        cell_t a = {3, 3}, b = {3, 4};        /* 单纯交换不形成匹配 */
        turn_result_t tr;
        int ok = controller_attempt_swap(&g, a, b, &tr);

        CHECK(ok == 0 && tr.valid == 0, "直线宝石单独交换不触发");
        CHECK(tr.round_count == 0, "没有产生消除轮次");
        CHECK(same_board(&g.b, &before), "棋盘恢复原状");
        CHECK(g.moves_left == moves, "不消耗步数");
        CHECK(g.state == ST_WAIT, "状态回到 WAIT");
    }

    printf("== 10. 炸弹宝石：不再交换即触发 ==========\n");
    {
        board_t init; quiet_board(&init);
        init.grid[4][4] = GEM_CROSS;
        game_t g; game_new_with_board(&g, 0, 22u, &init);
        board_t before = g.b;

        cell_t a = {4, 4}, b = {4, 5};
        turn_result_t tr;
        int ok = controller_attempt_swap(&g, a, b, &tr);
        CHECK(ok == 0 && tr.valid == 0, "炸弹单独交换不触发");
        CHECK(same_board(&g.b, &before), "棋盘恢复原状");
        CHECK(g.state == ST_WAIT || g.state == ST_OVER, "状态合法");
    }

    printf("== 11. 竖向宝石：不再交换即触发 ========\n");
    {
        board_t init; quiet_board(&init);
        init.grid[2][6] = GEM_COL;
        game_t g; game_new_with_board(&g, 0, 23u, &init);
        board_t before = g.b;

        cell_t a = {2, 6}, b = {2, 5};
        turn_result_t tr;
        int ok = controller_attempt_swap(&g, a, b, &tr);
        CHECK(ok == 0 && tr.valid == 0, "竖特效单独交换不触发");
        CHECK(same_board(&g.b, &before), "棋盘恢复原状");
    }

    printf("== 12. 五连仍会生成特殊宝石（功能保留）==\n");
    {
        board_t init; quiet_board(&init);
        init.grid[0][0] = GEM_R; init.grid[0][1] = GEM_R; init.grid[0][2] = GEM_G;
        init.grid[0][3] = GEM_R; init.grid[0][4] = GEM_R; init.grid[0][5] = GEM_B;
        init.grid[0][6] = GEM_Y; init.grid[0][7] = GEM_P;
        init.grid[1][2] = GEM_R;              /* (0,2)<->(1,2) 后第 0 行变 5 个 R */

        match_result_t pre; match_scan(&init, &pre);
        CHECK(pre.cells.count == 0, "摆盘本身没有三连");

        game_t g; game_new_with_board(&g, 0, 24u, &init);
        cell_t a = {0, 2}, b = {1, 2};
        turn_result_t tr;
        int ok = controller_attempt_swap(&g, a, b, &tr);
        CHECK(ok == 1, "五连交换有效");
        CHECK(tr.rounds[0].cleared.count == 4, "五连的第 5 格不消失、变身特殊宝石（清除数 = 4）");

        int specials = 0;
        for (int r = 0; r < BOARD_ROWS; ++r)
            for (int c = 0; c < BOARD_COLS; ++c)
                if (tr.round_count >= 1 &&
                    (int)tr.rounds[0].after.grid[r][c] >= (int)GEM_CROSS) specials++;
        CHECK(specials >= 1, "生成轮结束后棋盘上出现了特殊宝石");
    }

    printf("== 13. 四连即生成特殊宝石（v0.3.1 新阈值）==\n");
    {
        board_t init; quiet_board(&init);
        init.grid[0][0] = GEM_R; init.grid[0][1] = GEM_R;
        init.grid[0][2] = GEM_G; init.grid[0][3] = GEM_R;
        init.grid[1][2] = GEM_R;              /* (0,2)<->(1,2) 后第 0 行前 4 格变 RRRR */

        match_result_t pre; match_scan(&init, &pre);
        CHECK(pre.cells.count == 0, "摆盘本身没有三连");

        game_t g; game_new_with_board(&g, 0, 25u, &init);
        cell_t a = {0, 2}, b = {1, 2};
        turn_result_t tr;
        int ok = controller_attempt_swap(&g, a, b, &tr);
        CHECK(ok == 1, "四连交换有效");
        CHECK(tr.rounds[0].cleared.count == 3, "四连：3 格消失，第 4 格变身（清除数 = 3）");

        CHECK(tr.round_count >= 1 &&
              (int)tr.rounds[0].after.grid[0][2] >= (int)GEM_CROSS,
              "四连生成特殊宝石，并在本轮结束后留在棋盘");
    }

    printf("== 14. 存档 / 读档 ======================\n");
    {
        board_t init; quiet_board(&init);
        game_t g, loaded;
        game_new_with_board(&g, 1, 99u, &init);
        g.score = 123;
        g.moves_left = 7;

        CHECK(controller_save(&g, "test_save.txt"), "进度写入成功");
        game_new(&loaded, 0, 1u);
        CHECK(controller_load(&loaded, "test_save.txt"), "进度读取成功");
        CHECK(same_board(&g.b, &loaded.b), "读回棋盘逐格一致");
        CHECK(g.score == loaded.score && g.moves_left == loaded.moves_left,
              "分数与剩余步数一致");
        CHECK(g.seed == loaded.seed && g.goal == loaded.goal && g.level == loaded.level,
              "种子、目标与关卡一致");
        CHECK(remove("test_save.txt") == 0, "测试存档已清理");
    }

    printf("== 15. 彩虹按交换对象颜色消除 ==========\n");
    {
        board_t b;
        unsigned seed = 24u;
        round_t rounds[MAX_CASCADE];
        cell_t rainbow = { -1, -1 };

        quiet_board(&b);
        match_reset();
        for (int c = 0; c < 5; ++c) b.grid[0][c] = GEM_R;   /* 五连生成彩虹 */

        /* 只跑一轮：保留生成出的彩虹，避免后续级联把它按新规则激活掉 */
        CHECK(match_resolve(&b, &seed, rounds, 1) == 1, "五连生成轮完成");

        for (int r = 0; r < BOARD_ROWS && rainbow.r < 0; ++r) {
            for (int c = 0; c < BOARD_COLS; ++c) {
                if (match_fx_kind((cell_t){ r, c }) == FX_RAINBOW) {
                    rainbow = (cell_t){ r, c };
                    break;
                }
            }
        }
        CHECK(rainbow.r >= 0, "生成轮后旁路表记录了彩虹");

        if (rainbow.r >= 0) {
            cellset_t out;
            int expected_g = 1;       /* 彩虹自身也要消 */
            int wrong_r = 0;

            for (int r = 0; r < BOARD_ROWS; ++r)
                for (int c = 0; c < BOARD_COLS; ++c)
                    if (b.grid[r][c] == GEM_G) expected_g++;

            int got_g = match_trigger_special(&b, rainbow, GEM_G, &out);
            CHECK(got_g == expected_g, "彩虹只消传入的绿色 + 自身");
            for (int i = 0; i < out.count; ++i)
                if (b.grid[out.cells[i].r][out.cells[i].c] == GEM_R) wrong_r++;
            CHECK(wrong_r == 0, "不会误消没有传入的红色");

            {
                cellset_t out2;
                int expected_r = 1;
                for (int r = 0; r < BOARD_ROWS; ++r)
                    for (int c = 0; c < BOARD_COLS; ++c)
                        if (b.grid[r][c] == GEM_R) expected_r++;
                CHECK(match_trigger_special(&b, rainbow, GEM_R, &out2) == expected_r,
                      "传入红色时只消红色 + 彩虹");
            }
        }
    }

    printf("== 16. 特效宝石不能当万能色 ==\n");
    {
        board_t b, vb;
        match_result_t scan;
        round_t rounds[MAX_CASCADE];
        unsigned seed = 9u;

        quiet_board(&b);
        match_reset();
        b.grid[3][0] = GEM_ROW;   /* 无底色元数据的特效 */
        b.grid[3][1] = GEM_R;
        b.grid[3][2] = GEM_R;
        b.grid[3][3] = GEM_G;     /* 截断，保持只有两颗同色普通宝石 */

        match_scan(&b, &scan);
        CHECK((scan.cells.bits & (1ULL << (3 * BOARD_COLS + 0))) == 0 &&
              (scan.cells.bits & (1ULL << (3 * BOARD_COLS + 1))) == 0 &&
              (scan.cells.bits & (1ULL << (3 * BOARD_COLS + 2))) == 0,
              "无底色特效 + 两颗同色普通宝石不算三连");
        CHECK(match_resolve(&b, &seed, rounds, MAX_CASCADE) == 0, "通配段不会触发级联");
        CHECK(b.grid[3][0] == GEM_ROW, "特效没有被误消掉");

        quiet_board(&vb);
        match_reset();
        vb.grid[2][5] = GEM_COL;  /* 纵向无底色特效 */
        vb.grid[3][5] = GEM_G;
        vb.grid[4][5] = GEM_G;
        match_scan(&vb, &scan);
        CHECK((scan.cells.bits & (1ULL << (2 * BOARD_COLS + 5))) == 0 &&
              (scan.cells.bits & (1ULL << (3 * BOARD_COLS + 5))) == 0 &&
              (scan.cells.bits & (1ULL << (4 * BOARD_COLS + 5))) == 0,
              "纵段特效同样不能当通配符");
    }

    printf("== 16b. 炸弹底色不能取特效标记 ==\n");
    {
        board_t b;
        match_result_t scan;
        int bomb = 0;

        quiet_board(&b);
        match_reset();
        for (int c = 1; c <= 3; ++c) b.grid[3][c] = GEM_R;  /* 横三 */
        b.grid[3][4] = GEM_G;                                /* 截断 */
        for (int r = 2; r <= 4; ++r) b.grid[r][2] = GEM_R;  /* 竖三 */
        b.grid[1][2] = GEM_G;                                /* 两端截断 */
        b.grid[5][2] = GEM_G;

        match_scan(&b, &scan);
        CHECK(scan.crossed >= 1, "横三与竖三形成交叉");
        for (int i = 0; i < scan.special_count; ++i) {
            if (scan.special_kind[i] == FX_BOMB &&
                scan.special_pos[i].r == 3 && scan.special_pos[i].c == 2) {
                bomb = 1;
                CHECK(scan.special_color[i] == GEM_R, "炸弹底色取同段普通宝石红色");
            }
        }
        CHECK(bomb, "交叉格生成了炸弹");

        /* 交叉格本身是无底色特效时，不能再当通配符生成炸弹 */
        quiet_board(&b);
        match_reset();
        b.grid[3][1] = GEM_R;
        b.grid[3][2] = GEM_CROSS;
        b.grid[3][3] = GEM_R;
        b.grid[2][2] = GEM_R;
        b.grid[4][2] = GEM_R;
        b.grid[1][2] = GEM_G;
        b.grid[5][2] = GEM_G;
        match_scan(&b, &scan);
        CHECK(scan.crossed == 0, "无底色交叉特效不构成 T/L 炸弹");
    }

    printf("== 17. 特殊宝石下落后保留类型和底色 ==\n");
    {
        board_t b;
        unsigned seed = 1u;
        round_t rounds[MAX_CASCADE];

        quiet_board(&b);
        for (int c = 0; c < 5; ++c) b.grid[0][c] = GEM_R;  /* 五连生成彩虹 */
        b.grid[0][5] = GEM_G;                              /* 截断，避免六连 */
        b.grid[1][0] = GEM_P;                              /* 截断下一行三连 */
        b.grid[1][1] = GEM_G;
        b.grid[1][2] = GEM_G;                              /* 彩虹正下方同轮消除 */
        b.grid[1][3] = GEM_G;

        match_reset();
        CHECK(match_resolve(&b, &seed, rounds, 1) == 1, "同轮生成彩虹并发生下落");
        CHECK(b.grid[1][2] == GEM_CROSS, "彩虹从 (0,2) 下落到 (1,2)");
        CHECK(match_fx_kind((cell_t){ 1, 2 }) == FX_RAINBOW,
              "下落后仍是彩虹，没有被兜底成炸弹");
        CHECK(match_fx_color((cell_t){ 1, 2 }) == GEM_R, "下落后保留原底色");
    }

    printf("== 18. 无效交换与撤销后特效旁路表不残留 ==\n");
    {
        board_t init;
        game_t g, g2;
        cell_t a = { 0, 2 }, b = { 1, 2 }, sp = { 0, 2 };
        turn_result_t tr;
        unsigned use_seed = 41u;
        int found = 0;

        quiet_board(&init);
        init.grid[0][0] = GEM_R; init.grid[0][1] = GEM_R;
        init.grid[0][2] = GEM_G; init.grid[0][3] = GEM_R;
        init.grid[1][2] = GEM_R;              /* 交换后第 0 行前 4 格 RRRR */

        /* 找一个四连后特效没被后续级联吃掉的种子 */
        for (unsigned seed = 41u; seed < 200u; ++seed) {
            game_new_with_board(&g, 2, seed, &init);   /* 第 3 关目标分高，避免本轮直接通关 */
            if (controller_attempt_swap(&g, a, b, &tr) == 1 &&
                tr.status == STATUS_PLAYING &&
                (int)g.b.grid[sp.r][sp.c] >= (int)GEM_CROSS &&
                match_fx_kind(sp) == FX_ROW &&
                match_fx_color(sp) == GEM_R) {
                use_seed = seed;
                found = 1;
                break;
            }
        }
        CHECK(found, "找到四连后特效留在棋盘上的局面");
        CHECK(match_fx_kind(sp) == FX_ROW, "生成后类型是横");
        CHECK(match_fx_color(sp) == GEM_R, "生成后底色是红");

        if (found) {
            /* 找一颗相邻普通宝石，且交换后不会形成消除 */
            static const int dr[4] = { -1, 1, 0, 0 };
            static const int dc[4] = {  0, 0,-1, 1 };
            cell_t other = { -1, -1 };
            for (int i = 0; i < 4 && other.r < 0; ++i) {
                int nr = sp.r + dr[i], nc = sp.c + dc[i];
                cell_t q;
                board_t tmp;
                match_result_t scan;
                if (!board_in_bounds(nr, nc)) continue;
                q = (cell_t){ nr, nc };
                if ((int)g.b.grid[nr][nc] >= (int)GEM_CROSS) continue;
                board_clone(&g.b, &tmp);
                board_swap(&tmp, sp, q);
                match_scan(&tmp, &scan);
                if (scan.cells.count == 0) other = q;
            }
            CHECK(other.r >= 0, "找到相邻普通宝石用于无效交换");
            if (other.r >= 0) {
                turn_result_t bad;
                CHECK(controller_attempt_swap(&g, sp, other, &bad) == 0,
                      "特效与普通宝石的无效交换被换回");
                CHECK(match_fx_kind(sp) == FX_ROW && match_fx_color(sp) == GEM_R,
                      "换回后原格保留横特效和红底色");
                CHECK(match_fx_kind(other) == FX_NONE,
                      "换回后普通格不会变成幽灵特效");
            }
        }

        /* 撤销掉一次四连，不应残留幽灵特效 */
        game_new_with_board(&g2, 2, use_seed, &init);
        CHECK(controller_attempt_swap(&g2, a, b, &tr) == 1, "重新做四连用于撤销");
        CHECK(g2.state == ST_WAIT, "撤销前状态是 WAIT");
        CHECK(g2.undo.sp > 0, "撤销栈非空");
        CHECK(controller_undo(&g2) == 1, "撤销四连成功");
        CHECK(g2.b.grid[0][2] == GEM_G, "撤销后 (0,2) 回到普通宝石");
        CHECK(match_fx_kind((cell_t){ 0, 2 }) == FX_NONE, "撤销后没有幽灵横特效");
    }

    test_item_apis();

    test_use_limits();
    test_minimum_testset_extra();
    test_special_special_swap();
    test_fx_save_roundtrip();
    test_animation_fx_snapshots();

    printf("\n%s（失败 %d 项）\n", fails ? ">>> 有用例失败" : ">>> 全部通过", fails);
    return fails ? 1 : 0;
}
