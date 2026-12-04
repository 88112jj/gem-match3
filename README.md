# gem-match3

## A模块第一版 v0.1

本版本提供8×8棋盘类型、边界检查、相邻检查及交换操作，使用C11。
尚未实现随机初始化、下落、补充、消除、计分或GUI。

- `src/gems.h`：宝石编号，0为空格，1至5为宝石，6不是宝石。
- `src/board.h`、`src/board.c`：棋盘类型及三个基础操作。
- `examples/board_demo.c`：固定棋盘的独立演示入口，不占用团队正式main。
- `tests.c`：独立自动测试入口，不与演示入口一起编译。

## 编译与运行

在项目根目录使用GCC（Windows可使用MinGW-w64）：

```sh
gcc -std=c11 -Wall -Wextra -Wpedantic -g examples/board_demo.c src/board.c -o board_demo.exe
gcc -std=c11 -Wall -Wextra -Wpedantic -g tests.c src/board.c -o board_tests.exe
```

PowerShell中运行：

```powershell
.\board_demo.exe
.\board_tests.exe
```

演示输入四个整数，如 `0 0 0 1`。坐标从0至7，分别为两个格子的行、列。
演示仅允许相邻交换，不检查交换后是否形成消除；每次运行一组数据。
自动测试成功时输出 `ALL TESTS PASSED`。

## 接口约定

- `board_in_bounds`：有效坐标返回1，否则0。
- `board_adjacent`：有效坐标上下左右相邻返回1；同格、斜角和越界返回0。
- `board_swap`：只交换内容，不判断相邻、匹配或计分。空指针或越界时不修改棋盘。
- `board_t`采用枚举数组，不能假定大小是64字节，应使用 `sizeof(board_t)`。
- 各模块共用头文件中的类型，链接 `board.c`，不要包含 `.c` 文件。

## 本版验证

使用上述警告选项编译，无警告。测试覆盖100个边界坐标、4096对合法坐标的相邻关系、4096组交换及交换两次恢复，以及空指针和非法坐标。另检查演示的合法交换、斜角、同格、越界和非数字输入。

后续按实际开发进度增加下落、补充等功能，本版不提供未实现接口。
