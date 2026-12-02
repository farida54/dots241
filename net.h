#ifndef NET_H
#define NET_H

#include <signal.h>

/* Network play (Sprint 3): two computers play one game over TCP.
   The host is player A (moves first), the computer that joins is player B.
   Each move is sent as one text line:  MOVE r1 c1 r2 c2\n
   A receiver thread reads the other computer's moves and hands them to the
   game through a queue protected by a mutex and a condition variable. */

#define NET_PORT 5050

/* Waits for the other computer to connect. Returns the connected socket,
   or -1 on error or if *quit becomes set (Ctrl+C). */
int net_host(volatile sig_atomic_t *quit);

/* Connects to a host at an IPv4 address such as "192.168.1.20".
   Returns the connected socket, or -1 on error or Ctrl+C. */
int net_join(const char *ip, volatile sig_atomic_t *quit);

/* Checks that the other side runs this game, then starts the receiver
   thread. Returns 0 on success, -1 on error (the socket is then closed). */
int net_start(int fd, volatile sig_atomic_t *quit);

/* Sends one of our moves. Returns 0, or -1 if the connection is gone. */
int net_send_move(int r1, int c1, int r2, int c2);

/* Waits for the other computer's next move.
   Returns 1 with move[] filled, 0 if the other computer left (or sent
   something that is not a move), -1 if *quit became set (Ctrl+C). */
int net_wait_move(int move[4], volatile sig_atomic_t *quit);

/* 1 if the connection ended because the other side sent a bad message */
int net_protocol_error(void);

/* Stops the receiver thread and closes the connection. Safe to call twice. */
void net_stop(void);

#endif
