#include "graph.h"

/* 四邻接方向偏移量：DR/DC 一一对应，组合出上(-1,0)、下(1,0)、
 * 左(0,-1)、右(0,1) 四个方向。这是图遍历中“方向数组”的标准写法，
 * 用一个 for 循环即可枚举当前顶点的所有邻居。 */
static const int DR[4] = { -1, 1, 0, 0 };
static const int DC[4] = { 0, 0,-1, 1 };

/* graph_bfs_region：广度优先搜索同色连通块
 * 算法步骤：
 *   ① 把起点编号入队，并在位图中标记已访问；
 *   ② 队列非空时循环：取出队首 cur，还原其行列 (r,c)；
 *   ③ 对 4 个方向逐一计算邻居 (nr,nc)：
 *        - 越界则跳过；
 *        - 已访问（位图为 1）则跳过 —— 同时防止重复入队与成环；
 *        - 颜色不同则跳过（不属于同一连通块）；
 *        - 否则标记入集合、追加到 cells[]、入队等待继续扩展；
 *   ④ 队列空说明连通块已完整探索，返回格子数 out->count。
 * 复杂度：每个格子最多入队一次、每条邻接边最多检查一次，O(格子数)=O(64)；
 * 空间上借助环形队列，避免了递归 BFS 的栈开销。 */

int graph_bfs_region(const board_t* b, cell_t start, cellset_t* out)
{
    queue_t q;
    queue_init(&q);
    out->count = 0;
    out->bits = 0;

    gem_t color = b->grid[start.r][start.c];   /* 目标颜色：与起点同色才算连通 */
    if (color == GEM_EMPTY) return 0;          /* 空格无颜色，无法形成连通块 */

    int sid = start.r * BOARD_COLS + start.c;
    queue_push(&q, sid);
    out->bits |= 1ULL << sid;                  /* 起点即标记“已访问”，防重复入队 */
    out->cells[out->count++] = start;

    while (q.size > 0) {
        int cur;
        queue_pop(&q, &cur);
        int r = cur / BOARD_COLS, c = cur % BOARD_COLS;   /* 一维编号还原为二维坐标 */
        for (int k = 0; k < 4; ++k) {
            int nr = r + DR[k], nc = c + DC[k];           /* 试探第 k 个方向的邻居 */
            if (nr < 0 || nr >= BOARD_ROWS || nc < 0 || nc >= BOARD_COLS) continue;  /* 越界 */
            int nid = nr * BOARD_COLS + nc;
            if (out->bits & (1ULL << nid)) continue;      /* 已访问，跳过 */
            if (b->grid[nr][nc] != color) continue;       /* 异色，不属于本连通块 */
            out->bits |= 1ULL << nid;                     /* 标记已访问并加入集合 */
            out->cells[out->count++] = (cell_t){ nr, nc };
            queue_push(&q, nid);                          /* 入队，稍后向外扩展 */
        }
    }
    return out->count;
}

/* graph_is_cross：交叉格判定
 * 把 (r,c) 压成一维编号 id，检查 match_result_t 中 row_bits 与 col_bits
 * 的第 id 位是否同时为 1：同时为 1 表示该格既在横≥3段又在竖≥3段，
 * 也就是 match_scan 中生成十字宝石的位置。时间复杂度 O(1)。 */

int graph_is_cross(const match_result_t* m, cell_t c)
{
    int id = c.r * BOARD_COLS + c.c;
    return (m->row_bits & (1ULL << id)) && (m->col_bits & (1ULL << id));
}
