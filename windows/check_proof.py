#!/usr/bin/env python3
"""Checks a window proof: Builder forces C colours with cliques of at most w. Written by Claude, not reviewed by a person.

First line: w C. Every other line: number, window, the same window with Builder's insert Z, then for every colour the Algorithm can
give to Z the number of an earlier line. A line without colours is a win at once: Z meets all C - 1 old colours.

A window is a part of a board: AB[abC]c means that the intervals A and B are open at the left cut, then A ends, B ends, an interval of
colour C begins, and that one is still open at the right cut. The letter is the colour. Intervals end in the order in which they begin.
"new" stands for every colour that does not occur in the window: they are all alike.

The last line must be the empty window [], the empty board. Usage: check_proof.py FILE [--show]
"""
import sys

def read(text):                                               # AB[abC]c -> (colours open at the left cut, events); an event is a colour (begins) or None (the oldest ends)
    left, rest = text.split("["); inside, right = rest.split("]"); order = list(left); events = []; ended = 0
    for x in inside:
        if x.isupper(): order.append(x); events.append(x)
        else:
            if order[ended] != x.upper(): raise ValueError("%s: %s does not end first" % (text, x))
            ended += 1; events.append(None)
    if [x.lower() for x in order[ended:]] != list(right): raise ValueError("%s: wrong right side" % text)
    return tuple(left), events

def plain(left, events):                                      # colours renamed by first appearance, so that equal windows look equal
    names = {}
    for c in list(left) + [e for e in events if e is not None]: names.setdefault(c, len(names))
    return tuple(names[c] for c in left), tuple(None if e is None else names[e] for e in events)

def mirror(left, events):
    order = list(left) + [e for e in events if e is not None]; begun = len(left); ended = 0; out = []
    for e in events:
        if e is None: out.append(order[ended]); ended += 1    # an end becomes a beginning
        else: out.append(None)
    return tuple(reversed(order[ended:])), list(reversed(out))

def key(left, events): return min(plain(left, events), plain(*mirror(left, events)), key=lambda w: (w[0], tuple(-1 if e is None else e for e in w[1])))

def parts(left, events):                                      # all windows inside a window
    order = list(left); ended = 0
    for b in range(len(events) + 1):
        now = tuple(order[ended:])
        for e in range(b, len(events) + 1): yield now, events[b:e]
        if b < len(events):
            if events[b] is None: ended += 1
            else: order.append(events[b])

def intervals(left, events):                                  # colour, place where it begins, place where it ends, for every interval in order
    out = [[c, -1, len(events)] for c in left]; ended = 0
    for i, e in enumerate(events):
        if e is None: out[ended][2] = i; ended += 1
        else: out.append([e, i, len(events)])
    return out

def check(path, show=False):
    lines = [l.split() for l in open(path) if l.strip()]; w, C = map(int, lines[0]); known = {}; last = None
    for f in lines[1:]:
        number, text, moved = int(f[0]), f[1], f[2]; answers = dict(a.split(":") for a in f[3:]); left, events = read(text); l2, ev2 = read(moved)
        if number in known.values(): raise ValueError("line %d twice" % number)
        # the insert Z begins and ends inside the window, and without it nothing has changed
        if "Z" in left or "Z" in events or l2 != left or ev2.count("Z") != 1: raise ValueError("line %d: no insert" % number)
        iv = intervals(left, ev2); z = next(i for i in iv if i[0] == "Z")
        if z[2] == len(ev2): raise ValueError("line %d: Z does not end inside" % number)
        if [e for i, e in enumerate(ev2) if i not in z[1:]] != events: raise ValueError("line %d: something else has changed" % number)
        if max(sum(i[1] < p <= i[2] for i in iv) for p in range(len(ev2) + 1)) > w: raise ValueError("line %d: a clique of more than %d" % (number, w))
        # the colours that the Algorithm can give to Z: those of the C - 1 old ones that Z does not meet
        used = {i[0] for i in iv} - {"Z"}; meets = {i[0] for i in iv if i is not z and i[1] < z[2] and z[1] < i[2]}
        if len(used) > C - 1: raise ValueError("line %d: too many colours" % number)
        free = sorted(used - meets) + (["new"] if len(used) < C - 1 else [])
        if set(answers) != set(free): raise ValueError("line %d: the Algorithm can choose %s" % (number, free or "nothing"))
        for c in free:                                        # with this colour the board must contain the window of an earlier line
            after = ["Y" if x == "Z" and c == "new" else c if x == "Z" else x for x in ev2]; want = int(answers[c])
            if not any(known.get(key(a, b)) == want for a, b in parts(left, after)): raise ValueError("line %d, colour %s: window %d is not there" % (number, c, want))
        if show: print("%5d  %-24s %-26s %s" % (number, text, moved, ", ".join("%s: %s" % (c, answers[c]) for c in free) or "no old colour left"))
        known[key(left, events)] = number; last = (left, events)
    if last != ((), []): raise ValueError("the empty board is not the last line")
    return w, C, len(known)

if __name__ == "__main__":
    try: w, C, n = check(sys.argv[1], "--show" in sys.argv)
    except (ValueError, KeyError, IndexError) as e: print("%s: WRONG: %s" % (sys.argv[1], e)); sys.exit(1)
    print("%s: correct. Builder forces %d colours with cliques of %d, %d windows" % (sys.argv[1], C, w, n))
