// Stand-in callers/callees for ssa_seh.obj (not original code).
//
// Nothing is linked from here today. RgnIs1DominatedBy2 (rgn.obj, 10bdd420) is still unresolved in the probe
// link: ssa_seh passes its two arguments in ecx/eax there, exactly as the original does, so a C body linked in its
// place would let LTCG pick different registers and lose the alignment of the call sites. Keep it out until
// rgn.obj is decompiled.
