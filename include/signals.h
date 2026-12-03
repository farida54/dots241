#ifndef SIGNALS_H
#define SIGNALS_H

#include <signal.h>

/* set by the Ctrl+C handler; the game checks it after every read */
extern volatile sig_atomic_t quit_requested;

/* the Ctrl+C (SIGINT) handler: it only sets quit_requested */
void on_ctrl_c(int sig);

#endif
