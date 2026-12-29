# Window solver

Can Builder force `C` colours with cliques of at most `omega`? Written by Claude, 29 December 2026. **Not reviewed by a person.**

## Result: cliques of 5, 9 colours

Builder forces 9 colours with cliques of 5 (found on 29 December 2026). First-Fit never needs more than 2 * 5 - 1 = 9, so 9 is
the exact answer. The smallest board on which Builder wins has 14 intervals: 13 is a loss (full board, two different programs with the
same counts), 14 is a win. On 4 cores:

```bash
./tree 5 9 4 ends=20 from=8 most=14 order=o20.ord             # Builder WINS: 6 minutes and 2 GB
./proof2 o20.ord 5_9.strategy 4                               # 3 minutes, 4 GB: about 7 million positions, at most 14 intervals
strategy_check 5_9.strategy && python3 check_strategy.py 5_9.strategy
```

Three strategy files were made this way. `check_strategy.py` accepts all three (5 minutes, 5 GB), and `cxx/strategy_check` accepts the
first and the last (about 75 seconds; the second was not given to it):

- 6,872,327 positions, at most 14 intervals on the board (`most=14`),
- 7,366,479 positions, at most 15 intervals (without `most=`),
- 10,427,598 positions, at most 15 intervals and 189 inserts. This was the first one. It came from an older version of `tree.cpp`, which was killed
  for lack of memory at 12.6 GB after 475 million windows. By then nearly everything was there: `pick` took the 865,014 windows with at most
  14 end points from the order file, `win3 5 9 4 ends=14 load=... letters=20 order=...` got from them to the empty board in one second,
  `join` put the two order files together, and `proof2` wrote the strategy (568,815 windows are needed).

The numbers change a little from run to run, because the threads find windows in another order.

What happens: with 18 free end points the smallest winning windows have 7 end points, with 19 they have 6: `[AaBbAa]`, three
separate intervals coloured A, B, A. With 20 the window `[AaAa]` wins, two separate intervals of the same colour, and from then on
nearly everything wins.

## Result: cliques of 8, 13 colours

Builder forces 13 colours with cliques of 8 (found on 29 December 2026; 12 = 3/2 * 8 was the known bound, and board 13 is a loss).
At most 16 intervals on the board and 166 inserts, 131,994 positions in the file. Accepted by `check_strategy.py` and by
`cxx/strategy_check`. About 100 seconds on 4 cores:

```bash
./win3 8 13 4 ends=16 from=13 slots=25 words=25 order=o813.ord
./proof o813.ord 8_13.strategy && python3 check_strategy.py 8_13.strategy
```

## Result: cliques of 7, 12 colours

Builder forces 12 colours with cliques of 7 (found on 29 December 2026; 11 was the known bound, 13 is the most that is possible). With 19 free end
points he loses, with 20 he wins. The strategy has 14,038,181 positions, at most 17 intervals on the board and at most 184 inserts.
`cxx/strategy_check` (96 seconds, 3 GB) and `check_strategy.py` (7 minutes) accept it. On 4 cores:

```bash
./tree 7 12 4 ends=20 from=10 order=o712.ord                  # Builder WINS: about 50 minutes, 12 GB of memory, 7.7 GB for the order file
./plan o712.ord 4 7_12.plan                                   # 3 minutes, 6 GB: the 963,788 windows that are needed, out of 957 million in the file
./strategy 7_12.plan 7 12 4 7_12.strategy                     # half a minute
```

The run was stopped after 40 minutes, most likely for lack of memory, and went on from its order file with `resume=` (11 minutes). As with 5 9 the
turning point is the window `[AaAa]`, two separate intervals of the same colour. It came up after about 916 million windows, and from then on small
windows win one after the other.

## Short proofs

A win can also be written as a list of windows (the parts of a board explained under "Idea"). Every line has a window, Builder's insert, and for
every colour that the Algorithm can give the number of an earlier line. The last line is the empty board. That is much shorter than a strategy
file, which lists every position:

| file | Builder forces | lines |
|---|---|---|
| `proofs/4_7.proof` | 7 colours with cliques of 4 | 61 |
| `proofs/6_10.proof` | 10 colours with cliques of 6 | 298 |
| `proofs/8_13.proof` | 13 colours with cliques of 8 | 6,139 |

```bash
python3 check_proof.py proofs/8_13.proof                      # a few seconds; --show prints every line
```

`check_proof.py` shares nothing with the solvers and has about 80 lines. It checks for every line that the insert changes nothing else,
that no clique is too large, that no answer of the Algorithm is missing, and that every answer contains the window of the earlier line (or its
mirror image, with the colours renamed). How to read a window: `AB[abC]c` has the intervals A and B open at the left cut, then A ends, B ends,
and an interval of colour C begins that is still open at the right cut. `new` stands for every colour that does not occur in the window. For
example the last lines for 7 colours:

