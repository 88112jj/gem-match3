/* gcc -std=c11 -Wall -Wextra tests_save.c src/save.c -o save_tests.exe */
#include "src/save.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    const char *path = "a_save_test.tmp";
    FILE *f = fopen(path, "wbx"); /* 已有同名文件就停止，避免覆盖玩家数据 */
    assert(f && fclose(f) == 0);
    board_t b = {0}, copy = {0};
    b.grid[0][1] = GEM_R;
    b.grid[7][7] = GEM_CROSS;
    assert(board_save(&b, path) && board_load(&copy, path));
    assert(memcmp(&b, &copy, sizeof b) == 0);
    profile_t p = {0}, q = {0};
    p.unlocked[0] = p.unlocked[3] = 1;
    p.stars[0] = 3;
    p.fruit = 29;
    p.items[2] = 4;
    assert(!profile_load(&q, path));
    assert(profile_save(&p, path) && profile_load(&q, path));
    assert(memcmp(&p, &q, sizeof p) == 0);
    assert(!board_load(&copy, path) && memcmp(&b, &copy, sizeof b) == 0);
    puts("PASS: board/profile round trips and type checks");

    q.stars[0] = 4;
    assert(!profile_save(&q, path));
    f = fopen(path, "wb");
    assert(f && fwrite("PRF1", 1, 4, f) == 4 && fclose(f) == 0);
    assert(!profile_load(&p, path) && p.fruit == 29); /* 缺少正文 */
    f = fopen(path, "ab");
    assert(f && fwrite(&q, sizeof q, 1, f) == 1 && fclose(f) == 0);
    assert(!profile_load(&p, path) && p.stars[0] == 3); /* 正文星数非法 */
    assert(remove(path) == 0);
    assert(!board_load(&copy, path) && !board_save(NULL, path));
    assert(!profile_save(&p, NULL) && !profile_load(NULL, path));
    puts("PASS: wrong size, invalid stars, missing file and null inputs");
    return 0;
}
