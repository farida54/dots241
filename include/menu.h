#ifndef MENU_H
#define MENU_H

#include <stddef.h>

/* The questions the game asks: mode, who plays, address, play again. */

int ask_mode(void);

int ask_local_player(void);

int ask_ip(char *ip, size_t size);

int ask_play_again(void);

#endif
