#ifndef NET_PROTOCOL_H
#define NET_PROTOCOL_H

#include <stddef.h>
#include <signal.h>

/* The message format both computers use: one text line per message. */

#define HELLO        "HELLO DOTS 1"   /* both sides send this first */
#define LINE_LEN     64               /* longest message line we accept */

int send_all(int fd, const char *buf, size_t len);

int recv_line(int fd, char *buf, size_t size, volatile sig_atomic_t *quit);

int parse_move(const char *line, int m[4]);

#endif
