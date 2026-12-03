CC     = gcc
CFLAGS = -Wall -Wextra -g -O0 -pthread -Iinclude
# -MMD -MP: while compiling, write build/*.d listing the headers each .c uses
DEPFLAGS = -MMD -MP
PREFIX = /usr/local
BUILD  = build

# Source files in src/, grouped by feature; their headers are in include/
GAME_SRC  = main.c game.c modes.c menu.c input.c signals.c
BOARD_SRC = board.c display.c
BOT_SRC   = bot.c bot_mask.c bot_rules.c bot_search.c
NET_SRC   = net_connect.c net_protocol.c net_session.c

SRCS = $(addprefix src/,$(GAME_SRC) $(BOARD_SRC) $(BOT_SRC) $(NET_SRC))
OBJS = $(SRCS:src/%.c=$(BUILD)/%.o)

VALGRIND_FLAGS = --leak-check=full --show-leak-kinds=all --track-origins=yes --error-exitcode=1

# Link all object files into the game
dots: $(OBJS)
	$(CC) $(CFLAGS) -o dots $(OBJS)

# Compile one source file into build/. Thanks to the .d files, changing a
# header recompiles exactly the .c files that include it.
$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $(BUILD)

-include $(OBJS:.o=.d)

# Bot vs random and greedy opponents; checks every move. Built with -O2 so
# hundreds of games run quickly. Usage: make bot-test  or  ./bot_test 500 42
BOT_TEST_SRC = tests/bot_test.c $(addprefix src/,board.c $(BOT_SRC))
bot_test: $(BOT_TEST_SRC) $(wildcard include/*.h)
	$(CC) -Wall -Wextra -O2 -Iinclude -o bot_test $(BOT_TEST_SRC)

bot-test: bot_test
	./bot_test

# Play a full scripted game and an input that ends early under Valgrind.
# Logs are saved in debugging/.
valgrind: dots
	valgrind $(VALGRIND_FLAGS) ./dots < tests/full_game.txt > /dev/null 2> debugging/valgrind_full_game.txt
	valgrind $(VALGRIND_FLAGS) ./dots < tests/early_eof.txt > /dev/null 2> debugging/valgrind_early_eof.txt || true  # game exits 1 on early EOF by design
	valgrind $(VALGRIND_FLAGS) ./dots < tests/vs_bot_game.txt > /dev/null 2> debugging/valgrind_vs_bot.txt
	sh tests/net_test.sh valgrind $(VALGRIND_FLAGS) --log-file=debugging/valgrind_network.txt
	@grep -h "ERROR SUMMARY\|All heap blocks" debugging/valgrind_*.txt

# A full network game (bot vs bot) between two copies on this computer.
net-test: dots
	sh tests/net_test.sh

# The same network game with Helgrind, Valgrind's thread checker: it reports
# data races (shared data used by two threads without holding the lock).
helgrind: dots
	sh tests/net_test.sh valgrind --tool=helgrind --log-file=debugging/helgrind_network.txt
	@grep -h "ERROR SUMMARY" debugging/helgrind_network.txt || \
	  echo "Helgrind wrote no summary: it crashed at exit (known on Alpine/musl). Races reported: $$(grep -c 'Possible data race' debugging/helgrind_network.txt). Use make drd here."

# DRD, Valgrind's other thread checker; use it where Helgrind crashes (Alpine/musl).
drd: dots
	sh tests/net_test.sh valgrind --tool=drd --log-file=debugging/drd_network.txt
	@grep -h "ERROR SUMMARY" debugging/drd_network.txt

# Scripted GDB session (breakpoints, backtrace, inspecting the board).
gdb-session: dots
	gdb -q -batch -x debugging/session.gdb ./dots 2>&1 | tee debugging/gdb_session.txt

# Used by alpine/setup.sh inside the VM.
install: dots
	install -d $(PREFIX)/bin
	install -m 755 dots $(PREFIX)/bin/dots
	install -m 755 alpine/dots-launch $(PREFIX)/bin/dots-launch

clean:
	rm -rf dots bot_test $(BUILD)

.PHONY: clean valgrind gdb-session install bot-test net-test helgrind drd
