// Hand-written stand-in callers for lower.c (never original code).
//
// None are needed at the moment: lower.obj's functions that take hidden register arguments (modules.h `regs:`) are
// called from our own module with the argument order the original uses, and LTCG picks the callee's registers from
// those call sites. What a hand-written caller cannot fix here is that the *caller* must also have the value in the
// register c2's caller had; see work/fleet/lower.md ("hidden-register-argument calls").
//
// Kept as an empty, valid translation unit because tools/c2score.py compiles every src/c2/*.c.
#include "c2.h"
