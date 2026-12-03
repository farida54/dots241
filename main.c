#define _POSIX_C_SOURCE 200809L   /* for sigaction, nanosleep */
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include "board.h"
#include "bot.h"
#include "net.h"

/* Who plays a side: a human at this keyboard, a bot level (BOT_EASY,
   BOT_MEDIUM, BOT_HARD = 1, 2, 3), or the other computer over the network. */
#define PLAYER_HUMAN   0
#define PLAYER_REMOTE (-1)

/* how a game ended */
#define GAME_STOPPED      0   /* input ended or Ctrl+C: quit the program */
#define GAME_FINISHED     1   /* all boxes claimed */
#define GAME_DISCONNECTED 2   /* network problem: back to the menu */

/* set by the Ctrl+C handler; the game checks it after every read */
static volatile sig_atomic_t quit_requested = 0;

/* DOTS_FAST=1 in the environment: no pause before bot moves (used by tests) */
static int fast_bots = 0;

static void on_ctrl_c(int sig) {
    (void)sig;
    quit_requested = 1;          /* only set a flag: printf is not safe here */
}

/* Reads one line and keeps only its digits, ignoring all whitespace, so
   "0 0 0 1", "0001", "00 01" and "0 0 01" are the same move. Every
   coordinate is one digit (rows 0-4, columns 0-5).
   Returns 1 with move[] filled, 0 if the line is not exactly 4 digits,
   -1 if the input ended or Ctrl+C was pressed. */
static int read_move(int move[4]) {
    int ch, count = 0, bad = 0, seen = 0;

    while ((ch = getchar()) != '\n') {
        if (ch == EOF) {
            if (quit_requested || !seen) return -1;
            break;                       /* last line had no newline: use it */
        }
        seen = 1;
        if (isspace(ch)) continue;       /* spaces, tabs, '\r' from Windows files */
        if (!isdigit(ch) || count == 4) {
            bad = 1;                     /* a letter, a '-', or a 5th digit */
            continue;                    /* keep reading to the end of the line */
        }
        move[count++] = ch - '0';
    }
    if (quit_requested) return -1;
    return (!bad && count == 4) ? 1 : 0;
}

/* Reads one line into buf, cut to size-1 characters. Returns its length,
   or -1 if the input ended with nothing typed or Ctrl+C was pressed. */
static int read_line(char *buf, size_t size) {
    size_t len = 0;
    int ch, seen = 0;

    while ((ch = getchar()) != '\n') {
        if (ch == EOF) {
            if (quit_requested || !seen) return -1;
            break;
        }
        seen = 1;
        if (len + 1 < size) buf[len++] = (char)ch;
    }
    buf[len] = '\0';
    if (quit_requested) return -1;
    return (int)len;
}

/* first character that is not a space, or 0 */
static char first_char(const char *s) {
    while (*s != '\0' && isspace((unsigned char)*s)) s++;
    return *s;
}

