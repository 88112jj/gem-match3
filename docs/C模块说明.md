# C 模块说明（回合 / 计分 / 撤销 / 日志）

> 负责人：C　｜　分支：`feat/controller`　｜　状态：v0.2，43 条用例全部通过

## 一、这个模块负责什么

玩家每点一次宝石，这个模块负责把它变成**一个完整的回合**：

```
点击 → 合法性检查 → 快照入栈 → 交换 → 试消
                                        ├─ 无匹配 → 换回、步数不扣、栈弹出
                                        └─ 有匹配 → 级联（交给 B）→ 计分 → 关卡判定
```

对外只有两个入口：`controller_attempt_swap()` 和 `controller_undo()`。D 不需要知道棋盘存在。

## 二、文件与职责

| 文件 | 职责 | 行数 |
|---|---|---|
| `src/state.h` / `src/state.c` | 9 个回合状态 + 迁移表，非法跳转被断言拦住 | 60 |
| `src/controller.h` | 对外契约：`game_t`、`turn_result_t`、`undo_stack_t`、`event_log_t` | 91 |
| `src/controller.c` | 回合编排、计分、关卡判定 | 251 |
| `src/undo.c` | 撤销栈：整盘快照，深度 10，含随机种子 | 41 |
| `src/log.c` | 事件日志：顺序表 + 导出 txt | 33 |
| `tests_controller.c` | 8 组 43 条断言 | 199 |
| `build_controller.bat` | 一键编译运行（MSVC，自动找 vcvars） | 36 |

## 三、给 D 的对接说明（只依赖 `turn_result_t`）

```c
typedef struct {
    int           valid;        /* 0=无效交换，1=有效 */
    int           score_gained; /* 本回合得分 */
    int           round_count;  /* 级联轮数，1 表示只有一轮 */
    int           max_cascade;  /* 同 round_count，便于播"连击 xN"飘字 */
    round_t       rounds[MAX_CASCADE];
    turn_status_t status;       /* PLAYING / WIN / LOSE */
    char          message[64];  /* 直接显示在 HUD 上的一句话 */
} turn_result_t;
```

每轮的结构（由 B 填充，C 原样转交）：

```c
typedef struct {
    int       index;       /* 第几轮，从 1 开始，用于倍率与飘字 */
    cellset_t cleared;     /* 本轮消除的格子坐标 */
    board_t   before;      /* 消除前整盘快照 */
    board_t   after;       /* 下落补充后整盘快照 */
    int       score;       /* 基础分（B 填），C 已乘好倍率写入 turn_result.score_gained */
} round_t;
```

**D 的动画只需两件事**：

1. 对每轮 `before` 和 `after` 做 diff —— 哪些格子消失了、哪一列少了几格、顶上补了什么；
2. 按 `round_count` 依次播放，每轮显示 `index` 作为连击数。

`valid == 0` 时不要播消除动画，抖动一下并把 `message` 显示出来即可。

## 四、状态机

```
WAIT ──► SWAP ──► VALIDATE ──► SCAN ──► CLEAR ──► FALL ──► RESCAN ──┐
  ▲                   │          │                          ▲       │
  │                   │          └──────────────────────────┘       │
  └───────────────────┘                    有新匹配则继续           │
                                             无匹配则 SETTLE ◄──────┘
                                                    │
                                          ┌─────────┴─────────┐
                                          ▼                   ▼
                                        WAIT                OVER
```

只有 `WAIT` 状态接受输入。动画期间玩家乱点会被直接拒绝，**且不扣步数**。

## 五、计分规则

| 项 | 规则 |
|---|---|
| 基础分 | B 的 `round_t.score`（普通格每格 10 分） |
| 级联倍率 | 第 n 轮 × n，**上限 5 倍** |
| 无效交换 | 不得分、不扣步数、棋盘恢复原状 |

## 六、撤销为什么存随机种子

只恢复棋盘、分数、步数是不够的：`board_refill` 依赖 `seed`，不恢复种子，撤销后重走同一步会补出不同的宝石。

```c
typedef struct {
    board_t  snap[UNDO_DEPTH];
    int      score[UNDO_DEPTH];
    int      moves[UNDO_DEPTH];
    int      collected[UNDO_DEPTH];
    unsigned seed[UNDO_DEPTH];      /* ← 关键 */
    int      sp;
} undo_stack_t;
```

对应测试：

```
== 4b. 撤销后重走同一步必须完全复现（种子）====
  PASS  撤销把随机种子也回退了
  PASS  重走同一步，棋盘完全一致（补出的宝石相同）
  PASS  重走同一步，分数一致
  PASS  重走同一步，种子状态一致
```

## 七、怎么跑测试

```bat
build_controller.bat
```

需要 `src\` 下同时存在 `board.c`、`match.c`、`graph.c`（A 和 B 的模块）。

预期输出：

```
== 1. 状态机 ==  6 条
== 2. 无效交换 ==  6 条
== 3. 有效交换 ==  8 条
== 4. 撤销 ==  7 条
== 4b. 种子复现 ==  4 条
== 5. 边界 ==  5 条
== 6. 计分倍率 ==  4 条
== 7. 关卡 ==  4 条
== 8. 日志 ==  3 条
>>> 全部通过（失败 0 项）
```

## 八、当前阻塞（合并前必须解决）

| 阻塞 | 归属 | 处理 |
|---|---|---|
| `gems.h` 缺 `GEM_CROSS` / `GEM_ROW` / `GEM_COL` | A | 加 3 行，`GEM_KIND_NUM` 变 9 |
| `match.h` 缺 `#include <stdint.h>` | B | 加 1 行 |
| `board_init_random` 未提供 | A | 现用 `dev_board_new()` 占位，交付后改一行 |

## 九、未完成项（排期）

| 项 | 计划 | 说明 |
|---|---|---|
| 特殊宝石触发接入 | 第 15 周 | 需要 `board_clear_at`，属扩展项 |
| 洗牌（无解时） | 第 15 周 | 依赖 A 的 `board_shuffle` |
| 存档 / 读档 | 第 15 周 | A 存 `board_t`，C 存整个 `game_t` |
| 关卡数据外置 | 第 15 周 | 现在写死在 `controller.c` 的 `LEVELS[]` 表里 |
