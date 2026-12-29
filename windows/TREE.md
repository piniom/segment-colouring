# tree.cpp: the window solver with another engine

Same question, same rules and same answers as `win3.cpp` (branch `claude/project-thread-13r1gc`, folder `windows`), about 15 to 20 times as fast.
Written by Claude, 29 December 2026. **Not reviewed by a person.**

```bash
g++ -O3 -march=native -std=c++17 -pthread tree.cpp -o tree
./tree <omega> <C> <threads> board=N | ends=M | size=A,B,S  [from=S0] [most=N] [first=G,G,..] [load=FILE] [save=FILE] [order=FILE] [log=0/1/2] [check=1] [numa=1]
```

- `from=S0`: do size S0 first, then go up one by one. Use it for all large limits (`from=8`); it is faster and needs less memory.
- `most=N`: at most N intervals on the board, together with `ends=` or `size=`. `ends=2(N-1) most=N` is the same as `board=N`; smaller `ends=` ask for less.
- `first=G`: windows up to size - G are kept in a small tree of their own as well, and after every round these small boards are brought to an end
  before anything else. A win on a small board shows up at once, and small windows make many larger ones unnecessary. The default is 3;
  `first=0` turns it off; `first=4,2` uses two small trees (no better in the tests).
- `save=`, `load=`: the files of `win3`. `count`, `front`, `dump` read them.
- `order=FILE`: windows in the order of discovery for `proof` and `proof2`. Works with `from=`.
- `check=1`: reads the whole tree back after every round (slow, for tests). `numa=1`: spreads the memory over all sockets.
- `log=2`: one line per round.

The search part has two versions with the same steps: one for processors with AVX-512 (F, BW, DQ, VL), one for all others with AVX2 and BMI2.

## Cliques of 5, 9 colours in one go

```bash
./tree 5 9 4 ends=20 from=8 order=o20.ord       # Builder WINS: 346 seconds, 3.1 GB on 4 cores
./proof2 o20.ord 5_9.strategy 4                 # 3 minutes, 4 GB: 7,366,479 positions, at most 15 intervals on the board
python3 check_strategy.py 5_9.strategy          # correct
```

## How it works

- A window is a word of letters: 0 = the oldest open interval ends, r = an interval begins with the r-th closed colour, most recently opened
  first, the last number = a colour that does not occur. Such a letter does not depend on where the window starts. So all windows that begin
  at different cuts of the same board follow the same letters.
- All windows are one tree, 8 bytes per inner node, about 16 bytes per window. A node knows for every next letter the least size that is
  still missing, so hopeless ways are cut early.
- One walk over the boards from left to right does a whole round. It keeps the set of beginnings of stored windows that end here, each with
  the set of colours of the insert it is good for.
- The first letter of a board must be needed: if every colour can also be answered by a window that starts later, the shorter board is a win
  too and is found by itself. So the walk leaves such boards (AVX-512 version only; 10 to 40% fewer useless windows per round).
- After a round the new windows are sorted, tidied and merged. Parts of the tree that do not change are kept. Lists of new windows hold one
  number of 8 bytes per window, in the order of the tree.
- Memory at the peak: about 20 to 30 bytes per window of the largest set.

## Test numbers (4 cores, Xeon 2.1 GHz)

| command | result | smallest windows | time | win3 |
|---|---|---|---|---|
| `tree 5 9 4 ends=16 from=8` | LOSES | 405,623 | 0.8 s | 9.8 s |
| `tree 5 9 4 ends=17 from=8` | LOSES | 1,550,650 | 4.2 s | 63 s |
| `tree 5 9 4 ends=18 from=8` | LOSES | 7,810,985 | 27 s | |
| `tree 5 9 4 ends=19 from=8` | LOSES | 25,985,624 | 160 s, 0.8 GB | |
| `tree 5 9 4 ends=20 from=8` | WINS | | 346 s, 3.1 GB | |
| `tree 5 9 4 board=12` | LOSES | 622,901 | 2 s | 29 s |
| `tree 5 9 4 ends=22 from=8 most=12` | LOSES | 622,901 | 14 s | |
| `tree 5 9 4 board=13 from=8` | LOSES | 17,164,416 | 335 s (version of 14:30) | 37 min |
| `tree 7 12 4 ends=16 from=10` | LOSES | 577,696 | 0.7 s | 9.1 s |
| `tree 4 7 1 ends=9` / `tree 6 10 1 ends=13` | WINS | | | |

A closing pass over the set for ends=19 (`load=` the saved file, one walk over all boards) finds no further window: 24 s (version of 14:30).

The files for 5 9 ends=16, ends=17, board=12 and 7 12 ends=16 are the same as those of `win3`, window by window. The strategy files made
from the wins with `proof` pass `check_strategy.py`.
