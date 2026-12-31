# 11 colours with cliques of 6: what is known, what was tried

State of 31 December 2026, 08:15 (Warsaw). The question is **open**. Everything here is Claude's work and has not been reviewed by a person. "End points" are the
free end points of a window (`ends=`), see `README.md`. `w` is the clique size, `C` the number of colours that Builder wants to force, 6 11 means w = 6 and C = 11.

## Short answer

- Builder loses with up to 26 free end points (36,029,235,801 smallest wins). That does not settle it.
- **A final answer for a part of the game:** Builder loses on every board on which never more than 4 intervals are pairwise disjoint. The list of smallest wins is complete there: 91,475,496,641 windows,
  the longest has 27 end points. With 5 or more pairwise disjoint intervals the question is open.
- All final answers of this kind for all cases fit one formula (below). It says that 6 11 is won with exactly 5 pairwise disjoint intervals, but a list for 5 would have about 100 times as many nodes as fit on our large machine.
- So there is no clear sign for a win or a loss. The number of short smallest wins stops growing after 17 end points, which speaks for a loss or a very long win.

## Limits that make a loss final

`limits.sh` makes `limits` from `graph.cpp`. It has two limits with which the list of smallest wins is finite, so that a loss is a complete answer and not only "not with this many end points".

**P = most pairwise disjoint intervals in a window** (`alpha=P`). Such a window has at most 2Pw end points.

| P that Builder needs | cases (cliques, colours) |
|---|---|
| 2 | 2 3, 3 5, 4 6, 5 8, 6 9, 7 11, 8 12, 8 13 (18 end points), 9 14, 10 16 (20 end points) |
| 3 | 4 7, 6 10 |
| 4 | 5 9, 7 12 |
| more than 4 | 6 11 |
| more than 3 | 7 13 |
| 3 or more, not known | 9 15 (won, see below; with P = 3 no win up to 23 end points: 49,745,389,758 windows, 230 GB) |

Complete lists: 5 9 with P = 3: 65,215 windows. 6 11 with P = 3: 1,900,332. 7 12 with P = 3: 8,385,072,996 (154 GB). 7 13 with P = 3: 103,901,650. 6 11 with P = 4: 91,475,496,641 (254,385,214 nodes, 3 hours with
72 threads, 185 GB).

*One formula for all of them* (a guess, found by the thread "Measure how neighbouring cliques help Builder"): with at most P >= 2 pairwise disjoint intervals Builder gets

    (8w + 2P - 3) / 5 colours, rounded down, and at most 2w - 1.

For P = 2 this is the bound of Israel Curbelo (arXiv 2612.41520, 24 December 2026), and complete lists show that it is exact for w = 3 to 9 (for w = 10 the win is checked). The formula says that 2w - 1 colours need P = w - 1: 2 for w = 3, 3 for 4, 4 for 5 (all true) and
5 for w = 6. It also says that 9 15 is won with P = 3. (31 December, 00:05: 9 15 is won. There is one strategy file with 222,808,303 positions and at most 22 intervals on the board, accepted by both checkers, and a proof by hand from the thread
"Measure how neighbouring cliques help Builder". The least P is not known.)

*A second program finds the same numbers.* `win3.cpp` (the older solver with its own rules for windows) with the same limit P has 9 windows for 4 7 with P = 2, 23 for 5 9 with P = 2 and 65,215 for 5 9 with P = 3, as here.

*A quick test of the formula* against one fixed rule for the Algorithm ("take the colour of the nearest interval that is free"): with P = 3 Builder gets 15 colours with cliques of 9 (16 intervals) and 18 with cliques of 11 (18 intervals), as the
formula says. A better Algorithm may do more, so this is no proof.

*P = 2 is understood for every w.* The smallest wins for 2w - 1 colours are two neighbouring cliques L and R of w - 1 intervals, the i common colours are the first i of L and the last i of R in the same order, and the other ends of L
and beginnings of R are mixed in one of Catalan(w - 1 - i) ways. That gives 9, 23, 65, 197, 626 windows for w = 4 to 8.

**R = how often beginnings and ends take turns in a window** (`runs=R`). Such a window has at most Rw end points. Least number of end points with which Builder wins, and the final losses:

| case | R = 4 | 5 | 6 | 7 | no limit |
|---|---|---|---|---|---|
| 3 5 | 5 | 5 | 5 | 5 | 5 |
| 5 8 | 7 | 7 | 7 | 7 | 7 |
| 7 11 | 11 | 10 | 10 | 10 | 10 |
| 9 14 | 15 | 14 | 14 | 13 | 13 |
| 4 7 | loses (114 windows) | 12 | 10 | 9 | 9 |
| 6 10 | loses (168,699) | 15 | 13 | 13 | 13 |
| 8 13 | not with 25 | 19 | 16 | 16 | 16 |
| 5 9 | loses | loses | loses | loses | 20 |
| 6 11 | loses | loses | loses | loses (5,399,540) | more than 26 |
| 9 15 | | more than 29 | more than 24 | more than 23 | more than 21 |

So a limit of 6 or 7 costs nothing or one end point, except for 5 9, which needs more than 8 (with R = 8 there is no win up to 30 end points, and from there on the lists are about as long as without this limit). The lists for 9 15 get
much shorter: with 23 end points 497,149,305 windows in 6.5 million nodes for R = 7, 249,157,503 in 2.1 million for R = 6. With P = 3 and R = 9 9 15 has no win up to 25 end points (28,892,679,723 windows, 370 million nodes, 126 GB).
With both limits 8 13 needs R = 9 for P = 2.

## The bounds

| w | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|
| Builder forces at least | 7 | 9 | 10 | 12 | 13 | 14 | 16 |
| Curbelo, (8w + 1) / 5 | 6 | 8 | 9 | 11 | 13 | 14 | 16 |
| not more than 2w - 1 | 7 | 9 | 11 | 13 | 15 | 17 | 19 |

Curbelo's bound holds for unit intervals too, ours are for proper intervals only.

The least number of end points with which Builder wins, sorted by how far C is above 3w/2:

| C - 3w/2 | cases (cliques, colours: end points) |
|---|---|
| 0 | 2 3: 2, 4 6: 5, 6 9: 8, 8 12: 11 |
| 1/2 | 3 5: 5, 5 8: 7, 7 11: 10 |
| 1 | 4 7: 9, 6 10: 13, 8 13: 16, 10 16: 19 |
| 3/2 | 5 9: 20, 7 12: 20, 9 15: more than 21 |
| 2 | 6 11: more than 26, 8 14: more than 22 |
| 5/2 and more | 7 13: more than 26, 8 15: more than 27 |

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

**The key pattern.** For w = 5 it is AB | CD | AB, won with 13 end points. For w = 6 it is ABC | DEF | ABC with one more interval G at the far end of the first or the last group, won with 17 (without G it is not won). In general:
X | Y | Z, where Y has w - 3 intervals, the w - 3 colours of X and of Z nearest to the gaps are the same (in any order), X and Y have no common colour, and there is one more interval at the far end of X or Z. From there 5 9
goes on: one common colour instead of two is won with 18, A | B | A with 19, everything with 20. 6 11 does not go on: rows with fewer than three repeated colours are not won with 26. With 5 pairwise disjoint intervals
AB | CD | AB | CD | AB is won too (three windows more than the complete list for P = 4).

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

## Rows of equal cliques

E(k,m) is a long row of equal cliques of k intervals (k = 3: ABC | ABC | ABC ...) for w = k + m and C = 2w - 1. Every new interval sees each colour of the row, so k + 2m - 2 other colours are left. Two rules for Builder keep the
least number of end points and make the lists 25 to 100 times shorter: a new interval passes exactly k end points of the row, and it lies across a gap or next to one. What is left is a small game for the gaps: intervals across the
gap, intervals from the middle of the clique before into the gap, and intervals from the gap to the middle of the clique after. Programs and more tables are in the project files, `window-solver/equal-rows`.

| further end points for a win | k = 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| m = 2 | 3 | 4 | 6 | 9 | 11 | more than 17 |
| m = 3 | 7 | 10 | more than 15 | | | |
| m = 4 | more than 14 | | | | | |

- E(3,3) is ABC | ABC | ABC for 6 11. With two intervals across every gap given, Builder wins in most cases in which neighbouring gaps share a colour (7 to 9 further end points). For four patterns of colours nothing is found with 10 to
  12 further end points (up to 72 million windows each). So this row looks safe for the Algorithm, and a win of 6 11 has to come from other rows.
