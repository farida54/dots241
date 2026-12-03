# dots241 — Dots and Boxes (Sprints 1, 2 and 3)

Two-player console Dots and Boxes in C: a 4x5 grid of boxes (5 rows x 6 columns of dots).
Players A and B take turns drawing a line between two neighbouring dots. A player who
completes a box gets it (their letter appears inside it) and plays again. When all
20 boxes are claimed, the player with more boxes wins.

## Files

Source files are in `src/`, their headers in `include/`, one module per feature.
`make` puts the object files in `build/`.

| Feature | Files | Purpose |
|---------|-------|---------|
| Program | `main.c` | Starts the program: output, Ctrl+C handler, then the menu loop |
| | `game.c` / `game.h` | One game: turns, scores, winner; who plays A and B is a parameter |
| | `modes.c` / `modes.h` | Starts the mode chosen in the menu, including network games |
| | `menu.c` / `menu.h` | The questions: mode, who plays, host address, play again |
| | `input.c` / `input.h` | Reading moves and lines from the keyboard |
| | `signals.c` / `signals.h` | Ctrl+C handling (`quit_requested`) |
| Board | `dots.h` | Board size constants |
| | `board.c` / `board.h` | The rules: drawing lines, detecting and claiming boxes |
| | `display.c` / `display.h` | Printing the board, last turn in colour |
| Bot (Sprint 2) | `bot.c` / `bot.h` | Picks the bot's move for each level (the public interface) |
| | `bot_mask.c` / `bot_mask.h` | The bot's compact board: one bit per line, box/line tables |
| | `bot_rules.c` / `bot_rules.h` | Easy and medium rules: take a box, safe move, smallest sacrifice |
| | `bot_search.c` / `bot_search.h` | The extremely hard bot's exact search with its memo table |
| Network (Sprint 3) | `net.h` | The public interface of network play |
| | `net_connect.c` | Hosting and joining (TCP sockets) |
| | `net_protocol.c` / `net_protocol.h` | The message format: one text line per move |
| | `net_session.c` | The receiver thread, its queue, the mutex and condition variable |
| Build | `Makefile` | Build, test, debugging and install targets |
| `tests/` | Scripted inputs, `bot_test.c` and `net_test.sh` |
| `debugging/` | GDB script and saved Valgrind/GDB logs |
| `alpine/` | Scripts that make the Alpine VM boot straight into the game |

## Build and play

```sh
make
./dots
```

Enter a move as four digits: row and column of the first dot, then of the second dot.
Example: `0 0 0 1` draws the top-left horizontal line. Spaces are ignored, so `0001`,
`00 01` and `0 0 01` mean the same move. Invalid input, lines that are not
between neighbouring dots, and lines that are already drawn are rejected, and the same
player tries again.

Each game starts with a menu: `1` for two players, or `2`, `3`, `4` to play against
the easy, medium or extremely hard bot (you are A and move first, the bot is B), or
`5` / `6` to host or join a game with another computer (see Network play). After a
game ends, answer `y` to play again. Press **Ctrl+C** at any time to quit.

The lines of the most recent turn are shown in colour, **green for player A** and **red for
player B**, so you can see what the other player just did; they turn back to normal when the
other player moves. Colours are only used on a real terminal, not when output goes to a file.

## Bot strategy (Sprint 2)

