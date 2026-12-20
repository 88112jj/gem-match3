/* gcc -std=c11 -Wall -Wextra tests_save.c src/save.c src/meta.c src/levelmap.c -o save_tests.exe */
#include "src/save.h"
#include "src/levelmap.h"
#ifdef NDEBUG
#undef NDEBUG  /* 测试中的读写调用必须实际执行 */
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* 在独立测试文件上模拟损坏，绝不使用玩家的正式存档。 */
static const char path[] = "a_v06_test.dat";

static void damage(long offset)
{
    FILE *file = fopen(path, "r+b");
    assert(file && fseek(file, offset, SEEK_SET) == 0);
    int old = fgetc(file);
    assert(old != EOF && fseek(file, offset, SEEK_SET) == 0);
    assert(fputc(old ^ 1, file) != EOF && fclose(file) == 0);
}

int main(void)
{
    FILE *file = fopen(path, "wbx");
    assert(file && fclose(file) == 0);
    profile_t p, loaded;
    meta_profile_init(&p);
    assert(p.levels[0].unlocked && profile_save(&p, path));
    assert(meta_finish_level(&p, 0, meta_rate(10, 20)) == 3);
    levelmap_on_clear(&p, 0);
    int next = levelmap_next(0, 0);
    assert(next >= 0 && next < MAX_LEVELS && p.levels[next].unlocked);
    /* 商店规则已移交 D 的 shop.c；这里只给档案一个等价的状态变化（果-1、提示券+1），继续测存档 */
    p.berries -= 1; p.items[0] = 1;
    assert(profile_save(&p, path) && profile_load(&loaded, path));
    assert(memcmp(&loaded, &p, sizeof p) == 0);
    printf("PASS: levels=%d capacity=%d stars=%d berries=%d items[0]=%d\n",
           levelmap_count(), MAX_LEVELS, loaded.levels[0].best_stars,
           loaded.berries, loaded.items[0]);

    /* 当地图还没开放全部关卡时，最末一个容量位置也应当能保存。 */
    p.levels[MAX_LEVELS-1].unlocked = 1;
    p.levels[MAX_LEVELS-1].best_stars = META_MAX_STARS;
    p.items[SHOP_ITEM_KINDS-1] = 5;
    assert(profile_save(&p, path) && profile_load(&loaded, path));
    assert(memcmp(&loaded, &p, sizeof p) == 0);
    profile_t invalid = p;
    invalid.levels[0].best_stars = META_MAX_STARS + 1;
    assert(!profile_save(&invalid, path));
    invalid = p;
    invalid.berries = -1;
    assert(!profile_save(&invalid, path));
    assert(profile_load(&loaded, path) && memcmp(&loaded, &p, sizeof p) == 0);
    /* 临时文件已被占用时，不能覆盖旧档或别人正在写的文件。 */
    file = fopen("a_v06_test.dat.tmp", "wbx");
    assert(file && fclose(file) == 0);
    profile_t changed = p;
    changed.berries = 0;
    assert(!profile_save(&changed, path));
    assert(remove("a_v06_test.dat.tmp") == 0);
    assert(profile_load(&loaded, path) && memcmp(&loaded, &p, sizeof p) == 0);
    puts("PASS: last slots and invalid saves preserve previous file");

    /* 依次改坏魔数、版本、长度、校验值、正文。读失败不能动内存中的档案。 */
    const long offsets[] = {0, 4, 8, 12, 16};
    meta_profile_init(&loaded);
    profile_t before = loaded;
    for (int i = 0; i < 5; ++i) {
        assert(profile_save(&p, path));
        damage(offsets[i]);
        assert(!profile_load(&loaded, path) && !memcmp(&loaded, &before, sizeof loaded));
    }
    assert(profile_save(&p, path));
    file = fopen(path, "ab");
    assert(file && fputc(0, file) != EOF && fclose(file) == 0);
    assert(!profile_load(&loaded, path));
    file = fopen(path, "wb");
    assert(file && fwrite("PRF2", 1, 4, file) == 4 && fclose(file) == 0);
    assert(!profile_load(&loaded, path) && !memcmp(&loaded, &before, sizeof loaded));
    puts("PASS: damaged headers, checksum, truncated and oversized files");

    board_t b = {0}, copy = {0};
    b.grid[0][0] = GEM_R;
    b.grid[BOARD_ROWS-1][BOARD_COLS-1] = GEM_CROSS;
    assert(board_save(&b, path) && board_load(&copy, path));
    assert(!memcmp(&b, &copy, sizeof b) && !profile_load(&loaded, path));
    assert(profile_save(&p, path) && !board_load(&copy, path));
    assert(!memcmp(&b, &copy, sizeof b));
    assert(remove(path) == 0);
    assert(!board_load(&copy, path) && !profile_load(&loaded, path));
    assert(!profile_save(NULL, path) && !board_save(&b, NULL));
    puts("PASS: board, wrong file type, missing file and null inputs");
    return 0;
}
