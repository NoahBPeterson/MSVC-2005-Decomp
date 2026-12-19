// Stand-in callers for fppeeps.c. LTCG gives a callee the convention of its callers; the real callers are in
// modules not decompiled yet, so these copies are here only to give LTCG the call shapes c2 has
// (findFPDepth v in esi, fppFPXchToTop n in eax with t on the stack, FpTrackFPStack last eax / first edx).
#include "c2.h"
#define ICE_FILE C2_SRCDIR L"probe_fppeeps.c"

// The reorder tables fppeeps indexes are const arrays in c2 (f_opc_table 0x10ce5910=45,46,47,48,49,4a;
// f_opc_r_table 0x10ce5928=45,46,48,47,4a,49; f_opc_p_table 0x10ce5940=4b,4c,4d,4e,4f,50;
// f_opc_r_p_table 0x10ce5958=4b,4c,4e,4d,50,4f; f_opc_m_table 0x10ce5970=51,57,58,59,54,55). They are left
// undefined for the modules, so calls like FldFp0FopMemPeep's f_opc_r_table[idx] load a relocated constant.
const int f_opc_table[6] = { 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a };
const int f_opc_r_table[6] = { 0x45, 0x46, 0x48, 0x47, 0x4a, 0x49 };
const int f_opc_p_table[6] = { 0x4b, 0x4c, 0x4d, 0x4e, 0x4f, 0x50 };
const int f_opc_r_p_table[6] = { 0x4b, 0x4c, 0x4e, 0x4d, 0x50, 0x4f };
const int f_opc_m_table[6] = { 0x51, 0x57, 0x58, 0x59, 0x54, 0x55 };

// findFPDepth 0x10c2c9a0 (regs: v esi)
int __fastcall ProbeFindFPDepth(int v)
{
    int d = 0;
    int* p;

    if (fpd >= 0) {
        p = &FpStack[fpd];
        do {
            if (*p == v)
                return d;
            d++;
            p--;
        } while (d <= fpd);
    }
    return 0;
}

// fppFPXchToTop 0x10c2ca20 (regs: n eax, t stack)
void __fastcall ProbeFpxchToTop(TUPLE* t, int n)
{
    TUPLE* where;

    if (n == 0)
        return;
    FPexchange(n);
    where = t->u.ins.prev;
    while (where != 0 && where->u.h.opcode != 0x2a5 && where->u.h.opcode != 0x5b)
        where = where->u.ins.prev;
    if (where == 0)
        ICE(0x2c8);
    if (t->u.h.opcode == 0x5f)
        where->u.h.opcode = 0x60;
    else if (t->u.h.opcode == 0x28d)
        where->u.h.opcode = 0x1;
}

// FpAssignStackLevelAndFxch 0x10c2da20 (regs: last eax, first ecx)
void __fastcall ProbeFpAssign(TUPLE* last, TUPLE* first)
{
    FpAssignStackLevelAndFxch(last, first);
    if (first == last)
        ICE(0);
}

// FpTrackFPStack 0x10c2d7d0 (regs: last eax, first edx)
int __fastcall ProbeFpTrack(TUPLE* last, TUPLE* first)
{
    int r = FpTrackFPStack(last, first);

    if (r == -2)
        r = FpStack[1];
    return r;
}
