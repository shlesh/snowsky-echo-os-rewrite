# Small games

**Home > Games.** Three of them, each a `.APP` file of about 6 KB that is loaded only while you play it
([PROGRAMS.md](PROGRAMS.md)):

![Home with Games, Rowfall and Wallop in the simulator](images/games.png)

| Game | What it is | Left, right | Play | Menu |
|---|---|---|---|---|
| **Adder** | a snake: eat, grow, do not run into yourself | turn left, turn right | pause | pause |
| **Rowfall** | falling blocks: a full row goes away, three at once give the most | move | turn | drop |
| **Wallop** | bricks: six walls, three balls, faster with every level | move the bat | throw the ball | pause |

- Volume + is left and Volume - is right, as they lie on the player. Menu on the start and pause cards swaps them.
- A tap on Power pauses every game. Return leaves it. Power held for two seconds leaves any program.
- Each game keeps its best score next to itself (`GILB/APPS/ADDER.SCO`). A damaged file counts as none.
- Two minutes without a button end the game, so that a forgotten one does not empty the battery.
- **Starting a game stops the music**, because it uses the memory the music is read into. So a game can never make
  music stutter. Nothing of a game stays in memory after it.

State: they run in the simulator, at both screen sizes. **No game has run on a player yet.**

## Put them on the player

Copy `ADDER.APP`, `ROWFALL.APP` and `WALLOP.APP` into `GILB/APPS` on the internal storage. `make -C sdk games` builds
them into `sdk/build/`. The firmware needs `PROGRAMS=1`, which costs 52 bytes of always-loaded memory (measured on the
Echo Mini build).

In the simulator they are in Home > Games without any file; `--app adder` starts one straight away.

## Make one

A game is two files in `sdk/games/<name>/`:

- `<name>_rules.c`: the rules, without screen, clock or buttons, so that a computer can play it thousands of times.
- `<name>.c`: the picture and what each button does, as a `kit_game_t` (`sdk/games/kit/kit.h`).

The kit does the rest: the start, pause and game over cards, the score panel, the best score's file, swapping the
sides, the user's theme colours and 50 frames a second. A game draws only what changed and asks for the screen's size, so
the same file runs on the ECHO and the Echo Mini.

Put its name into `sdk/Makefile` (`NAME_<name>`), `sim/Makefile` (`GAME_SRCS`) and `sim/sim_prog.c`, and its rules into
`sdk/games/tests/rules_test.c`.

**Tests** (`sh tools/check.sh`, before every release): thousands of random games with every rule checked after every
step, by a build that stops at any wrong memory access; then each game in the simulator, from Home to its saved score.
The first of these found a ball that could bounce from corner to corner for ever.
