#ifndef BOT_H
#define BOT_H

#include "dots.h"

/* Bot difficulty levels */
#define BOT_EASY   1    /* random lines, takes a box only half the time */
#define BOT_MEDIUM 2    /* takes boxes, plays safe lines, gives away as little as possible */
#define BOT_HARD   3    /* medium + exact search of the rest of the game */

/* bot_exact_value returns this when the search ran out of its time budget */
#define BOT_UNKNOWN (-1000)

/* Picks the bot's next line for the given level. Fills r1 c1 r2 c2 with two
   neighbouring dots whose line is not drawn yet, and returns a short name of
   the rule that chose it (shown to the player). The board must not be full. */
const char *bot_choose_move(int level,
                            int h[DOT_ROWS][DOT_COLS - 1],
                            int v[DOT_ROWS - 1][DOT_COLS],
                            int *r1, int *c1, int *r2, int *c2);

/* For tests: the exact result (boxes of the player to move minus the other
   player's, from now to the end) with perfect play on both sides. prune = 1
   uses the capture shortcut, prune = 0 tries every line. Returns BOT_UNKNOWN
   if the search ran out of its budget. */
int bot_exact_value(int h[DOT_ROWS][DOT_COLS - 1],
                    int v[DOT_ROWS - 1][DOT_COLS], int prune);

/* Frees the search's memo table. Safe to call more than once. */
void bot_cleanup(void);

#endif
