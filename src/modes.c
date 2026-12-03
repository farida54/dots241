#include <stdio.h>
#include "modes.h"
#include "game.h"
#include "menu.h"
#include "bot.h"
#include "net.h"
#include "signals.h"

/* Modes 5 and 6: host or join a game with another computer. */
int play_network(int hosting) {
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

int run_mode(int mode) {
    switch (mode) {
    case 1:  return play_game(PLAYER_HUMAN, PLAYER_HUMAN);
    case 2:  return play_game(PLAYER_HUMAN, BOT_EASY);
    case 3:  return play_game(PLAYER_HUMAN, BOT_MEDIUM);
    case 4:  return play_game(PLAYER_HUMAN, BOT_HARD);
    case 5:  return play_network(1);
    default: return play_network(0);
    }
}
