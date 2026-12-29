# Builder's strategy: 9 colours with cliques of 5

`5_9.strategy.xz` forces 9 colours while no clique is larger than 5. Format: see `cxx/README.md`.

- 7,366,479 positions (1,489,636 inserts, 5,876,843 drops)
- at most 15 intervals on the board, at most 236 inserts
- unpacked: 221,204,244 bytes, md5 `301904c4228c0c8890f60a75e1fad8b2`

Unpack and check, from the root of the repository:

```bash
xz -dk strategies/5_9.strategy.xz
(cd cxx && make strategy_check && ./strategy_check ../strategies/5_9.strategy)
```

The check takes one to three minutes and about 2 GB of memory. It must print `Strategy is correct.`

Found on 29 December 2026 with `tree.cpp` (commit db81c7f, branch `claude/project-thread-q8qdk2`, folder `windows`)
and written out with `proof2.cpp` (branch `claude/project-thread-13r1gc`, folder `windows`):

```bash
./tree 5 9 72 ends=20 from=8 order=o20.ord log=1
./proof2 o20.ord 5_9.strategy 72
```

`strategy_check` and `check_strategy.py` (same folder as `proof2.cpp`) both accept the file.
