#include "save.h"
#include <stdio.h>
#include <string.h>

/* 前四字节是文件类型和版本。后面整块写入结构体，只供同布局的程序使用。
   结构体布局变化时要升级版本。魔数只能识别格式，不能检测所有数据损坏。 */
static int write_block(const char *path, const char *tag, const void *data, size_t size)
{
    if (!path || !*path) return 0;
    FILE *file = fopen(path, "wb");
    if (!file) return 0;
    int ok = fwrite(tag, 1, 4, file) == 4 && fwrite(data, size, 1, file) == 1;
    if (fclose(file) != 0) ok = 0; /* 缓冲区最后写入时也可能失败 */
    return ok;
}

static int read_block(const char *path, const char *tag, void *data, size_t size)
{
    if (!path || !*path) return 0;
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    char header[4]; /* 固定四字节，没有字符串结束符，用 memcmp 比较 */
    int ok = fread(header, 1, 4, file) == 4 && memcmp(header, tag, 4) == 0
          && fread(data, size, 1, file) == 1;
    if (ok && (fgetc(file) != EOF || ferror(file))) ok = 0; /* 多余数据也拒绝 */
    if (fclose(file) != 0) ok = 0;
    return ok;
}

static int valid_board(const board_t *b)
{
    if (!b) return 0;
    for (int r = 0; r < BOARD_ROWS; ++r)
        for (int c = 0; c < BOARD_COLS; ++c)
            if (b->grid[r][c] < GEM_EMPTY || b->grid[r][c] >= GEM_KIND_NUM)
                return 0;
    return 1;
}

static int valid_profile(const profile_t *p)
{
    if (!p || p->fruit < 0) return 0;
    for (int i = 0; i < PROFILE_LEVEL_CAP; ++i) {
        if (p->unlocked[i] != 0 && p->unlocked[i] != 1) return 0;
        if (p->stars[i] < 0 || p->stars[i] > 3) return 0;
    }
    for (int i = 0; i < PROFILE_ITEM_CAP; ++i)
        if (p->items[i] < 0) return 0;
    return 1;
}

int board_save(const board_t *b, const char *path)
{
    /* sizeof *b 取整张棋盘的大小，sizeof b 只能得到指针大小。 */
    return valid_board(b) && write_block(path, "BRD1", b, sizeof *b);
}

int board_load(board_t *b, const char *path)
{
    board_t tmp;
    if (!b || !read_block(path, "BRD1", &tmp, sizeof tmp) || !valid_board(&tmp))
        return 0;
    *b = tmp; /* 先读到临时变量，全部检查通过再替换原棋盘 */
    return 1;
}

int profile_save(const profile_t *p, const char *path)
{
    return valid_profile(p) && write_block(path, "PRF1", p, sizeof *p);
}

int profile_load(profile_t *p, const char *path)
{
    profile_t tmp;
    if (!p || !read_block(path, "PRF1", &tmp, sizeof tmp) || !valid_profile(&tmp))
        return 0;
    *p = tmp;
    return 1;
}
