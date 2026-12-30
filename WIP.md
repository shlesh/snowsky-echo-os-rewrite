# Unfinished: small games

Three games as loadable programs: Adder (snake), Rowfall (blocks), Wallop (bricks). They compile. Not merged into main,
never run on a player.

Done: `sdk/games/`, program API version 7 (theme colours, the player's fonts, the button held now), the half of the API
that needs no chip in `firmware/services/prg_api.c`, `--app adder|rowfall|wallop` in the simulator.

Still to do: screenshots at both screen sizes, host tests of the three rule files, `docs/GAMES.md`, how much always-loaded
memory `PROGRAMS=1` costs in the normal build, `sh tools/check.sh`. Then remove this file and merge.
