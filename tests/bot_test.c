/* Tests the bot:
   1. The capture shortcut in the exact search never changes the answer:
      on random positions, the search with the shortcut must give the same
      value as the search that tries every line.
   2. Many games between the levels and two simple players (random, greedy).
      Every bot move must be valid and every game must claim all 20 boxes.
   Build and run:  make bot-test   (or: ./bot_test <games> <seed>) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../board.h"
#include "../bot.h"

#define NUM_BOXES (BOX_ROWS * BOX_COLS)

/* players in a test game: a bot level, or one of these */
#define RANDOM_PLAYER 10
#define GREEDY_PLAYER 11

static const char *name(int who) {
    switch (who) {
    case BOT_EASY:      return "easy";
    case BOT_MEDIUM:    return "medium";
    case BOT_HARD:      return "hard";
    case RANDOM_PLAYER: return "random";
    default:            return "greedy";
    }
}

/* lists every line not drawn yet as r1 c1 r2 c2 */
static int list_moves(int h[DOT_ROWS][DOT_COLS - 1], int v[DOT_ROWS - 1][DOT_COLS],
                      int moves[TOTAL_LINES][4]) {
    int n = 0;
    for (int r = 0; r < DOT_ROWS; r++)
        for (int c = 0; c < DOT_COLS - 1; c++)
            if (!h[r][c]) {
                moves[n][0] = r; moves[n][1] = c; moves[n][2] = r; moves[n][3] = c + 1;
                n++;
            }
    for (int r = 0; r < DOT_ROWS - 1; r++)
        for (int c = 0; c < DOT_COLS; c++)
            if (!v[r][c]) {
                moves[n][0] = r; moves[n][1] = c; moves[n][2] = r + 1; moves[n][3] = c;
                n++;
            }
    return n;
}

/* random player; the greedy one first looks for a line that completes a box */
static void simple_move(int h[DOT_ROWS][DOT_COLS - 1], int v[DOT_ROWS - 1][DOT_COLS],
                        char box[BOX_ROWS][BOX_COLS], int greedy, int out[4]) {
    int moves[TOTAL_LINES][4];
    int n = list_moves(h, v, moves);

    if (greedy) {
        for (int i = 0; i < n; i++) {
            int h2[DOT_ROWS][DOT_COLS - 1], v2[DOT_ROWS - 1][DOT_COLS];
            char box2[BOX_ROWS][BOX_COLS];
            memcpy(h2, h, sizeof h2);
            memcpy(v2, v, sizeof v2);
            memcpy(box2, box, sizeof box2);
            draw_line(h2, v2, moves[i][0], moves[i][1], moves[i][2], moves[i][3]);
            if (check_boxes(h2, v2, box2, moves[i][0], moves[i][1],
                            moves[i][2], moves[i][3], 'X') > 0) {
                memcpy(out, moves[i], sizeof moves[i]);
                return;
            }
        }
    }
    memcpy(out, moves[rand() % n], sizeof moves[0]);
}

/* Plays one game, A moves first. Returns A's boxes - B's boxes, or exits on a bug. */
static int play_one(int who_a, int who_b) {
    int h[DOT_ROWS][DOT_COLS - 1] = {0};
    int v[DOT_ROWS - 1][DOT_COLS] = {0};
    char box[BOX_ROWS][BOX_COLS];
    char player = 'A';
    int score[2] = {0, 0};               /* [0] = A, [1] = B */
    int m[4];

    memset(box, ' ', sizeof box);
    for (int lines = 0; lines < TOTAL_LINES; lines++) {
        int who = (player == 'A') ? who_a : who_b;
        if (who == RANDOM_PLAYER || who == GREEDY_PLAYER) {
            simple_move(h, v, box, who == GREEDY_PLAYER, m);
        } else {
            bot_choose_move(who, h, v, &m[0], &m[1], &m[2], &m[3]);
        }
        if (!draw_line(h, v, m[0], m[1], m[2], m[3])) {
            printf("FAIL: %s chose invalid move %d %d %d %d\n",
                   name(who), m[0], m[1], m[2], m[3]);
            exit(1);
        }
        int got = check_boxes(h, v, box, m[0], m[1], m[2], m[3], player);
        score[player - 'A'] += got;
        if (got == 0) player = (player == 'A') ? 'B' : 'A';
    }
    if (score[0] + score[1] != NUM_BOXES) {
        printf("FAIL: scores add up to %d, not %d\n", score[0] + score[1], NUM_BOXES);
        exit(1);
    }
    return score[0] - score[1];
}

/* Test 1: random positions with `left` lines left, shortcut vs full search */
static void check_shortcut(int positions, int left) {
    int checked = 0;
    for (int p = 0; p < positions; p++) {
        int h[DOT_ROWS][DOT_COLS - 1] = {0};
        int v[DOT_ROWS - 1][DOT_COLS] = {0};
        int moves[TOTAL_LINES][4];
        int n;
        while ((n = list_moves(h, v, moves)) > left) {
            int *mv = moves[rand() % n];
            draw_line(h, v, mv[0], mv[1], mv[2], mv[3]);
        }
        int fast = bot_exact_value(h, v, 1);
        int full = bot_exact_value(h, v, 0);
        if (fast == BOT_UNKNOWN || full == BOT_UNKNOWN) continue;
        if (fast != full) {
            printf("FAIL: shortcut gives %d but the full search gives %d\n", fast, full);
            exit(1);
        }
        checked++;
    }
    printf("shortcut check: %d positions with %d lines left, all equal to the full search\n",
           checked, left);
}

/* Test 2: `games` games, each side playing A (first) in half of them */
static void match(int bot, int other, int games) {
    int wins = 0, ties = 0, losses = 0, margin = 0;
    clock_t start = clock();
    for (int g = 0; g < games; g++) {
        int bot_first = (g % 2 == 0);
        int diff = bot_first ? play_one(bot, other) : -play_one(other, bot);
        if (diff > 0) wins++;
        else if (diff == 0) ties++;
        else losses++;
        margin += diff;
    }
    double secs = (double)(clock() - start) / CLOCKS_PER_SEC;
    printf("%-6s vs %-6s: %3d wins %3d ties %3d losses, average margin %+5.1f, %.1f s\n",
           name(bot), name(other), wins, ties, losses,
           games ? (double)margin / games : 0.0, secs);
}

int main(int argc, char *argv[]) {
    int games = (argc > 1) ? atoi(argv[1]) : 40;
    unsigned seed = (argc > 2) ? (unsigned)atoi(argv[2]) : (unsigned)time(NULL);

    srand(seed);
    printf("seed %u, %d games per match (each side moves first in half)\n", seed, games);

    check_shortcut(200, 12);
    check_shortcut(50, 16);

    match(BOT_EASY,   RANDOM_PLAYER, games);
    match(BOT_MEDIUM, GREEDY_PLAYER, games);
    match(BOT_MEDIUM, BOT_EASY,      games);
    match(BOT_HARD,   GREEDY_PLAYER, games);
    match(BOT_HARD,   BOT_MEDIUM,    games);

    bot_cleanup();
    printf("PASS: every move was valid and every game claimed all %d boxes\n", NUM_BOXES);
    return 0;
}
