#include "signals.h"

/* set by the Ctrl+C handler; the game checks it after every read */
volatile sig_atomic_t quit_requested = 0;

void on_ctrl_c(int sig) {
    (void)sig;
    quit_requested = 1;          /* only set a flag: printf is not safe here */
}
