# rows.cpp: Builder's smallest wins on a coarser board

Cliques of at most w intervals, the Algorithm has 2w-2 colours. The exact order of the end points is dropped; a win here is a win on real boards (checked with 21 million random moves played on both boards at once, no written proof yet).

## Board and moves

A row of groups. A group is a clique, only the set of its colours counts. Between two neighbouring groups is a wall with a room: open (nothing has crossed it yet) or the number of further intervals that can cross it. An outer end of a window is closed (`#`, not used) or open (`|`, free space).

1. Cross a wall with room between two groups without a common colour (at most w-1 intervals each). The Algorithm answers a colour that neither group has; if there is none, Builder has won. Builder adds the interval to one of the two groups; the new room is the smaller of (old room - 1) and (w-1 - size of the other group). At an open wall it may also become a group of its own in between, with rooms w-1 - size on both sides.
2. Next to an open wall: an interval that meets one group only. It joins the group (no room changes), or becomes a group of its own on that side, with room w-1 - size towards the group.
3. In an open wall or open end: a separate interval, any colour.

The size of a window is the sum, over its inner walls, of the sizes of the two groups (`mode=2`). First win: two full groups (w-1) with all colours and room 1, size 2w-2.

## Results

| command | result |
|---|---|
| `./rows 3 4 6` | WON, 7 windows (lost with 5) |
| `./rows 4 6 12` | WON, 214 windows, 23 rounds, 8 s with 3 threads (lost with 11: 4 windows) |
| `./rows 5 8 20` | lost, 124 windows, 20 rounds |
| `./rows 5 8 22` | lost, 510 windows, 30 rounds |
| `./rows 5 8 24` | lost, 2,251 windows, 33 rounds, 36 s with 3 threads |
| `./rows 5 8 26` | lost, 10,284 windows, 35 rounds, 266 s with 3 threads |
| `./rows 6 10 24` | lost, 21 windows, 11 rounds |

Windows grow about 2.1 times and time about 2.8 times with every unit of size.

`out=FILE` is written after every round: round, number of groups n, the rooms s_0 ... s_n (0 = closed end, w = open), then the groups as bit masks of colours.

# ptop.cpp: is one row won? Search from the top

Closed rows only (every inner wall is used, so every move costs room and the game is finite). `ptop` starts with one row, for example `A4B4A4B4A4B` (groups A, B, A, ... with room 4 between them), and looks for a win within 1, 2, 3, ... further intervals. A branch ends as soon as the row contains a known win: from a file of `rows.cpp` (`load=`), or a lemma that the search found itself (the groups and rooms that a proof used). Builder keeps every colour in groups of one parity (odd or even place); of the 4,993 closed windows of `./rows 5 8 26` 4,930 have this form. With `free` he may do anything.

    g++ -O2 -march=native -std=c++17 -pthread ptop.cpp -o ptop
    ./ptop 5 A4B4A4B4A4B4A4B4A4B load=rows_5_28.txt reach=1 threads=4 table=28 depth=11

`reach=K`: only walls at most K away from the part already played (K = 1 gave the same results as all walls on every row with cliques of 4; "no" is then no proof of a loss). `table=T`: 2^T places of 8 bytes. "no" at depth d: no win within d further intervals.

| command | result |
|---|---|
| `./ptop 3 A2B2A` | WON at depth 3 |
| `./ptop 4 A3B3A3B` | WON at depth 7 |
| `./ptop 5 A3BC3A3BC3A3BC` | WON at depth 8 |
| the line above with depth=11 | no, 9,550,895 nodes at depth 11, 36 s with 4 threads (number of nodes changes a little from run to run) |
