#include "satellite_data.h"
#include "text_line.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LINE_CAPACITY = 256 };
static const char whitespace[] = " \t\r\n\v\f";

static char *next_field(char **cursor)
{
    char *field = *cursor + strspn(*cursor, whitespace);
    char *end = field + strcspn(field, whitespace);
    *cursor = end;
    if (*end != '\0') {
        *end = '\0';
        *cursor = end + 1;
    }
    return field;
}

static bool valid_header(char *line)
{
    const char *const suffixes[] = {
        ".UTCGregorian", ".EarthMJ2000Eq.X", ".EarthMJ2000Eq.Y", ".EarthMJ2000Eq.Z"
    };
    for (size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); ++i) {
        const char *field = next_field(&line);
        size_t field_length = strlen(field);
        size_t suffix_length = strlen(suffixes[i]);
        if (field_length <= suffix_length ||
            strcmp(field + field_length - suffix_length, suffixes[i]) != 0) {
            return false;
        }
    }
    return *next_field(&line) == '\0';
}

static int parse_digits(const char *field, size_t width)
{
    int value = 0;
    for (size_t i = 0; i < width; ++i) {
        if (field[i] < '0' || field[i] > '9') {
            return -1;
        }
        value = value * 10 + (field[i] - '0');
    }
    return value;
}

static bool parse_timestamp(char **cursor, char timestamp[SAT_TIMESTAMP_SIZE])
{
    static const char *const months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    static const int month_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const char *day_field = next_field(cursor);
    const char *month_field = next_field(cursor);
    const char *year_field = next_field(cursor);
    const char *time = next_field(cursor);
    if (strlen(day_field) != 2 || strlen(year_field) != 4 || strlen(time) != 12 ||
        time[2] != ':' || time[5] != ':' || time[8] != '.') {
        return false;
    }

    int month = 0;
    while (month < 12 && strcmp(month_field, months[month]) != 0) {
        ++month;
    }
    int day = parse_digits(day_field, 2);
    int year = parse_digits(year_field, 4);
    int hour = parse_digits(time, 2);
    int minute = parse_digits(time + 3, 2);
    int second = parse_digits(time + 6, 2);
    int millis = parse_digits(time + 9, 3);
    if (year < 1 || month == 12 || day < 1 || hour < 0 || hour > 23 ||
        minute < 0 || minute > 59 || second < 0 || second > 59 || millis < 0) {
        return false;
    }

    bool leap_year = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    if (day > month_days[month] + (month == 1 && leap_year)) {
        return false;
    }

    snprintf(timestamp, SAT_TIMESTAMP_SIZE, "%s-%02d-%s %s",
             year_field, month + 1, day_field, time);
    return true;
}

static bool parse_position(char *cursor, Position *position)
{
    double coordinates[3];
    for (size_t i = 0; i < sizeof(coordinates) / sizeof(coordinates[0]); ++i) {
        const char *field = next_field(&cursor);
        char *end;
        errno = 0;
        coordinates[i] = strtod(field, &end);
        if (end == field || *end != '\0' || errno == ERANGE || !isfinite(coordinates[i])) {
            return false;
        }
    }
    if (*next_field(&cursor) != '\0') {
        return false;
    }
    *position = (Position){coordinates[0], coordinates[1], coordinates[2]};
    return true;
}

static bool read_required_line(FILE *file, const char *path, int line_number,
                               char line[LINE_CAPACITY])
{
    const char *message = "could not read line";
    switch (read_text_line(file, line, LINE_CAPACITY)) {
    case TEXT_LINE_OK:
        return true;
    case TEXT_LINE_EOF:
        message = "unexpected end of file";
        break;
    case TEXT_LINE_TOO_LONG:
        message = "line is too long";
        break;
    case TEXT_LINE_NUL:
        message = "line contains a NUL byte";
        break;
    case TEXT_LINE_READ_ERROR:
        break;
    }
    fprintf(stderr, "%s:%d: %s\n", path, line_number, message);
    return false;
}

static bool read_sample(const char *path, int sample, Position *position,
                        char timestamp[SAT_TIMESTAMP_SIZE])
{
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        return false;
    }

    char line[LINE_CAPACITY];
    bool valid = read_required_line(file, path, 1, line);
    if (valid && !valid_header(line)) {
        fprintf(stderr, "%s:1: expected UTCGregorian and EarthMJ2000Eq.X/Y/Z columns\n", path);
        valid = false;
    }
    for (int line_number = 2; valid && line_number <= sample + 1; ++line_number) {
        valid = read_required_line(file, path, line_number, line);
        if (valid && line[strspn(line, whitespace)] == '\0') {
            fprintf(stderr, "%s:%d: empty sample row\n", path, line_number);
            valid = false;
        }
    }
    fclose(file);
    if (!valid) {
        return false;
    }

    char *cursor = line;
    if (!parse_timestamp(&cursor, timestamp)) {
        fprintf(stderr, "%s:%d: invalid UTC timestamp (expected DD Mon YYYY HH:MM:SS.mmm)\n",
                path, sample + 1);
        return false;
    }
    if (!parse_position(cursor, position)) {
        fprintf(stderr, "%s:%d: expected three finite satellite coordinates\n", path, sample + 1);
        return false;
    }
    return true;
}

bool load_satellite_snapshot(const char *directory, int sample,
                             Position positions[SAT_COUNT],
                             char timestamp[SAT_TIMESTAMP_SIZE])
{
    if (sample < 1 || sample > SAT_SAMPLE_COUNT) {
        fprintf(stderr, "Sample number must be between 1 and %d.\n", SAT_SAMPLE_COUNT);
        return false;
    }
    if (directory == NULL || *directory == '\0') {
        fprintf(stderr, "Satellite data directory is empty.\n");
        return false;
    }

    size_t directory_length = strlen(directory);
    size_t path_size = directory_length + sizeof("/starlink_distance000.txt");
    char *path = malloc(path_size);
    if (path == NULL) {
        fprintf(stderr, "Could not allocate satellite data path.\n");
        return false;
    }

    Position snapshot[SAT_COUNT];
    char sample_time[SAT_TIMESTAMP_SIZE];
    char reference_time[SAT_TIMESTAMP_SIZE];
    const char *separator = directory[directory_length - 1] == '/' ? "" : "/";
    bool loaded = true;
    for (int i = 0; i < SAT_COUNT; ++i) {
        snprintf(path, path_size, "%s%sstarlink_distance%03d.txt", directory, separator, i + 1);
        if (!read_sample(path, sample, &snapshot[i], sample_time)) {
            loaded = false;
            break;
        }
        if (i == 0) {
            strcpy(reference_time, sample_time);
        } else if (strcmp(sample_time, reference_time) != 0) {
            fprintf(stderr, "%s:%d: timestamp %s does not match Sat001 (%s)\n",
                    path, sample + 1, sample_time, reference_time);
            loaded = false;
            break;
        }
    }
    free(path);

    if (loaded) {
        memcpy(positions, snapshot, sizeof(snapshot));
        strcpy(timestamp, reference_time);
    }
    return loaded;
}