**Research.** The 4x5 board is solved: with perfect play the game is a **tie**
([Barker & Korf, AAAI 2011](https://ojs.aaai.org/index.php/AAAI/article/view/8046)).
Their solver needed 9 days and a 24 GB table, so no bot can play perfectly from the
first move in real time, and even a perfect bot cannot force a win, only avoid losing.
Expert play is about **control**: the player who has to open the first long chain
(3+ boxes) usually loses, because the other player takes all but the last 2 boxes of
each chain and gives those 2 away (*double-dealing*), forcing the opener to open the next
chain too ([long chain rule](https://www.math.ucla.edu/~tom/Games/dots&boxes_hints.html)).
Strong programs therefore play safe moves early and switch to an exact search as
soon as it is affordable; the search finds the long chain rule and double-dealing by
itself, because it looks at every way the game can end.

The bot stores the board as one 64-bit number: each of the L = 49 lines has a bit,
1 = drawn. Each level picks a move with the first rule that applies:

| Level | Rules, in order |
|-------|-----------------|
| Easy | Half the time take a box if it can; otherwise a random line |
| Medium | 1. **Take a box** · 2. **Safe move**: a line after which no box has 3 sides, chosen at random · 3. **Smallest sacrifice**: for each line, count how many boxes the human could then take in a row, and draw the line that gives the fewest |
| Extremely hard | **Free capture**: a box whose last line gives no other box its 3rd side (taking it changes nothing else, so it is never wrong) · **Perfect search** once 26 lines or fewer are left: tries every way the rest of the game can go and picks the line with the best final score · if the search is too big for its budget yet, the medium rules |

The perfect search plays the rest of the game perfectly: from that point the bot
cannot lose a position that is not already lost. It uses two speed-ups:
- **Memo table**: a position is just the set of drawn lines, so each one is solved once
  and remembered (also across moves and games).
- **Free-capture shortcut**: in a position with a free capture, only that line is searched.
  `make bot-test` checks on hundreds of random positions that this gives exactly the
  same answer as searching every line.

The search gives up after 3,000,000 positions (`NODE_BUDGET` in `bot.c`) and the bot uses
the medium rules for that move instead, so it never freezes; as the board fills up,
the search soon fits in the budget.

The bot only picks lines that are not drawn yet, and its move still goes through
`draw_line`; if that ever rejected a bot move, the program would stop with `BUG`.

**Complexity** (L = 49 lines, B = 20 boxes, k = lines left):

| Part | Cost per bot move |
|------|-------------------|
| Easy, take a box / safe move, free capture | O(L): each line looks at its 1–2 neighbouring boxes |
| Smallest sacrifice | O(L · B²) worst case: for each line, a capture loop over the boxes |
| Perfect search, plain minimax | O(k!): 26! ≈ 4 × 10²⁶ move sequences — impossible |
| Perfect search with memo table | O(k · 2ᵏ): at most 2ᵏ positions, each solved once with k moves |
| With the node budget | O(N · L) with N = 3,000,000: a bounded amount of work per move |

The memo table is a hash table of 2²¹ entries (32 MB), allocated once with `calloc`
the first time the search starts, reused for later moves and games (a position's
value never changes), and freed at exit with `atexit(bot_cleanup)`.
`EXACT_MAX_LINES` and `NODE_BUDGET` in `bot.c` tune when the search starts and how
long it may take.

**Testing the bot**: `make bot-test` first checks the free-capture shortcut against the
full search on random positions, then plays 40 games per match (each side moves first
in half): easy vs a random player, medium vs a greedy player (always takes a box when it
can), medium vs easy, hard vs greedy and hard vs medium. It fails if any move is invalid
or a game does not claim all 20 boxes, and prints wins, ties, losses, average margin and time.

## Network play (Sprint 3)

Two computers on the same network play one game. On each computer, choose who plays
there: you, or a bot (easy, medium, extremely hard). So all of these work:
player vs player, player vs bot and bot vs bot, each side on its own machine.

1. On the first computer choose **5) host**. It prints its address, e.g.
   `This computer's address: 192.168.1.20 (eth0)`, and waits. It is player **A**.
2. On the second computer choose **6) join** and type that address. It is player **B**.
3. Both screens show the same board and scores after every move.

Both computers must be on the same network (home Wi-Fi or a phone hotspot; university
networks often block devices from reaching each other). Check with `ping <address>`.
If one machine can reach the other but not the reverse, host on the machine that can be
reached: only the joining side opens the connection. In our setup the Mac's UTM VM hosts
and the PC's VirtualBox VM joins (tested Dec 3 on a phone hotspot).
To try it on one computer, host on one console (Alt+F1) and join `127.0.0.1` on another
(Alt+F2), or run `make net-test`.

**How it works**

| Part | Detail |
|------|--------|
| Connection | TCP on port 5050 (`NET_PORT` in `net.h`). The host `bind`s, `listen`s and `accept`s one player; the other `connect`s |
| Handshake | Both send `HELLO DOTS 1`, so the game never plays against some other program on that port |
| Moves | One text line per move: `MOVE r1 c1 r2 c2`. Only the player whose turn it is sends; both computers check every move with `draw_line`, so a wrong move is caught (the game ends as "out of sync") |
| Thread | A **receiver thread** reads the other computer's lines and puts the moves in a queue |
| Lock | The queue is shared by the receiver thread and the game, so it is protected by a **mutex**; a **condition variable** wakes the game when a move arrives or the connection ends |
| Ending | If one side quits (Ctrl+C) or the connection drops, the other side says "The other computer left the game" and goes back to the menu |

## Debugging (Valgrind and GDB)

```sh
make valgrind      # memcheck: full game, early end-of-input, game vs bot, network game
make helgrind      # Valgrind's thread checker on a network game (data races)
make net-test      # a full network game between two copies on this computer
make gdb-session   # scripted GDB session, output saved to debugging/gdb_session.txt
```

**Valgrind** (`--leak-check=full --show-leak-kinds=all --track-origins=yes`) runs four cases:
- `tests/full_game.txt`: bad input (text, a diagonal, off-board dots, a repeated line),
  then every one of the 49 lines until the game ends.
- `tests/early_eof.txt`: input stops in the middle of the game.
- `tests/vs_bot_game.txt`: a full game against the extremely hard bot; checks that the
  memo table is freed.
- a network game (`tests/net_test.sh`): the host runs under Valgrind, the other copy
  joins `127.0.0.1`; checks the thread, the socket and `getifaddrs` memory.

Each should report `0 errors` and `All heap blocks were freed -- no leaks are possible`
(see `debugging/valgrind_*.txt`).

**Helgrind** (`make helgrind`) and **DRD** (`make drd`) are Valgrind's thread checkers:
they watch every memory access of both threads and report shared data used without the
lock. Expected: `ERROR SUMMARY: 0 errors` (`debugging/helgrind_network.txt`,
`debugging/drd_network.txt`). On the Alpine VM, Helgrind found **0 data races** but then
crashed inside its own `pthread_join` wrapper (`hg_intercepts.c`), a known weak spot of
Helgrind with Alpine's C library (musl); DRD is the fallback there, and Helgrind runs
normally on a glibc system such as Ubuntu.

**Results (Dec 2), on the PC VM (x86_64) and the Mac VM (ARM, M1):** `make net-test` PASS;
`make drd` 0 errors (no data races); `make valgrind` 0 errors and "All heap blocks were
freed" for all four cases.

**GDB** (`debugging/session.gdb`) runs the full game and uses:
1. a *conditional breakpoint* on `draw_line` that stops only on the diagonal move
   `0 0 1 1`, then `finish` to show it returns `0` (rejected);
2. a breakpoint where a box is claimed in `try_claim`: `info args`, `backtrace`
   (main → run_mode → play_game → check_boxes → try_claim) and printing the box's 4 sides;
3. a breakpoint at the end of the game, printing `lines_drawn` (49), both scores
   (they add up to 20) and the full `box` array.

To debug by hand: `gdb ./dots`, then for example `break check_boxes`, `run`,
`next`, `print box`, `watch scoreA`.

## Debugging log

Every bug we hit or prevented, how it showed up, and the fix. "Found by" says whether it
was found by running the program (test, GDB, Valgrind) or by reviewing the code before
running it.

**Game and input (Sprints 1–2)**

| Bug | Symptom | Fix | Found by |
|-----|---------|-----|----------|
| `#` used for comments | Did not compile | C comments are `//` or `/* */` | Compiler |
| Box index `r - 1` on the top row | Would read `box[-1]` (outside the array) | `try_claim` checks bounds first | Review + GDB |
| `scanf` left extra text in the input | `0 0 0 1 extra` made the *next* turn fail | Read a whole line each time | Running |
| `sscanf("%d")` on `99999999999` | Undefined behaviour in C (int overflow) | Read one character at a time, keep single digits | Review |
| Lines longer than the 128-byte buffer | The first part was used as a move | No buffer: read to the end of the line | Review |
| Prompt without a newline | Prompt did not appear before waiting (piped input, serial console) | `fflush(stdout)` before reading | Review |
| `signal()` uses `SA_RESTART` | Ctrl+C did not stop a waiting `getchar()` | `sigaction` without `SA_RESTART`, handler only sets a flag | Review |
| Windows line endings (`\r\n`) in test files | `\r` counted as an invalid character | `\r` treated as whitespace; `.gitattributes` keeps scripts in Linux format | Review |
| GDB breakpoint by line number | After each edit it would stop on the wrong line (66 → 96 → 111 → 179) | Update the line after edits; prefer breaking on a function | Review |
| Bot search out of budget | A half-finished search would store wrong values in the memo table | Only finished positions are stored | Review |
| Bot memo table (32 MB `calloc`) | Would show as "still reachable" in Valgrind | `atexit(bot_cleanup)` frees it on every exit | Review |

**Network and threads (Sprint 3)**

| Bug | Symptom | Fix | Found by |
|-----|---------|-----|----------|
| TCP is a byte stream, not messages | One `recv` can return half a move or two moves | Read byte by byte up to `\n` | Review |
| `send` may write only part of the buffer | Moves cut off | `send_all` loops until everything is sent | Review |
| Writing to a closed connection | `SIGPIPE` kills the whole program | `send(..., MSG_NOSIGNAL)` returns an error instead | Review |
| Ctrl+C delivered to the receiver thread | Ctrl+C seemed to do nothing while typing | Block `SIGINT` in the receiver thread (`pthread_sigmask`) | Review |
| `pthread_cond_wait` ignores Ctrl+C | Waiting for the other computer could not be cancelled | `pthread_cond_timedwait` every 0.2 s and check the flag | Review |
| Spurious wake-ups of a condition variable | Could read an empty queue | Wait in a `while` loop, not an `if` | Review |
| Hosting twice in a row | `bind: Address in use` for about a minute (TIME_WAIT) | `SO_REUSEADDR` | Review |
| Port number byte order | Would listen on the wrong port | `htons(5050)` | Review |
| Other side quits right after its last move | Its last move could be lost | Moves already queued are delivered before "left the game" | Review |
| Bot vs bot over the network | Ctrl+C only worked on the other computer's turn | Check the Ctrl+C flag at the start of every turn | Review |
| Malformed or huge messages | A crash or a wrong board | Lines over 64 bytes or not `MOVE d d d d` end the game; moves still checked by `draw_line` | Review |
| Test joined before the host was listening | `Connection refused`, the test hung | `net_test.sh` waits until the host prints "Waiting" | Review |
| `make helgrind` on a VM without Valgrind | `valgrind: not found`, then a misleading 30 s wait and "host did not start listening" | The script checks the tool exists and notices at once if the host exited | Running (Mac VM) |
| Helgrind crashed on Alpine (in its own `pthread_join` wrapper, `hg_intercepts.c:588`) | `make helgrind` failed; the host's log stopped one move before the end | Not our bug: 0 data races reported, and with line-buffered output (next row) the game is seen to finish on both sides before Helgrind crashes at exit (PC and Mac VMs). Use `make drd` on Alpine (0 errors on both), Helgrind on Ubuntu | Running (both VMs) |
| Output to a file is buffered | When the process crashed, its last lines were lost, which made the log above misleading | `setvbuf(stdout, NULL, _IOLBF, 0)`: output is written line by line | Running (PC VM) |

**VM and network setup (not code)**

| Problem | Fix |
|---------|-----|
| UTM showed two login prompts (`tty0` and `tty1`) that split the keyboard | Removed the `tty0` line from `/etc/inittab` |
| University Wi-Fi: the two VMs could not reach each other | Same home Wi-Fi or phone hotspot; VMs in **Bridged** network mode |
| Mac VM could not reach the PC VM ("Host is unreachable"), though the PC VM reached the Mac VM | VirtualBox bridging over the laptop's Wi-Fi did not accept new incoming connections on the phone hotspot. The Mac VM hosts, the PC VM joins: once connected, moves flow both ways |
| A ping "timed out" between the laptops | Typo in the address (`172.20.100.2` for `172.20.10.2`); a hotspot hands out only `172.20.10.x` |
| VirtualBox catches Ctrl+Alt+F2 | Use Host key (Right Ctrl) + F2 to reach the login console |
| VirtualBox window cut off the left of the board | View → Scaled Mode |

## Alpine Linux VM: boot straight into the game

1. Download the **Alpine "Virtual" x86_64 ISO** from https://alpinelinux.org/downloads/.
2. Create a VM (VirtualBox, VMware, QEMU or UTM): 512 MB RAM, 2 GB disk, boot from the ISO.
3. Log in as `root` (no password) and run `setup-alpine`. Pick your keyboard, network
   (`eth0`, `dhcp`), a root password, and at the end the disk `sda` with mode **`sys`**.
4. Reboot, remove the ISO, log in as root.
5. Get the code and run the setup script:
   ```sh
   apk add git
   git clone https://github.com/farida54/dots241.git dots241
   cd dots241
   sh alpine/setup.sh
   reboot
   ```

After the reboot, the game appears on screen with no login prompt.

How it works: Alpine's init (busybox) reads `/etc/inittab`. The line
`tty1::respawn:/sbin/getty 38400 tty1` normally shows the login prompt on the first
console. `setup.sh` replaces it with `tty1::respawn:/usr/local/bin/dots-launch`, so init
starts the game on tty1 instead, and `respawn` restarts it if it ever exits.
`dots-launch` runs the game in a loop ("Press Enter to play again").

- A normal login is still available on the second console: **Alt+F2**.
- To undo: `cp /etc/inittab.orig /etc/inittab && reboot`.

## Ubuntu VM: boot straight into the game

Same idea as Alpine, using systemd. Run from the repository folder:

```sh
make
sudo sh ubuntu/setup.sh
sudo reboot
```

`setup.sh` installs the game, adds a drop-in file
`/etc/systemd/system/getty@tty1.service.d/dots.conf` so the tty1 service runs
`dots-launch` instead of the login prompt, and sets the default boot target to
`multi-user.target` (text console, no desktop).

- Normal login: **Ctrl+Alt+F2**. Start the desktop once: `sudo systemctl start lightdm`.
- Undo everything: `sudo sh ubuntu/undo.sh && sudo reboot`.
