/* opeq.obj hand stand-in callers: not original code.
 *
 * Note: the original takes every opeq function's arguments in non-standard registers or on the stack, with packed
 * frames (Opeq f in edi, opeq_tuple t on the stack, opeq_tryToCreateOpeq def in ebx, opeq_xform t esi / def ebx,
 * deep_opeq ecx/edx, nop_val/nop_const t in eax, opeq_optimize t in edi), and opeq_tuple parks t in a non-parameter
 * register. That cannot be expressed as a C hand stand-in (a native caller must pass a parameter in the first
 * register slot, which is eax here), so the exact per-function comparison uses the build helper in
 * work/ltcg/fl_opeq/p_opeq.c (a copy of opeq.c with extra by-value frame-sizing parameters; see work/fleet/opeq.md
 * and `--disasm NAME`), which is not allowed in the sources. This file is left empty of code. */
