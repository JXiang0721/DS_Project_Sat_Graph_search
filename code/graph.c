#include "graph.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct Edge {
    size_t satellite_id;
    double distance;
    struct Edge *next;
} Edge;

typedef struct {
    Position position;
    Edge *neighbors;
} Vertex;

struct Graph {
    size_t satellite_count;
    size_t edge_count;
    Vertex *vertices;
};

typedef struct {
    double distance;
    size_t previous_id;
    double previous_distance;
    bool settled;
} SearchState;

static double satellite_distance(Position first, Position second)
{
    return hypot(hypot(first.x - second.x, first.y - second.y), first.z - second.z);
}

static bool add_link(Graph *graph, size_t first_id, size_t second_id, double distance)
{
    Edge *forward = malloc(sizeof(*forward));
    Edge *reverse = malloc(sizeof(*reverse));
    if (forward == NULL || reverse == NULL) {
        free(forward);
        free(reverse);
        return false;
    }

    Vertex *first = &graph->vertices[first_id];
    Vertex *second = &graph->vertices[second_id];
    *forward = (Edge){second_id, distance, first->neighbors};
    *reverse = (Edge){first_id, distance, second->neighbors};
    first->neighbors = forward;
    second->neighbors = reverse;
    ++graph->edge_count;
    return true;
}

Graph *graph_create(const Position positions[], size_t satellite_count,
                    double max_distance)
{
    if (positions == NULL || satellite_count == 0 || satellite_count == SIZE_MAX ||
        !isfinite(max_distance) || max_distance < 0.0) {
        return NULL;
    }

    Graph *graph = malloc(sizeof(*graph));
    if (graph == NULL) {
        return NULL;
    }

    *graph = (Graph){.satellite_count = satellite_count};
    graph->vertices = calloc(satellite_count + 1, sizeof(*graph->vertices));
    if (graph->vertices == NULL) {
        graph_destroy(graph);
        return NULL;
    }

    /* Index vertices by their public IDs and leave slot zero unused. */
    for (size_t id = 1; id <= satellite_count; ++id) {
        Position position = positions[id - 1];
        if (!isfinite(position.x) || !isfinite(position.y) || !isfinite(position.z)) {
            graph_destroy(graph);
            return NULL;
        }
        graph->vertices[id].position = position;
    }

    /* Visit pairs in descending order so prepended neighbors end up sorted. */
    for (size_t first = satellite_count; first > 0; --first) {
        for (size_t second = satellite_count; second > first; --second) {
            double distance = satellite_distance(graph->vertices[first].position,
                                                 graph->vertices[second].position);
            if (distance <= max_distance && !add_link(graph, first, second, distance)) {
                graph_destroy(graph);
                return NULL;
            }
        }
    }

    return graph;
}

void graph_destroy(Graph *graph)
{
    if (graph == NULL) {
        return;
    }

    if (graph->vertices != NULL) {
        for (size_t id = 1; id <= graph->satellite_count; ++id) {
            Edge *edge = graph->vertices[id].neighbors;
            while (edge != NULL) {
                Edge *next = edge->next;
                free(edge);
                edge = next;
            }
        }
    }

    free(graph->vertices);
    free(graph);
}

size_t graph_edge_count(const Graph *graph)
{
    return graph->edge_count;
}

void graph_print_distances(const Graph *graph)
{
    size_t pairs = 0;
    for (size_t first = 1; first < graph->satellite_count; ++first) {
        for (size_t second = first + 1; second <= graph->satellite_count; ++second) {
            double distance = satellite_distance(graph->vertices[first].position,
                                                 graph->vertices[second].position);
            printf("Sat%03zu <-> Sat%03zu   %12.3f km\n", first, second, distance);
            ++pairs;
        }
    }
    printf("Total pairs: %zu\n", pairs);
}

void graph_print_adjacency(const Graph *graph)
{
    for (size_t id = 1; id <= graph->satellite_count; ++id) {
        const Edge *edge = graph->vertices[id].neighbors;
        printf("Sat%03zu", id);
        if (edge == NULL) {
            printf(" (no neighbors)");
        }
        for (; edge != NULL; edge = edge->next) {
            printf(" -> Sat%03zu", edge->satellite_id);
        }
        putchar('\n');
    }
    printf("Total links: %zu\n", graph->edge_count);
}

static bool valid_id(const Graph *graph, size_t satellite_id)
{
    return satellite_id > 0 && satellite_id <= graph->satellite_count;
}

