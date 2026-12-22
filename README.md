# 宝石消消乐 · 数据结构综合实训（专题 06）

> 四人小组项目 ｜ C11 + Win32 GDI，**不使用 C++、STL 或任何第三方库** ｜ 2026-12

当前版本：**v1.4（新版界面、每局限次与免费提示，2026-12-23）** —— 可直接编译、可运行、可测试。

---

## 一、跑起来（30 秒）

**方式 A：直接运行**

双击仓库根目录的 `game.exe`（若不存在，先按方式 B 编译一次）。

**方式 B：从源码编译**（需要 Visual Studio 的 MSVC，`cl.exe` 在 PATH 或装了 VS 2022 Community）

```bat
build_game.bat
```

产物：`game.exe`。只依赖 Windows 自带的 `user32.lib`、`gdi32.lib`。

**操作**

| 按键 | 作用 |
|---|---|
| 鼠标左键 | 点两颗相邻的宝石交换 |
| Z | 撤销一步（含随机种子回退，重走同一步结果一致） |
| H | 提示一对可交换的坐标 |
| R | 重开本关 |
| 1 / 2 / 3 | 切换关卡（限步得分 / 收集红宝石 / 高难度得分） |

**一局的规则**：交换必须形成横向或纵向连续 ≥3 的同类宝石；消除后上方下落、顶部补充；补充后再次形成匹配则继续级联；无效交换不扣步数。

---

## 二、跑测试

```bat
:: 回合 / 计分 / 撤销 / 日志（C 模块）—— 14 组 63 条断言
build_controller.bat

:: 棋盘（A 模块）—— 8 组（需要 gcc/g++ 或自行用 cl 编译 tests.c + src/board.c）
gcc -std=c11 -Wall -Wextra -Isrc tests.c src/board.c -o a_tests.exe
a_tests.exe
```

当前预期：`tests_controller` 输出 `>>> 全部通过（失败 0 项）`；`a_tests` 输出 `ALL TESTS PASSED`。

---

## 三、目录结构

```text
src/
  gems.h        宝石枚举：0 空、1-5 普通宝石、6-8 特殊宝石、9 种类终点
  board.h/.c    棋盘：边界 / 相邻 / 交换 / 按列下落 / 补充 / 复制        （A）
  match.h/.c    匹配：扫描 / 位图去重 / 队列级联 / 提示 / 特殊宝石        （B）
  graph.h/.c    图搜索：BFS 连通块、交叉判定                              （B）
  state.h/.c    回合状态机：9 状态 + 迁移表                               （C）
  controller.h/.c 回合编排 / 计分 / 关卡 / 提示包装                       （C）
  undo.c        撤销栈：整盘快照（深度 10）+ 随机种子                     （C）
  log.c         事件日志：顺序表 + 导出 txt                               （C）
  main.c        程序入口（只调用 ui_run）                                  （集成）
  ui_win32.c    Win32 界面：窗口、双缓冲绘制、点击、HUD、快捷键            （集成，替代 D 模块初版）
data/levels.txt （待做：关卡外置）
examples/board_demo.c   A 的独立演示（不参与正式构建）
tools/tools_simulate.c  B 的批量模拟（不参与正式构建）
tests.c                  A 的棋盘测试
tests_controller.c       C 的回合测试
build_game.bat / build_controller.bat   MSVC 构建脚本
docs/C模块说明.md        给界面层的 turn_result_t 对接说明
```

---

## 四、版本记录

