#include <stdio.h>
#include <ctype.h>
#include "menu.h"
#include "input.h"
#include "signals.h"

/* Who plays on this computer in a network game. Returns PLAYER_HUMAN or a
   bot level, or -1 if the input ended or Ctrl+C was pressed. */
int ask_local_player(void) {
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
int ask_ip(char *ip, size_t size) {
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

/* Returns 1 if the player answers y or yes, 0 for anything else,
   end of input or Ctrl+C. */
int ask_play_again(void) {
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
int ask_mode(void) {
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