static void pause_ms(long ms) {
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

/* Plays one full game. kind_a and kind_b say who plays A (moves first)
   and B: PLAYER_HUMAN, a bot level, or PLAYER_REMOTE.
   Returns GAME_FINISHED, GAME_STOPPED or GAME_DISCONNECTED. */
static int play_game(int kind_a, int kind_b) {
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

/* Who plays on this computer in a network game. Returns PLAYER_HUMAN or a
   bot level, or -1 if the input ended or Ctrl+C was pressed. */
static int ask_local_player(void) {
    char line[32];
    for (;;) {
        printf("Who plays on this computer?\n"
               "  1) You\n"
               "  2) Bot - easy\n"
               "  3) Bot - medium\n"
               "  4) Bot - extremely hard\n"
               "Your choice: ");
        fflush(stdout);
        if (read_line(line, sizeof line) < 0) return -1;
        char c = first_char(line);
        if (c >= '1' && c <= '4') return c - '1';    /* '1' -> 0 = PLAYER_HUMAN */
        printf("Please enter 1, 2, 3 or 4.\n");
    }
}

/* Asks for the host's address. Returns 1 with ip filled, 0 on Ctrl+C/end. */
static int ask_ip(char *ip, size_t size) {
    char line[64];
    size_t n = 0;

    printf("Enter the host's IP address (shown on its screen, e.g. 192.168.1.20;\n"
           "127.0.0.1 = this same computer): ");
    fflush(stdout);
    if (read_line(line, sizeof line) < 0) return 0;
    for (const char *p = line; *p != '\0' && n + 1 < size; p++) {
        if (!isspace((unsigned char)*p)) ip[n++] = *p;   /* drop spaces */
    }
    ip[n] = '\0';
    return 1;
}

/* Modes 5 and 6: host or join a game with another computer. */
static int play_network(int hosting) {
    int local = ask_local_player();
    if (local < 0) return GAME_STOPPED;

    int fd;
    if (hosting) {
        fd = net_host(&quit_requested);
    } else {
        char ip[64];
        if (!ask_ip(ip, sizeof ip)) return GAME_STOPPED;
        fd = net_join(ip, &quit_requested);
    }
    if (fd < 0 || net_start(fd, &quit_requested) < 0) {
        return quit_requested ? GAME_STOPPED : GAME_DISCONNECTED;
    }

    printf("You are player %c%s.\n", hosting ? 'A' : 'B',
           hosting ? " and move first" : "; player A moves first");
    int result = hosting ? play_game(local, PLAYER_REMOTE)
                         : play_game(PLAYER_REMOTE, local);
    net_stop();                          /* always: joins the receiver thread */
    return result;
}

/* Returns 1 if the player answers y or yes, 0 for anything else,
   end of input or Ctrl+C. */
static int ask_play_again(void) {
    int ch, answer = 0;

    printf("Play again? (y/n): ");
    fflush(stdout);
    while ((ch = getchar()) != '\n' && ch != EOF) {
        if (answer == 0 && !isspace(ch)) answer = ch;   /* first real letter */
    }
    if (quit_requested) return 0;
    return answer == 'y' || answer == 'Y';
}

/* Returns the mode 1-6, or -1 if the input ended or Ctrl+C was pressed.
   Asks again until it gets 1-6. */
static int ask_mode(void) {
    for (;;) {
        int ch, answer = 0, seen = 0;

        printf("Choose a mode:\n"
               "  1) Two players\n"
               "  2) Bot - easy\n"
               "  3) Bot - medium\n"
               "  4) Bot - extremely hard\n"
               "  5) Network - host a game (you are A)\n"
               "  6) Network - join a game (you are B)\n"
               "Your choice: ");
        fflush(stdout);
        while ((ch = getchar()) != '\n') {
            if (ch == EOF) {
                if (quit_requested || !seen) return -1;
                break;
            }
            seen = 1;
            if (answer == 0 && !isspace(ch)) answer = ch;   /* first real character */
        }
        if (quit_requested) return -1;
        if (answer >= '1' && answer <= '6') return answer - '0';
        printf("Please enter a number from 1 to 6.\n");
    }
}

static int run_mode(int mode) {
    switch (mode) {
    case 1:  return play_game(PLAYER_HUMAN, PLAYER_HUMAN);
    case 2:  return play_game(PLAYER_HUMAN, BOT_EASY);
    case 3:  return play_game(PLAYER_HUMAN, BOT_MEDIUM);
    case 4:  return play_game(PLAYER_HUMAN, BOT_HARD);
    case 5:  return play_network(1);
    default: return play_network(0);
    }
}

int main(void) {
    /* write output line by line even into a file or pipe, so a crash
       (or a tool crashing around us) never loses the last lines */
    setvbuf(stdout, NULL, _IOLBF, 0);

    struct sigaction sa = {0};
    sa.sa_handler = on_ctrl_c;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;                     /* no SA_RESTART: Ctrl+C stops the read */
    sigaction(SIGINT, &sa, NULL);

    srand((unsigned)time(NULL));         /* different bot games every run */
    atexit(bot_cleanup);                 /* free the bot's memo table on every exit */
    fast_bots = (getenv("DOTS_FAST") != NULL);
    /* colours only on a real terminal, so files and test logs stay plain text */
    board_use_color(isatty(STDOUT_FILENO));

    printf("Dots and Boxes - press Ctrl+C at any time to quit.\n");

    int result = GAME_STOPPED, played = 0, mode;
    while ((mode = ask_mode()) > 0) {
        result = run_mode(mode);
        if (result == GAME_STOPPED) break;
        played = 1;
        if (result == GAME_DISCONNECTED) {
            printf("\nBack to the menu.\n");
            continue;
        }
        if (!ask_play_again()) break;
        printf("\nNew game!\n");
    }

    if (quit_requested) {
        printf("\nGame stopped with Ctrl+C. Goodbye!\n");
        return 0;
    }
    if (!played || result == GAME_STOPPED) {
        printf("\nInput ended.\n");
        return 1;                        /* stopped in the middle of a game */
    }
    printf("Thanks for playing!\n");
    return 0;
}
