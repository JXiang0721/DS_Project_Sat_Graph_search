#ifndef TEXT_LINE_H
#define TEXT_LINE_H

#include <stddef.h>
#include <stdio.h>

typedef enum {
    TEXT_LINE_OK,
    TEXT_LINE_EOF,
    TEXT_LINE_TOO_LONG,
    TEXT_LINE_NUL,
    TEXT_LINE_READ_ERROR
} TextLineStatus;

/* Consume one physical line, with or without a final LF or CRLF. The capacity
   includes the terminating NUL. The buffer holds text only on TEXT_LINE_OK. */
TextLineStatus read_text_line(FILE *stream, char *buffer, size_t capacity);

#endif
