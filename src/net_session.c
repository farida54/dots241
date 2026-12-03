#define _DEFAULT_SOURCE            /* getifaddrs(), IFF_LOOPBACK */
#define _POSIX_C_SOURCE 200809L    /* clock_gettime(), pthread_sigmask() */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include "net.h"
#include "net_protocol.h"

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