- By hand: for k >= 2m + 2 the Algorithm can hold the row for ever in this small game (two sets of 2m colours, one for every second gap). This is no upper bound for the real game, where Builder may also build something new inside a gap.
- Rows of unequal cliques are harder for Builder: 120 random rows of three 4-cliques are lost up to 9 further end points.

**A limit on what is in view makes these lists finite** (`marks=N`: at most N cliques and gaps of the row are in one window). Then a loss is a complete answer for the small game:

| row | N = 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|
| E(3,3), ABC \| ABC for 6 11 | loses (240) | | loses (202,004) | loses (489,536) | loses (3,646,750) | loses (5,805,641) | no win with 20 further end points (1,188,438,515, still doubling) |
| E(1,3), A \| A for 4 7 | loses (1,415) | loses (13,159) | wins | wins | wins | wins | wins |
| E(1,4), A \| A for 5 9 | loses (352,103) | | | | | | |

E(2,3) (AB \| AB for 5 9), which Builder wins with 10 further end points, needs N = 10. So N = 8 may be too small for E(3,3).

## How 5 9 is won

The proof with 568,815 windows has this skeleton. First A | B | AB is won (377,338 lines), then A | B | AC (up to line 548,384), A | B | A (548,602), rows of one colour A | A | A | A, A | A | A, A | A (548,743 to 568,743), then A | AB, A | BA, AB |
BC, AB | AC, A | ABC. The empty board follows from a row of four separate groups AB | C | DE | FGH with all 8 colours: the next separate interval must repeat a colour, and every such row is one of the patterns before. 4 7 goes the same way
with three groups, AB | C | DEF.

- Of all smallest wins with 14 end points the proof uses 90%, with 15 60%, 16 53%, 17 33%, 18 about 8%, 19 about 2%. The needed windows have more colours, fewer disjoint intervals and more turns than the others, but no simple rule
  separates them.
- The complete list for P = 3 (65,215 windows) saves only 2.5% of the lines.

**The ladder.** Least number of free end points with which 5 9 has the next step:

| step | end points |
|---|---|
| two neighbouring cliques that are not already won with P = 2 | 14 |
| ABC \| ABC | 15 |
| A \| B \| A \| B | 17 (the row has 8, and 9 further ones are exactly the number for 4 7) |
| A \| B \| A | 19 (6 and 13) |
| empty board | 20 |

A | B | A | B comes from the next smaller case, because every new interval across it meets A and B. The other steps don't: the shortest proof found for A | B | A alone has 207,940 lines.

*For 6 11 not even the first step is there.* With up to 24 end points (with P = 4 and also without it) there is no pair of neighbouring cliques that is won and not in the list for P = 2 (65 pairs). By the same count
A | B | A | B | A would come at about 30 end points (10 and the 20 of 5 9), so a win, if there is one, needs about 33 to 40. The lists get about three times longer with every end point (36 billion windows with 26), so a list
can't show such a win.

## Rows with new cliques in the gaps and a limited view (30 December evening, 31 December night)

Programs and short proofs: folder `rows/`. Builder has a long row of separate cliques of k intervals and may put a new one into every gap where nothing is open. Every other interval contains exactly k end points of the row (a rule for Builder only, so a
win stays a win). A window has at most N end points of the row and S end points of other intervals. With N fixed every list is **finite**, so a loss is final for this N. Two versions:

- *Stable row* (`rowview.cpp`): every new separate clique of k intervals gets the same colours in the same order. A win only counts under this assumption.
- *Any colours* (`anyrow.cpp`, k = 1): the Algorithm colours the new single intervals as it likes. This is the full game, a win is a win of w C.

**Stable rows for 6 11.** Builder wins for k = 4 (by hand, S = 6) and k = 3 (computer, S = 14). Open for k = 2 (N = 4 and 5 are final losses with 6,417,846 and 16,686,647 windows, N = 6 lost up to S = 20 with 336,851,945, N = 8 up to S = 18 with 534,616,160) and k = 1 (N = 1 and 2 final
losses with 17,298 and 212,407,435, N = 3 lost up to S = 23 with 11,332,159,165).

Least S of a win, m = w - k:

