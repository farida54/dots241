#include <stdlib.h>
#include "bot_rules.h"

/* picks one of n candidate lines at random, or -1 if there are none */
static int pick(const int *lines, int n) {
    return (n > 0) ? lines[rand() % n] : -1;
}

/* ---------- simple rules (easy, medium, and hard's fallback) ---------- */

int random_line(Mask m) {
    int lines[NUM_LINES], n = 0;
    for (int l = 0; l < NUM_LINES; l++) {
        if (!(m & BIT(l))) lines[n++] = l;
    }
    return pick(lines, n);
}

/* 1. any line that completes a box */
int take_box(Mask m) {
    int lines[NUM_LINES], n = 0;
    for (int l = 0; l < NUM_LINES; l++) {
        if (!(m & BIT(l)) && boxes_completed(m, l) > 0) lines[n++] = l;
    }
    return pick(lines, n);
}

/* 2. a line after which no box has 3 sides (the other player gets nothing) */
int safe_move(Mask m) {
    int lines[NUM_LINES], n = 0;
    for (int l = 0; l < NUM_LINES; l++) {
        if (m & BIT(l)) continue;
        int safe = 1;
        for (int i = 0; i < line_nboxes[l]; i++) {
            if (sides_drawn(m, line_boxes[l][i]) >= 2) safe = 0;
        }
        if (safe) lines[n++] = l;
    }
    return pick(lines, n);
}

/* how many boxes the other player can take in a row after we draw line l */
static int boxes_given_away(Mask m, int l) {
    int total = 0, found = 1;
    m |= BIT(l);
    while (found) {
        found = 0;
        for (int b = 0; b < NUM_BOXES; b++) {
            if (sides_drawn(m, b) != 3) continue;
            for (int s = 0; s < 4; s++) {
                int side = box_sides[b][s];
                if (!(m & BIT(side))) {        /* the missing 4th side */
                    total += boxes_completed(m, side);
                    m |= BIT(side);
                    found = 1;
                    break;
                }
            }
        }
    }
    return total;
}

/* 3. no safe line left: open the smallest chain */
int smallest_sacrifice(Mask m) {
    int best = NUM_BOXES + 1, best_line = -1;
    for (int l = 0; l < NUM_LINES; l++) {
        if (m & BIT(l)) continue;
        int given = boxes_given_away(m, l);
        if (given < best) {
            best = given;
            best_line = l;
        }
    }
    return best_line;
}
