/* 資料結構期末專題：使用圖狀資料結構模擬衛星網路
 * 組員：吳嘉祥、許柏弘
 */
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "graph.h"
#include "satellite_data.h"
#include "text_line.h"

static const double default_max_distance_km = 2000.0;

static void print_usage(FILE *stream, const char *program)
{
    fprintf(stream,
            "Usage: %s [--sample N] [--data-dir PATH] [--max-distance KM]\n"
            "       %s --help\n"
            "\n"
            "  --sample N         Select a sample from 1 to %d (default: random).\n"
            "  --data-dir PATH    Read data from PATH (default: sat_data or ../sat_data).\n"
            "  --max-distance KM  Set the link distance limit in km (default: %.0f).\n"
            "  --help             Print this help and exit.\n",
            program, program, SAT_SAMPLE_COUNT, default_max_distance_km);
}

static bool parse_number(const char *text, int minimum, int maximum, int *result)
{
    char *end;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (end == text || errno == ERANGE || value < minimum || value > maximum) {
        return false;
    }

    while (isspace((unsigned char)*end)) {
        ++end;
    }
    if (*end != '\0') {
        return false;
    }

    *result = (int)value;
    return true;
}

static bool read_number(const char *prompt, int minimum, int maximum, int *result)
{
    char line[128];
    for (;;) {
        printf("%s (%d-%d): ", prompt, minimum, maximum);
        fflush(stdout);
        TextLineStatus status = read_text_line(stdin, line, sizeof(line));
        if (status == TEXT_LINE_EOF || status == TEXT_LINE_READ_ERROR) {
            return false;
        }
        if (status == TEXT_LINE_OK && parse_number(line, minimum, maximum, result)) {
            return true;
        }
        printf("Enter a whole number from %d to %d.\n", minimum, maximum);
    }
}

static const char *default_data_directory(void)
{
    struct stat info;
    if (stat("sat_data", &info) == 0 && S_ISDIR(info.st_mode)) {
        return "sat_data";
    }
    if (stat("../sat_data", &info) == 0 && S_ISDIR(info.st_mode)) {
        return "../sat_data";
    }
    return "sat_data";
}

static bool parse_max_distance(const char *text, double *distance)
{
    char *end;
    errno = 0;
    double value = strtod(text, &end);
    if (end == text || errno == ERANGE || !isfinite(value) || value < 0.0) {
        return false;
    }

    while (isspace((unsigned char)*end)) {
        ++end;
    }
    if (*end != '\0') {
        return false;
    }

    *distance = value == 0.0 ? 0.0 : value;
    return true;
}

static int run_menu(const Graph *graph)
{
    int mode;
    int start;
    int end;

    for (;;) {
        puts("\n1. List all satellite pair distances"
             "\n2. Show adjacency lists"
             "\n3. Show distances to direct neighbors"
             "\n4. Depth-first search (DFS)"
             "\n5. Shortest path (Dijkstra)"
             "\n6. Quit");

        if (!read_number("Select a mode", 1, 6, &mode)) {
            break;
        }

        switch (mode) {
        case 1:
            graph_print_distances(graph);
            break;
        case 2:
            graph_print_adjacency(graph);
            break;
        case 3:
            if (!read_number("Satellite ID", 1, SAT_COUNT, &start)) {
                return ferror(stdin) ? EXIT_FAILURE : EXIT_SUCCESS;
            }
            graph_print_neighbors(graph, (size_t)start);
            break;
        case 4:
            if (!read_number("Satellite ID", 1, SAT_COUNT, &start)) {
                return ferror(stdin) ? EXIT_FAILURE : EXIT_SUCCESS;
            }
            if (!graph_print_dfs(graph, (size_t)start)) {
                fputs("Could not allocate memory for DFS.\n", stderr);
                return EXIT_FAILURE;
            }
            break;
        case 5:
            if (!read_number("Start satellite ID", 1, SAT_COUNT, &start) ||
                !read_number("End satellite ID", 1, SAT_COUNT, &end)) {
                return ferror(stdin) ? EXIT_FAILURE : EXIT_SUCCESS;
            }
            if (!graph_print_shortest_path(graph, (size_t)start, (size_t)end)) {
                fputs("Could not allocate memory for the shortest-path search.\n", stderr);
                return EXIT_FAILURE;
            }
            break;
        case 6:
            return EXIT_SUCCESS;
        }
    }
    return ferror(stdin) ? EXIT_FAILURE : EXIT_SUCCESS;
}

int main(int argc, char *argv[])
{
    if (argc == 2 && strcmp(argv[1], "--help") == 0) {
        print_usage(stdout, argv[0]);
        return EXIT_SUCCESS;
    }

    const char *data_directory = NULL;
    int sample = 0;
    double max_distance_km = default_max_distance_km;
    for (int index = 1; index < argc; ++index) {
        if (strcmp(argv[index], "--sample") == 0) {
            if (++index == argc || !parse_number(argv[index], 1, SAT_SAMPLE_COUNT, &sample)) {
                fprintf(stderr, "--sample requires a whole number from 1 to %d.\n", SAT_SAMPLE_COUNT);
                print_usage(stderr, argv[0]);
                return EXIT_FAILURE;
            }
        } else if (strcmp(argv[index], "--data-dir") == 0) {
            if (++index == argc || argv[index][0] == '\0') {
                fputs("--data-dir requires a directory path.\n", stderr);
                print_usage(stderr, argv[0]);
                return EXIT_FAILURE;
            }
            data_directory = argv[index];
        } else if (strcmp(argv[index], "--max-distance") == 0) {
            if (++index == argc || !parse_max_distance(argv[index], &max_distance_km)) {
                fputs("--max-distance requires a finite, non-negative number in km.\n", stderr);
                print_usage(stderr, argv[0]);
                return EXIT_FAILURE;
            }
        } else {
            fprintf(stderr, "Unknown argument: %s\n", argv[index]);
            print_usage(stderr, argv[0]);
            return EXIT_FAILURE;
        }
    }

    if (sample == 0) {
        srand((unsigned int)time(NULL));
        sample = 1 + rand() % SAT_SAMPLE_COUNT;
    }
    if (data_directory == NULL) {
        data_directory = default_data_directory();
    }

    Position positions[SAT_COUNT];
    char timestamp[SAT_TIMESTAMP_SIZE];
    if (!load_satellite_snapshot(data_directory, sample, positions, timestamp)) {
        return EXIT_FAILURE;
    }

    Graph *graph = graph_create(positions, SAT_COUNT, max_distance_km);
    if (graph == NULL) {
        fputs("Could not build the satellite graph.\n", stderr);
        return EXIT_FAILURE;
    }

    printf("Satellite Graph Search\n"
           "Sample: %d/%d\n"
           "Time: %s UTC\n"
           "Satellites: %d | Links: %zu | Maximum link distance: %.15g km\n",
           sample, SAT_SAMPLE_COUNT, timestamp, SAT_COUNT, graph_edge_count(graph),
           max_distance_km);

    const int result = run_menu(graph);
    if (ferror(stdin)) {
        perror("Could not read standard input");
    }
    puts("");
    graph_destroy(graph);
    return result;
}
