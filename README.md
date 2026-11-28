# dots241 — Dots and Boxes (Sprints 1 and 2)

Two-player console Dots and Boxes in C: a 4x5 grid of boxes (5 rows x 6 columns of dots).
Players A and B take turns drawing a line between two neighbouring dots. A player who
completes a box gets it (their letter appears inside it) and plays again. When all
20 boxes are claimed, the player with more boxes wins.

## Files

| File | Purpose |
|------|---------|
| `dots.h` | Board size constants |
| `board.h` / `board.c` | Printing the board, drawing lines, detecting and claiming boxes |
| `bot.h` / `bot.c` | The hard-level bot (Sprint 2) |
| `main.c` | Mode menu, game loop: input, turns, scores, winner |
| `Makefile` | Build, test, debugging and install targets |
| `tests/` | Scripted inputs (full game, early end, input formats, a game vs the bot) and `bot_test.c` |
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
the easy, medium or extremely hard bot (you are A and move first, the bot is B). After a game ends, answer `y` to play again.
Press **Ctrl+C** at any time to quit.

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

## Debugging (Valgrind and GDB)

```sh
make valgrind      # memcheck on a full game and on early end-of-input
make gdb-session   # scripted GDB session, output saved to debugging/gdb_session.txt
```

**Valgrind** (`--leak-check=full --show-leak-kinds=all --track-origins=yes`) runs three cases:
- `tests/full_game.txt`: bad input (text, a diagonal, off-board dots, a repeated line),
  then every one of the 49 lines until the game ends.
- `tests/early_eof.txt`: input stops in the middle of the game.
- `tests/vs_bot_game.txt`: a full game against the bot; checks that the memo table is freed.

All report `0 errors` and `All heap blocks were freed -- no leaks are possible`
(see `debugging/valgrind_*.txt`).

**GDB** (`debugging/session.gdb`) runs the full game and uses:
1. a *conditional breakpoint* on `draw_line` that stops only on the diagonal move
   `0 0 1 1`, then `finish` to show it returns `0` (rejected);
2. a breakpoint where a box is claimed in `try_claim`: `info args`, `backtrace`
   (main → play_game → check_boxes → try_claim) and printing the box's 4 sides;
3. a breakpoint at the end of the game, printing `lines_drawn` (49), both scores
   (they add up to 20) and the full `box` array.

To debug by hand: `gdb ./dots`, then for example `break check_boxes`, `run`,
`next`, `print box`, `watch scoreA`.

Bug found while debugging: input was read with `scanf`, so extra text after the four
numbers (`0 0 0 1 extra`) stayed in the input and showed up as an error on the next
turn. Fixed by reading one full line with `fgets` and parsing it with `sscanf`.

Later, input is read one character at a time and only digits are kept. This also removes
two rarer bugs: `sscanf("%d")` on a huge number like `99999999999` is undefined behaviour
in C, and a line longer than the 128-byte buffer used to be cut and parsed.

## Alpine Linux VM: boot straight into the game

1. Download the **Alpine "Virtual" x86_64 ISO** from https://alpinelinux.org/downloads/.
2. Create a VM (VirtualBox, VMware, QEMU or UTM): 512 MB RAM, 2 GB disk, boot from the ISO.
3. Log in as `root` (no password) and run `setup-alpine`. Pick your keyboard, network
   (`eth0`, `dhcp`), a root password, and at the end the disk `sda` with mode **`sys`**.
4. Reboot, remove the ISO, log in as root.
5. Get the code and run the setup script:
   ```sh
   apk add git
   git clone https://github.com/farida54/<repo-name>.git dots241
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
