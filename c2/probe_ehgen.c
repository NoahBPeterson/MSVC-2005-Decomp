// Stand-in callers for ehgen.obj functions whose real callers pass their arguments differently from a plain
// __fastcall caller (LTCG picks the convention from the call sites it sees). Only the calling convention matters:
// these are never run.
#include "c2.h"

// EhgSetOprStackLevels: 14.00 code has the operand on the stack (ret 4) and the FUNC* in EDX (c2's caller keeps
// it in EDI and the callee reloads it from the stack); the FUNC* must not be a constant, or LTCG spills it.
void probe_EhgSetOprStackLevels(TUPLE* o, FUNC* f) { EhgSetOprStackLevels(o, f); }

// gen_ehentry: three arguments on the stack (the original's prologue pushes ebx/ebp/esi/edi and the arguments are
// at esp+0x1c, +0x20 and +0x24 past the pushed registers).
TUPLE* __fastcall probe_gen_ehentry(TUPLE* where, int hasEh, int size)
{
    return gen_ehentry(where, hasEh, size);
}

// gen_ehPrologCall: three arguments on the stack (the original's ebp frame keeps them at ebp+8/+0xc).
TUPLE* __fastcall probe_gen_ehPrologCall(TUPLE* where, int unused, int size)
{
    return gen_ehPrologCall(where, unused, size);
}

// gen_ehexit / gen_ehEpilogCall / gen_ehtrycatch: the one argument is on the stack.
TUPLE* __fastcall probe_gen_ehexit(TUPLE* where) { return gen_ehexit(where); }
TUPLE* __fastcall probe_gen_ehEpilogCall(TUPLE* where) { return gen_ehEpilogCall(where); }
TUPLE* __fastcall probe_gen_ehtrycatch(TUPLE* t) { return gen_ehtrycatch(t); }

// EhgSetFuncletStackLevels: f in EAX, parent in EDI. (The second operand must not be a compile-time constant, or
// LTCG stores it in memory and the callee never sees EDI.)
void __fastcall probe_EhgSetFuncletStackLevels(FUNC* a)
{
    EhgSetFuncletStackLevels(a, a);
}

// EhgStartupEhCodegen / EhMdPostProcessSEH / EhRemoveExceptNodes: the FUNC* on the stack at [esp+4].
void probe_EhgStartupEhCodegen(FUNC* f) { EhgStartupEhCodegen(f); }
void probe_EhgMdPostProcessSEH(FUNC* f) { EhgMdPostProcessSEH(f); }
void probe_EhRemoveExceptNodes(FUNC* f) { EhRemoveExceptNodes(f); }

// EhgIpToStateMap: f on the stack (inserted function, cdecl with the FUNC* first) and pp in ESI.
void __cdecl probe_EhgIpToStateMap(FUNC* f, initil*** pp) { EhgIpToStateMap(f, pp); }
