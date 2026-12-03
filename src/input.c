#include <stdio.h>
#include <ctype.h>
#include "input.h"
#include "signals.h"

/* Reads one line and keeps only its digits, ignoring all whitespace, so
   "0 0 0 1", "0001", "00 01" and "0 0 01" are the same move. Every
   coordinate is one digit (rows 0-4, columns 0-5).
   Returns 1 with move[] filled, 0 if the line is not exactly 4 digits,
   -1 if the input ended or Ctrl+C was pressed. */
int read_move(int move[4]) {
    int ch, count = 0, bad = 0, seen = 0;

    while ((ch = getchar()) != '\n') {
        if (ch == EOF) {
            if (quit_requested || !seen) return -1;
            break;                       /* last line had no newline: use it */
        }
        seen = 1;
        if (isspace(ch)) continue;       /* spaces, tabs, '\r' from Windows files */
        if (!isdigit(ch) || count == 4) {
            bad = 1;                     /* a letter, a '-', or a 5th digit */
            continue;                    /* keep reading to the end of the line */
        }
        move[count++] = ch - '0';
    }
    if (quit_requested) return -1;
    return (!bad && count == 4) ? 1 : 0;
}

/* Reads one line into buf, cut to size-1 characters. Returns its length,
   or -1 if the input ended with nothing typed or Ctrl+C was pressed. */
int read_line(char *buf, size_t size) {
    size_t len = 0;
    int ch, seen = 0;

    while ((ch = getchar()) != '\n') {
        if (ch == EOF) {
            if (quit_requested || !seen) return -1;
            break;
        }
        seen = 1;
        if (len + 1 < size) buf[len++] = (char)ch;
    }
    buf[len] = '\0';
    if (quit_requested) return -1;
    return (int)len;
}

/* first character that is not a space, or 0 */
char first_char(const char *s) {
    while (*s != '\0' && isspace((unsigned char)*s)) s++;
    return *s;
}
