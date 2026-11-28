#include <stdlib.h>
#include <stdint.h>
#include "bot.h"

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

#define NUM_LINES TOTAL_LINES                   /* 49 */
#define NUM_H     (DOT_ROWS * (DOT_COLS - 1))   /* 25 horizontal lines */
#define NUM_BOXES (BOX_ROWS * BOX_COLS)         /* 20 */

#define EXACT_MAX_LINES 26          /* hard bot tries the exact search from here on */
#define NODE_BUDGET 3000000L        /* a search gives up after this many positions */
#define TABLE_BITS 21
#define TABLE_SIZE ((size_t)1 << TABLE_BITS)     /* 2M entries, 32 MB */

typedef uint64_t Mask;
#define BIT(l)    ((Mask)1 << (l))
#define ALL_LINES (BIT(NUM_LINES) - 1)

static int box_sides[NUM_BOXES][4];     /* the 4 line numbers around each box */
static int line_boxes[NUM_LINES][2];    /* the 1 or 2 boxes next to each line */
static int line_nboxes[NUM_LINES];
static int tables_ready = 0;

typedef struct {
    Mask key;       /* position + flag bits 62/63, so 0 means "empty slot" */
    int value;      /* best (my boxes - other player's boxes) from here on */
} Entry;
static Entry *memo = NULL;
static long nodes;                      /* positions searched in this search */
static int out_of_budget;

static int h_id(int r, int c) { return r * (DOT_COLS - 1) + c; }
static int v_id(int r, int c) { return NUM_H + r * DOT_COLS + c; }

static void init_tables(void) {
    if (tables_ready) return;
    for (int l = 0; l < NUM_LINES; l++) line_nboxes[l] = 0;
    for (int r = 0; r < BOX_ROWS; r++) {
        for (int c = 0; c < BOX_COLS; c++) {
            int b = r * BOX_COLS + c;
            box_sides[b][0] = h_id(r, c);        /* top    */
            box_sides[b][1] = h_id(r + 1, c);    /* bottom */
            box_sides[b][2] = v_id(r, c);        /* left   */
            box_sides[b][3] = v_id(r, c + 1);    /* right  */
            for (int s = 0; s < 4; s++) {
                int l = box_sides[b][s];
                line_boxes[l][line_nboxes[l]++] = b;
            }
        }
    }
    tables_ready = 1;
}

static Mask board_mask(int h[DOT_ROWS][DOT_COLS - 1], int v[DOT_ROWS - 1][DOT_COLS]) {
    Mask m = 0;
    init_tables();
    for (int r = 0; r < DOT_ROWS; r++)
        for (int c = 0; c < DOT_COLS - 1; c++)
            if (h[r][c]) m |= BIT(h_id(r, c));
    for (int r = 0; r < DOT_ROWS - 1; r++)
        for (int c = 0; c < DOT_COLS; c++)
            if (v[r][c]) m |= BIT(v_id(r, c));
    return m;
}

static int sides_drawn(Mask m, int b) {
    int n = 0;
    for (int s = 0; s < 4; s++) {
        if (m & BIT(box_sides[b][s])) n++;
    }
    return n;
}

/* how many boxes drawing line l (not drawn yet) would complete: 0, 1 or 2 */
static int boxes_completed(Mask m, int l) {
    int n = 0;
    for (int i = 0; i < line_nboxes[l]; i++) {
        if (sides_drawn(m, line_boxes[l][i]) == 3) n++;
    }
    return n;
}

/* picks one of n candidate lines at random, or -1 if there are none */
static int pick(const int *lines, int n) {
    return (n > 0) ? lines[rand() % n] : -1;
}

/* ---------- exact search (hard) ---------- */

/* A "free capture" completes a box and gives no box its 3rd side, so it
   changes nothing else on the board: taking it now is never worse than any
   other move. (Captures that DO give a box its 3rd side are the ones where
   declining can be right - the all-but-two / double-dealing trick - so the
   search still tries every line there.) Returns such a line, or -1. */
static int free_capture(Mask m) {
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
static int exact_move(Mask m) {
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

/* ---------- simple rules (easy, medium, and hard's fallback) ---------- */

static int random_line(Mask m) {
    int lines[NUM_LINES], n = 0;
    for (int l = 0; l < NUM_LINES; l++) {
        if (!(m & BIT(l))) lines[n++] = l;
    }
    return pick(lines, n);
}

/* 1. any line that completes a box */
static int take_box(Mask m) {
    int lines[NUM_LINES], n = 0;
    for (int l = 0; l < NUM_LINES; l++) {
        if (!(m & BIT(l)) && boxes_completed(m, l) > 0) lines[n++] = l;
    }
    return pick(lines, n);
}

/* 2. a line after which no box has 3 sides (the other player gets nothing) */
static int safe_move(Mask m) {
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
static int smallest_sacrifice(Mask m) {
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

void bot_cleanup(void) {
    free(memo);
    memo = NULL;
}
