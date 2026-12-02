#define _DEFAULT_SOURCE            /* getifaddrs(), IFF_LOOPBACK */
#define _POSIX_C_SOURCE 200809L    /* clock_gettime(), pthread_sigmask() */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include "net.h"

#define HELLO        "HELLO DOTS 1"   /* both sides send this first */
#define LINE_LEN     64               /* longest message line we accept */
#define QUEUE_SIZE   64               /* more than the 49 lines on the board */

static int sock = -1;                 /* the connection to the other computer */
static pthread_t receiver_thread;
static int thread_running = 0;

/* Shared between the receiver thread and the game (main thread).
   Every access holds `lock`; `arrived` wakes the game when a move or the
   end of the connection is recorded. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t arrived = PTHREAD_COND_INITIALIZER;
static int queue[QUEUE_SIZE][4];      /* moves received but not played yet */
static int q_head = 0, q_count = 0;
static int peer_closed = 0;           /* the other side is gone */
static int bad_message = 0;           /* ...because it sent something wrong */

/* ---------- helpers ---------- */

/* send() may write only part of the buffer: keep going until all is sent.
   MSG_NOSIGNAL: if the other side is gone, return an error instead of the
   process being killed by SIGPIPE. */
static int send_all(int fd, const char *buf, size_t len) {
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
static int recv_line(int fd, char *buf, size_t size, volatile sig_atomic_t *quit) {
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
static int parse_move(const char *line, int m[4]) {
    int count = 0;
    if (strncmp(line, "MOVE", 4) != 0) return 0;
    for (const char *p = line + 4; *p != '\0'; p++) {
        if (*p == ' ') continue;
        if (!isdigit((unsigned char)*p) || count == 4) return 0;
        m[count++] = *p - '0';
    }
    return count == 4;
}

static void print_my_addresses(void) {
    struct ifaddrs *list, *it;
    if (getifaddrs(&list) != 0) return;
    printf("This computer's address:");
    for (it = list; it != NULL; it = it->ifa_next) {
        if (it->ifa_addr == NULL || it->ifa_addr->sa_family != AF_INET) continue;
        if (it->ifa_flags & IFF_LOOPBACK) continue;      /* skip 127.0.0.1 */
        char ip[INET_ADDRSTRLEN];
        struct sockaddr_in *a = (struct sockaddr_in *)it->ifa_addr;
        inet_ntop(AF_INET, &a->sin_addr, ip, sizeof ip);
        printf("  %s (%s)", ip, it->ifa_name);
    }
    printf("\n");
    freeifaddrs(list);
}

/* ---------- connecting ---------- */

int net_host(volatile sig_atomic_t *quit) {
    struct sockaddr_in addr, peer;
    socklen_t peer_len = sizeof peer;
    int yes = 1, fd;

    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) {
        perror("socket");
        return -1;
    }
    /* lets us host again right after a game; without it bind() fails with
       "Address in use" for about a minute (TIME_WAIT) */
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);

    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);     /* any network card */
    addr.sin_port = htons(NET_PORT);              /* network byte order */
    if (bind(srv, (struct sockaddr *)&addr, sizeof addr) < 0) {
        if (errno == EADDRINUSE)
            printf("Port %d is busy: is another game already hosting here?\n", NET_PORT);
        else
            perror("bind");
        close(srv);
        return -1;
    }
    if (listen(srv, 1) < 0) {
        perror("listen");
        close(srv);
        return -1;
    }

    print_my_addresses();
    printf("Waiting for the other computer to join on port %d (Ctrl+C to cancel)...\n",
           NET_PORT);
    fflush(stdout);

    /* Ctrl+C interrupts accept() with EINTR (no SA_RESTART), so we can stop */
    do {
        fd = accept(srv, (struct sockaddr *)&peer, &peer_len);
    } while (fd < 0 && errno == EINTR && !*quit);
    close(srv);                                   /* only one player joins */

    if (fd < 0) {
        if (!*quit) perror("accept");
        return -1;
    }
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof ip);
    printf("%s joined the game.\n", ip);
    return fd;
}

