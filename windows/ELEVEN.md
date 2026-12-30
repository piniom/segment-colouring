# 11 colours with cliques of 6: what is known, what was tried

State of 30 December 2026, 04:00 (Warsaw). The question is **open**. Everything here is Claude's work and has not been reviewed by a person. "End points" are the
free end points of a window (`ends=`), see `README.md`. `w` is the clique size, `C` the number of colours that Builder wants to force.

## Short answer

- Builder loses with up to 25 free end points. That does not settle it.
- If Builder can win at all, then my estimate is 35 to 40 end points. A list for one more end point has 4.5 times as many windows, so the plain list will not get there.
- All bounds that were found fit one formula, `3 (w + 1) / 2` rounded down. For cliques of 6 it gives 10. So it is also possible that 11 cannot be forced.

## The bounds and one formula

| w | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|
| Builder forces at least | 7 | 9 | 10 | 12 | 13 | 14 | 16 |
| 3 (w + 1) / 2, rounded down | 7 | 9 | 10 | 12 | 13 | 15 | 16 |
| not more than 2w - 1 | 7 | 9 | 11 | 13 | 15 | 17 | 19 |

(14 for cliques of 9 comes from 13 for cliques of 8.) The formula is a guess and nothing more: for w = 4 and 5 it is exact, for larger w no Algorithm is known that needs fewer than
2w - 1 colours. Two cases test it. 15 colours with cliques of 9 should win, 14 with cliques of 8 should not. Both are open: 9 15 loses with 20 end points, 8 14 with 22.

The least number of end points with which Builder wins, sorted by how far C is above 3w/2:

| C - 3w/2 | cases (cliques, colours: end points) |
|---|---|
| 0 | 2 3: 2, 4 6: 5, 6 9: 8, 8 12: 11 |
| 1/2 | 3 5: 5, 5 8: 7, 7 11: 10 |
| 1 | 4 7: 9, 6 10: 13, 8 13: 16, 10 16: 19 |
| 3/2 | 5 9: 20, 7 12: 20, 9 15: more than 20 |
| 2 | 6 11: more than 25, 8 14: more than 22 |
| 5/2 and more | 7 13: more than 24, 8 15: more than 27 |

So the step above 3w/2 decides how hard a case is, and the clique size adds only 3/2 end points per interval. No win 2 above 3w/2 is known.

## How close is a win?

Take a random long board without a clique that is too large, and ask at which share of the places one of the known smallest wins begins (per thousand):

| end points | 11 | 13 | 14 | 16 | 17 | 18 | 19 | 20 | 22 | 25 |
|---|---|---|---|---|---|---|---|---|---|---|
| cliques of 5, 9 colours | 1.17 | 1.88 | 2.33 | 3.81 | 5.46 | 8.4 | 16.0 | wins | | |
| cliques of 7, 12 colours | | | 1.41 | 1.53 | 4.26 | 6.0 | 9.9 | wins | | |
| cliques of 9, 15 colours | | | | 1.25 | | 1.29 | 1.32 | 1.56 | | |
| cliques of 8, 14 colours | | | 0.45 | | | 0.47 | | 0.48 | 0.59 | |
| cliques of 6, 11 colours | | | 0.30 | 0.31 | | 0.35 | | 0.35 | 0.36 | 0.37 |

Before the known wins this share grows faster and faster. For 6 11 it is nearly flat. With 25 end points 6 11 looks like 5 9 between 11 and 13.

Two more signs of the distance:

- Two neighbouring full cliques: with 10 end points Builder wins against 84 of 13,290 colourings of 6 | 6 and against 6 of 1,546 of 5 | 5. With 21 end points these numbers are the same.
- The shortest proofs that `slim.cpp` and `shrink.cpp` find: 61 lines for 4 7, 275 for 6 10, 313,400 for 5 9. A proof for 6 11 would have far more than a billion lines.

## A promise that makes it easier (near=D)

