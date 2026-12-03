#ifndef INPUT_H
#define INPUT_H

#include <stddef.h>

/* Reading from the keyboard (see input.c for the details). */

int read_move(int move[4]);

int read_line(char *buf, size_t size);

char first_char(const char *s);

#endif
