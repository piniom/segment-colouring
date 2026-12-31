# Can the lists be made shorter? (31 December, 08:15 to 12:10)

A list with S end points holds every smallest position ("window") that Builder wins without ever looking at more than S end points. It grows 3 to 6 times per end point, and that is what stops 6 11 and 8 14. Here is what was tried to make it shorter and still win. By Claude, no person has reviewed it, one program each.
`w C` = cliques of at most w, C colours. The programs are in the project files, `window-solver/shorter-lists/` (README there).

## In one paragraph

Almost every limit on Builder only moves the win to longer positions, and the list just before the win is then about as large as before. Two things are different. A limit on **repeats** makes every list finite and small cases 2 to 5 times cheaper. And almost all of a list is **not needed**: 13 with 8 is still won when the program keeps
14,151 windows instead of 805,989. But nobody knows how to find the needed ones without working out the newest length in full.

## At most r repeats

Repeats = intervals in the window minus different colours in it. A window has at most C - 1 + r intervals, so every list is finite and a loss is final for this r (`reps=r` in `lim6.cpp`).

| case | final loss | win |
|---|---|---|
| 4 7 | r = 1 (16 windows) | r = 2 with S = 11, r = 3 with S = 9 (the least S) |
| 6 10 | r = 1 (608), r = 2 (7,729) | r = 3 with S = 13 (the least S), 0.28 s instead of 1.44 s |
| 8 13 | r = 2 (260,849) | r = 4 with S = 17 (1,288,896 windows before), r = 5 with S = 16 (the least S; 632,558 before) |
| 5 9 | r = 3 (9,213), r = 4 (956,703), r = 5 (82,557,924) | needs r = 6 or more |

8 13 with r = 3 has 7,465,095 windows, unchanged from S = 27 to 29 (S = 30 not run). For 8 14 a win would need r of at least 5 or 6, where the saving is small.

## What is needed

- **Keep only what the smallest wins use.** After every length take the 1,000 windows with the fewest intervals, work out a common plan for them, and forget every window that the plan does not use. 8 13 from S = 13 on: 6,256, 9,879 and 14,151 windows are kept with 13, 14 and 15 end points instead of 41,798, 259,232 and 805,989, and
  the empty board is still won with 16. The kept part grows 1.5 times per end point. But the next length, worked out from the small base, has nearly as many windows as the full list (292,540 and 578,334), so the memory for the newest length and the time stay the same.
- **Needed windows look different.** A linear score on short pieces of the word (3 to 15 letters, colours by how recently they were seen) and on pairs of equal colours, learned from the windows of a known strategy: it keeps 90% of the strategy and 6.4% of the list for 8 13, 5% for 5 9 and 7 12. With this filter 8 13 is won with the same 16 end points (95% kept: 74,118 windows before
  instead of 805,989). Learned from another case it is weak: 7 12 to 5 9 keeps 60% of the list for 90% of the strategy, 5 9 to 7 12 70%. The number of nodes falls only 2 to 3 times, because the windows that stay share less.
- **A score learned while the program runs** (needed windows of the lengths before against the others, applied after every round):

| 8 13, windows written down | best windows after S = 15 | 16 | 17 |
|---|---|---|---|
| all | 4:1 5:2 6:11 7:97 | won | |
| best 10% | 4:1 5:2 6:7 7:39 | 4:3 5:37 6:275 (714,820 windows) | |
| best 3% | 4:1 5:2 6:7 7:37 | 4:3 5:20 6:113 (193,277) | 3:2 4:12 5:71 6:382 (1,018,500) |
| best 1% | 4:1 5:2 6:7 7:35 | 4:1 5:2 6:7 7:37 (46,750) | 4:3 5:18 6:97 7:508 (232,729) |

  "5:37" means: 37 won windows with 5 intervals. The same progress costs about the same number of nodes (300,000 to 500,000 just before the win) in every variant.
- **At most X open intervals at the two edges together**: X = 11 (of 14): S = 15 with 255,016 windows makes the same progress as the full list, but no win with 16; X = 9 is 2 to 3 end points behind; X = 7 finds nothing new.
- **Only positions that use a window of the last 1, 2 or 3 lengths**: falls behind at once.
- **Whole classes**: windows that differ only in the order of twins (neighbours whose beginnings and ends no end point separates) count only when every order is won, so cliques can be kept as sets. Counted that way the lists have 7 to 42 times fewer entries, but 4 7 is won with 12 instead of 9 end points and 6 10 with 16 instead of 13, from more classes (51,890) than the
  full list has windows (12,583).

## Limits on Builder that do not help

- A new interval meets no colour twice (`rain=0`): 4 7 and 6 10 with the same S, 9 14 no win up to 15, 8 13 none up to 16, 5 9 with P = 4 none at 22 and 23 (45,960,471 and 62,134,569 windows).
- A price for every colour that a new interval could get (`ans=`): the win moves to larger S.
- `valley=V`: 8 13 with V = 1 to 4 no win up to 19, V = 5 with 17, V = 6 with 16, at the same cost.
- At most R rounds per length: 8 13 with R = 1 and 2 no win up to 18, R = 4 with 17, R = 8 with 16.
- Positions close to a row of separate cliques, the early game among separate cliques alone, a limit on turns, one small win assumed for free (it adds only itself): nothing beyond S = 24 for 8 14.
- A given pair as the start of a local game (the pair costs nothing): AB | AB is won with 5, 7 and 10 further end points for 4 7, 6 10 and 8 13, but these lists are longer than the full ones.

## Nothing to gain from symmetry

- Two nodes that differ only by the names of closed colours: 1.07 to 1.10 times fewer nodes.
- About 100 colourings per shape; a filter on shapes gives at most a factor of 3.
- Small changes of a won window (two beginnings swapped, an end and a beginning swapped, a colour changed, an interval taken out): none of them keeps every win, 20 to 80% are lost.

## A search from the front with the learned score

Trained on 1 of 40 windows of the same length it puts a winning move first in 90% of the positions (7 12, S = 17), trained one length lower in 46 to 56%. The 37 positions of the proof of AB | AB for 7 12 (list up to 16, at most 17 end points) are then solved one by one with 1 to 2,509 looks, but not AB | AB itself in 1,000,000 looks, and not the empty board of 8 13 from the list with 15.

## The Algorithm's side

For C = 2w - 1 and larger w the lists are long but very regular: 8 15 has 49,617,793 windows with 24 end points in only 16,460 nodes, and nodes grow about 2 times per 2 end points. Then it changes: 63,483, 312,669 and 483,391 nodes for S = 25, 26, 27 (5,083,424,191 windows). 7 13: 5,357 nodes for S = 20, then 21,318, 99,361, 167,627, 660,051. So no list becomes complete by
itself, and there is no proof yet that the Algorithm survives with 2w - 2 colours for any w.
