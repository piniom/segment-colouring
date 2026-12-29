#!/usr/bin/env python3
"""Turns a list of needed windows (plan file of proof2, proof3 or slim: place, end points, window, window with insert) into a proof with line
numbers for check_proof.py. Usage: write_proof.py PLAN w C OUT"""
import sys; from check_proof import read, key, parts, intervals
plan, w, C, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]; rows = [l.split()[2:4] for l in open(plan)]; known = {}; o = open(out, "w"); o.write("%d %d\n" % (w, C))
for n, (text, moved) in enumerate(rows, 1):
    left, events = read(text); l2, ev2 = read(moved); iv = intervals(left, ev2); z = next(i for i in iv if i[0] == "Z"); used = {i[0] for i in iv} - {"Z"}
    meets = {i[0] for i in iv if i is not z and i[1] < z[2] and z[1] < i[2]}; free = sorted(used - meets) + (["new"] if len(used) < C - 1 else []); ans = []
    for c in free: col = c if c != "new" else "Y"; ans.append("%s:%d" % (c, min(known[k] for k in (key(a, b) for a, b in parts(left, [col if x == "Z" else x for x in ev2])) if k in known)))
    o.write(" ".join([str(n), text, moved] + ans) + "\n"); known[key(left, events)] = n
