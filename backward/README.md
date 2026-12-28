# Backward solvers

Can Builder force 9 colours with cliques of 5? He loses on boards 8 to 13, so the next board is 14.

Written by Claude on 27 and 28 December 2026. Nobody else has reviewed these programs, and they use no
code from `rust/` or `cxx/`. They write no files unless you ask with `state=` or `strategy=`.
Boards 12 and 13 had no closing check.

## Build and test

    cd backward
    make
    ./big 5 9 11 $(nproc) peaks=6 count     # 4 core minutes, must end with: winning states: 10281366
    ./big 5 9 14 $(nproc) peaks=3 count     # 2 core minutes, must end with: winning states: 5508445

`wide.cpp`, which works in rounds, gave the same two counts.

## Board 14 with at most 6 cliques side by side, in tmux

The full board 14 needs 508 GiB. If Builder only keeps boards with at most 6 cliques side by side, it is 70 GiB.

    free -g                                 # at least 80 GiB must be available
    SAVE=/path/to/folder                    # with 141 GiB free, not the home folder
    df -h $SAVE
    tmux new -s b14
    nice -n 19 ./big 5 9 14 $(nproc) peaks=6 count state=$SAVE/b14.bin every=120 2>&1 | tee -a $SAVE/b14.log

A new tmux session may not know `SAVE`, so set it again inside. Detach with Ctrl-b d, come back with
`tmux attach -t b14`.

- Time: a rough guess of 1 to 2 days on 72 threads. Board 13 took 7 h 53 min there.
- It prints a line and saves every 2 hours (`every=MINUTES`). The same command goes on after an interruption.
- It stops at once if there is no room for two saves. Without a place for them, leave out `state=` and
  write the log elsewhere. An interruption then loses everything.
- `Builder WINS` settles the question at 9: fewer positions only make it harder for Builder. The program writes no
  strategy, so a strategy file still has to be extracted and passed to `strategy_check`.
- `Builder LOSES` only covers a Builder who keeps to 6 cliques. It does not decide board 14.

## Arguments of big

    ./big <largest clique> <colours> <board> <threads> [peaks=P] [check] [count] [state=FILE] [every=MINUTES]

- `peaks=P`: only keep boards with at most P cliques side by side. Board 14 needs 205 GiB with `peaks=7`
  and 367 GiB with `peaks=8`.
- `check`: after a loss, test every position that is not marked as won. This proves the loss, and takes much longer.
- `count`: print the won positions per number of intervals.

## retro_fast

Its memory follows the number of won positions, and it can write a strategy file:

    ./retro_fast 4 7 8 4 lg=22 strategy=test.strategy

`lg` is the base-2 logarithm of the number of hash slots. A run starts with 12 * 2^lg bytes.