| 版本 | 日期 | 内容 |
|---|---|---|
| v0.1-a | 12-04 14:09 | A：`board_in_bounds / board_adjacent / board_swap` + 4096 组性质测试 |
| v0.1-b | 12-04 15:26 | B：`match_scan / match_resolve / match_find_hint`，位图去重 + 环形队列级联 |
| v0.2-a | 12-04 15:49 | A：`board_gravity / board_refill / board_clone` + `fall_t`（6 组测试） |
| v0.1-c | 12-05 16:39 | C：状态机 / 回合编排 / 计分 / 撤销栈 / 日志 / 关卡（43 条断言） |
| **v0.1** | **12-18** | **集成 A v0.2 + B + C，补 `GEM_CROSS/ROW/COL` 枚举与 `stdint.h`，新增最小可玩 Win32 界面；`main` 首次可编译、可运行、测试全过** |
| **v0.2** | **12-18** | **修复：初版界面出现不会触发的“横/竖/十”宝石（界面层尚未接入触发）→ `match.c` 增加 `MATCH_ENABLE_SPECIAL` 开关并默认关闭，5 连按普通消除处理** |
| **v0.2.1** | **12-18** | **界面窗口标题与右下角显示版本号 v0.2.1，便于确认运行的是修复后的构建** |
| **v0.2.2** | **12-18** | **修复根因：`board_refill` 用 `GEM_KIND_NUM-1` 作随机范围，枚举扩到 9 后会把 6/7/8 随机补成“十字/横/竖”→ 改用 `GEM_NORMAL_COUNT`（=5）；模拟 287 步 0 个特殊宝石** |
| **v0.3** | **12-18** | **特殊宝石启用：C 的 `attempt_swap` 接入 `match_trigger_special`（交换即触发，清除 → 下落 → 补充 → 继续级联）；`match.c` 开关改回 1** |
| **v0.3.1** | **12-18** | **按需求降低特殊宝石生成门槛：横向/纵向 4 连及以上即生成「横/竖」；L/T 交叉仍生成「十」；新增四连用例 4 条** |
| **v0.4** | **12-18** | **接入 A 的 board v0.4：开局改用 `board_init_random`；回合结束后 `board_has_move` 检测死局 → `board_shuffle` 自动重排；`controller_hint` 优先提示特殊宝石** |
| **v0.5** | **12-18** | **B：特效机制升级（4 连→直线 / ≥5 连→彩虹 / T·L 交叉→炸弹，特效当通配符、直线·炸弹靠消除激活、彩虹靠交换触发）+ Win32 动画（交换滑动/下落/金色荧光/飘分/粒子/提示音）+ `controller_save/load` 文本存档；C：`controller_hint` 适配新规则、修 CLEAR 末帧与彩虹轮 `refilled` 造成的空白；A：棋盘不变 |
| **v1.3** | **12-23** | **C：每局提示/撤销各最多 3 次，新增 `controller_use_hint` 与次数字段** |
| **v1.4** | **12-23** | **D：新版对局主界面与宝石/标题/入口图标，点击撤销提示、设置、商店和下一关，半透明结果/设置浮层，三档星级过关界面，玩法说明重绘，每局 3 次提示免费，清理 B/S/L 键盘快捷键** |

> 官方 `main` 的 v1.3 基线为 `278b29e`（每局提示/撤销各 3 次上限）；`feat/ui` 在其上完成 D 的界面改动，版本为 v1.4。

分支：`feat/board-v0.1`、`feat/board-v0.2`、`feat/match`、`feat/controller`、`integration-test`、`main`。
PR：#1（B，`feat/match`）、#2（C，`feat/controller`）。

---

## 五、分工

| 成员 | 模块 | 文件 |
|---|---|---|
| A（uuiinALS） | 棋盘与下落 | `src/gems.h`、`src/board.h/.c` |
| B（summerxqy） | 消除与级联 | `src/match.h/.c`、`src/graph.h/.c` |
| C（88112jj，组长） | 回合与计分 | `src/state.*`、`src/controller.*`、`src/undo.c`、`src/log.c` |
| D（fys-030） | 界面与交互 | 初版由集成分支补位实现：`src/ui_win32.c`、`src/main.c` |

---

## 六、已知限制（v0.4）

- 界面为最小可玩版：**暂无动画帧队列**（直接刷新），下一版（v0.2）补；
- 随机开局已改用 A 的 `board_init_random`（无三连、只用普通宝石）；回合结束后用 `board_has_move` 检测死局，`board_shuffle` 自动重排；
- 特殊宝石（十字/横/纵）已启用：四连及以上生成「横/竖」、L/T 交叉生成「十」；**与相邻宝石交换即触发**（横→清整行，竖→清整列，十→清整行+清整列），之后照常下落、补充、继续级联；
- 存档/读档未做；
- 关卡表写死在 `controller.c` 的 `LEVELS[]` 中。

---

## 附：棋盘模块（A）原始说明

## A模块第二版 v0.2

在第一版基础上增加按列下落、移动记录、空位补充、棋盘复制，使用C11。
尚未实现无初始三连的随机开局、消除、计分、洗牌、存读档或GUI（团队集成层已另行补齐）。

- `src/gems.h`：宝石编号，0为空格，1至5为宝石；6-8 为特殊宝石（集成时补充）。
- `src/board.h`、`src/board.c`：棋盘类型及基础操作。
- `examples/board_demo.c`：固定棋盘的独立演示入口，不占用团队正式main。
- `tests.c`：独立自动测试入口，不与演示入口一起编译。
