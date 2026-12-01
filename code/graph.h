#ifndef CODE_GRAPH_H_
#define CODE_GRAPH_H_

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    double x;
    double y;
    double z;
} Position;

typedef struct Graph Graph;

/* positions[0] belongs to satellite 1. The graph keeps its own copy. */
Graph *graph_create(const Position positions[], size_t satellite_count,
                    double max_distance);
void graph_destroy(Graph *graph);
size_t graph_edge_count(const Graph *graph);

void graph_print_distances(const Graph *graph);
void graph_print_adjacency(const Graph *graph);
void graph_print_neighbors(const Graph *graph, size_t satellite_id);

/* Satellite IDs range from 1 to the number of vertices. A search returns
   false on invalid input or allocation failure. */
bool graph_print_dfs(const Graph *graph, size_t start_id);
bool graph_print_shortest_path(const Graph *graph, size_t start_id, size_t end_id);

#endif
