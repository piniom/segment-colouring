#!/usr/bin/env python3
"""Checks a strategy file for Builder, straight from the rules of the game.

usage: check_strategy.py FILE [...]

It shares no code with the solvers or with strategy_check. A position is a string such as
[AaBb]: capitals are left ends, small letters right ends, equal letters equal colours, and
Builder may only play between the brackets. No interval contains another, so the k-th left end
belongs to the k-th right end. The file is accepted only if
  * the empty board is in it,
  * every move keeps to the rules (between the brackets, no containment, cliques at most w),
  * every answer of the Algorithm leads to a position in the file, up to renaming and mirroring,
  * play cannot go round in a circle.
"""
import sys


def parse(text):
    front, back = text.index("["), text.index("]") - 1
    events = text.replace("[", "").replace("]", "")
    colours = [e.lower() for e in events if e.isupper()]
    assert colours == [e for e in events if e.islower()], "ends do not match: " + text
    assert events[:front].isupper() or front == 0, "right end before [: " + text
    assert events[back:].islower() or back == len(events), "left end after ]: " + text
    return [e.isupper() for e in events], colours, front, back


def key(lefts, colours, front, back):
    """The same position for every naming of the colours and for its mirror image, as a short byte string."""
    def one(lefts, colours, front, back):
        names = {}
        return bytes([front, back, *lefts, *(names.setdefault(c, len(names)) for c in colours)])
    n = len(lefts)
    return min(one(lefts, colours, front, back),
               one([not e for e in reversed(lefts)], colours[::-1], n - back, n - front))


def drop_first(lefts, colours, front, back):
    """Moves [ just past the first right end; the first interval leaves the board."""
    end = lefts.index(False)
    assert end < back, "[ cannot move past a right end"
    return lefts[1:end] + lefts[end + 1:], colours[1:], end - 1, back - 2


def drop_last(lefts, colours, front, back):
    n = len(lefts)
    a, b, c, d = drop_first([not e for e in reversed(lefts)], colours[::-1], n - back, n - front)
    return [not e for e in reversed(a)], b[::-1], len(a) - d, len(a) - c


def results(position, move, w, limit):
    """The positions that the move can lead to: one after a drop, one per allowed colour after an insert."""
    lefts, colours, front, back = position
    if move == [">"]:
        return [drop_first(*position)]
    if move == ["<"]:
        return [drop_last(*position)]
    i, j = map(int, move)
    assert front <= i <= j <= back, "outside the brackets"
    started = [sum(lefts[:g]) for g in range(len(lefts) + 1)]
    ended = [g - started[g] for g in range(len(lefts) + 1)]
    assert started[i] == ended[j], "one interval would contain another"
    assert max(started[g] - ended[g] for g in range(i, j + 1)) < w, "clique too large"
    met = set(colours[ended[i]:started[j]])
    free = [c for c in dict.fromkeys(colours) if c not in met]
    if len(set(colours)) < limit:
        free.append("new")
    k = started[i]
    board = lefts[:i] + [True] + lefts[i:j] + [False] + lefts[j:]
    return [(board, colours[:k] + [c] + colours[k:], front, back + 2) for c in free]


def check(name):
    lines = (line for line in open(name) if line.strip() and line[0] not in "#;")
    w, goal = map(int, next(lines).split())
    moves = {}
    for line in lines:
        moves.setdefault(key(*parse(line.split()[0])), line.strip().encode())
    start = key([], [], 0, 0)
    assert start in moves, "the empty board is missing"
    # depth-first walk from the empty board; "open" positions are on the current line of play
    depth, stack, largest, inserts = {}, [(start, None)], 0, 0
    todo = {}
    while stack:
        at = stack[-1][0]
        if at not in todo:
            text, *move = moves[at].decode().split()
            position = parse(text)
            todo[at] = [key(*p) for p in results(position, move, w, goal - 1)]
            for p in todo[at]:
                assert p in moves, "no move for a position that follows %s %s" % (at, move)
            depth[at] = None
            largest = max(largest, len(position[1]))
            stack[-1] = (at, iter(todo[at]))
        for p in stack[-1][1]:
            if p not in depth:
                stack.append((p, None))
                break
            assert depth[p] is not None, "play can go round in a circle"
        else:
            insert = len(moves[at].split()) == 3
            inserts += insert
            depth[at] = insert + max((depth[p] for p in todo[at]), default=0)
            stack.pop()
            todo[at] = ()
    print("%s: correct. Builder forces %d colours with cliques of %d in at most %d inserts, never more than %d "
          "intervals on the board. %d positions are used (%d inserts, %d drops), %d are in the file."
          % (name, goal, w, depth[start], largest, len(depth), inserts, len(depth) - inserts, len(moves)))


if __name__ == "__main__":
    for name in sys.argv[1:]:
        try:
            check(name)
        except AssertionError as problem:
            print("%s: NOT accepted: %s" % (name, problem))
            sys.exit(1)
