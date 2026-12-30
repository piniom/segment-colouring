# 11 colours with cliques of 6: what is known, what was tried

State of 30 December 2026, 08:00 (Warsaw). The question is **open**. Everything here is Claude's work and has not been reviewed by a person. "End points" are the
free end points of a window (`ends=`), see `README.md`. `w` is the clique size, `C` the number of colours that Builder wants to force.

## Short answer

- Builder loses with up to 26 free end points (36,029,235,801 smallest wins). That does not settle it.
- The new lists of rows (below) go much further, but only for a part of the positions: he loses with up to 40 end points when 1 of them may lie outside a row of separate groups, 32 with 2, 31 with 3.
- The number of short smallest wins stops growing after 17 end points. In the cases that Builder wins it grows until the win. So 11 is either not possible or needs far more end points than any list can reach (my guess: 40 or more).
- All bounds that were found fit one formula, `3 (w + 1) / 2` rounded down, but not more than `2w - 1`. For cliques of 6 it gives 10.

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

## Does the list of short wins still grow?

Number of smallest wins of one fixed length, for a growing limit on the end points:

| case | length | numbers | |
|---|---|---|---|
| 5 9 | 12 | 536, 1312, 1849, 2497, 3649, 4537 for limits 12 to 17, 6836 for 19 | wins with 20 |
| 7 12 | 12 | 4406, 4787, 5732, 16216 for limits 14 to 17 | wins with 20 |
| 9 15 | 12 | 569, 779, 1288, 1533, 2673 for limits 14 to 18 | open |
| 8 14 | 12 | 289 for 14, then 318 up to 19 | open |
| 8 14 | 15 | 16720, 17484, 22792, 23488, 33406 for limits 15 to 19 | open |
| 6 11 | 14 | 1252 for 16, then 1934 for 17 to 25 | open |
| 6 11 | 15 | 332, 16196, 23048 for limits 16 to 18, 23622 for 25 | open |
| 7 13 | 12, 14, 16, 18 | 197, 320, 2994, 42268, final as soon as they appear | open |

(The numbers up to 25 for 6 11 were counted by the thread "Speed up the new solver further".) A win of the empty board makes every window a win, so short wins must appear at some limit.
For 6 11 and 7 13 there is no sign of it.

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

For cliques of 3 with m = 2 the list of smallest wins stops growing: 14 windows with 4 or 6 end points, nothing new with 7, 8 and 9. Each of them breaks one simple rule: every group of new intervals that Builder
could add at one place must still be colourable. For cliques of 4 this rule is not enough, 83 of 825 windows need one more move ahead.

So for cliques of 3 equal copies give only 3/2. What brings Builder more is that he sees every colour before he places the next interval.

## Rows of separate groups

Builder can always make a row of separate groups first: ABCDE, then FGHI beside it, and so on, no interval of one group meets the next group. `onrow.cpp` (branch `claude/project-thread-q8qdk2`)
takes one such row as given and counts only the end points that he adds. This is far stronger than a list with a limit on all end points:

- Cliques of 6, 11 colours, groups of 5, 4, 4, 5 with all colours: when neighbouring groups have no common colour, 23 of 24 random rows are won with 3 more end points, half a second each.
  When the colours are drawn at random (so that neighbours share about two), 0 of 40 are won with 5 more and 0 of 16 with up to 8.
- Cliques of 5, 9 colours, groups of 4, 2, 3, 4: 32 of 40 with 3 more (no common colours), 2 of 16 with up to 7 (random).

So for cliques of 6 the Algorithm has to repeat colours in neighbouring groups, and as far as we see that is enough.

**One list for all rows.** `rowg.sh` makes `rowg` from `graph.cpp`: a list of all smallest wins that are a row of separate groups plus at most `row=D` end points of other intervals.
Least number of end points with which Builder wins:

| case | D = 0 | 1 | 2 | 3 | no limit |
|---|---|---|---|---|---|
| 3 5 | 5 | 5 | | | 5 |
| 5 8 | 14 | 7 | 7 | | 7 |
| 7 11 | more than 20 | 13 | 11 | | 10 |
| 4 7 | more than 22 | 12 | 9 | 9 | 9 |
| 6 10 | | 20 | 13 | 13 | 13 |
| 8 13 | more than 20 | more than 20 | 17 | | 16 |
| 7 12 | | | more than 24 | more than 21 | 20 |
| 5 9 | | more than 30 | more than 25 | more than 22 | 20 |
| 6 11 | | more than 40 | more than 32 | more than 31 | more than 26 |

