CC = gcc
CFLAGS = -Wall -Wextra -g -O0 -pthread
OBJS = main.o board.o bot.o net.o
PREFIX = /usr/local

VALGRIND_FLAGS = --leak-check=full --show-leak-kinds=all --track-origins=yes --error-exitcode=1

dots: $(OBJS)
	$(CC) $(CFLAGS) -o dots $(OBJS)

main.o: main.c board.h bot.h net.h dots.h
	$(CC) $(CFLAGS) -c main.c

net.o: net.c net.h
	$(CC) $(CFLAGS) -c net.c

board.o: board.c board.h dots.h
	$(CC) $(CFLAGS) -c board.c

bot.o: bot.c bot.h dots.h
	$(CC) $(CFLAGS) -c bot.c

# Bot vs random and greedy opponents; checks every move. Built with -O2 so
# hundreds of games run quickly. Usage: make bot-test  or  ./bot_test 500 42
bot_test: tests/bot_test.c board.c bot.c board.h bot.h dots.h
	$(CC) -Wall -Wextra -O2 -o bot_test tests/bot_test.c board.c bot.c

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
	rm -f dots $(OBJS) bot_test

.PHONY: clean valgrind gdb-session install bot-test net-test helgrind drd
