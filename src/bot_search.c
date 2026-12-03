#include <stdlib.h>
#include "bot.h"
#include "bot_search.h"

#define NODE_BUDGET 3000000L        /* a search gives up after this many positions */
#define TABLE_BITS 21
#define TABLE_SIZE ((size_t)1 << TABLE_BITS)     /* 2M entries, 32 MB */

typedef struct {
    Mask key;       /* position + flag bits 62/63, so 0 means "empty slot" */
    int value;      /* best (my boxes - other player's boxes) from here on */
} Entry;
static Entry *memo = NULL;
static long nodes;                      /* positions searched in this search */
static int out_of_budget;

/* ---------- exact search (hard) ---------- */

/* A "free capture" completes a box and gives no box its 3rd side, so it
   changes nothing else on the board: taking it now is never worse than any
   other move. (Captures that DO give a box its 3rd side are the ones where
   declining can be right - the all-but-two / double-dealing trick - so the
   search still tries every line there.) Returns such a line, or -1. */
int free_capture(Mask m) {
    for (int l = 0; l < NUM_LINES; l++) {
        if ((m & BIT(l)) || boxes_completed(m, l) == 0) continue;
        int opens = 0;
        for (int i = 0; i < line_nboxes[l]; i++) {
            if (sides_drawn(m, line_boxes[l][i]) == 2) opens = 1;
        }
        if (!opens) return l;
    }
    return -1;
}

/* Best score difference (player to move minus the other player) for the
   rest of the game with perfect play. A player who completes a box moves
   again, so those boxes are added; otherwise the turn passes and the other
   player's best result is subtracted (negamax). Results are kept in the memo
   table, so each position is solved once. */
static int solve(Mask m, int prune) {
    if (m == ALL_LINES) return 0;
    if (out_of_budget) return 0;
    if (++nodes > NODE_BUDGET) {
        out_of_budget = 1;
        return 0;
    }

    Mask key = m | BIT(63) | (prune ? BIT(62) : 0);
    size_t slot = (size_t)((key * 0x9E3779B97F4A7C15ULL) >> (64 - TABLE_BITS));
    if (memo[slot].key == key) return memo[slot].value;

    int best;
    int l = prune ? free_capture(m) : -1;
    if (l >= 0) {
        best = boxes_completed(m, l) + solve(m | BIT(l), prune);
    } else {
        best = -NUM_BOXES - 1;
        for (l = 0; l < NUM_LINES; l++) {
            if (m & BIT(l)) continue;
            int got = boxes_completed(m, l);
            int val = (got > 0) ? got + solve(m | BIT(l), prune)
                                : -solve(m | BIT(l), prune);
            if (val > best) best = val;
        }
    }
    if (out_of_budget) return 0;       /* unfinished: don't store a wrong value */
    memo[slot].key = key;              /* may overwrite an older entry: */
    memo[slot].value = best;           /* that costs time, never correctness */
    return best;
}

static int start_search(void) {
    if (memo == NULL) {
        memo = calloc(TABLE_SIZE, sizeof *memo);
        if (memo == NULL) return 0;    /* no memory: no search */
    }
    nodes = 0;
    out_of_budget = 0;
    return 1;
}

/* the best line by exact search, or -1 if it ran out of budget */
int exact_move(Mask m) {
    if (!start_search()) return -1;
    int best = -NUM_BOXES - 1, best_line = -1;
    for (int l = 0; l < NUM_LINES; l++) {
        if (m & BIT(l)) continue;
        int got = boxes_completed(m, l);
        int val = (got > 0) ? got + solve(m | BIT(l), 1) : -solve(m | BIT(l), 1);
        if (out_of_budget) return -1;
        if (val > best) {
            best = val;
            best_line = l;
        }
    }
    return best_line;
}

int bot_exact_value(int h[DOT_ROWS][DOT_COLS - 1],
                    int v[DOT_ROWS - 1][DOT_COLS], int prune) {
    Mask m = board_mask(h, v);
    if (!start_search()) return BOT_UNKNOWN;
    int value = solve(m, prune);
    return out_of_budget ? BOT_UNKNOWN : value;
}

void bot_cleanup(void) {
    free(memo);
    memo = NULL;
}
