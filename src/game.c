#define _POSIX_C_SOURCE 200809L   /* for nanosleep */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "game.h"
#include "board.h"
#include "display.h"
#include "bot.h"
#include "net.h"
#include "input.h"
#include "signals.h"

/* DOTS_FAST=1 in the environment: no pause before bot moves (used by tests) */
int fast_bots = 0;

static void pause_ms(long ms) {
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

/* Plays one full game. kind_a and kind_b say who plays A (moves first)
   and B: PLAYER_HUMAN, a bot level, or PLAYER_REMOTE.
   Returns GAME_FINISHED, GAME_STOPPED or GAME_DISCONNECTED. */
int play_game(int kind_a, int kind_b) {
    int r1, c1, r2, c2;
    int move[4];
    int h[DOT_ROWS][DOT_COLS - 1] = {0};
    int v[DOT_ROWS - 1][DOT_COLS] = {0};
    char box[BOX_ROWS][BOX_COLS];
    char player = 'A';
    int lines_drawn = 0;
    int scoreA = 0, scoreB = 0;
    int network = (kind_a == PLAYER_REMOTE || kind_b == PLAYER_REMOTE);

    for (int r = 0; r < BOX_ROWS; r++) {
        for (int c = 0; c < BOX_COLS; c++) {
            box[r][c] = ' ';
        }
    }
    board_clear_marks();                 /* no coloured lines from a previous game */

    while (lines_drawn < TOTAL_LINES) {
        if (quit_requested) return GAME_STOPPED;   /* Ctrl+C during a bot's turn */
        print_board(h, v, box);

        int kind = (player == 'A') ? kind_a : kind_b;
        if (kind == PLAYER_REMOTE) {
            printf("Waiting for player %c on the other computer...\n", player);
            fflush(stdout);
            int status = net_wait_move(move, &quit_requested);
            if (status < 0) return GAME_STOPPED;
            if (status == 0) {
                printf("\nThe other computer left the game%s.\n",
                       net_protocol_error() ? " (it sent something that is not a move)" : "");
                return GAME_DISCONNECTED;
            }
            r1 = move[0]; c1 = move[1]; r2 = move[2]; c2 = move[3];
            printf("Player %c (other computer) plays %d %d %d %d\n", player, r1, c1, r2, c2);
        } else if (kind != PLAYER_HUMAN) {
            if (network && !fast_bots) pause_ms(700);   /* let people watch */
            const char *why = bot_choose_move(kind, h, v, &r1, &c1, &r2, &c2);
            printf("Bot (player %c) plays %d %d %d %d  [%s]\n", player, r1, c1, r2, c2, why);
        } else {
            printf("Player %c's turn. Enter the row and column of the first dot "
                   "(e.g., A0 -> 0 0) and second dot: ", player);
            fflush(stdout);              /* show the prompt before waiting */

            int status = read_move(move);
            if (status < 0) return GAME_STOPPED;
            if (status == 0) {
                printf("Invalid input, enter 4 digits (e.g. 0 0 0 1 or 0001).\n");
                continue;                /* same player again */
            }
            r1 = move[0]; c1 = move[1]; r2 = move[2]; c2 = move[3];
        }

        if (!draw_line(h, v, r1, c1, r2, c2)) {
            if (kind == PLAYER_REMOTE) { /* the two boards no longer agree */
                printf("The other computer sent an invalid move; the game is out of sync.\n");
                return GAME_DISCONNECTED;
            }
            if (kind != PLAYER_HUMAN) {  /* must never happen: stop loudly */
                fprintf(stderr, "BUG: the bot chose an invalid move\n");
                abort();
            }
            printf("Invalid move, try again.\n");
            continue;
        }
        lines_drawn++;
        board_mark_move(r1, c1, r2, c2, player);   /* show it in A's or B's colour */

        /* our own valid moves go to the other computer */
        if (network && kind != PLAYER_REMOTE && net_send_move(r1, c1, r2, c2) < 0) {
            printf("\nLost the connection to the other computer.\n");
            return GAME_DISCONNECTED;
        }

        int completed = check_boxes(h, v, box, r1, c1, r2, c2, player);
        if (completed > 0) {
            if (player == 'A') scoreA += completed;
            else               scoreB += completed;
            printf("Player %c completed %d box(es) and plays again.\n",
                   player, completed);
        } else {
            player = (player == 'A') ? 'B' : 'A';  /* switch only if no box */
        }

        /* score banner after every valid move, like the sample output */
        printf("**********************************************************************\n");
        printf("Player A score: %d\n", scoreA);
        printf("Player B score: %d\n", scoreB);
        printf("**********************************************************************\n");
    }

    print_board(h, v, box);
    printf("Final score  A: %d  B: %d\n", scoreA, scoreB);
    if (scoreA > scoreB)      printf("Player A wins!\n");
    else if (scoreB > scoreA) printf("Player B wins!\n");
    else                      printf("It's a tie!\n");
    return GAME_FINISHED;
}
