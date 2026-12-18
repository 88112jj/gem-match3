#include "save.h"
#include <stdio.h>
#include <string.h>

#include <stdint.h>
#ifdef _WIN32
#include <windows.h>
#endif

/* 文件依次存放：4 字节魔数、版本、正文长度、校验值、整个结构体。
   旧版没有校验值，不能直接混读。若字段含义变化，即使大小没变也要升级版本。 */
#define SAVE_VERSION 2u

/* FNV-1a 逐字节计算校验值，用来发现意外损坏，不用于防作弊。 */
static uint32_t checksum(const void *data, size_t size)
{
    const unsigned char *bytes = data;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i]; /* 将当前字节混入已有结果 */
        hash *= 16777619u;
    }
    return hash;
}

static int write_block(const char *path, const char *tag, const void *data, size_t size)
{
    if (!path || !*path) return 0;
    /* 临时文件和正式文件放在同一目录。写完、关闭成功才替换旧档。 */
    char temp[1024];
    int n = snprintf(temp, sizeof temp, "%s.tmp", path);
    if (n < 0 || (size_t)n >= sizeof temp) return 0;
    FILE *file = fopen(temp, "wbx"); /* x 表示同名临时文件已存在就退出 */
    if (!file) return 0;
    uint32_t header[3] = {SAVE_VERSION, (uint32_t)size, checksum(data, size)};
    int ok = fwrite(tag, 1, 4, file) == 4
          && fwrite(header, sizeof header, 1, file) == 1
          && fwrite(data, size, 1, file) == 1;
    if (fclose(file) != 0) ok = 0;
    if (ok) {
#ifdef _WIN32
        /* Windows 下普通 rename 不能直接覆盖已有文件。 */
        ok = MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
        ok = rename(temp, path) == 0;
#endif
    }
    if (!ok) remove(temp); /* 只清理本次成功创建的临时文件 */
    return ok;
}

static int read_block(const char *path, const char *tag, void *data, size_t size)
{
    if (!path || !*path) return 0;
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    char magic[4];
    uint32_t header[3];
    /* && 从左向右检查，任何一步失败就停止，不按文件中的长度申请内存。 */
    int ok = fread(magic, 1, 4, file) == 4 && memcmp(magic, tag, 4) == 0
          && fread(header, sizeof header, 1, file) == 1
          && header[0] == SAVE_VERSION && header[1] == size
          && fread(data, size, 1, file) == 1
          && checksum(data, size) == header[2]
          && fgetc(file) == EOF && !ferror(file);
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
    if (!p || p->berries < 0) return 0;
    for (int i = 0; i < MAX_LEVELS; ++i) {
        if (p->levels[i].unlocked != 0 && p->levels[i].unlocked != 1) return 0;
        if (p->levels[i].best_stars < 0 || p->levels[i].best_stars > META_MAX_STARS) return 0;
    }
    for (int i = 0; i < SHOP_ITEM_KINDS; ++i)
        if (p->items[i] < 0) return 0;
    return 1;
}

int board_save(const board_t *b, const char *path)
{
    /* sizeof *b 取整张棋盘的大小，sizeof b 只能得到指针大小。 */
    return valid_board(b) && write_block(path, "BRD2", b, sizeof *b);
}

int board_load(board_t *b, const char *path)
{
    board_t tmp;
    if (!b || !read_block(path, "BRD2", &tmp, sizeof tmp) || !valid_board(&tmp))
        return 0;
    *b = tmp; /* 先读到临时变量，全部检查通过再替换原棋盘 */
    return 1;
}

int profile_save(const profile_t *p, const char *path)
{
    return valid_profile(p) && write_block(path, "PRF2", p, sizeof *p);
}

int profile_load(profile_t *p, const char *path)
{
    profile_t tmp;
    if (!p || !read_block(path, "PRF2", &tmp, sizeof tmp) || !valid_profile(&tmp))
        return 0;
    *p = tmp;
    return 1;
}