| k | m = 2 | 3 | 4 | 5 |
|---|---|---|---|---|
| 0 (the full game with cliques of m) | 2 | 5 | 9 (10 with N = 5) | 20 |
| 1 | 3 | 7 | 15 | lost up to 23 with N = 3 |
| 2 | 4 | 10 | lost up to 20 with N = 6 | |
| 3 | 5 | 14 | | |

All known values except one fit S(k, m) = S(k - 1, m) + S(k - 1, m - 1) with S(0, m) = 1, 2, 5, 10, 20. The exception is the full game with cliques of 4, which needs 9 and not 10. For cliques of 5 the values are 5, 10, 15, 20. This is
only a pattern. For cliques of 6 it predicts 6, 14, 22, 30, 38 for k = 4, 3, 2, 1, 0 (6 and 14 are known). The lists get about three times longer with every end point, so 38 is far out of reach for a list.

**Any colours.** 4 7 is won (N = 5: S = 10, N = 6: S = 9): first A | A, then A | B | A, A | B | C, the empty board. 5 9: N = 2 is a final loss (524,592 windows), N = 5 is lost up to S = 16 (340,430,372; S = 17 was stopped for lack of memory after 1,493,310,843 windows). 6 11: N = 1 and N = 2 are final losses (17,298 and
296,052,913). A | A has very short proofs: 7 lines for cliques of 3, 31 for cliques of 4. The stable row of A for cliques of 5 has one with 35,595 lines.

**Which rows Builder needs.** Let L be a set of colour words closed under taking parts. The Algorithm can keep a row of separate intervals inside L exactly if at every place of every word some colour can be inserted so that the word stays in L. So Builder
needs a set of won rows that no such L with 10 colours avoids. The Algorithm avoids A | A with 3 colours, A | B | A | B with 4, and every repeat at distance up to d with 2d + 1.

**Fixed habits.** Builder can go to a place where the Algorithm uses the fewest different colours for separate intervals. There every one of these colours comes back in every gap. With one colour this is the stable row. The same works for larger patterns.

**Fixed places** (every interval contains exactly one of P points): Builder seems to get floor((3w + P - 2) / 2) colours for 2 <= P <= w. Least number of end points: w = 3: 3 (P = 2), 5 (P = 3); w = 4: 5 (P = 2), 10 (P = 5); w = 5: 6 (P = 2), 9 (P = 3);
w = 6: 9 (P = 2), more than 13 (P = 4); w = 7: 9 (P = 2), 13 (P = 3). For P = 3 and odd w this is 2w - 1.

**Free cliques** (separate cliques cost nothing, at most D other end points, at most P pairwise disjoint intervals). 6 11: D = 0 and 1 with P up to 5 (588,131,109 and 2,635,348,707 windows) and D = 2 with P = 4 (51,085,586) are final losses. 5 9 with free
single intervals only: D = 12, P = 4 (6,246,856) and D = 10, P = 5 (1,656,362) are final losses, and D = 12, P = 5 is **won** (20 end points; 402,855, 1,529,006, 7,479,255 and 18,288,305 windows with 16 to 19). Boards that are only rows of
separate cliques (D = 0): won for 3 5 (P = 2) and 4 7 (P = 4, a strategy of 288 positions), lost for 5 9 with P up to 7 (137,916,729,150 windows in only 238,000 nodes, two minutes). They can't be a plan for every size: the Algorithm can use the
same w - 1 colours in every separate clique, each time in another order than in both neighbours, and then no pair is won at once. 5 9 with D = 1, P = 6: no win up to 32 end points (3,416,163,868 windows).

**Repeats are not the expensive part.** 4 7 with A | A given as won everywhere, or A | A and A | B | A: the empty board needs exactly as many end points as before.

**Any number of colours.** Stable rows of cliques of k with C colours: up to C = w + floor((w + k) / 2) Builder wins with S = C - 1 - k, that is one end point for every other colour of the Algorithm (checked for w = 3 to 8 and all k where the list is
short). Beyond this limit he needs more. First values there: 4 7 with k = 1: 7 instead of 5; 5 9 with k = 1 and 2: 15 and 10 instead of 7 and 6; 6 10 with k = 1: 10 instead of 8; 6 11 with k = 3: 14 instead of 7; more than 14 for 7 12 with k = 1,
more than 13 for 8 13 with k = 1 and for 8 14 with k = 3. For k = 0 the limit is the old bound floor(3w / 2).

