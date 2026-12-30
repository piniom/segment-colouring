# Window solver

Can Builder force `C` colours with cliques of at most `omega`? Written by Claude, 29 December 2026. **Not reviewed by a person.**

## Results

| cliques | colours that Builder forces | known before | most that is possible | intervals on the board | lines of the proof |
|---|---|---|---|---|---|
| 4 | 7 (exact) | 7 | 7 | 8 (the least) | 61 |
| 5 | **9** (exact) | 8 | 9 | 14 (the least) | 568,815 |
| 6 | **10** | 9 | 11 | 11 (the least) | 298 |
| 7 | **12** | 11 | 13 | 17 | 963,788 |
| 8 | **13** | 12 | 15 | 16 | 6,139 |
| 10 | **16** | 15 | 19 | 19 | 131,905 |

"Known before" is what the papers give: 3/2 of the clique size, rounded up, and 7 for cliques of 4. (10 colours with cliques of 6 were found two
days earlier with an older program.) Where the table does not say "the least", fewer intervals may be enough. The proofs in the last column may use a
few more intervals than the column before says, and shorter proofs may exist.

The searches are not needed to believe the wins. Every win comes as a file that a small separate program checks:

- **Strategy file**: a move for every position, in the format of `cxx/README.md`. Checked by `cxx/strategy_check` and by `check_strategy.cpp`, which
  shares no code with it or with the solvers. Cliques of 5: 10,427,598 positions, or 6,872,327 with at most 14 intervals. Cliques of 7: 14,038,181.
  Cliques of 8: 131,994. Cliques of 10: 1,523,860. Both checkers accept all five files.
- **Proof**: a list of windows (see "Idea"), each with Builder's insert and, for every colour that the Algorithm can give, the number of an earlier line. The
  last line is the empty board. `check_proof.cpp` checks it: 6 seconds for cliques of 5, 10 seconds for cliques of 7.

The files for cliques of 4, 6 and 8 are in `proofs/`. The large ones are in the project files.

### How to read a proof

`AB[abC]c` has the intervals A and B open at the left cut. Then A ends, B ends, and an interval of colour C begins that is still open at the right cut.
The letter is the colour. Z is Builder's new interval, and `new` stands for every colour that does not occur in the window. The last lines for 7
colours with cliques of 4:

```
57 A[aBbCD]cd A[ZazBbCD]cd B:49 C:41 D:55 new:56
58 A[aBbC]c A[aBbZCz]c A:41 B:49 new:57
59 A[aB]b A[aZzB]b A:49 B:49 new:58
60 [A]a [ZzA]a A:52 new:59
61 [] [Zz] new:60
```

So on the empty board Builder plays one interval. With an interval of colour A that is still open at the right (line 60) he plays Z just before it: if
Z gets the same colour he goes on with line 52, otherwise with line 59.

### How to repeat the wins

```bash
for f in tree win2 win3 count front proof proof2 proof3 plan strategy slim write_proof check_proof check_strategy peek pick join dump; do g++ -O3 -march=native -std=c++17 -pthread $f.cpp -o $f; done

./tree 5 9 4 ends=20 from=8 most=14 order=o59.ord             # WINS: 6 minutes, 2 GB, at most 14 intervals
./tree 7 12 4 ends=20 from=10 order=o712.ord                  # WINS: about 50 minutes, 12 GB, and 7.7 GB of disk for the order file
./win3 8 13 4 ends=16 from=13 slots=25 words=25 order=o813.ord    # WINS: 100 seconds

./plan o712.ord 4 7_12.plan                                   # which windows are needed: 3 minutes, 6 GB
./write_proof 7_12.plan 7 12 4 7_12.proof && ./check_proof 7_12.proof
./strategy 7_12.plan 7 12 4 7_12.strategy && ./check_strategy 7_12.strategy

./tree 4 7 1 ends=10 order=o47.ord && ./slim 4_7.plan 1000 2 o47.ord && ./write_proof 4_7.plan 4 7 1 4_7.proof          # the short proofs
./tree 6 10 1 ends=13 from=13 order=o610.ord && ./slim 6_10.plan 400 2 o610.ord && ./write_proof 6_10.plan 6 10 1 6_10.proof
./proof3 o813.ord 8_13.strategy 4 30 8_13.plan && ./write_proof 8_13.plan 8 13 1 8_13.proof
```

