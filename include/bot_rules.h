#ifndef BOT_RULES_H
#define BOT_RULES_H

#include "bot_mask.h"

/* The rules of the easy and medium bots (and the hard bot's fallback). */

int random_line(Mask m);

int take_box(Mask m);

int safe_move(Mask m);

int smallest_sacrifice(Mask m);

#endif
