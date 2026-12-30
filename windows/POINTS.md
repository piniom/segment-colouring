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

    g++ -O2 -march=native -o points windows/points.cpp
    ./points 4 6 11 points=4          cliques of 4, 6 colours for the Algorithm, windows with at most 11 end points
    ./points 5 8 15 from=10 marks=0   the normal game (test): 78, 78, 632, 4274, 27319, 85516 windows at 10 to 15
    ./points 4 6 11 points=4 dump=w.txt ; ./points_plan 4 6 w.txt "||||" 5      the plan with the smallest tree

In the windows a capital letter starts an interval, the small letter ends it, `|` is a point and `A'` means that A is open at the left edge and already holds its point.
