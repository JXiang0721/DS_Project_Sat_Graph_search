CC ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
LDLIBS ?= -lm
PYTHON ?= python3

OBJECTS = main.o graph.o satellite_data.o text_line.o

.PHONY: all test clean

all: main

main: $(OBJECTS)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

main.o: main.c graph.h satellite_data.h text_line.h
graph.o: graph.c graph.h
satellite_data.o: satellite_data.c satellite_data.h graph.h text_line.h
text_line.o: text_line.c text_line.h

test: main
	$(PYTHON) ../tests/test_cli.py

clean:
	$(RM) main $(OBJECTS)