**Two free levels, every k, by hand** (stable row of k-cliques, w = k + 2, C = 2w - 1, k + 2 other colours). In a gap between two neighbouring cliques look at the last interval p that ends in the gap after covering the middle of the left clique, and the
first interval q that begins in the gap and covers the middle of the right one. If p and q are disjoint and have different colours, Builder fills the gap with k intervals that cross it and wins. So p and q always have the same colour. Now he puts a new
clique Z into the gap between them. The new q' in the left half must have the colour of p, the new p'' in the right half the colour of q, but q' and p'' meet in the middle of Z. With three free levels this argument alone is not enough: if only this
kind of ending counts, the list is complete with 208 windows and Builder loses, whatever the number of colours. So for long equal cliques the Algorithm probably survives a stable row, although Builder wins for k = 0, 1, 2, 3.

**No counting of colours.** A new interval needs a new colour if it meets 2w - 2 different ones. The board that does this is always the same: 2w - 2 intervals in a row, each meets the next w - 2, all colours different. Take this as the goal and give
the Algorithm as many colours as it likes. Builder still reaches it for w = 3 (5 end points, a plan with 11 lines) and w = 4 (9 end points), so his win there is a pure pattern. For w = 5 the Algorithm does better with more colours: with 11 instead of 8
colours and at most 4 pairwise disjoint intervals there is no such row up to 22 end points (18 to 22: 5,327,992, 11,247,626, 52,284,728, 80,408,519 and 217,003,679 windows), where 8 colours lose.

**Two guesses that contradict each other.** All values and bounds known on 31 December (3, 5, 7, 9 exact; at least 10, 12, 13, 15 for w = 6 to 9, 20 for w = 12, and the general bounds 21w/13 and 55w/34) fit *floor(1.618 w) + 1, at most 2w - 1*, with
the golden ratio. It would make 6 11 a loss. (Correction, 07:30: another thread now has floor((47w + 11) / 29) colours for every w >= 3, that is 1.6207w, which is more than this guess from w = 254 on. If that proof is right, the guess is wrong for large w. Since 12:00 it is floor((57w + 16) / 35), 1.6286w.) The formula *(8w + 2P - 3) / 5* fits all finished lists too and gives 2w - 1 for P = w - 1, so a win of 6 11 with P = 5. The first guess only repeats what our plans reach today, the second one is checked only
up to P = 4. So neither is a reason to believe in a win or a loss.

**First step** (corrected, 07:05). Two neighbouring cliques of w - 1 that are not won at once: the first such pair is ABCD | BCDE for 5 9, a shift by one colour, with 14 end points and P = 3 (and ABCD | BCDA). For 4 7 it is ABC | BCD with 9 end points and P = 3, for
3 5 AB | BC with P = 2. Short proofs have 6, 10 and 19 lines for w = 3, 4, 5. With P = 4 ABCD | ABCE follows with 19 end points, all other 200 pairs only with 20 to 22. For 6 11 there is no such pair with P = 4 or with up to 24 end points.

**What did not help here**: a limit on turns of beginnings and ends (`rowlim.cpp`, `anylim.cpp`), no limit on S, moves that see as little or as much as possible on each side, a final place number for every interval, and a forward search that ends in these
lists. With the list for 4 7 it wins the empty board after 2,700 positions, but for 5 9 it does not close a gap of two end points: with the complete list up to 18 end points (P = 4) A | A, A | B | A and A | B | C are not won after 1,260,000 positions
each, though they are won with 19 and 20 end points.

## Later results (31 December, 05:10 to 08:15)

All from one program each, no second check yet, if nothing else is said.

**The stable row of A B for 6 11 with N = 6 is a final loss** (930,139,878 windows, complete list, tcs, 05:45). N = 8 was stopped in limit 19. N = 7 has 565, 637, 2,451, 2,845, 44,970, 285,842, 2,026,147, 4,445,223 windows for limits 8 to 15, without a limit on N
there are 45,599, 287,818, 2,093,351, 5,174,982 for 12 to 15. So N = 6 to 8 was too small to test the pattern of the table above: the row of A B C needs N = 15 and the row of A B C D needs 14, so A B probably needs 10 to 12.

