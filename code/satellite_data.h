#ifndef SATELLITE_DATA_H
#define SATELLITE_DATA_H

#include <stdbool.h>

#include "graph.h"

enum { SAT_COUNT = 114, SAT_SAMPLE_COUNT = 186, SAT_TIMESTAMP_SIZE = 25 };

/* Samples are numbered from 1 after the header. positions[0] is Sat001. */
bool load_satellite_snapshot(const char *directory, int sample,
                             Position positions[SAT_COUNT],
                             char timestamp[SAT_TIMESTAMP_SIZE]);

#endif