```
56 AB[abCcDE]de AB[ZabzCcDE]de C:49 D:41 E:55 new:51
57 A[aBbCD]cd A[ZazBbCD]cd B:49 C:41 D:55 new:56
58 A[aBbC]c A[aBbZCz]c A:41 B:49 new:57
59 A[aB]b A[aZzB]b A:49 B:49 new:58
60 [A]a [ZzA]a A:52 new:59
61 [] [Zz] new:60
```

The files are small because the plan was improved many times (`slim` for small order files, `proof3` for larger ones). They are not known to be
the smallest possible. How they were made:

```bash
./tree 4 7 1 ends=10 order=o47.ord && ./slim 4_7.plan 1000 2 o47.ord && python3 write_proof.py 4_7.plan 4 7 4_7.proof
./tree 6 10 1 ends=13 from=13 order=o610.ord && ./slim 6_10.plan 400 2 o610.ord && python3 write_proof.py 6_10.plan 6 10 6_10.proof
./proof3 o813.ord 8_13.strategy 4 30 8_13.plan && python3 write_proof.py 8_13.plan 8 13 8_13.proof      # o813.ord as above
```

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
| `tree.cpp` | the fastest solver, the one to use: same options and files, 10 to 15 times as fast as `win3`. See `TREE.md` |
| `win3.cpp` | the solver before it: cheaper closing passes, saves and restarts |
| `win2.cpp` | the version before it. The other tools include this one; they read the files of both |
| `count.cpp` | counts the positions with few intervals that win because of a file of windows, to compare with the older solvers |
| `front.cpp` | share of all windows with m end points that win |
| `proof.cpp` | turns a win into a strategy file in the format of `cxx/README.md` |
| `proof2.cpp` | the same for very large order files: 15 bytes per window instead of 40, several threads, can also write the list of needed windows |
| `plan.cpp`, `strategy.cpp` | the two halves of `proof2` for order files larger than the memory: the needed windows (about 4 bytes per window of the file), and the strategy file from them |
| `proof3.cpp` | `proof2` with better plans: made several times, with prices learned from the last plan. Writes the list of needed windows too |
| `slim.cpp` | the shortest list of windows it can find for a win, for small order files: `slim <plan file> <rounds> <seed> <order file> [order file ...]` |
| `write_proof.py`, `check_proof.py` | a list of windows as a proof with line numbers, and its separate checker |
| `peek.cpp` | shows the small windows of an order file, also while it is being written |
| `pick.cpp`, `join.cpp` | the small windows of an order file as a file for `load=`; several order files as one |
| `check_strategy.py` | separate checker for strategy files |
| `dump.cpp` | windows as text: `AB[aCb]c` = A and B open at the left cut, C open at the right cut |

```bash
for f in tree win2 win3 count front proof proof2 proof3 plan strategy slim peek pick join dump; do g++ -O3 -march=native -std=c++17 -pthread $f.cpp -o $f; done
./win2 <omega> <C> <threads> board=N | ends=M | size=A,B,S  [from=S0] [passes=P] [slots=lg] [words=lg] [save=FILE] [order=FILE] [log=seconds]
```

- `from=S0`: do size S0 first, clean up, then go up one by one. Best for large limits.
- `slots=`, `words=`: log2 of the first table size and of the filter size. The table grows by itself at 75%.
- `passes=0`: stop after the first phase. Enough when only a win is wanted; prints `has no win yet`.
- `order=FILE`: windows in order of discovery, for `proof`. In `win2` use it without `from=` and with enough `slots=`, because the
  clean-up loses the order. `win3` keeps a list of everything it finds, so there it works with `from=` and with passes (not with `load=`).

`win3` takes the same options and four more:

- `save=FILE`: writes the smallest windows after every size and every pass, not only at the end. On SIGTERM or Ctrl-C it cleans up,
  saves and stops.
- `load=FILE`: starts from a saved file with the same omega, C and kind of size, and goes on one size higher (or repeats the last
  size when the file is at the limit already). `ends=17 load=e16.win` is the normal way to go one step further.
- `add=FILE`: windows from another search (any limit) join a set that is already closed at this limit; only what they change is tried.
- `delta=0`: every pass tries everything again, as in `win2`. Without it only the first pass does. A later pass tries only inserts in
  which a window can take part that was found since the last pass began. Same numbers as `win2` on 5 9 at 15, 16 and 17, 6 10 at 12, 7 12 at 15.

A win as a strategy file:

```bash
./win3 6 10 4 ends=13 from=10 order=o610.ord && ./proof o610.ord 6_10.strategy && python3 check_strategy.py 6_10.strategy
```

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

## Forward search (work in progress)

`goal.cpp` starts from a small window and searches forward, best first, with a file of stored windows as known wins. Every win it
proves is cut down to a smallest window and stored at once. `model_5_9.txt` is a rule for the odds of a win, fitted by `fitv.py`
on positions with known answers. It needs `-DNKID=8` for up to 9 colours and `-DNKID=12` for up to 13.