**Chains: fixed places with given room.** Every interval contains exactly one of a row of places, the rooms between neighbouring places take a, b, a, b, ... intervals, and the Algorithm has a + b - 2 colours. Least number of end points: (2,2) 2, (2,3) 3, (3,3) 5, (3,4) 7,
(4,4) 10. A row A | BC | A | BC ... for 6 11 is (4,5): no win up to 16 end points with 4 places in view, up to 17 with 5 (193,560,593 windows, tcs), up to 13 with 6. (5,5): none up to 29 (other thread). Rooms that differ by 2 or more are final losses.
If new places can be made where nothing is open, (4,5) is won with 15 (the stable row of A for 5 9).

**Given rows.** The row costs nothing, S counts the end points of the other intervals. X | Y | X | Y with |X| = |Y| = w - 3: S = 5 for w = 4, 5, 6. |X| = |Y| = w - 4: S = 10 for A | B | A | B | A | B (w = 5) and AB | CD | AB | CD | AB | CD (w = 6). These are the chains
(3,3) and (4,4). Rows of single intervals with period 1, 2, 3, ...: S = 3, 2, 2, 2 for w = 3 and 7, 5, 6, 5, 5, 5 for w = 4, so A | A | A is the hardest one.

**One gap between two equal cliques of w - 2.** A | A (w = 3), AB | AB (w = 4), ABC | ABC (w = 5) are won with S = 3, 5, 7, also when every new interval has to meet at least w - 2 of the given ones. ABCD | ABCD (w = 6) is a **final loss** when every new interval meets at
least 4 (9,072 windows) or 3 (279,998 windows) of them. With at least 2 it is open (4,415,416 windows for S = 11, still growing). With three equal cliques in a row it is won. This is the first place where w = 6 behaves in another way than w = 3, 4, 5.

**Won rows of separate cliques for 6 11** (list up to 24 end points, P = 4, 230 shapes). The shortest: ABCD | EFG | any order of BCD; ABC | DEF | any order of ABC and one more; ABC | ABCD | ABCD; ABCD | ABCD | ABCD; ABCD | EFGH | any order of ABCD. No pair of 4-cliques.

**A search forward from one pair of neighbouring cliques.** For 5 9 it wins ABCD | BCDE in 1 to 5 seconds with lists of only 8 to 12 end points. If a new interval may only meet different colours and may have at most 3 answers, 12,757 positions are enough instead of 322,851.
ABCD | ABCE (19 end points) stays open after 9 million positions, and so does ABCDE | BCDEF for 6 11 after 7 million (list up to 24, P = 4).

**The short strategy for 5 9 begins with few rows.** Of its 568,815 windows only 362 are rows of separate cliques: in 266 Builder adds to the row, from 96 he goes on across the gaps (mostly three or four groups of 2 and 3, for example ABC | DEA | FBD, at most 10 intervals).
But each of the 96 rows still needs between 188 and 114,414 windows with more than 18 end points, and a forward search with the list up to 18 wins only 10 of them in 3 seconds each. So "rows first, then a search from every row" does not get around the long lists.

**More colours for 5 9.** With 11 instead of 8 colours and P = 4 the board of the paragraph "No counting of colours" is not forced with up to 24 end points either (22 to 24: 217,003,679, 279,862,832, 502,664,931 windows).

**Four equal groups of colours** (class game, the Algorithm only names a group): Builder wins for w = 3, 5, 7 with 5, 9, 14 end points. w = 7 needs P = 3.

**Promises.** `near=1` (up to 22 end points) and `near=2` (up to 21) change the lists for 6 11 by less than 1 percent, so they don't make them shorter. For 4 7 with 8 end points 7,941 of 8,818 windows can be promised away one at a time without an earlier win. The Algorithm needs
at least two kinds of neighbouring cliques of 3 there.

**First-Fit** (least free colour) loses with 2w - 2 end points in view, the least possible number, for w = 2 to 5.

**How far away is a win?** All counts point to 32 to 40 end points for 6 11: the pattern of the stable rows (38), the ladder of 5 9 (33 to 40), and the steps between neighbouring cases with odd and even w (5 to 9 from 3 5 to 4 7, 7 to 13, 10 to 16, 13 to 20; from the 20 of 5 9 this gives 31 to 37). Lists reach 26.

## Later results (31 December, 08:15 to 12:10)

