# The game on top of a given row (equal.cpp and onrow.cpp)

The lists of `tree.cpp` and `graph.cpp` count all end points of a window. When Builder already has a long row of separate groups, most of these end points belong to the row. Here the row is given
and costs nothing, only the end points of the other intervals count. All by Claude, not reviewed by a person.

- `equal.cpp`: a long row of equal groups, for example ABC | ABC | ABC. Every other interval has to meet all own colours (a rule for Builder only), so these colours drop out of the game.
- `onrow.cpp`: any given row, for example `ABabCDcdABab` (capital letter = begins, small letter = ends). The other intervals may do anything (`see=0`), or have to meet at least Q own intervals (`see=Q`).

"WON" means: a board that contains this row and nothing next to it is a win for Builder in the normal game. "lost" only means: not with this size.

    g++ -O2 -march=native -pthread -o equal windows/equal.cpp        (-DUNIT=4 for more than 16 GB of nodes)
    g++ -O2 -march=native -pthread -o onrow windows/onrow.cpp
    ./equal 5 6 10 own=2 marks=12 from=6 threads=4        cliques of 5, 8 colours, 2 of them own, so 6 are left
    ./onrow 5 8 10 ABabABabABab see=2 from=6 threads=4    the same row

## Results (W = cliques, C = colours forced)

| W, C | row | further end points |
|---|---|---|
| 4, 7 | A A A | 7 |
| 4, 7 | A B A B | 5 |
| 4, 7 | A B C A B C | 6 |
| 4, 7 | A B C D A B C D, A B C D E F A B | 5 |
| 5, 9 | ABC ABC ABC | 6 |
| 5, 9 | AB AB AB | 10 |
| 5, 9 | AB CD AB | 5 |
| 5, 9 | AB CD AE | more than 10 (see=2) |
| 6, 11 | ABCD ABCD ABCD | 9 |
| 6, 11 | ABC ABC ABC | more than 12 |

## Test numbers (`equal 6 7 S own=3 marks=18 from=8`)

| S | windows |
|---|---|
| 8 | 10,588 |
| 9 | 19,712 |
| 10 | 141,047 |
| 11 | 2,685,842 |
| 12 | 22,060,293 |
