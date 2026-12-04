#ifndef GRAPH_H
#define GRAPH_H

#include "match.h"

/* 从 start 出发 BFS 找同色四邻接连通块，结果写入 out，返回块大小 */
int graph_bfs_region(const board_t* b, cell_t start, cellset_t* out);

/* 判断某格是否同时属于横≥3段和竖≥3段（交叉格） */
int graph_is_cross(const match_result_t* m, cell_t c);

#endif