The work went on with 8 14 and with ways to shorten the lists: [FOURTEEN.md](FOURTEEN.md) and [SHORTER.md](SHORTER.md). What belongs here:

- **5 9 by P**: with P = 3 (a complete list) ABC | ABC, AB | CD | AB and AB | CD | BA are won, and nothing smaller. With P = 4: AB | AB, ABC | BCA and ABC | D | ABC with 17 end points, AB | BA and AB | C | AB with 18, the empty board with 22. Proofs that a second program accepts: ABC | ABC 19 positions,
  AB | CD | BA and AB | CD | AB 18 each, AB | AB 1,123. For comparison: 4 7 AB | AB 10, 6 10 AB | AB 42, 7 12 ABC | ABC 42, ABC | BCA 83, AB | AB 132.
- **How Builder repairs the wrong order** (AB | BA for 7 12): one interval far left over X, then one that sees only the nearest interval of Y. If it gets A again, the order AB | AB is reached, otherwise a new colour is spent, and stairs on both sides finish it.
- **At most r repeats** (see SHORTER.md) gives 6 11 lists that are finite for every r. Not run yet for 6 11.
- A guess for all w that makes 6 11 impossible is at the end of FOURTEEN.md. It is only a pattern in numbers.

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
- **A new interval never crosses the middle of a clique** (`valley=V`): with V = 4 for 6 10 and V = 6 for 8 13 the least number of end points stays the same, but the lists are only 1.3 to 2.4 times shorter. With a smaller V the
  win comes later or not at all.
- **Any colour**: in a stored window 1.4 intervals on average may have any colour. One window with "any colour" would stand for 3 windows.
- **Neighbouring end points in another order**: when an end and a beginning next to each other are swapped, the window stays a win in only 60 to 70% of the cases.
- **Only the places that Builder still needs**: a window written as the colours open at these places and the largest clique in between. 5 times fewer in the complete list for 5 9 with P = 3, but only 1.3 to 1.7 times fewer in the
  proofs for 4 7, 6 10 and 8 13.
- **A game with a few places** in a row, new intervals only from one place to the next (as in Curbelo's proof): 4 6 and 6 9 are won with 3 places, 3 5, 5 8 and 7 11 with 4, each in about a second. 4 7 is lost with up to 6 places, 6 10
  with up to 5.
- **A row A | B | A | B ... as a fixed start**: every new interval across a gap meets A and B, so it looks like the game for one size smaller: 5 further end points for 4 7 (as for 3 5), 9 for 5 9 (as for 4 7), 20 for 6 11 (as for 5 9).
  It is no short cut, because Builder has to get the row first. (Correction, 31 December: this is exact only for intervals that cross exactly one gap, the game with fixed places below. The numbers of end points were a guess from 5 9 and are not computed for 6 11.)
- **All windows with P = 3 and from P = 4 only rows with a few other end points** (5 9): with up to 2 others the list is complete (5,135,765 windows) and loses, with 3 too (15,389,676), with 4 there is no win up to 28 end points.
- **Random rows of pairs as a test**: 20 seconds of search win 3 of 24 for 5 9 and 0 of 24 for 6 11. This says nothing.

## Next runs

- 9 15 with P = 3 would test the formula (9 15 itself is won, see above). The best limit is R = 7 (see the table of turns): `./limits 9 15 72 ends=30 from=16 runs=7 save=... mem=440 free=60`, then the same with `runs=6 ends=32`. My estimate: 70 million nodes with 26 end
  points, 300 million with 28, 500 million with 29.
- With exactly 15 colours older versions of `limits.cpp`, `alpha.cpp` and `graph.cpp` have places for only 34 GB of the graph and crash when it is full. The patch in this folder has the repair (`places` with 36 bits). Finished runs are not affected.
- 8 14 with P = 3 should lose. 6 11 with P = 5 is out of reach for a list: about 10^11 nodes (my estimate from the step P = 3 to P = 4 of 5 9).
- The planned game and the class games of the thread "Speed up the new solver further" (simpler games for the Algorithm; a loss for Builder there is a loss of 6 11).

`run_case.sh` does one case with more and more end points on a large machine and can be stopped and continued:

    ./run_case.sh 9 15 "17 19 20 21 22 23 24"
    ./run_case.sh 8 14 "18 20 21 22 23 24 25 26 27"
