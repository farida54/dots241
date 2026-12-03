#define _POSIX_C_SOURCE 200809L   /* for sigaction */
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include "bot.h"
#include "display.h"
#include "game.h"
#include "menu.h"
#include "modes.h"
#include "signals.h"

int main(void) {
    /* write output line by line even into a file or pipe, so a crash
       (or a tool crashing around us) never loses the last lines */
    setvbuf(stdout, NULL, _IOLBF, 0);

    struct sigaction sa = {0};
    sa.sa_handler = on_ctrl_c;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;                     /* no SA_RESTART: Ctrl+C stops the read */
    sigaction(SIGINT, &sa, NULL);

    srand((unsigned)time(NULL));         /* different bot games every run */
    atexit(bot_cleanup);                 /* free the bot's memo table on every exit */
    fast_bots = (getenv("DOTS_FAST") != NULL);
    /* colours only on a real terminal, so files and test logs stay plain text */
    board_use_color(isatty(STDOUT_FILENO));

    printf("Dots and Boxes - press Ctrl+C at any time to quit.\n");

    int result = GAME_STOPPED, played = 0, mode;
    while ((mode = ask_mode()) > 0) {
        result = run_mode(mode);
        if (result == GAME_STOPPED) break;
        played = 1;
        if (result == GAME_DISCONNECTED) {
            printf("\nBack to the menu.\n");
            continue;
        }
        if (!ask_play_again()) break;
        printf("\nNew game!\n");
    }

    if (quit_requested) {
        printf("\nGame stopped with Ctrl+C. Goodbye!\n");
        return 0;
    }
    if (!played || result == GAME_STOPPED) {
        printf("\nInput ended.\n");
        return 1;                        /* stopped in the middle of a game */
    }
    printf("Thanks for playing!\n");
    return 0;
}
