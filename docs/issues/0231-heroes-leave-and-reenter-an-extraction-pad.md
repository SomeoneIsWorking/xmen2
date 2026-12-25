---
id: 231
title: the party can leave and re-enter an extraction pad while standing on it
status: resolved
symptom: the free revive restores the party two or three times in one visit; live case extraction-free fails
state_items: [S024]
tags: extraction,revive,physics,live-case
created: 2026-12-22
updated: 2026-12-25
---

# 0231: more than one restore per visit to a pad

On 2026-12-22 the `extraction-free` case, which puts the party on a pad and counts restores,
counted two or three in one visit, in four of four runs under a heavily loaded machine: two with
the released v0.5.3 program and two with the next build.

Not known: whether the heroes are pushed off the pad and step back, and whether the native
collision trace of v0.5.1 changed that. First check: the same case with that override off.

On 2026-12-23 it also failed on a nearly idle machine, two of two runs with x86port `7163582` and one
of one with `b997beb`, so neither load nor the translator is the cause.

## Cause and fix (2026-12-25)

A visit ended on the first scan, four a second, with no hero inside the pad's 120-unit touch box. The
runs' logs show heroes drifting over the edge right after landing and back 0.25 to 1 s later, each
time a new visit. A visit now begins on a touch and ends when every hero is more than twice the box
away (`x2::extraction::PadVisit`, `pad_reach`). The paid offer still shows only on the pad. In
`extraction-free` each visit restores once.
