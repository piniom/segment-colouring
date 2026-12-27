# Backward solvers

Can Builder force 9 colours with cliques of 5? He loses on boards 8 to 12, so the next board is 13.

Written by Claude on 27 December 2026. Nobody else has reviewed these programs, and they use no code
from `rust/` or `cxx/`. They write no files unless you ask with `state=` or `strategy=`.

## Build and test

    cd backward
    make
    ./big 5 9 11 $(nproc) count       # about 8 core minutes, must end with: winning states: 16991500

## Board 13, in tmux

    tmux new -s b13
    ./big 5 9 13 $(nproc) count state=b13.bin 2>&1 | tee -a b13.log

Detach with Ctrl-b d, come back with `tmux attach -t b13`, or read `b13.log`.

- Memory: 29 GiB. Disk: up to 58 GiB in this folder, because the old save stays until the new one is complete.
- Time: a guess of 100 to 300 core hours. The program has only been run on 4 threads.
- It prints a line and saves every 30 minutes (`every=MINUTES` changes that). After an interruption the
  same command goes on from `b13.bin`. Work since the last save is done again.
- The line that matters starts with `omega=5 C=9 N=13` and says `Builder WINS` or `Builder LOSES`.

`LOSES` means that a win needs board 14 or larger. `WINS` settles the question at 9, but this program
writes no strategy, so a strategy file still has to be extracted and passed to `strategy_check`.

## Arguments of big

    ./big <largest clique> <colours> <board> <threads> [peaks=P] [check] [count] [state=FILE] [every=MINUTES]

- `peaks=P`: only keep boards with at most P cliques side by side. A win is a real win, a loss only
  covers a Builder who keeps to that limit. Board 14 needs 508 GiB, 367 GiB with `peaks=8`, 205 GiB with `peaks=7`.
- `check`: after a loss, test every position that is not marked as won. This proves the loss, and takes much longer.
- `count`: print the won positions per number of intervals.

## retro_fast

Its memory follows the number of won positions, and it can write a strategy file:

    ./retro_fast 4 7 8 4 lg=22 strategy=test.strategy

`lg` is the base-2 logarithm of the number of hash slots. A run takes 12 * 2^lg bytes. For board 13 use
`big` first: `retro_fast` would need about 200 GiB there (`lg=34`), and that is a guess.