int net_join(const char *ip, volatile sig_atomic_t *quit) {
    struct sockaddr_in addr;

    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons(NET_PORT);
    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
        printf("\"%s\" is not an IPv4 address (example: 192.168.1.20).\n", ip);
        return -1;
    }

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }
    printf("Connecting to %s on port %d (Ctrl+C to cancel)...\n", ip, NET_PORT);
    fflush(stdout);
    if (connect(fd, (struct sockaddr *)&addr, sizeof addr) < 0) {
        if (!*quit) {
            printf("Could not connect: %s\n", strerror(errno));
            printf("Is the other computer hosting (option 5) and on the same network?\n");
        }
        close(fd);
        return -1;
    }
    printf("Connected.\n");
    return fd;
}

/* ---------- the receiver thread ---------- */

static void *receive_moves(void *arg) {
    char line[LINE_LEN];
    int m[4];
    (void)arg;

    for (;;) {
        int got = recv_line(sock, line, sizeof line, NULL);
        int ok = (got == 1) && parse_move(line, m);

        pthread_mutex_lock(&lock);
        if (ok && q_count < QUEUE_SIZE) {
            int slot = (q_head + q_count) % QUEUE_SIZE;
            memcpy(queue[slot], m, sizeof m);
            q_count++;
        } else {
            if (got != 0) bad_message = 1;   /* too long, not a move, or flooding */
            peer_closed = 1;
        }
        int stop = peer_closed;
        pthread_cond_signal(&arrived);      /* wake the game */
        pthread_mutex_unlock(&lock);
        if (stop) break;
    }
    return NULL;
}

int net_start(int fd, volatile sig_atomic_t *quit) {
    char line[LINE_LEN];
    sigset_t block, old;

    /* handshake: both sides say hello, so we never play against some other
       program that happens to use port 5050 */
    if (send_all(fd, HELLO "\n", strlen(HELLO) + 1) < 0 ||
        recv_line(fd, line, sizeof line, quit) != 1 || strcmp(line, HELLO) != 0) {
        if (!*quit) printf("Connection failed during setup "
                           "(is the other computer running this game?).\n");
        close(fd);
        return -1;
    }

    pthread_mutex_lock(&lock);
    q_head = q_count = 0;
    peer_closed = bad_message = 0;
    pthread_mutex_unlock(&lock);
    sock = fd;

    /* The thread must not receive Ctrl+C: if it did, the signal would
       interrupt its recv() instead of the main thread's getchar(), and the
       player's Ctrl+C would seem to do nothing. Threads inherit the signal
       mask, so block SIGINT, create the thread, then unblock it again. */
    sigemptyset(&block);
    sigaddset(&block, SIGINT);
    pthread_sigmask(SIG_BLOCK, &block, &old);
    int err = pthread_create(&receiver_thread, NULL, receive_moves, NULL);
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    if (err != 0) {
        printf("Could not start the network thread.\n");
        close(fd);
        sock = -1;
        return -1;
    }
    thread_running = 1;
    return 0;
}

/* ---------- during the game ---------- */

int net_send_move(int r1, int c1, int r2, int c2) {
    char msg[64];
    int len = snprintf(msg, sizeof msg, "MOVE %d %d %d %d\n", r1, c1, r2, c2);
    if (sock < 0 || len < 0) return -1;
    return send_all(sock, msg, (size_t)len);
}

int net_wait_move(int move[4], volatile sig_atomic_t *quit) {
    int result;

    pthread_mutex_lock(&lock);
    /* a loop, not an if: condition variables can wake up spuriously.
       Wake every 0.2 s to notice Ctrl+C, which does not end the wait. */
    while (q_count == 0 && !peer_closed && !*quit) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_nsec += 200000000L;
        if (ts.tv_nsec >= 1000000000L) {
            ts.tv_sec++;
            ts.tv_nsec -= 1000000000L;
        }
        pthread_cond_timedwait(&arrived, &lock, &ts);
    }
    if (*quit) {
        result = -1;
    } else if (q_count > 0) {             /* moves sent before a close still count */
        memcpy(move, queue[q_head], sizeof queue[q_head]);
        q_head = (q_head + 1) % QUEUE_SIZE;
        q_count--;
        result = 1;
    } else {
        result = 0;
    }
    pthread_mutex_unlock(&lock);
    return result;
}

int net_protocol_error(void) {
    pthread_mutex_lock(&lock);
    int bad = bad_message;
    pthread_mutex_unlock(&lock);
    return bad;
}

void net_stop(void) {
    if (sock < 0) return;
    shutdown(sock, SHUT_RDWR);            /* makes the thread's recv() return 0 */
    if (thread_running) {
        pthread_join(receiver_thread, NULL);
        thread_running = 0;
    }
    close(sock);
    sock = -1;
}
