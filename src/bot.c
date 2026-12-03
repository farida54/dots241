#include <stdlib.h>
#include "bot.h"
#include "bot_mask.h"
#include "bot_search.h"
#include "bot_rules.h"

/* The bot keeps its own compact copy of the board: every line gets a number
   0..48 and the drawn lines are the 1-bits of one 64-bit mask.
     horizontal line h[r][c] -> r * 5 + c          (0..24)
     vertical   line v[r][c] -> 25 + r * 6 + c     (25..48)
   Levels (see README "Bot strategy"):
     easy:   random line, takes a box only half the time
     medium: 1. take a box  2. safe line  3. smallest sacrifice
     hard:   free capture, then an exact search of the rest of the game once
             EXACT_MAX_LINES or fewer lines are left; if the search runs out
             of budget, the medium rules                                    */

/* ---------- public ---------- */

const char *bot_choose_move(int level,
                            int h[DOT_ROWS][DOT_COLS - 1],
                            int v[DOT_ROWS - 1][DOT_COLS],
                            int *r1, int *c1, int *r2, int *c2) {
    Mask m = board_mask(h, v);
    int remaining = 0;
    int l = -1;
    const char *why = "";

    for (int i = 0; i < NUM_LINES; i++)
        if (!(m & BIT(i))) remaining++;

    if (level == BOT_EASY) {
        if (rand() % 2) { why = "takes a box"; l = take_box(m); }
        if (l < 0)      { why = "random";      l = random_line(m); }
    } else {
        if (level == BOT_HARD) {
            l = free_capture(m);
            why = "takes a box";
            if (l < 0 && remaining <= EXACT_MAX_LINES) {
                why = "perfect endgame search";
                l = exact_move(m);
            }
        }
        if (l < 0) { why = "takes a box";        l = take_box(m); }
        if (l < 0) { why = "safe move";          l = safe_move(m); }
        if (l < 0) { why = "smallest sacrifice"; l = smallest_sacrifice(m); }
    }

    if (l < NUM_H) {                       /* horizontal: (r,c)-(r,c+1) */
        *r1 = l / (DOT_COLS - 1);
        *c1 = l % (DOT_COLS - 1);
        *r2 = *r1;
        *c2 = *c1 + 1;
    } else {                               /* vertical: (r,c)-(r+1,c) */
        *r1 = (l - NUM_H) / DOT_COLS;
        *c1 = (l - NUM_H) % DOT_COLS;
        *r2 = *r1 + 1;
        *c2 = *c1;
    }
    return why;
}
