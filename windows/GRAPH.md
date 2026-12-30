# graph.cpp: the window solver on shared endings

Same question, rules and answers as `tree.cpp` (see `TREE.md`), another engine. Written by Claude, 29 December 2026. **Not reviewed by a person.**

Most smallest windows have equal endings: 156,602,306 windows (cliques of 6, 11 colours, 22 end points) have only about 580,000 different
sets of endings. `graph.cpp` stores every set of endings once and works on these sets from start to end. It never writes a window down.

```bash
g++ -O2 -march=native -std=c++17 -pthread graph.cpp -o graph          # needs a processor with AVX-512
./graph 6 11 4 ends=22                                                # cliques of 6, 11 colours, 4 threads, at most 22 end points
./graph 8 13 4 ends=16 plan=8_13.plan                                 # a win, and the windows it needs
```

## Times

4 cores of a cloud machine with AVX-512, 15 GB. `tree.cpp` is the version of commit 8ac3849.

| question | smallest windows | `tree.cpp` | `graph.cpp` | memory |
|---|---|---|---|---|
| 5 9 `ends=17` | 1,550,650 | 4.0 s | 3.9 s | 0.4 GB |
| 7 12 `ends=17` | 4,515,755 | 8.1 s | 4.8 s | 0.5 GB |
| 6 11 `ends=21` | 25,631,759 | 18 s | 1.7 s | 0.4 GB |
| 6 11 `ends=22` | 156,602,306 | 100 s | 10 s | 1.1 GB (`tree.cpp` 4.3) |
| 8 14 `ends=20` | 34,786,469 | not run | 1.7 s | 0.4 GB |
| 8 14 `ends=21` | 234,587,794 | not run | 21 s | 1.0 GB |

It gains most where many windows share their endings (cliques of 6 and 8), and more with every end point.

**Start at the last limit.** Without `from=` the program works on the largest size at once. That is about twice as fast as `from=10`, which goes
up in steps of 1, because there are far fewer rounds. Use `from=` only to find out the smallest limit with which Builder wins.

## Options

| option | meaning |
|---|---|
| `ends=M`, `board=N`, `size=A,B,S` | the limit, as in `tree.cpp` |
| `from=S0` | first limit; the run goes up to the last one in steps of 1. Without it only the last one |
| `most=N` | boards with at most N intervals after the insert |
| `memo=B` | at most 2^B lines of 64 bytes for what is known already (25, that is 2 GB). It grows as it is needed. A line holds up to 8 answers. If 2^B is too small, the answers stay right and the run gets slower |
| `table=B` | 2^B entries of 8 bytes to find equal nodes, at the start (25). The table grows by itself; a round in which it gets full is done again |
| `mem=GB`, `free=GB`, `hours=H` | stops when the program takes more than that, when the machine has less than that left (0.5 GB), or after this time. With `save=` nothing is lost but the round it was in |
| `save=FILE`, `resume=FILE` | everything, written every 15 minutes, at a stop and at the end; goes on from there. The limit `ends=` can be larger than before |
| `keep=1` | keeps the windows of every round, `plan=` sets it. They go into the file of `save=` too |
| `plan=FILE` | after a win: the windows that are needed, in the format of `plan.cpp` |
| `won=WINDOW` or `won=FILE` | these windows count as won from the start (a file has one per line). Written as in the plans: `A[aBCA]bca` = A is open at the left cut, it ends, then B, C and A begin and are open at the right cut. Mirror images are added |
| `near=D` | every window in which a colour comes back within D intervals counts as won from the start |
| `target=WINDOW` | with `plan=`: the proof for this window instead of the empty board. What counts as won from the start is marked `given` |
| `list=FILE` | all smallest windows, in the file format of `win3.cpp` |
| `log=0/1/2` | 2 = every round. Counting takes time in large runs |

Exit code 0: finished, 3: stopped by a limit, 2: error.

From a plan to a strategy file or a proof, with the programs of branch `claude/project-thread-13r1gc`:

```bash
./strategy 8_13.plan 8 13 4 8_13.strategy && ./check_strategy 8_13.strategy
./write_proof 8_13.plan 8 13 4 8_13.proof && ./check_proof 8_13.proof
```

## Promises: what can the Algorithm avoid?

With `won=` and `near=` the question becomes: can the Algorithm keep a promise for ever, or does Builder break it (or force the last colour)?
Least `ends=` with which Builder breaks the promise "a colour does not come back within D intervals":

