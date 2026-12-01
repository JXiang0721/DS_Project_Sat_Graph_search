#include "text_line.h"

#include <limits.h>
#include <stdbool.h>
#include <string.h>

TextLineStatus read_text_line(FILE *stream, char *buffer, size_t capacity)
{
    if (capacity < 2 || capacity > INT_MAX) {
        return TEXT_LINE_READ_ERROR;
    }

    /* Unwritten bytes stay nonzero, so a second NUL identifies input NULs. */
    memset(buffer, 1, capacity);
    if (fgets(buffer, (int)capacity, stream) == NULL) {
        return ferror(stream) ? TEXT_LINE_READ_ERROR : TEXT_LINE_EOF;
    }

    size_t length = strlen(buffer);
    bool strip_cr = false;
    if (length > 0 && buffer[length - 1] == '\n') {
        --length;
        strip_cr = true;
    } else {
        bool embedded_nul = memchr(buffer + length + 1, '\0', capacity - length - 1) != NULL;
        bool line_complete = embedded_nul && memchr(buffer, '\n', capacity) != NULL;
        bool too_long = false;
        if (!line_complete && !feof(stream)) {
            int next = fgetc(stream);
            if (next == '\r') {
                next = fgetc(stream);
                too_long = next != '\n';
            } else if (next == '\n') {
                strip_cr = true;
            }

            /* Drain the rest so the next call starts on a new physical line. */
            while (next != '\n' && next != EOF) {
                too_long = true;
                embedded_nul = embedded_nul || next == '\0';
                next = fgetc(stream);
            }
        }
        if (ferror(stream)) {
            return TEXT_LINE_READ_ERROR;
        }
        if (embedded_nul) {
            return TEXT_LINE_NUL;
        }
        if (too_long) {
            return TEXT_LINE_TOO_LONG;
        }
    }

    if (strip_cr && length > 0 && buffer[length - 1] == '\r') {
        --length;
    }
    buffer[length] = '\0';
    return TEXT_LINE_OK;
}
