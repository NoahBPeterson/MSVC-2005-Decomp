// Stand-in callers for addr.c (linked as roots, never scored). Real callers of these functions are in other
// modules (lglobmd.c: AddrModes; no module calls BuildAddr/LoadIndirs/AdrKilledBetween/AdrFoldLea yet: they are
// addr.obj internals).
#include "c2.h"

extern void sinkp(void*);
extern void sinki(long);

// 10c09cf0 AddrModes(FUNC* f): the original is not __fastcall at all (arg at [esp+4], ret 4).
void probe_addr_AddrModes(FUNC* f)
{
    sinkp(f);
    AddrModes(f);
    sinki(FWvmSafe);
}

// 10c09ea0 BuildAddr(def, instr, leaf, disp, repl): def ecx, the rest on the stack (ret 0x10).
void probe_addr_BuildAddr(TUPLE* def, TUPLE* instr, TUPLE* leaf, long disp,
                          TUPLE* (__fastcall* repl)(TUPLE*, TUPLE*, TUPLE*))
{
    sinkp(def);
    BuildAddr(def, instr, leaf, disp, repl);
}

// 10c0b5c0 AdrKilledBetween: start in eax, leaf/end/reg on the stack, ret 0xc (the callee pops 3 words). The end
// of the range is always the caller's `instr` (BuildAddr's second argument) or 0.
int probe_addr_AdrKilledBetween(TUPLE* start, TUPLE* leaf, TUPLE* instr, SYM* reg)
{
    sinkp(start);
    return AdrKilledBetween(start, leaf, instr, reg) + AdrKilledBetween(start, leaf, 0, reg) + (instr != 0);
}

// 10c0b640 AdrFoldLea: mem in eax, instr on the stack, ret 4.
TUPLE* probe_addr_AdrFoldLea(TUPLE* mem, TUPLE* instr)
{
    sinkp(mem);
    sinki(FWvmSafe);
    return AdrFoldLea(mem, instr);
}