| cliques, colours | D = 4 | D = 3 | D = 2 | D = 1 | no promise |
|---|---|---|---|---|---|
| 4, 7 | | | 6 | 9 | 9 |
| 5, 9 | | 8 | 13 | 18 | 20 |
| 6, 11 | 10 | 18 | not with 22 | not with 22 | not with 25 |

One window can be enough. If `A[aBCA]bca` (an interval A, right after it a clique B C A) counts as won, Builder wins 6 11 with `ends=18`. So Builder can force
11 colours with cliques of 6 if and only if he wins from this window. For 5 9 the windows of this kind are `A[aBCA]bca` (8), `A[aBA]ba` (14), `A[aA]a` (18).

`closer.cpp` answers many such questions quickly. It adds windows to a closed list, closes it again and says whether the empty board falls:

```bash
g++ -O2 -march=native -std=c++17 -pthread closer.cpp -o closer
./closer 6 11 4 ends=18 ask=windows.txt bad=falls.txt                 # every window for itself: holds or falls
./closer 6 11 4 ends=18 ask=windows.txt bad=falls.txt add=1           # one after the other, those that hold stay in the list
```

`bad=` are windows that are known to fall. A question ends as soon as a part of one of them is won, so long ones help most. A question takes 2 to 50 ms with
`ends=18` for most windows with 6 to 8 letters, seconds for the strongest ones. `close_again()` is the function for other programs.

## How it works

- **Nodes.** A node has 16 numbers of 4 bits, one per letter: a window is complete, no window goes on, or the least size that is still needed.
  Its children lie side by side in a block. Every block exists once, so two sets are equal if and only if node and place are equal.
- **Walk.** After the beginning of a board the only things that matter are the beginnings of stored windows that end here, each with the colours
  of the insert it is good for, and a few numbers (open intervals, colours, size left). The set of all winning endings of this situation is
  worked out once and remembered in `memo` under a hash of 128 bits. All children of a situation are made first and their memory is
  fetched ahead, then they are looked up.
- **Only half of the boards.** A board is looked at only if it has at most as many letters after the insert as before it. The other half are the
  mirror images.
- **Mirror images on the graph.** They are read from left to right, so the windows are read backwards from their ends. A situation is the set of
  places in the graph where windows with this ending can be, each with the list that tells which closed colours are the same on both sides. There are
  about as many situations as nodes, and it is 30 times faster than turning the windows one by one.
- **Boards that contain a stored window** are not left out during the walk (more situations are equal that way) but afterwards, again on nodes.
- **Threads.** All threads do the same walk, each in another order. A situation on which a thread works is marked, the others do something else first.
  Nobody waits and nothing is locked: an answer carries its own name and a check number, so a half-written one is never read. With 144 threads the walk
  looks at 3% more situations than with one.
- **Long lists of places** (mirror images) are done length by length, each by one thread, the very long ones by all threads together.

## What was checked

- The numbers of 11 known questions (4 7, 5 9, 6 10, 7 12; `ends=` and `board=`), with 1, 4 and 72 threads, with g++ 13 and with g++ 15.2 `-O3 -march=skylake-avx512`; also with a table that gets full on the way.
- 5 9 `ends=17`: the same 1,550,650 windows as `tree.cpp`, one by one. 6 11 `ends=22` after a stop and `resume=`: the same total.
- 6 11 `ends=21`, 7 12 `ends=17` and 8 14 `ends=19`: the same numbers of every length as `tree.cpp`; 6 11 `ends=22`: the same total. What is larger is known only from this program: 6 11 is lost up to `ends=25` (563,614,505, 2,929,426,705 and 8,346,296,895 smallest windows with 23, 24 and 25; the last one took 24 minutes and 11.3 GB), 8 14 up to `ends=22`.
- The wins 4 7 (`ends=9`), 6 10 (`ends=13`) and 8 13 (`ends=16`): `check_proof` and `check_strategy` accept what comes out of `plan=`.
- `closer.cpp`: for all 199 windows of 6 11 with at most 5 letters the same answers as `graph.cpp` with `won=` (`ends=18`), and the same number of windows after 122 of them had been added one by one (`ends=16`).

Limits: at most 31 letters in a window (28 with 16 colours; before 30 December 2026: 28), cliques up to 10, 16 colours. The files of `save=` are the same as before, so a run
that stopped at 28 goes on with `resume=` and a larger `ends=`. The graph can have 2^36 words of 8 bytes with up to 14 colours, 2^32 with more.
