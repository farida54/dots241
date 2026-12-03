#ifndef BOT_MASK_H
#define BOT_MASK_H

#include <stdint.h>
#include "dots.h"

/* The bot's compact copy of the board: one bit per line in a 64-bit mask,
   plus tables saying which lines surround each box. */

#define NUM_LINES TOTAL_LINES                   /* 49 */
#define NUM_H     (DOT_ROWS * (DOT_COLS - 1))   /* 25 horizontal lines */
#define NUM_BOXES (BOX_ROWS * BOX_COLS)         /* 20 */

typedef uint64_t Mask;
#define BIT(l)    ((Mask)1 << (l))
#define ALL_LINES (BIT(NUM_LINES) - 1)

extern int box_sides[NUM_BOXES][4];     /* the 4 line numbers around each box */
extern int line_boxes[NUM_LINES][2];    /* the 1 or 2 boxes next to each line */
extern int line_nboxes[NUM_LINES];

Mask board_mask(int h[DOT_ROWS][DOT_COLS - 1], int v[DOT_ROWS - 1][DOT_COLS]);

int sides_drawn(Mask m, int b);

int boxes_completed(Mask m, int l);

#endif
