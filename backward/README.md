# Backward solvers

Settled on 29 December 2026: Builder can force 9 colours with cliques of 5. The strategy file was found by the
newer solver in `windows/` on branch `claude/project-thread-13r1gc`, not by the programs here.

These programs show that Builder loses on boards 8 to 13, and on board 14 if he keeps at most 6 maximal cliques.

Written by Claude on 27 and 28 December 2026. Nobody else has reviewed these programs, and they use no
code from `rust/` or `cxx/`. They write no files unless you ask with `state=` or `strategy=`.
Board 12 passed its closing check on 29 December (0 violations). Board 13 has none: that run was stopped.

## Build and test

    cd backward
    make
    ./big 5 9 11 $(nproc) peaks=6 count     # 4 core minutes, must end with: winning states: 10281366
    ./big 5 9 14 $(nproc) peaks=3 count     # 2 core minutes, must end with: winning states: 5508445

`wide.cpp`, which works in rounds, gave the same two counts.

## Closing checks

`check` tests every position that is not won. Board 12 took 33 minutes on 72 threads and passed.

    nice -n 19 ./big 5 9 12 $(nproc) check count    # 1.7 GiB: 716976009 winning states, 0 violations
    nice -n 19 ./big 5 9 13 $(nproc) check count    # 29 GiB, about 15 to 17 hours (an estimate, never finished)

The check uses the same move rules as the solver, so it cannot find a mistake in those rules.

## Climbing from board 12: no win found (29 December)

`climb.cpp` solves a board completely, searches forward from small lost positions into the
known wins on boards of up to 15 intervals, spreads what it finds backwards, and repeats.
On 72 threads all 8 rounds took 2 h 4 min. It proved nothing.

    ./climb 4 7 6 $(nproc) top=12 roots=5-5 nodes=2000 rounds=3    # 2 core minutes, must end with: Builder WINS

    tmux new -s c12
    mkdir -p /tmp/$USER-c12
    nice -n 19 ./climb 5 9 12 $(nproc) rounds=8 2>&1 | tee -a /tmp/$USER-c12/c12.log

- Memory: 1.7 GiB plus 1 GiB for the table of searched positions, which all threads share. It writes nothing but the log, and it cannot resume.
- After every round it prints the won positions by number of intervals. Complete boards, for comparison:

| Board | 4 | 5 | 6 | 7 | 8 | 9 |
|---|---|---|---|---|---|---|
| 11 | 0 | 0 | 53 | 1,882 | 42,899 | 850,201 |
| 12 | 0 | 3 | 253 | 6,313 | 118,105 | 2,100,195 |
| 13 | 5 | 99 | 1,698 | 27,181 | 419,351 | 6,579,386 |
| 14, at most 6 cliques | 2 | 38 | 685 | 11,609 | 182,269 | 2,639,664 |
| climb from 12, after 8 rounds | 1 | 23 | 569 | 10,680 | 178,865 | 2,969,676 |

- `RESULT: Builder WINS` settles the question at 9. The program writes no strategy, so one still has to be
  extracted and passed to `strategy_check`. `no win found` proves nothing.

Tests: from board 10, which is lost, it finds the known win for 10 colours with cliques of 6. From
board 11 with cliques of 5, all 605,493 small wins found with a search up to board 12 are in the complete set of board 12.

## Arguments of big

    ./big <largest clique> <colours> <board> <threads> [peaks=P] [check] [count] [state=FILE] [every=MINUTES]

- `peaks=P`: only keep boards with at most P maximal cliques. Board 14 needs 205 GiB with `peaks=7`
  and 367 GiB with `peaks=8`.
- `check`: after a loss, test every position that is not marked as won. This proves the loss, and takes much longer.
- `count`: print the won positions per number of intervals.

## retro_fast

Its memory follows the number of won positions, and it can write a strategy file:

    ./retro_fast 4 7 8 4 lg=22 strategy=test.strategy

`lg` is the base-2 logarithm of the number of hash slots. A run starts with 12 * 2^lg bytes.
