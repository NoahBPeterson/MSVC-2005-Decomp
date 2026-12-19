/* probe_lowerflt.c: hand stand-in callers (built with src/c2/lowerflt.c).
   NOTE: adding a root here changes LTCG's inlining decisions for the whole module (it made LowerFloat/float_intrin
   lose the --all-internal treatment), so the canonical build does NOT include this file. */
#include "c2.h"

extern TUPLE* __fastcall LowerFloat(TUPLE* t);
extern TUPLE* __fastcall float_intrin(TUPLE* t);
extern int __fastcall FindFltMov(TUPLE* t);
extern TUPLE* __fastcall LoInlineFtol(TUPLE* t);
extern void __fastcall handle_binary_fp(TUPLE* t);
extern void __fastcall spill_fp_stack(TUPLE* t, int n, int skip);
extern void __fastcall spill_fp_stackreg(TUPLE* t, int pos);
extern void __fastcall LfFPCanonicalFormSrc(TUPLE* t);
extern void __fastcall LfFPCanonicalFormDst(TUPLE* t);

void __fastcall probe_lf2(TUPLE* t, int n, int s)
{
    spill_fp_stack(t, n, s);
    spill_fp_stackreg(t, n);
}

void __fastcall probe_lf3(TUPLE* t, FUNC* f)
{
    LoFltUseSdsuCC(f);
    EmitFcomiCompare(t);
}

void __fastcall probe_lf4(TUPLE* t)
{
    TUPLE* n;
    n = LowerFloat(t);
    LfFPCanonicalFormSrc(t);
    LfFPCanonicalFormDst(n);
}