static void print_link(size_t first_id, size_t second_id, double distance)
{
    printf("Sat%03zu -> Sat%03zu   %12.3f km\n", first_id, second_id, distance);
}

void graph_print_neighbors(const Graph *graph, size_t satellite_id)
{
    if (!valid_id(graph, satellite_id)) {
        return;
    }

    printf("Neighbors of Sat%03zu:\n", satellite_id);
    size_t count = 0;
    for (const Edge *edge = graph->vertices[satellite_id].neighbors;
         edge != NULL; edge = edge->next) {
        print_link(satellite_id, edge->satellite_id, edge->distance);
        ++count;
    }
    printf("Direct neighbors: %zu\n", count);
}

bool graph_print_dfs(const Graph *graph, size_t start_id)
{
    if (!valid_id(graph, start_id)) {
        return false;
    }

    bool *visited = calloc(graph->satellite_count + 1, sizeof(*visited));
    const Edge **stack = malloc(graph->satellite_count * sizeof(*stack));
    if (visited == NULL || stack == NULL) {
        free(visited);
        free(stack);
        return false;
    }

    printf("DFS from Sat%03zu:\n", start_id);
    printf("Visited Sat%03zu\n", start_id);
    visited[start_id] = true;
    size_t count = 1;
    size_t depth = 1;
    stack[0] = graph->vertices[start_id].neighbors;

    /* Each stack entry remembers where to resume scanning a vertex. */
    while (depth > 0) {
        const Edge *edge = stack[depth - 1];
        if (edge == NULL) {
            --depth;
            continue;
        }

        stack[depth - 1] = edge->next;
        size_t next_id = edge->satellite_id;
        if (!visited[next_id]) {
            visited[next_id] = true;
            stack[depth++] = graph->vertices[next_id].neighbors;
            ++count;
            printf("Visited Sat%03zu\n", next_id);
        }
    }

    printf("Visited satellites: %zu\n", count);
    free(stack);
    free(visited);
    return true;
}

static void find_shortest_path(const Graph *graph, SearchState state[],
                               size_t start_id, size_t end_id)
{
    for (size_t id = 1; id <= graph->satellite_count; ++id) {
        state[id].distance = INFINITY;
    }
    state[start_id].distance = 0.0;

    for (;;) {
        size_t current = 0;
        double nearest = INFINITY;

        /* An ascending scan settles the lower ID first when costs tie. */
        for (size_t id = 1; id <= graph->satellite_count; ++id) {
            if (!state[id].settled && state[id].distance < nearest) {
                current = id;
                nearest = state[id].distance;
            }
        }

        if (current == 0 || current == end_id) {
            return;
        }

        state[current].settled = true;
        for (const Edge *edge = graph->vertices[current].neighbors;
             edge != NULL; edge = edge->next) {
            SearchState *next = &state[edge->satellite_id];
            double candidate = nearest + edge->distance;
            if (!next->settled && candidate < next->distance) {
                next->distance = candidate;
                next->previous_id = current;
                next->previous_distance = edge->distance;
            }
        }
    }
}

bool graph_print_shortest_path(const Graph *graph, size_t start_id, size_t end_id)
{
    if (!valid_id(graph, start_id) || !valid_id(graph, end_id)) {
        return false;
    }

    SearchState *state = calloc(graph->satellite_count + 1, sizeof(*state));
    if (state == NULL) {
        return false;
    }

    find_shortest_path(graph, state, start_id, end_id);
    if (isinf(state[end_id].distance)) {
        printf("No path from Sat%03zu to Sat%03zu.\n", start_id, end_id);
        free(state);
        return true;
    }

    size_t *path = malloc(graph->satellite_count * sizeof(*path));
    if (path == NULL) {
        free(state);
        return false;
    }

    size_t hops = 0;
    for (size_t id = end_id; id != start_id; id = state[id].previous_id) {
        path[hops++] = id;
    }

    printf("Shortest distance from Sat%03zu to Sat%03zu: %.3f km\n",
           start_id, end_id, state[end_id].distance);
    printf("Shortest path: Sat%03zu", start_id);
    for (size_t step = hops; step > 0; --step) {
        printf(" -> Sat%03zu", path[step - 1]);
    }
    printf("\nHop count: %zu\n", hops);

    for (size_t step = hops; step > 0; --step) {
        size_t id = path[step - 1];
        print_link(state[id].previous_id, id, state[id].previous_distance);
    }

    free(path);
    free(state);
    return true;
}
