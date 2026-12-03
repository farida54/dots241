#ifndef GAME_H
#define GAME_H

/* Who plays a side: a human at this keyboard, a bot level (BOT_EASY,
   BOT_MEDIUM, BOT_HARD = 1, 2, 3), or the other computer over the network. */
#define PLAYER_HUMAN   0
#define PLAYER_REMOTE (-1)

/* how a game ended */
#define GAME_STOPPED      0   /* input ended or Ctrl+C: quit the program */
#define GAME_FINISHED     1   /* all boxes claimed */
#define GAME_DISCONNECTED 2   /* network problem: back to the menu */

/* DOTS_FAST=1 in the environment: no pause before bot moves (used by tests) */
extern int fast_bots;

int play_game(int kind_a, int kind_b);

#endif