Times are for 4 cores. The numbers change a little from run to run, because the threads find windows in another order.

### What happens in the searches

- 5 9 loses with 19 free end points and wins with 20. With 18 the smallest winning windows have 7 end points, with 19 they have 6: `[AaBbAa]`, three
  separate intervals coloured A, B, A. With 20 the window `[AaAa]` wins, two separate intervals of the same colour, and from then on nearly everything wins.
- 7 12 also loses with 19 and wins with 20, and `[AaAa]` is the turning point again. It came up after about 916 of 957 million windows.
- 10 16 loses with 18 (98,139,223 smallest windows) and wins with 19. For even cliques and one colour more than 3/2 of the clique size, the least number of
  free end points is 9, 13, 16 and 19 for cliques of 4, 6, 8 and 10.
- The run for 7 12 was stopped after 40 minutes, most likely for lack of memory, and went on from its order file with `resume=` (11 minutes).
- The first strategy for 5 9 (10,427,598 positions, at most 15 intervals, 189 inserts) came from an older program that ran out of memory at 475 million
  windows. By then the windows with at most 14 end points were enough: `pick` took them from the order file, a search with `ends=14` got from them to the
  empty board in one second, and `join` put the two order files together.

## 11 colours with cliques of 6: open

State of 30 December 2026, 16:30. 11 is the most that is possible (2 * 6 - 1), so this is the first clique size for which the answer is not known. All that is known and all that was
tried is in `ELEVEN.md`, here is the short version.

- **Final for a part of the game:** Builder loses on every board on which never more than 4 intervals are pairwise disjoint. With this limit the list of smallest windows is finite, and it is
  complete: 91,475,496,641 windows (`limits.sh`, `alpha=4`, 3 hours on 72 threads). With 5 or more it is open.
- With at most 26 free end points Builder loses: 36,029,235,801 smallest windows (25: 8,346,296,895 windows, `graph.cpp` of branch `claude/project-thread-q8qdk2`, 24 minutes and
  11.3 GB on 4 cores). That does not settle the question.
- If it is a win, then only at a much larger limit. Take the smallest `ends=` with which some window wins that has nowhere more than `d`
  intervals above each other:

  | cliques, colours | d = 6 | 5 | 4 | 3 | 2 | 1 | empty board |
  |---|---|---|---|---|---|---|---|
  | 4, 7 | | | | 6 | 8 | 9 | 9 |
  | 5, 9 | | | 8 | 12 | 13 | 16 | 20 |
  | 6, 11 | | 10 | 16 | 18 | 22 | more than 25 | more than 25 |
  | 7, 13 | 12 | 20 | 24 | | | | |

  The steps are regular, and the first windows that win are rows of separate cliques P Q P Q ... with `d` colours each. Above such a row every interval that
  spans a gap meets all `2d` colours, so Builder plays the game for cliques of `w - d` there. (He has less freedom above a row than on an empty board,
  because no interval may contain another one. So this is a picture, not a proof.) If the steps go on like this, 6 11 wins with about 32 to 45 end points. A
  list for one more end point has 3.2 times as many nodes and 4.5 times as many windows, so a plain list will not get there.
- One small window is as good as the empty board. If `A[aBCDEFA]bcdefa` counts as won (a full clique B C D E F A, and right before it a separate
  interval of the same colour A), the empty board wins with `ends=13` in 0.02 seconds. For 5 9 the same holds for `A[aBCDEA]bcdea` and `ends=10`.

### Two equal neighbours always win

Let n = w - 1. Take two neighbouring cliques of n intervals, p1 ... pn and q1 ... qn, separate from each other and with nothing in between. If they have the
same colours in the same order, Builder gets 2w - 1 colours, for every w:

He puts Z1, Z2, ..., Zw between them, from left to right. Zi meets pi ... pn, all Z before it, and q1 ... q(i-1). So it meets every one of the n colours once
(the colours 1 to i-1 at the q's, the colours i to n at the p's) and all earlier Z. Its colour must be new. At the end there are n + w = 2w - 1 colours, and no
point lies in more than w intervals.

So an Algorithm that looks only at the connected part of the board around the new interval, like First-Fit, never does better than 2w - 1: Builder makes the same
clique twice. An Algorithm that saves a colour has to colour neighbouring cliques differently.

## Idea

A board is a word: every interval gives a left end and, later, a right end. Intervals close in the order in which they
open, so a letter is either "the oldest open interval ends" or "an interval with colour c begins".

A **window** is the part of that word between two cuts. At the left cut the open intervals are known, in order and with
their colours. Builder plays only inside the window, so a window that wins makes every board that contains it a win.
The program stores the winning windows that contain no smaller one. It does not store boards.

A window wins when Builder has an insert after which, for every colour the Algorithm can give, the word contains a
stored window. The size of a window is `A * (end points inside) + B * (intervals that meet it)`:

- `board=N` (A=0, B=1) is the usual board with at most N intervals.
- `ends=M` (A=1, B=0) limits only the free end points. This gives about the same power with 3 to 8 times fewer windows.

`LOSES` is said only after a full pass over all stored windows found nothing new. It holds for that limit only.

## Files

| file | what it does |
|---|---|
| `tree.cpp` | the solver to use, 10 to 15 times as fast as `win3`. Options in `TREE.md` |
| `win3.cpp`, `win2.cpp` | the solvers before it. They read and write the same files, and the tools below include them |
| `plan.cpp` | the windows that a win needs, from an order file (about 4 bytes of memory per window of the file) |
| `write_proof.cpp`, `check_proof.cpp` | a plan as a proof with line numbers, and its separate checker |
| `strategy.cpp`, `check_strategy.cpp` | a plan as a strategy file, and a separate checker for strategy files |
| `slim.cpp` | the shortest plan it can find for small order files: `slim <plan file> <rounds> <seed> <order file> [order file ...]` |
| `shrink.cpp` | the same for large plans, with many threads, from plan or proof files: `shrink <omega> <C> <out.plan> <rounds> <seconds> <threads> <seed> <file> [file ...]` |
| `mfold.cpp` | the game in which every interval gets m colours: `mfold <omega> <m> <colours of the Algorithm> <ends> [threads] [show]` |
| `rowg.sh`, `limits.sh` | make two more solvers from `graph.cpp` (branch `claude/project-thread-q8qdk2`): lists of rows (`row=`), and limits that make a loss final: at most P pairwise disjoint intervals (`alpha=`), at most R turns (`runs=`). See `ELEVEN.md` |
| `run_case.sh`, `run_611.sh` | one case with more and more end points on a large machine; can be stopped and continued |
| `ELEVEN.md` | 11 colours with cliques of 6: what is known, what was tried |
| `proof.cpp`, `proof2.cpp`, `proof3.cpp` | older: plan and strategy in one program. `proof3` improves the plan several times, with prices learned from the last one |
| `peek.cpp`, `pick.cpp`, `join.cpp` | show the small windows of an order file; take them out as a file for `load=`; put several order files together |
| `count.cpp` | counts the positions with few intervals that win because of a file of windows, to compare with the older solvers |
| `front.cpp`, `dump.cpp` | share of all windows with m end points that win; windows as text |

`win2` and `win3` have these options:

```bash
./win3 <omega> <C> <threads> board=N | ends=M | size=A,B,S  [from=S0] [passes=P] [slots=lg] [words=lg] [save=FILE] [order=FILE] [log=seconds]
```

