#include "graph.h"

static const int DR[4] = { -1, 1, 0, 0 };
static const int DC[4] = { 0, 0,-1, 1 };

int graph_bfs_region(const board_t* b, cell_t start, cellset_t* out)
{
    queue_t q;
    queue_init(&q);
    out->count = 0;
    out->bits = 0;

    gem_t color = b->grid[start.r][start.c];
    if (color == GEM_EMPTY) return 0;

    int sid = start.r * BOARD_COLS + start.c;
    queue_push(&q, sid);
    out->bits |= 1ULL << sid;
    out->cells[out->count++] = start;

    while (q.size > 0) {
        int cur;
        queue_pop(&q, &cur);
        int r = cur / BOARD_COLS, c = cur % BOARD_COLS;
        for (int k = 0; k < 4; ++k) {
            int nr = r + DR[k], nc = c + DC[k];
            if (nr < 0 || nr >= BOARD_ROWS || nc < 0 || nc >= BOARD_COLS) continue;
            int nid = nr * BOARD_COLS + nc;
            if (out->bits & (1ULL << nid)) continue;
            if (b->grid[nr][nc] != color) continue;
            out->bits |= 1ULL << nid;
            out->cells[out->count++] = (cell_t){ nr, nc };
            queue_push(&q, nid);
        }
    }
    return out->count;
}

int graph_is_cross(const match_result_t* m, cell_t c)
{
    int id = c.r * BOARD_COLS + c.c;
    return (m->row_bits & (1ULL << id)) && (m->col_bits & (1ULL << id));
}