These lists are small. 6 11 with 30 end points and D = 3: 8,077,085,275 windows in 4.9 million nodes, two minutes on four cores. The wins for 4 7 and 6 10 pass `check_proof`.
For the step 3/2 above 3w/2 (5 9 and 7 12) a small D is not enough: the proof for 5 9 has windows with up to 8 end points outside the row.

**The key pattern.** X | Y | X with groups of w - 3 intervals, X and Y without a common colour, the second X in any order: won with 13 end points for w = 5 (AB | CD | AB), with 17 for w = 6
(ABC | DEF | ABC), so with 5 more than the pattern itself. From there 5 9 goes on: one common colour instead of two is won with 18, A | B | A with 19, everything with 20. 6 11 does not go on:
rows with fewer than three repeated colours are not won with 26.

**How many rows are won.** Share of all colourings of four separate groups (neighbours without a common colour) that contain a smallest win of the plain list:

| | limits |
|---|---|
| 5 9, groups 4, 2, 3, 4 | 14: 44%, 16: 45%, 17: 56%, 18: 78%, 19: 100% (win at 20) |
| 5 9, groups 4, 2, 2, 4 | 14: 13%, 16: 38%, 17: 55%, 18: 67%, 19: 85% |
| 6 11, groups 5, 3, 4, 5 | 21: 29.1%, 22: 29.4%, 23: 34.6%, 24: 51.9%, 25: 53.1%, 26: 54.7% |
| 6 11, groups 5, 3, 3, 5 | 21: 6.8%, 22: 16.9%, 23: 21.0%, 24: 29.5%, 25 and 26: 29.8% |

**A row that is hard for the search but has a short proof.** `ABCD|EF|GAC|HEDF` (cliques of 5, 9 colours) is not won with 18 end points and not found by a search from the top with two million
positions. Its shortest proof found has 452 positions, with at most 19 end points and at most 7 of them not from the row. With the row given it is won with 5 more end points in 3 seconds. Builder
renews the outer group of four one interval at a time, then crosses the gap beside it again and again with one or two answers left.

## The game with given points

Every new interval has to contain one of P given points (`points.cpp` of the other branch). For small cases Builder forces `(3w + P - 2) / 2` colours, rounded down, for 2 <= P <= w, and w for P = 1. If this
went on, P = w points would give 2w - 1 for every w, also 11 for cliques of 6 with 6 points. Checked only up to P = 4. For cliques of 5 with 5 points 9 colours are not found with up to 19 end points,
so the fifth point is where it gets hard here too.

## Tried without gain

- **Other sizes of a window**: more weight for intervals, for open intervals, for colours that repeat.
- **Rules for Builder's moves** (longest interval, no colour met twice, as many colours as possible): 1.3 to 3 times fewer windows for the same win.
- **Rules for what is stored**: only windows that look needed; only windows from which no interval can be taken out; only windows that become a win of 4 7 when two colours are taken out (this
  holds for 54% of all windows of 5 9 and for 61% of those in the proof, so it does not separate them).
- **Endings in which all remaining moves meet in one point**, solved directly: only 0.2% of the lines of the proof for 5 9 are of this kind.
- **Wins given for free** (rows A B A B, A A ...): the last steps for 5 9 need 18 to 20 end points all the same.
- **Rows of separate cliques only**: enough for 3 5, not for 4 7. **Two separate cliques only** give exactly 3w/2, rounded up.
- **Search from the empty board** with the list as its end, with a learned order of moves.
- **Rows first, then only crossings of the gaps** (every gap a small game with lists of free colours): two patterns of five groups are won that the lists don't see, for example ABC|DEF|ABG|DEH|ABC, but this does
  not win from an empty board, not even for 5 9.
- **Search from the top with a learned value of a position** (how many moves leave one or two answers) or with positions cut to 19 end points: no better than plain proof numbers on the hard rows.
- **More weight for end points outside a row** (each counts 2 or 3): fewer windows for small cases, no win for 5 9 at the same cost.
- **The other side**: a finite list of forbidden windows with which the Algorithm survives. The list grows until it forbids everything, or the search for a good choice does not end.

## Next runs

Running on a large machine since 07:21: `rowg` for 5 9 with D = 4 up to 25 end points, then 6 11 with D = 4 up to 36 and D = 5 up to 34.

`run_case.sh` does one case with more and more end points on a large machine and can be stopped and continued:

    ./run_case.sh 9 15 "17 19 20 21 22 23 24"          # looks close to a win
    ./run_case.sh 8 14 "18 20 21 22 23 24 25 26 27"    # the same step above 3w/2 as 6 11