- `from=S0`: do size S0 first, clean up, then go up one by one. Best for large limits.
- `slots=`, `words=`: log2 of the first table size and of the filter size. The table grows by itself at 75%.
- `passes=0`: stop after the first phase. Enough when only a win is wanted; prints `has no win yet`.
- `order=FILE`: windows in order of discovery. In `win2` use it without `from=` and with enough `slots=`, because the clean-up loses the order.
- `save=FILE` (`win3`): writes the smallest windows after every size and every pass. On SIGTERM or Ctrl-C it cleans up, saves and stops.
- `load=FILE` (`win3`): starts from a saved file with the same omega, C and kind of size, and goes on one size higher (or repeats the last
  size when the file is at the limit already). `ends=17 load=e16.win` is the normal way to go one step further.
- `add=FILE` (`win3`): windows from another search join a set that is already closed at this limit; only what they change is tried.
- `delta=0` (`win3`): every pass tries everything again, as in `win2`.

## Test numbers

Any faster version must give the same numbers of smallest windows (last line of the output, both orientations).

| command | result | smallest windows |
|---|---|---|
| `win2 4 7 4 ends=8` / `ends=9` | LOSES / WINS | 38 / - |
| `win2 6 10 4 ends=12` / `ends=13` | LOSES / WINS | 12,583 / - |
| `win2 5 9 4 ends=14` | LOSES | 27,319 |
| `win2 5 9 4 ends=15` | LOSES | 85,516 = 8:23 9:16 10:107 11:1012 12:2497 13:11272 14:23857 15:46732 |
| `win3 5 9 4 ends=16 slots=22 words=22` (win2 does not end here) | LOSES | 405,623 = 8:24 9:30 10:261 11:1174 12:3649 13:15184 14:43098 15:91120 16:251083 |
| `win2 5 9 4 ends=17 slots=25 words=24` | LOSES, 190 s | 1,550,650 = 8:26 9:38 10:310 11:1430 12:4537 13:20392 14:57855 15:165338 16:407040 17:893684 |
| `win3 5 9 4 ends=18 slots=25 words=25` | LOSES, 6 min | 7,810,985 = 7:2 8:27 9:58 10:349 11:1796 12:5798 13:24140 14:80909 15:219132 16:797969 17:1691428 18:4989377 |
| `win2 5 9 4 board=10` / `11` / `12` | LOSES | 78 / 35,071 / 622,901 (30 s) |
| `win3 5 9 4 board=13 slots=26 words=26` | LOSES, 37 min | 17,164,416 |
| `tree 5 9 4 ends=19 from=8` | LOSES, 5 min | 25,985,624 |
| `win2 7 12 4 ends=13` / `14` / `15` / `16` | LOSES | 9,660 / 32,638 / 129,498 / 577,696 |
| `tree 7 12 4 ends=17 from=8` / `18` / `19` / `20` | LOSES, LOSES, LOSES, WINS | 4,515,755 / 23,619,167 / 115,933,871 / - |
| `tree 6 11 4 ends=17 from=8` / `18` / `19` / `20` / `21` / `22` | LOSES | 95,160 / 879,752 / 1,667,682 / 6,678,869 / 25,631,759 / 156,602,306 |
| `tree 8 14 4 ends=17 from=8` / `18` / `19` | LOSES | 445,993 / 1,797,389 / 7,837,080 |
| `win3 8 13 4 ends=13` / `14` / `15` / `16` | LOSES, LOSES, LOSES, WINS | 41,798 / 259,232 / 805,989 / - |
| `win3 8 14 4 ends=16` | LOSES | 119,171 |

`count <board 12 file> 9 4` must give 5:3 6:253 7:6313 8:118105 9:2100195, and the board 13 file 4:5 5:99 6:1698 7:27181 8:419351
9:6579386. These are the numbers of the older solver `big.cpp`, which works in a different way.
Times are for 4 cores (Xeon, 2.1 GHz).

## Where time and memory go

Measured on `5 9 ends=16` and `ends=17`, one pass over all windows:

- About 610 filter questions ("steps") per window at 16 and 1,180 at 17, 3,200 on board 13. One step takes about 46 ns
  with a 128 MB filter and about 70 ns with 512 MB. So nearly all time is waiting for memory.
- Steps per window at 16: `prepare` 90, an unused colour for the insert 66, the other colours 141, the board without the
  insert 60, `expand`/`child` 53. No single part dominates.
