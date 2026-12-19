// Stand-in callee experiments for color.obj. Not original code.
//
// Tried: defining TyGetIndex (type.obj, 10bf7940) here with both a small 16-bit body
// and the real type.obj switch body, to give NoOverlappingEnregisterableSyms the
// original's `mov ax,[esi+0x10)` call setup. Neither made LTCG pass the argument in
// ax: ltcg.py pins an exported original's stand-in to the standard __fastcall
// convention (ecx), so the call site still emitted `mov cx`. The body also perturbs
// register allocation in Spillcosts/NoOverlapping, so this file is not linked into
// the build. NoOverlapping stays 1 byte off (blocked).
