#ifndef BOT_SEARCH_H
#define BOT_SEARCH_H

#include "bot_mask.h"

/* The extremely hard bot's exact search of the rest of the game. */

#define EXACT_MAX_LINES 26          /* hard bot tries the exact search from here on */

int free_capture(Mask m);

int exact_move(Mask m);

#endif