- In `win2` the full passes cost more than the first phase: at 17 the first phase takes 28 s and 7 passes take 162 s. In `win3` the
  first pass costs as much as before and each later one about a quarter.
- 63 to 84% of the windows found in the first phase are later found to contain a smaller one ("stale"). They cost
  little time but most of the table: 8.5 million stored for 1.55 million kept at 17, 106 million found for 16.3 million kept on board 13.
- Memory: 8 bytes per table slot, 8 bytes per filter word (one word per slot now), 8 bytes per waiting window.
  With the table 30 to 75% full that is 21 to 50 bytes per stored window.
- The filter is only 4 to 13% full, so it could be smaller or more precise.

## Growth, cliques of 5 with 9 colours

| end points | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 |
|---|---|---|---|---|---|---|---|---|
| smallest windows | 632 | 4,274 | 27,319 | 85,516 | 405,623 | 1,550,650 | 7,810,985 | 25,985,624 |
| share of all windows with 12 end points that win | 0.37% | 0.71% | 0.78% | 0.85% | 1.23% | 1.47% | 1.93% | 3.21% |

All of these are losses for Builder; 20 is the win. From 17 on the number of windows grows by 3 to 5 per step.

## Ideas that did not help

Tested on 29 December, so that nobody has to try them again:

- Another size: an interval that lies inside the window counts 3, one that is open at a cut counts 1 (`size=2,-1,S`; `ends=` counts 2 and 1,
  `board=` 1 and 1). The strategy for 5 9 needs mostly windows with few inner intervals, but for the same number of stored windows this
  size is no stronger than `ends=` (5 9, 7 12, 8 13).
- Storing only windows that look needed. A table made from the 568,815 needed windows of 5 9 (distance to the limit, least number of neighbours of
  an interval, colours left after the best insert, distance between equal colours, repeated colours) keeps 95% of the needed windows and 15% of
  all. The search with it is as strong as one with a smaller `ends=` and the same number of windows, and it misses the win at 20.
- Colours that do not matter, because every new interval that meets them also meets the same colour elsewhere: 30% fewer windows (5 9 at 16).
- Storing only windows from which no interval can be taken out. In most stored windows Builder still wins when some interval is removed. The share of
  windows that need all their intervals is 20, 13, 8 and 4% for 5 9 at 14 to 17, 3 and 1% for 7 12 at 16 and 17, 2% for 8 14 at 16 to 19, and 14 to
  35% for 6 11 at 17 to 20. A first solver that stores only those agrees with the others where it ends (4 7 loses at 8 and wins at 9; 5 9 loses at
  11 to 13; 6 10 loses at 10 and 11). But it has to look at 100 to 1000 times as many boards, and 4 7 needs the same `ends=` for a win.
- Other ways to write a window. Windows with the same ending can share it in memory (5 times fewer nodes for 5 9, 11 to 16 times for 7 12), so the order and the
  names of the letters matter. The present ones are the best of four; the others need 15 to 90% more nodes. Letting the shared part rename
  the colours saves only 10% more.
- Fewer moves for Builder (changed copies of `graph.cpp`). Every insert as long as possible at both ends: up to 300 times fewer nodes, but Builder loses (4 7 up to 22 end
  points, 6 10 up to 20, 8 13 up to 19, 5 9 up to 22). As long as possible at one end at least: 4 7 wins with 10 and 6 10 with 13, but 8 13 loses with 16 and 5 9 with 20.
  Both ends, but only in windows with more than L letters: the win stays from L = 8 on for 4 7, 10 for 6 10, 13 for 8 13, more than 17 for 5 9, and the list gets only 2
  to 3 times smaller. "No colour twice", "few colours left", "cannot be made to meet one more colour": the same picture. Bad moves are not the reason for the long lists.
- Rows of separate cliques only, or boards that grow only at the right end (there the Algorithm survives for ever with 8 to 389 states).
- A search forward from one window with the list as its last step and an order of moves learned from the proof for 5 9. It does not find proofs 15 moves deep.
