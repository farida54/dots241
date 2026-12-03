#define _DEFAULT_SOURCE            /* getifaddrs(), IFF_LOOPBACK */
#define _POSIX_C_SOURCE 200809L    /* clock_gettime(), pthread_sigmask() */
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include <sys/types.h>
#include <sys/socket.h>
#include "net_protocol.h"

/* ---------- helpers ---------- */

/* send() may write only part of the buffer: keep going until all is sent.
   MSG_NOSIGNAL: if the other side is gone, return an error instead of the
   process being killed by SIGPIPE. */
int send_all(int fd, const char *buf, size_t len) {
    while (len > 0) {
        ssize_t n = send(fd, buf, len, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        buf += n;
        len -= (size_t)n;
    }
    return 0;
}

/* TCP is a stream, not messages: one recv() can return half a line or two
   lines. So read one byte at a time until '\n'.
   Returns 1 with the line in buf (no '\n'), 0 if the connection closed
   (or Ctrl+C when quit is given), -1 if the line is too long. */
int recv_line(int fd, char *buf, size_t size, volatile sig_atomic_t *quit) {
    size_t len = 0;
    for (;;) {
        char c;
        ssize_t n = recv(fd, &c, 1, 0);
        if (n < 0 && errno == EINTR) {
            if (quit != NULL && *quit) return 0;
            continue;
        }
        if (n <= 0) return 0;
        if (c == '\r') continue;               /* tolerate Windows line endings */
        if (c == '\n') {
            buf[len] = '\0';
            return 1;
        }
        if (len + 1 >= size) return -1;
        buf[len++] = c;
    }
}

/* "MOVE 2 3 2 4" -> 1 with m[] filled, anything else -> 0. Each coordinate
   is a single digit, so a huge number can never overflow an int. The game
   still checks the move with draw_line(). */
int parse_move(const char *line, int m[4]) {
    int count = 0;
    if (strncmp(line, "MOVE", 4) != 0) return 0;
    for (const char *p = line + 4; *p != '\0'; p++) {
        if (*p == ' ') continue;
        if (!isdigit((unsigned char)*p) || count == 4) return 0;
        m[count++] = *p - '0';
    }
    return count == 4;
}