`near=D` counts a window as won when a colour comes back within the next D intervals. Least number of end points with which Builder wins:

| D | w-1, w-2 | w-3 | w-4 | w-5 |
|---|---|---|---|---|
| 4 7 | 6 | 9 | 9 (no promise) | |
| 5 9 | 8 | 13 | 18 | 20 (no promise) |
| 6 11 | 10 | 18 | more than 26 (tcs) | |

So with cliques of 6 Builder can force a colour that comes back within 3 intervals (plan with 11,581 windows). What is missing is the way from there to a win without a promise.

## Neighbouring cliques that always win

Let L and R be two neighbouring separate cliques of w - 1 intervals each, with c common colours. Builder gets 2w - 1 colours by playing between them when the common colours are the
ones farthest from the gap in both cliques and stand in the same order:

    L = c1 ... cc u1 ... uk     R = v1 ... vk c1 ... cc     (k = w - 1 - c, left to right)

He puts Z1 ... Z(c+1) between them, from left to right. Zi meets L from ci on, and in R all v and c1 ... c(i-1). So it meets every colour of L and R exactly once, and all other Z. At its left
end there are w - i intervals of L and i of the Z, at its right end k + i - 1 of R and c + 2 - i of the Z, so w each time. This gives 2k + c + (c + 1) = 2w - 1 colours. For c = 0
these are two cliques without a common colour, for c = w - 1 two equal cliques.

For w = 5 and w = 6 the search finds no other pair of such cliques that is lost, up to 17 and 21 end points. So the Algorithm needs only one colour in a wrong place in every pair of
neighbours. This is easy at one place. The question is whether it is possible everywhere at once.

## Intervals with several colours

What if every interval has to get m colours (Builder plays m equal copies at once)? `mfold.cpp`:

| cliques of | m | Builder forces | end points |
|---|---|---|---|
| 2 | 2 | 5, not 6 (searched to 14) | 2 |
| 2 | 3 | at least 8 | 2 |
| 2 | 4 | 10, not 11 (searched to 7) | 2 |
| 3 | 2 | 9, not 10 (searched to 9) | 6 |
| 4 | 2 | 12, 13 open (searched to 9) | 8 |

For cliques of 3 with m = 2 the list of smallest wins stops growing: 14 windows with 6, 7, 8 and 9 end points. Each of them breaks one simple rule: every group of new intervals that Builder
could add at one place must still be colourable. For cliques of 4 this rule is not enough, 83 of 825 windows need one more move ahead.

So for cliques of 3 equal copies give only 3/2. What brings Builder more is that he sees every colour before he places the next interval.

## Tried without gain

- **Other sizes of a window**: more weight for intervals, for open intervals, for colours that repeat.
- **Rules for Builder's moves** (longest interval, no colour met twice, as many colours as possible): 1.3 to 3 times fewer windows for the same win.
- **Rules for what is stored**: only windows that look needed; only windows from which no interval can be taken out; only windows that become a win of 4 7 when two colours are taken out (this
  holds for 54% of all windows of 5 9 and for 61% of those in the proof, so it does not separate them).
- **Endings in which all remaining moves meet in one point**, solved directly: only 0.2% of the lines of the proof for 5 9 are of this kind.
- **Wins given for free** (rows A B A B, A A ...): the last steps for 5 9 need 18 to 20 end points all the same.
- **Rows of separate cliques only**: enough for 3 5, not for 4 7. **Two separate cliques only** give exactly 3w/2, rounded up.
- **Search from the empty board** with the list as its end, with a learned order of moves.
- **The other side**: a finite list of forbidden windows with which the Algorithm survives. The list grows until it forbids everything, or the search for a good choice does not end.

## Next runs

`run_case.sh` does one case with more and more end points on a large machine and can be stopped and continued:

    ./run_case.sh 9 15 "17 19 20 21 22 23 24"          # looks close to a win
    ./run_case.sh 8 14 "18 20 21 22 23 24 25 26 27"    # the same step above 3w/2 as 6 11
