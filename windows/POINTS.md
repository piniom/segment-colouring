# The game with given points (points.cpp)

N points on the line are given before the game starts. Every interval of Builder must contain exactly one of them. Cliques have at most k intervals.
This is a restriction for Builder only, so whatever he forces here he also forces in the normal game.

Why it is the right small game: put single intervals A, B, A, B, ... side by side in the normal game with cliques of k + 1. Every interval that crosses exactly one gap
sees A and B, so two colours are used up and one place of the clique. The gaps are the points, and the rest is this game with cliques of k.

## Results (Claude's program, not reviewed by a person)

| k | colours forced | points | end points in a window |
|---|---|---|---|
| 1 | 1 | 1 | 1 |
| 2 | 3 | 2 | 2 |
| 3 | 5 | 3 | 5 |
| 4 | 7 | 5 | 10 |
| 4 | 7 | 4 | 11 |

These are the full 2k - 1 colours. Guess: k points are always enough. For k = 6 that would be 11 colours with cliques of 6.
Three points are not enough for k = 4. For k = 5 and 9 colours the game is lost with up to 14 end points (483,545 smallest wins), larger sizes are open.

## Commands

    g++ -O2 -march=native -pthread -o points windows/points.cpp          (-DUNIT=4 for more than 16 GB of nodes)
    ./points 4 6 11 points=4 from=4 threads=4        cliques of 4, 6 colours for the Algorithm, windows with 4 to 11 end points
    ./points 5 8 15 from=10 marks=0 threads=4        the normal game (test)
    ./points 4 6 11 points=4 dump=w.txt ; ./points_plan 4 6 w.txt "||||" 5      the plan with the smallest tree
    save=FILE writes the set after every limit, load=FILE goes on from there

In the windows a capital letter starts an interval, the small letter ends it, `|` is a point and `A'` means that A is open at the left edge and already holds its point.

## Test numbers (smallest wins when nothing new is found)

| game | end points: windows |
|---|---|
| normal, cliques of 5, 9 colours forced (`5 8`) | 10: 78, 12: 632, 13: 4,274, 14: 27,319, 15: 85,516 |
| 7 points, cliques of 5, 9 colours forced (`5 8`) | 8: 219, 10: 848, 12: 7,832, 13: 60,734, 14: 483,545, 15: 1,597,415 |
| 5 points, the same | 15: 1,596,659, 16: 9,186,987 |
| 3 points, cliques of 6, 10 colours forced (`6 9`) | 9: 2,260, 10: 14,131, 11: 41,479, 12: 201,534, 13: 1,424,984 |

The version of the first commit (one thread, written separately in the parts that use threads) gives the same counts.
