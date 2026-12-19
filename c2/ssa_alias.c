// c2.dll ssa_alias.obj (F:\SP\vctools\compiler\utc\src\P2\ssa_alias.c [I path]): SSA rename / alias numbering for the
// global optimizer: hash numbering of operands, the three rename-stack families (unaliased, aliased, machine ops),
// phi/rho placement bookkeeping, SsaOptimize / SsaOptimizeEnd and the per-definition use vectors.
// FIRST DRAFT: written from Ghidra's output and the disassembly; parameter orders were read from the asm (the
// shipped c2sigs orders differ in a few places; see ssa_alias.md). Status per function in ssa_alias.md.
// Functions in original address order.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4703 4146)

// ---- constants and field overlays (-> il.h next to LEAFHDR / BLOCK) ----
#define SSA_USE 1                                       // low tag of the SSA word: use
#define SSA_DEF 2                                       // ... def
#define SSA_WORD(t)   ((t)->u.leaf.f0c)                 // leaf +0x0c: (ordinal << 2) | tag; instructions use it too
#define SSA_LVAL(t)   ((t)->u.leaf.pair)                // leaf +0x10: def-use link
#define SYM_BYTE40(s) (((u8*)(s))[0x40])                // SYM +0x40 (NoCodeGenPass: bit 2 = unaliased)
#define BLK_AT(b, off)    (*(int*)((char*)(b) + (off))) // BLOCK f64 region dwords used by ssa (0x130, 0x134, 0x138)
#define SSA_PHIS_UNALIASED   0x148                      // BLOCK: SBV* phi sets, by family
#define SSA_PHIS_ALIASED_HSH 0x14c
#define SSA_PHIS_ALIASED     0x150
#define SSA_PHIS_MACHOPS     0x154
#define BLK_PHISET(b, off) (*(SBV**)((char*)(b) + (off)))
#define SSA_DOMINATES(a, b) (((b)->dom->bits[((unsigned)(a)->number) >> 6] & BIT_masks[(a)->number & 63]) != 0)   // b dominated by a

// ---- predicates shared by the rename code (-> opt.h) ----
// SYM a leaf names for aliasing purposes (TK_SYM, the dummy globreg, float registers: the SYM; else the base)
static SYM* SsaLeafSym(TUPLE* l)
{
    if (l->u.h.kind == TK_SYM ||
        (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_GR && l->u.reg.reg == &DummyGlobreg) ||
        TY_CLASS(l->u.h.type) == TYC_FLOAT)
        return l->u.sym.u.sym;
    return (SYM*)*(void**)((char*)l + 0x1c);
}
// leaf is an unaliased scalar (register or unaliased local/temp)
static int SsaLeafIsUnaliased(TUPLE* l)
{
    unsigned char k = l->u.h.kind;
    if (NoCodeGenPass == 0) {
        if (k == TK_REG)
            return !(l->u.reg.reg->kind == SK_REG && TY_CLASS(l->u.h.type) == TYC_FLOAT);
        if (k == TK_SYM) {
            SYM* s = l->u.sym.u.sym;
            return s->base->equivNext == 0 &&
                   (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA) &&
                   (!(s->fl5 & 2) || !(s->fl6 & 0x80));
        }
        return 0;
    }
    return k == TK_REG || (k == TK_SYM && (SYM_BYTE40(l->u.sym.u.sym) & 4));
}
// the instruction takes part in SSA numbering
static int SsaInstrIsInteresting(TUPLE* t)
{
    unsigned op = t->u.h.opcode;
    if (!(t->u.h.iflags & 1))
        return 0;
    if (t->u.h.kind == TK_TUPLIST && op == OPASM)
        return 0;
    if (op == 0x2c7 || op == 0x2c5 || op == 0x2c0 || op == 0x2c6)
        return 0;
    return op == 0x2d9 || op == 0x2d6 || op == 0x2f1 || op == 0x2e5 || t->u.h.kind != TK_EHINSTR ||
           op == 0x2d3 || op == 0x2d1 || op == 0x2d5;
}

// a leaf that takes part in renaming: registers, locals with no single def, memory references
#define SSA_RENAMEABLE(l) \
    (((TKBIT(l) & 6) == 0 || (l)->u.sym.u.sym->def == 0 || (l)->u.h.kind == TK_REG) && ((TKBIT(l) & 6) || (TKBIT(l) & 0x60)))
// which rename stack the leaf lives in
static OPTRENAME** SsaStackOf(TUPLE* l)
{
    if (SsaLeafIsUnaliased(l))
        return ssaOptUnaliasedRenameStack;
    if ((l->u.h.iflags & 1) || l->u.h.kind == TK_EA)
        return ssaOptMachineOpsRenameStack;
    return ssaOptAliasedRenameStack;
}

/* ============================================================================================================
 * Hash numbering of operands (the unaliased / aliased / machine-op "hash vars" of SSA)
 * ========================================================================================================== */

// 0x10be3c00 regs: t ecx. Number of the aliased scalar (TK_SYM leaf) t, in the aliased table (0xd3 buckets)
int __fastcall SsaOptHshAliasedSym(TUPLE* t)
{
    SYM* s = t->u.sym.u.sym;
    unsigned b = s->base->key % 0xd3;
    SSAHSHNODE* n;

    for (n = ssaOptAliasedHsh[b]; n; n = n->next) {
        SYM* s2;
        if (n->t->u.h.kind != TK_SYM)
            continue;
        s2 = n->t->u.sym.u.sym;
        if (s->key == s2->key && s->kind == s2->kind)
            return n->no;
    }
    n = (SSAHSHNODE*)getmem(0x16, sizeof(SSAHSHNODE));
    SsaAliasedHshNo++;
    n->no = SsaAliasedHshNo;
    n->t = t;
    n->next = ssaOptAliasedHsh[b];
    ssaOptAliasedHsh[b] = n;
    return SsaAliasedHshNo;
}

// 0x10be3ca0 regs: s eax. Number of the register / unaliased scalar s, in the unaliased table
int __fastcall SsaOptHshRegOrUnaliasedSym(SYM* s)
{
    unsigned b = s->base->key % 0xd3;
    SSAHSHNODE* n;
    int no;

    for (n = ssaOptUnaliasedHsh[b]; n; n = n->next) {
        SYM* s2 = n->sym;
        if (SsaWantOpRhos != 0) {
            if (s->base->key == s2->key && s->base->kind == s2->kind)
                return n->no;
        } else if (s->key == s2->key && s->kind == s2->kind)
            return n->no;
    }
    n = (SSAHSHNODE*)getmem(0x16, sizeof(SSAHSHNODE));
    no = ++SsaUnaliasedHshNo;
    n->no = no;
    n->sym = SsaWantOpRhos ? s->base : s;
    n->next = ssaOptUnaliasedHsh[b];
    ssaOptUnaliasedHsh[b] = n;
    return no;
}

// 0x10be3d50 regs: l eax. The definition a leaf's lval link leads to
TUPLE* __fastcall SsaDeriveLvalDef(TUPLE* l)
{
    TUPLE* d = SSA_LVAL(l);
    int w;

    if (d != 0 && d->u.h.opcode == OPPHI)
        return l;
    if ((SSA_WORD(d) & ~3) == 0)
        return l;
    if (d->u.h.opcode == OPLOAD) {
        TUPLE* src = d->u.instr.src;
        if ((SSA_WORD(src) & ~3) == 0)
            return SSA_LVAL(src);
        return src;
    }
    w = *(volatile int*)&SSA_WORD(d);
    if ((w & 3) != 0)
        return d;
    return (TUPLE*)w;
}

// 0x10be3d90. Hash number of any leaf: scalar, aliased symbol, indirection or machine operation
static __forceinline int SsaLeafIsUnaliasedHshLeaf(TUPLE* l)
{
    unsigned char k = l->u.h.kind;
    if (NoCodeGenPass != 0)
        return k == TK_REG || (k == TK_SYM && (SYM_BYTE40(l->u.sym.u.sym) & 4));
    if (k == TK_REG)
        return !(l->u.reg.reg->kind == SK_REG && TY_CLASS(l->u.h.type) == TYC_FLOAT);
    if (k == TK_SYM) {
        SYM* s = l->u.sym.u.sym;
        return s->base->equivNext == 0 &&
               (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA) &&
               (!(s->fl5 & 2) || !(s->fl6 & 0x80));
    }
    return 0;
}
int __fastcall SsaOptHshLeaf(TUPLE* t)
{
    int no;

    if (SsaLeafIsUnaliasedHshLeaf(t))
        no = SsaOptHshRegOrUnaliasedSym(SsaLeafSym(t));
    else if (t->u.h.kind == TK_SYM)
        no = SsaOptHshAliasedSym(t);
    else if (t->u.h.kind == TK_INDIR)
        no = SsaOptHshIndir(t);
    else
        no = ++SsaMachineOpsHshNo;
    if (SsaCurrentVarLimit <= no)
        SsaIncreaseCurrentVarLimit();
    return no;
}

// 0x10be3e90 regs: t edx. The number of the base of an indirection operand
__declspec(noinline) int __fastcall SsaOptHshIndirBase(TUPLE* t)
{
    TUPLE* d;

    if ((TKBIT(t) & 0x66) == 0)
        return SsaOptHshLeaf(t);
    d = SSA_LVAL(t);
    if (d != 0) {
        if ((SSA_WORD(d) & 3) == 2)
            d = SsaDeriveLvalDef(d);
        return ssaHshMap[(unsigned)SSA_WORD(d) >> 2];
    }
    return ssaHshMap[(unsigned)SSA_WORD(t) >> 2];
}

// 0x10be3ee0 regs: t ecx. Bucket (0xd3) of an indirection in the aliased table
__declspec(noinline) int __fastcall SsaDetermineIndirBucket(TUPLE* t)
{
    int n;
    TUPLE* b = t->u.mem.base;

    if (b == 0)
        b = t->u.mem.index;
    if (b != 0)
        n = SsaOptHshIndirBase(b);
    else if (t->u.mem.sym != 0)
        n = SsaOptHshRegOrUnaliasedSym(t->u.mem.sym);
    else {
        n = t->u.mem.disp;
        if (n < 0)
            n = -n;
    }
    return n % 0xd3;
}

// 0x10be3f30 regs: t edi. Number of the indirection t (equal base, index, symbol, displacement, scale, segment)
int __fastcall SsaOptHshIndir(TUPLE* t)
{
    int b = SsaDetermineIndirBucket(t);
    SSAHSHNODE* n;

    for (n = ssaOptAliasedHsh[b]; n; n = n->next) {
        TUPLE* o = n->t;
        if (o->u.h.kind == TK_INDIR) {
            TUPLE* tb = t->u.mem.base;
            if (tb != 0 && o->u.mem.base != 0) {
                if (SsaOptHshIndirBase(tb) != SsaOptHshIndirBase(o->u.mem.base))
                    continue;
            }
            if (TupCmpLeafs(t->u.mem.index, o->u.mem.index) == 0 && t->u.mem.sym == o->u.mem.sym &&
                t->u.mem.disp == o->u.mem.disp && ((o->u.leaf.lflags ^ t->u.leaf.lflags) & 0xf) == 0 &&
                ((o->u.leaf.lflags2 ^ t->u.leaf.lflags2) & 7) == 0)
                return n->no;
        }
    }
    n = (SSAHSHNODE*)getmem(0x16, sizeof(SSAHSHNODE));
    n->t = t;
    n->next = ssaOptAliasedHsh[b];
    SsaAliasedHshNo++;
    n->no = SsaAliasedHshNo;
    ssaOptAliasedHsh[b] = n;
    return SsaAliasedHshNo;
}

/* ============================================================================================================
 * Rename stacks
 * ========================================================================================================== */

// 0x10be4000 regs: hsh esi, l ecx. Top of the rename stack of variable hsh in the stack set l belongs to
static __forceinline int SsaLeafIsUnaliasedInl(TUPLE* l);
OPTRENAME* __fastcall SsaOptTos(int hsh, TUPLE* l)
{
    OPTRENAME** stk;
    if (SsaLeafIsUnaliasedInl(l))
        stk = ssaOptUnaliasedRenameStack;
    else if ((l->u.h.iflags & 1) || l->u.h.kind == TK_EA)
        stk = ssaOptMachineOpsRenameStack;
    else
        stk = ssaOptAliasedRenameStack;
    return stk[hsh];
}

// 0x10be40a0 regs: l esi. The rename stack array that leaf l belongs to; *bv gets the matching "has a stack" set.
// instr is the instruction the leaf is in (iflags bit 3 sends non-register aliased operands to the aliased set)
static __forceinline int SsaLeafIsUnaliasedObtain(TUPLE* l)
{
    unsigned char k = l->u.h.kind;
    if (NoCodeGenPass != 0)
        return k == TK_REG || (k == TK_SYM && (SYM_BYTE40(l->u.sym.u.sym) & 4));
    if (k == TK_REG)
        return !(l->u.reg.reg->kind == SK_REG && TY_CLASS(l->u.h.type) == TYC_FLOAT);
    if (k == TK_SYM) {
        SYM* s = l->u.sym.u.sym;
        return s->base->equivNext == 0 &&
               (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA) &&
               (!(s->fl5 & 2) || !(s->fl6 & 0x80));
    }
    return 0;
}
OPTRENAME** __fastcall SsaObtainStackAndBv(TUPLE* l, TUPLE* instr, SBV** bv)
{
    SBV* aliased;
    if (SsaLeafIsUnaliasedObtain(l)) {
        *bv = ssaOptUnaliasedBv;
        return ssaOptUnaliasedRenameStack;
    }
    if (!(l->u.h.iflags & 1) && l->u.h.kind != TK_EA) {
        if (l->u.h.kind == TK_INDIR || l->u.h.kind == TK_SYM) {
            *bv = ssaOptAliasedBv;
            return ssaOptAliasedRenameStack;
        }
        aliased = ssaOptAliasedBv;
        if (instr->u.h.iflags & 8) {
            *bv = aliased;
            return ssaOptAliasedRenameStack;
        }
        *bv = aliased;              // as the original: the set is picked before the stack
        return ssaOptMachineOpsRenameStack;
    }
    *bv = ssaOptMachineOpsBv;
    return ssaOptMachineOpsRenameStack;
}

// 0x10be41a0. Push a new definition (ctx SSA_DEF) or a use that needs its own node (ctx SSA_USE) of leaf l, with
// hash number hsh, found in instr of block blk.
OPTRENAME* __fastcall SsaOptPushDef(TUPLE* l, int ctx, TUPLE* instr, int hsh, BLOCK* blk)
{
    SBV* bv;
    OPTRENAME** stk = SsaObtainStackAndBv(l, instr, &bv);
    OPTRENAME* prev = stk[hsh];
    OPTRENAME* n = (OPTRENAME*)getmem(0x17, sizeof(OPTRENAME));

    n->state = 1;
    n->def = l;
    n->hsh = hsh;
    n->blk = blk;
    n->prev = prev;
    n->uses = 0;
    if (SsaWantOpRhos)
        n = SsaOptMaintainAssociateSet(l, instr, hsh, n, prev, blk);
    stk[hsh] = n;
    SbvSetBitGInl(hsh, bv);
    if (ctx == SSA_USE && !(l->u.h.iflags & 1) && instr->u.h.kind != TK_ENTRY) {
        TUPLE* lv = SSA_LVAL(l);
        if (lv != 0 && ((SSA_WORD(lv) & 3) != SSA_DEF || SSA_LVAL(lv)->u.h.opcode != OPPHI))
            SSA_LVAL(l) = 0;
    }
    if (instr->u.h.opcode == OPPHI)
        n->kills = prev->kills;
    if ((SSA_WORD(l) & 3) == 0) {
        ssaDefOrdinal++;
        SSA_WORD(l) = ssaDefOrdinal * 4 ^ (ctx & 3);
        if (ctx == SSA_DEF)
            SSA_LVAL(l) = instr;
    }
    ssaDefMap[(unsigned)SSA_WORD(l) >> 2] = n;
    ssaHshMap[(unsigned)SSA_WORD(l) >> 2] = hsh;
    return n;
}

// 0x10be42e0. With operator rhos (SsaWantOpRhos): the new node n for a partial definition of l pushed over prev.
// Keeps prev's chain (assocNext) of the overlapping partial definitions of the same base, merging n into it.
OPTRENAME* __fastcall SsaOptMaintainAssociateSet(TUPLE* l, TUPLE* instr, int hsh, OPTRENAME* n, OPTRENAME* prev,
                                                 BLOCK* blk)
{
    SYM* s = SsaLeafSym(l);
    SYM* base = s->base;
    OPTRENAME* head;
    OPTRENAME* pp;
    OPTRENAME* cur;
    OPTRENAME* sub;

    if (base == s || (s->kind == SK_REG && (TY_CLASS(s->ty) == TYC_FLOAT || base == &FlagsSym)) ||
        base->size <= s->size || prev == 0) {
        n->assocNext = 0;
        n->assocSub = 0;
        return n;
    }
    head = prev;
    pp = 0;
    cur = prev;
    for (;;) {
        SYM* cs = SsaLeafSym(cur->def);
        int co = cs->offset;
        int so = s->offset;
        int overlap = 1;

        if (so >= co) {
            int cend = cs->base->size;
            int send = s->base->size;
            if (co + cs->size < cend)
                cend = co + cs->size;
            if (s->size + so < send)
                send = s->size + so;
            if (!(cend < send)) {
                // cur covers the whole of s: cur leaves the chain and n takes its sub-chain
                overlap = 0;
                if (pp == 0)
                    head = cur->assocNext;
                else
                    pp->assocNext = cur->assocNext;
                if (cs->offset < s->offset) {
                    n->assocSub = cur;
                } else {
                    int se = s->base->size;
                    int ce = cs->base->size;
                    if (s->size + s->offset < se)
                        se = s->size + s->offset;
                    if (cs->size + cs->offset < ce)
                        ce = cs->size + cs->offset;
                    if (se < ce)
                        n->assocSub = cur;
                    else
                        n->assocSub = cur->assocSub;
                }
            }
        }
        if (overlap) {
            if (s == cs || (so < cs->size + co && co < s->size + so)) {
                SsaOptInsertRho(l, instr, head, blk);
                n->assocSub = SsaOptTos(hsh, l);
                n->assocNext = 0;
                return n;
            }
            for (sub = cur->assocSub; sub != 0; sub = sub->assocSub) {
                SYM* ss = SsaLeafSym(sub->def);
                int sso = ss->offset;
                if (sso <= so) {
                    int e1 = ss->base->size;
                    int e2 = s->base->size;
                    if (ss->size + sso < e1)
                        e1 = ss->size + sso;
                    if (s->size + so < e2)
                        e2 = s->size + so;
                    if (e2 <= e1) {
                        n->assocSub = sub;
                        break;
                    }
                }
                if (s == ss || (so < ss->size + sso && sso < s->size + so)) {
                    SsaOptInsertRho(l, instr, head, blk);
                    n->assocSub = SsaOptTos(hsh, l);
                    head = 0;
                    cur = n;
                    break;
                }
            }
        }
        pp = cur;
        cur = cur->assocNext;
        if (cur == 0) {
            n->assocNext = head;
            return n;
        }
    }
}

// 0x10be4600. Definition node to use for a use/def of l whose symbol is a part of a variable: scans the chain
// list of partial definitions; inserts a rho when nothing in it covers l (and instr is not itself a rho use)
OPTRENAME* __fastcall SsaOptCheckAssociateDef(OPTRENAME* list, TUPLE* l, TUPLE* instr, BLOCK* blk, int hsh)
{
    SYM* s = SsaLeafSym(l);
    OPTRENAME* cur = list;

    if (list != 0) {
        int so = s->offset;
        do {
            SYM* cs = SsaLeafSym(cur->def);
            int co = cs->offset;

            if (co <= so) {
                int e1 = cs->base->size;
                int e2 = s->base->size;
                if (co + cs->size < e1)
                    e1 = co + cs->size;
                if (s->size + so < e2)
                    e2 = s->size + so;
                if (e1 >= e2)
                    break;
            }
            if (cs->kind == SK_REG && (TY_CLASS(cs->ty) == TYC_FLOAT || cs->base == &FlagsSym))
                break;
            if (cs == s || (co < s->size + so && so < cs->size + co)) {
                OPTRENAME* sub;
                if (instr->u.h.opcode != OPRHO) {
                    SsaOptInsertRho(l, instr, list, blk);
                    cur = SsaOptTos(hsh, l);
                    break;
                }
                for (sub = cur->assocSub; sub != 0; sub = sub->assocSub) {
                    SYM* ss = SsaLeafSym(sub->def);
                    if (ss->offset <= so) {
                        int e1 = ss->base->size;
                        int e2 = s->base->size;
                        if (ss->offset + ss->size < e1)
                            e1 = ss->offset + ss->size;
                        if (s->size + so < e2)
                            e2 = s->size + so;
                        if (e2 <= e1) {
                            cur = cur->assocSub;
                            goto done;
                        }
                    }
                }
            }
            cur = cur->assocNext;
        } while (cur != 0);
        if (cur == 0 && instr->u.h.opcode != OPRHO) {
            SsaOptInsertRho(l, instr, list, list->blk);
            cur = SsaOptTos(hsh, l);
        }
    }
done:
    return cur;
}

// 0x10be4840. Insert "rho(l, partial definitions in list...)" before instr (a use of a part of a variable)
void __fastcall SsaOptInsertRho(TUPLE* l, TUPLE* instr, OPTRENAME* list, BLOCK* blk)
{
    __int64 pad;
    SBV* seen = SbvCreateInl(0x17);
    SYM* base = SsaLeafSym(l)->base;
    TUPLE* bl;
    TUPLE* rho;
    TY ty;
    int op;
    pad = 0;

    // a leaf of the same kind naming the whole variable
    if (l->u.h.kind == TK_SYM) {
        ty = base->ty;
        op = l->u.h.opcode;
        bl = TupAlloc(TK_SYM);
        bl->u.reg.reg = 0;
    } else if (l->u.reg.reg != 0) {
        ty = base->ty;
        op = l->u.h.opcode;
        bl = TupAlloc(TK_REG);
        bl->u.h.type = ty;
        bl->u.reg.sym = base;
        bl->u.reg.reg = l->u.reg.reg->base;
        goto leafdone;
    } else {
        ty = base->ty;
        op = l->u.h.opcode;
        bl = TupAlloc(TK_REG);
        bl->u.reg.reg = 0;
    }
    bl->u.reg.sym = base;
    bl->u.h.type = ty;
leafdone:
    bl->u.h.opcode = op;
    rho = TupAlloc(TK_INSTR);
    rho->u.h.iflags |= 1;
    rho->u.h.type = bl->u.h.type;
    rho->u.h.opcode = OPRHO;
    rho->u.instr.dst = 0;
    rho->u.instr.src = 0;
    rho->u.ins.prev = instr->u.ins.prev;        // link in before instr
    instr->u.ins.prev = rho;
    rho->u.h.next = instr;
    rho->u.ins.prev->u.h.next = rho;
    rho->u.ins.x24.bb = blk;
    TupAppendDst(rho, bl);
    for (;; list = list->assocNext) {
        OPTRENAME* sub;
        SYM* ls;
        TUPLE* c;

        if (list == 0) {
            if (!SbvTestBit(seen, base->key)) {
                c = TupCopy(bl);
                SSA_LVAL(c) = 0;
                SSA_WORD(c) = 0;
                TupAppendSrc(rho, c);
            }
            SsaLoptRenameInstrUnaliased(rho, rho->u.ins.x24.bb, 1);
            return;
        }
        c = TupCopy(list->def);
        SSA_LVAL(c) = 0;
        SSA_WORD(c) = 0;
        TupAppendSrc(rho, c);
        ls = SsaLeafSym(c);
        SbvSetBitInl(ls->key, seen);
        for (sub = list->assocSub; sub != 0; sub = sub->assocSub) {
            SYM* ss = SsaLeafSym(sub->def);
            TUPLE* sc;
            if (SbvTestBitInl(seen, ss->key))
                break;
            sc = TupCopy(sub->def);
            SSA_LVAL(sc) = 0;
            SSA_WORD(sc) = 0;
            TupAppendSrc(rho, sc);
            SbvSetBitInl(ss->key, seen);
        }
    }
}

// 0x10be4b90. At the end of block blk: every unaliased variable whose top definition is a partial one (not a
// use node) gets a rho before the block's end tuple
static __forceinline unsigned SsaSbvNextExInlTerminate(SBVITER* it)
{
    unsigned bits;
    int add;
    unsigned long i;
    unsigned r;
    if (((unsigned)it->bits | (unsigned)(it->bits >> 32)) == 0) {
        if (!it->node)
            return -1;
        it->node = it->node->next;
        if (!it->node)
            return -1;
        it->bits = it->node->bits;
    }
    if ((unsigned)it->bits) {
        add = 0;
        bits = (unsigned)it->bits;
    } else {
        add = 32;
        bits = (unsigned)(it->bits >> 32);
    }
    if (!_BitScanForward(&i, bits))
        return -1;
    r = it->node->base + i + add;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}
void __fastcall SsaLoptTerminatePartials(BLOCK* blk, int unused)
{
    SBVITER it;
    unsigned n;

    for (n = SbvNextEx(ssaOptUnaliasedBv, &it); n != (unsigned)-1; n = SsaSbvNextExInlTerminate(&it)) {
        OPTRENAME* node = ssaOptUnaliasedRenameStack[n];
        TUPLE* l = node->def;
        if ((SSA_WORD(l) & 3) != SSA_USE) {
            SYM* s = SsaLeafSym(l);
            if (s->base != s && (s->kind != SK_REG || (TY_CLASS(s->ty) != TYC_FLOAT && s->base != &FlagsSym)))
                SsaOptInsertRho(l, blk->end, node, blk);
        }
    }
}

// 0x10be4ca0. Wire the use leaf l (hash number hsh, in instr of blk) to the definition node `node` when the
// definition dominates blk
void __fastcall SsaOptWireRvalUse(TUPLE* l, TUPLE* instr, int hsh, BLOCK* blk, OPTRENAME* node)
{
    if (SsaWantOpRhos)
        node = SsaOptCheckAssociateDef(node, l, instr, blk, hsh);
    if (node != 0 && SSA_DOMINATES(node->blk, blk) && SSA_LVAL(l) != node->def) {
        SSA_LVAL(l) = node->def;
        node->uses++;
    }
}

// 0x10be4d10. Try to find a definition of l through an enclosing variable (equivalence base) whose current
// definition dominates blk: wires the use to it and returns 1
int __fastcall SsaDefThroughEquiv(TUPLE* l, TUPLE* instr, BLOCK* blk)
{
    SYM* s;
    SYM* e;

    if (l->u.h.kind == TK_SYM ||
        (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_GR && l->u.reg.reg == &DummyGlobreg))
        s = l->u.sym.u.sym;
    else if (TY_CLASS(l->u.h.type) == TYC_FLOAT)
        s = l->u.sym.u.sym;
    else
        s = *(SYM**)((char*)l + 0x1c);
    for (e = s->base; e != 0; e = e->equivNext) {
        if (e->offset <= s->offset && e->size + e->offset >= s->size + s->offset) {
            int hsh = SsaOptHshRegOrUnaliasedSym(e);
            OPTRENAME* node = ssaOptUnaliasedRenameStack[hsh];
            if (node != 0 && node->state != 3 && SSA_DOMINATES(node->blk, blk)) {
                SsaOptWireRvalUse(l, instr, hsh, blk, node);
                return 1;
            }
        }
    }
    return 0;
}

/* ============================================================================================================
 * Renaming of lvalues and rvalues in the local (block) renamer
 * ========================================================================================================== */

// 0x10be4e10. Rename the use l (and the registers of an address expression) in instr of blk. flag: the caller
// may create a use node (SsaOptPushDef) when the current definition is a phi's
void __fastcall SsaLoptRenameRval(TUPLE* l, TUPLE* instr, BLOCK* blk, int flag)
{
    int hsh;
    OPTRENAME* top;
    int push;

    if (SSA_LVAL(l) != 0)
        return;
    if ((SSA_WORD(l) & 3) != 0)
        return;
    if (TKBIT(l) & 0x60) {
        if (l->u.mem.base != 0)
            SsaLoptRenameRval(l->u.mem.base, instr, blk, flag);
        if (l->u.mem.index != 0)
            SsaLoptRenameRval(l->u.mem.index, instr, blk, flag);
    }
    hsh = SsaOptHshLeaf(l);
    top = SsaOptTos(hsh, l);
    if (top != 0 && top->state != 3) {
        TUPLE* d = top->def;
        if ((SSA_WORD(d) & 3) == SSA_DEF && SSA_LVAL(d)->u.h.opcode == OPPHI && flag != 0)
            SsaOptPushDef(l, SSA_USE, instr, hsh, blk);
        if (SSA_DOMINATES(top->blk, blk)) {
            SsaOptWireRvalUse(l, instr, hsh, blk, top);
            return;
        }
        push = (SSA_WORD(l) & 3) != SSA_USE;
    } else {
        if (SsaLeafIsUnaliased(l)) {
            if (SsaDefThroughEquiv(l, instr, blk))
                return;
        }
        push = flag != 0;
    }
    if (push)
        SsaOptPushDef(l, SSA_USE, instr, hsh, blk);
}

// 0x10be4f90 regs: instr eax. For each memory/scalar source of instr: record `thread` in the kill list of the
// definition the source reads, so that killing that definition also kills thread
// SsaLeafIsUnaliased as c2 inlined it at both call sites in this function.
static __forceinline int SsaThreadLeafUnaliased(TUPLE* l)
{
    unsigned char k = l->u.h.kind;
    if (NoCodeGenPass != 0)
        return k == TK_REG || (k == TK_SYM && (SYM_BYTE40(l->u.sym.u.sym) & 4));
    if (k == TK_REG)
        return !(l->u.reg.reg->kind == SK_REG && TY_CLASS(l->u.h.type) == TYC_FLOAT);
    if (k == TK_SYM) {
        SYM* s = l->u.sym.u.sym;
        return s->base->equivNext == 0 &&
               (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA) &&
               (!(s->fl5 & 2) || !(s->fl6 & 0x80));
    }
    return 0;
}
// the original calls SsaDeriveLvalDef out of line here; a distinct noinline wrapper keeps it out of line
static __declspec(noinline) TUPLE* SsaThreadDeriveLvalDef(TUPLE* d)
{
    if (d == 0)
        return 0;
    return SsaDeriveLvalDef(d);
}
void __fastcall SsaThreadKillActions(TUPLE* instr, OPTRENAME* thread, int ctx)
{
    TUPLE* l;

    for (l = instr->u.instr.src; l != 0; l = l->u.h.next) {
        unsigned bit = TKBIT(l);
        if ((bit & 6) || (bit & 0x60)) {
            if (ctx == SSA_DEF) {
                if (SsaThreadLeafUnaliased(l) && (SSA_WORD(l) & 3) == SSA_USE)
                    continue;
            }
            if ((l->u.h.kind == TK_INDIR || (bit & 6)) && (SSA_WORD(l) & 3) != SSA_USE) {
                TUPLE* d = SSA_LVAL(l);
                OPTRENAME* defnode;
                KILLACT* k;
                KILLACT* old;

                if (d == 0) {
                    defnode = ssaDefMap[(unsigned)SSA_WORD(l) >> 2];
                } else {
                    if (SsaThreadLeafUnaliased(l) && (SSA_WORD(d) & 3) == SSA_USE)
                        continue;
                    if ((SSA_WORD(d) & 3) == SSA_DEF)
                        d = SsaThreadDeriveLvalDef(d);
                    defnode = ssaDefMap[(unsigned)SSA_WORD(d) >> 2];
                }
                k = (KILLACT*)getmem(0x17, sizeof(KILLACT));
                k->thread = thread;
                old = defnode->kills;
                defnode->kills = k;
                k->next = old ? old : 0;
            }
        }
    }
}

// 0x10be5140. Operations the killing walk (SsaOptKillReaching) skips
int __fastcall SsaOptIgnoreOperation(TUPLE* t)
{
    int op = t->u.h.opcode;

    if (op == OPARG || (t->u.h.kind == TK_TUPLIST && op == OPASM) || op == OPASSIGN || op == OPINTRINSIC ||
        op == OPEXITGOTO || op == OPRET || op == OPLEA || op == 0xf || op == 0x10 || op == 0xe || op == OPLOAD ||
        op == OPBRANCH || op == OPGOTO || op == OPCALL || t->u.h.kind == TK_EHINSTR)
        return 1;
    return 0;
}

// 0x10be51c0 regs: rs eax. A call's register-set result kills the current definition of each register in it
static __forceinline unsigned SsaSbvNextExInl(SBVITER* it);
void __fastcall SsaOptKillWithRegSet(TUPLE* rs, TUPLE* instr, BLOCK* blk)
{
    SBVITER it;
    unsigned r;

    for (r = SbvNextEx((SBV*)rs->u.set.value, &it); r != (unsigned)-1; r = SsaSbvNextExInl(&it)) {
        OPTRENAME* n = ssaOptUnaliasedRenameStack[SsaOptHshRegOrUnaliasedSym(&RegSym[r])];
        if (n != 0)
            n->state = 3;
    }
}

// 0x10be5280 regs: k ecx. Kill every live definition on the kill list (and what they thread)
__declspec(noinline) void __fastcall SsaOptKillWith(KILLACT* k)
{
    OPTRENAME* n;

    for (; k != 0 && (n = k->thread) != 0 && n->state != 3; k = k->next) {
        n->state = 3;
        if (n->kills != 0)
            SsaOptKillWith(n->kills);
    }
}

// SbvNextEx(0, it) as LTCG inlined it in the original
static __forceinline unsigned SsaSbvNextExInl(SBVITER* it)
{
    unsigned bits;
    int add;
    unsigned long i;
    unsigned r;
    if ((unsigned)it->bits == 0 && (unsigned)(it->bits >> 32) == 0) {
        if (!it->node)
            return -1;
        it->node = it->node->next;
        if (!it->node)
            return -1;
        it->bits = it->node->bits;
    }
    if ((unsigned)it->bits) {
        add = 0;
        bits = (unsigned)it->bits;
    } else {
        add = 32;
        bits = (unsigned)(it->bits >> 32);
    }
    if (!_BitScanForward(&i, bits))
        return -1;
    r = it->node->base + i + add;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}

// 0x10be52b0 regs: call eax. A call kills its register-set results and every aliased definition
void __fastcall SsaOptKillWithCall(TUPLE* call, BLOCK* blk)
{
    TUPLE* l;
    SBVITER it;
    unsigned h;

    for (l = call->u.instr.dst; l != 0; l = l->u.h.next)
        if (l->u.h.kind == TK_REGSET)
            SsaOptKillWithRegSet(l, call, blk);
    for (h = SbvNextEx(ssaOptAliasedBv, &it); h != (unsigned)-1; h = SsaSbvNextExInl(&it)) {
        OPTRENAME* n = ssaOptAliasedRenameStack[h];
        if (n != 0 && n->state != 3) {
            KILLACT* k;
            n->state = 3;
            for (k = n->kills; k != 0 && (n = k->thread) != 0 && n->state != 3; k = k->next) {
                n->state = 3;
                if (n->kills != 0)
                    SsaOptKillWith(n->kills);
            }
        }
    }
}

// 0x10be53a0 regs: l edi. A definition of the unaliased scalar l kills what is threaded to it, and the current
// definitions of its overlapping equivalents that interfere
void __fastcall SsaKillCurrentUnaliasedScalars(TUPLE* l)
{
    SYM* e;
    OPTRENAME* n = ssaOptUnaliasedRenameStack[SsaOptHshLeaf(l)];

    if (n != 0 && n->kills != 0)
        SsaOptKillWith(n->kills);
    for (e = SsaLeafSym(l)->base; e != 0; e = e->equivNext) {
        OPTRENAME* o = ssaOptUnaliasedRenameStack[SsaOptHshLeaf(l)];    // as compiled: the same leaf each time
        if (o != 0 && ItfPartialInterf(n->def, o->def) != 0)
            SsaOptKillWith(o->kills);
    }
}

// 0x10be5440 regs: l stack. A definition l kills each live aliased definition it interferes with
static __forceinline unsigned SsaSbvNextExInlKillAliased(SBVITER* it)
{
    unsigned bits;
    int add;
    unsigned long i;
    unsigned r;
    if (((unsigned)it->bits | (unsigned)(it->bits >> 32)) == 0) {
        if (!it->node)
            return -1;
        it->node = it->node->next;
        if (!it->node)
            return -1;
        it->bits = it->node->bits;
    }
    if ((unsigned)it->bits) {
        add = 0;
        bits = (unsigned)it->bits;
    } else {
        add = 32;
        bits = (unsigned)(it->bits >> 32);
    }
    if (!_BitScanForward(&i, bits))
        return -1;
    r = it->node->base + i + add;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}
void __fastcall SsaKillCurrentAliasedScalars(TUPLE* l)
{
    SBVITER it;
    unsigned h;

    for (h = SbvNextEx(ssaOptAliasedBv, &it); h != (unsigned)-1; h = SsaSbvNextExInlKillAliased(&it)) {
        OPTRENAME* n = ssaOptAliasedRenameStack[h];
        if (n != 0 && n->state != 3) {
            TUPLE* d = n->def;
            if (d->u.h.kind == TK_ICONST) {     // a hash proxy: its number is in +0x18
                int h2 = (int)d->u.icon.value;
                OPTRENAME* t2;
                if (!(SSA_LVAL(d)->u.h.iflags & 8))
                    t2 = ssaOptMachineOpsRenameStack[h2];
                else
                    t2 = ssaOptAliasedRenameStack[h2];
                while (t2 != 0 && t2->def->u.h.kind == TK_ICONST)
                    t2 = t2->prev;
                d = t2->def;
            }
            if (ItfPartialInterf(l, d) != 0) {
                n->state = 3;
                if (n->kills != 0)
                    SsaOptKillWith(n->kills);
            }
        }
    }
}

// 0x10be5540 regs: instr eax. instr's stores kill the definitions they overlap
static __forceinline int SsaLeafIsUnaliasedInl(TUPLE* l);
void __fastcall SsaOptKillReaching(TUPLE* instr, BLOCK* blk)
{
    TUPLE* l;

    if (instr->u.h.kind == TK_CALL) {
        SsaOptKillWithCall(instr, blk);
        return;
    }
    for (l = instr->u.instr.dst; l != 0; l = l->u.h.next) {
        if (SsaLeafIsUnaliasedInl(l))
            SsaKillCurrentUnaliasedScalars(l);
        if (l->u.h.kind == TK_INDIR || l->u.h.kind == TK_SYM)
            SsaKillCurrentAliasedScalars(l);
    }
}

// 0x10be55f0 regs: instr edi. Rename the unaliased scalar sources of instr (when flag; not for phis) and push a
// definition for each unaliased scalar it writes
static __forceinline int SsaLeafIsUnaliasedRenameInstr(TUPLE* l)
{
    unsigned char k = l->u.h.kind;
    if (NoCodeGenPass != 0)
        return k == TK_REG || (k == TK_SYM && (SYM_BYTE40(l->u.sym.u.sym) & 4));
    if (k == TK_REG)
        return !(l->u.reg.reg->kind == SK_REG && TY_CLASS(l->u.h.type) == TYC_FLOAT);
    if (k == TK_SYM) {
        SYM* s = l->u.sym.u.sym;
        return s->base->equivNext == 0 &&
               (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA) &&
               (!(s->fl5 & 2) || !(s->fl6 & 0x80));
    }
    return 0;
}
void __fastcall SsaLoptRenameInstrUnaliased(TUPLE* instr, BLOCK* blk, int flag)
{
    TUPLE* l;
    int hsh;

    if (flag != 0 && instr->u.h.opcode != OPPHI) {
        for (l = instr->u.instr.src; l != 0; l = l->u.h.next)
            if ((TKBIT(l) & 0x66) && SsaLeafIsUnaliasedRenameInstr(l))
                SsaLoptRenameRval(l, instr, blk, 0);
    }
    for (l = instr->u.instr.dst; l != 0; l = l->u.h.next) {
        if ((TKBIT(l) & 0x66) && SsaLeafIsUnaliasedRenameInstr(l)) {
            int hsh;
            if (l->u.h.kind == TK_ICONST)
                hsh = (int)l->u.icon.value;
            else {
                hsh = SsaOptHshLeaf(l);
                SSA_LVAL(l) = instr;
            }
            SsaOptPushDef(l, SSA_DEF, instr, hsh, blk);
        }
    }
}

/* ============================================================================================================
 * End of block, phi nodes, global renamer
 * ========================================================================================================== */

// 0x10be5770. End of block blk in the local renamer: every live definition made in blk is "virtually" placed in
// the dominance frontier (SsaInsertVirtualDominanceFrontier) and killed. The four sets are the aliased,
// unaliased and machine-op stacks (kinds 1/2, 4, 3).
// SbvNextEx(0, &it) as c2 inlined it here: the iterator state stays in memory.
static __forceinline int SsaOptEndBitScan64(unsigned __int64 w)
{
    unsigned lo = (unsigned)w, hi = (unsigned)(w >> 32);
    int add;
    unsigned long i;
    if (lo == 0) { add = 32; lo = hi; } else add = 0;
    if (_BitScanForward(&i, lo))
        return i + add;
    return -1;
}
static __forceinline unsigned SsaOptEndNext(SBVITER* it)
{
    int bit;
    unsigned r;
    if (it->bits == 0) {
        if (!it->node) return -1;
        it->node = it->node->next;
        if (!it->node) return -1;
        it->bits = it->node->bits;
    }
    bit = SsaOptEndBitScan64(it->bits);
    if (bit == -1) return -1;
    r = it->node->base + bit;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}
void __fastcall SsaOptEnd(BLOCK* blk, int unused1, int unused2)
{
    SBVITER it;
    unsigned h;

    for (h = SbvNextEx(ssaOptAliasedBv, &it); h != (unsigned)-1; h = SsaOptEndNext(&it)) {
        OPTRENAME* n = ssaOptAliasedRenameStack[h];
        if (n != 0) {
            if (n->state != 3 && n->blk == blk) {
                TUPLE* d = n->def;
                int kind = d->u.h.kind;
                if ((kind != TK_REG || d->u.reg.reg->kind != SK_REG || d->u.reg.reg->base != &FlagsSym) &&
                    ((TKBIT(d) & 6) == 0 || d->u.reg.sym->def == 0 || (kind == TK_REG && d->u.reg.reg->kind == SK_REG)))
                    if (kind == TK_INDIR)
                        SsaInsertVirtualDominanceFrontier(1, n->blk, n->hsh);
                    else
                        SsaInsertVirtualDominanceFrontier(2, n->blk, n->hsh);
            }
            n->state = 3;
        }
    }
    for (h = SbvNextEx(ssaOptUnaliasedBv, &it); h != (unsigned)-1; h = SsaOptEndNext(&it)) {
        OPTRENAME* n = ssaOptUnaliasedRenameStack[h];
        TUPLE* d = n->def;
        if (d != 0 && (SSA_WORD(d) & 3) != SSA_USE && n->state != 3 && n->blk == blk) {
            int kind = d->u.h.kind;
            if ((kind != TK_REG || d->u.reg.reg->kind != SK_REG || d->u.reg.reg->base != &FlagsSym) &&
                ((TKBIT(d) & 6) == 0 || d->u.reg.sym->def == 0 || (kind == TK_REG && d->u.reg.reg->kind == SK_REG)))
                SsaInsertVirtualDominanceFrontier(4, n->blk, n->hsh);
        }
        n->state = 3;
    }
    for (h = SbvNextEx(ssaOptMachineOpsBv, &it); h != (unsigned)-1; h = SsaOptEndNext(&it)) {
        OPTRENAME* n = ssaOptMachineOpsRenameStack[h];
        if (n != 0) {
            if (n->state != 3 && n->blk == blk) {
                TUPLE* d = n->def;
                int kind = d->u.h.kind;
                if ((kind != TK_REG || d->u.reg.reg->kind != SK_REG || d->u.reg.reg->base != &FlagsSym) &&
                    ((TKBIT(d) & 6) == 0 || d->u.reg.sym->def == 0 || (kind == TK_REG && d->u.reg.reg->kind == SK_REG)))
                    SsaInsertVirtualDominanceFrontier(3, n->blk, n->hsh);
            }
            n->state = 3;
        }
    }
}

// 0x10be5ab0 regs: blk esi. Link phi into blk's stream after the leading block/label tuples; the
// phi gets an SSA ordinal when flag
__declspec(noinline) void __fastcall SsaOptPutPhiInTupleStream(TUPLE* phi, BLOCK* blk, int flag)
{
    TUPLE* t;

    for (t = blk->first;
         (t->u.h.kind == TK_BLOCK || t->u.h.kind == TK_LABEL) && t != blk->end; t = t->u.h.next)
        ;
    phi->u.ins.prev = t->u.ins.prev;
    t->u.ins.prev = phi;
    phi->u.h.next = t;
    phi->u.ins.prev->u.h.next = phi;
    blk->n.flags |= 2;
    if (flag != 0) {
        ssaDefOrdinal++;
        SSA_WORD(phi) = ssaDefOrdinal * 4 | 1;
    } else
        SSA_WORD(phi) = 0;
}

// 0x10be5b10 regs: blk eax. phi (leaf, leaf, ... ) for a variable of leaf's type: one source per predecessor
TUPLE* __fastcall SsaOptMakeSimplePhiNode(TUPLE* leaf, BLOCK* blk)
{
    volatile int ty = leaf->u.h.type;
    TUPLE* phi = TupAlloc(TK_INSTR);
    GREDGE* p;
    TUPLE* c;

    phi->u.h.iflags |= 1;
    phi->u.h.opcode = OPPHI;
    phi->u.h.type = *(TY*)&ty;
    phi->u.instr.dst = 0;
    phi->u.instr.src = 0;
    phi->u.ins.x24.bb = blk;
    *(u8*)&phi->u.ins.seqno = 0;
    SSA_WORD(phi) = 0;
    for (p = blk->n.preds; p != 0; p = p->next_pred) {
        c = TupCopy(leaf);
        SSA_WORD(c) = 0;
        SSA_LVAL(c) = 0;
        TupAppendSrc(phi, c);
    }
    c = TupCopy(leaf);
    SSA_WORD(c) = 0;
    SSA_LVAL(c) = 0;
    TupAppendDst(phi, c);
    return phi;
}

// 0x10be5b90 regs: n eax. Insert a phi for the hash-numbered (machine-op / aliased) variable n into blk. Its
// destination is an integer constant leaf standing for the hash number
void __fastcall SsaOptInstantiateHshNoPhi(BLOCK* unused, BLOCK* blk, OPTRENAME* n, int flag)
{
    TUPLE* d = n->def;
    TY ty = d->u.h.type;
    TUPLE* phi = TupAlloc(TK_INSTR);
    TUPLE* c;
    int hsh;
    GREDGE* p;

    phi->u.h.iflags |= 1;
    phi->u.instr.dst = 0;
    phi->u.instr.src = 0;
    phi->u.h.opcode = OPPHI;
    phi->u.h.type = ty;
    hsh = n->hsh;
    c = TupAlloc(TK_ICONST);
    c->u.icon.value = hsh;
    c->u.h.opcode = OPICONST;
    c->u.h.type = 0x1004;
    phi->u.ins.x24.bb = blk;
    SSA_WORD(c) = 0;
    SSA_LVAL(c) = phi;
    TupAppendDst(phi, c);
    if (d->u.h.kind == TK_INDIR)
        phi->u.h.iflags |= 8;
    else if (d->u.h.kind == TK_ICONST && (SSA_LVAL(d)->u.h.iflags & 8))
        phi->u.h.iflags |= 8;
    else
        phi->u.h.iflags &= ~8;
    for (p = blk->n.preds; p != 0; p = p->next_pred) {
        TUPLE* cc = TupCopy(c);
        SSA_WORD(cc) = 0;
        SSA_LVAL(cc) = 0;
        TupAppendSrc(phi, cc);
    }
    SsaOptPutPhiInTupleStream(phi, blk, flag);
}

// 0x10be5c80 regs: blk eax. Page phis in at the top of blk: from the block's four phi sets (+0x148 unaliased,
// +0x14c aliased with a hash number, +0x150 aliased simple, +0x154 machine ops)
// The advance of SbvNextEx(0, &it) as c2 inlined it here: iterator state lives in registers across the loop.
static __forceinline unsigned SsaPageInPhisNext(SBVITER* it)
{
    SBVNODE* node = it->node;
    unsigned __int64 bits = it->bits;
    unsigned long i;
    unsigned r;
    unsigned b;
    int add;

    if (bits == 0) {
        if (!node)
            return -1;
        node = node->next;
        if (!node)
            return -1;
        bits = node->bits;
    }
    b = (unsigned)bits;
    if (b) {
        add = 0;
    } else {
        add = 32;
        b = (unsigned)(bits >> 32);
    }
    if (!_BitScanForward(&i, b))
        return -1;
    r = node->base + i + add;
    bits &= BIT_clear_masks[r & 63];
    it->node = node;
    it->bits = bits;
    return r;
}
void __fastcall SsaGoptPageInPhis(BLOCK* blk, BLOCK* unused, int flag)
{
    SBVITER it;
    unsigned h;

    if (BLK_PHISET(blk, SSA_PHIS_MACHOPS) != 0) {
        for (h = SbvNextEx(BLK_PHISET(blk, SSA_PHIS_MACHOPS), &it); h != (unsigned)-1; h = SsaPageInPhisNext(&it)) {
            OPTRENAME* n = ssaOptMachineOpsRenameStack[h];
            if (n != 0 && n->state != 3)
                SsaOptInstantiateHshNoPhi(0, blk, n, flag);
        }
    }
    if (BLK_PHISET(blk, SSA_PHIS_ALIASED_HSH) != 0) {
        for (h = SbvNextEx(BLK_PHISET(blk, SSA_PHIS_ALIASED_HSH), &it); h != (unsigned)-1; h = SsaPageInPhisNext(&it)) {
            OPTRENAME* n = ssaOptAliasedRenameStack[h];
            if (n != 0 && n->state != 3) {
                unsigned char k = n->def->u.h.kind;
                if (k == TK_INDIR || k == TK_ICONST)
                    SsaOptInstantiateHshNoPhi(0, blk, n, flag);
            }
        }
    }
    if (BLK_PHISET(blk, SSA_PHIS_ALIASED) != 0) {
        for (h = SbvNextEx(BLK_PHISET(blk, SSA_PHIS_ALIASED), &it); h != (unsigned)-1; h = SsaPageInPhisNext(&it)) {
            OPTRENAME* n = ssaOptAliasedRenameStack[h];
            if (n != 0 && n->state != 3) {
                unsigned char k = n->def->u.h.kind;
                if (k != TK_INDIR && k != TK_ICONST)
                    SsaOptPutPhiInTupleStream(SsaOptMakeSimplePhiNode(n->def, blk), blk, flag);
            }
        }
    }
    if (BLK_PHISET(blk, SSA_PHIS_UNALIASED) != 0) {
        for (h = SbvNextEx(BLK_PHISET(blk, SSA_PHIS_UNALIASED), &it); h != (unsigned)-1; h = SsaPageInPhisNext(&it)) {
            OPTRENAME* n = ssaOptUnaliasedRenameStack[h];
            if (n != 0)
                SsaOptPutPhiInTupleStream(SsaOptMakeSimplePhiNode(n->def, blk), blk, flag);
        }
    }
}

// 0x10be5f80 regs: instr eax. The top of the unaliased stack for instr's destination (0 if it is not unaliased)
static __forceinline int SsaLeafIsUnaliasedInl(TUPLE* l);
OPTRENAME* __fastcall SsaGoptProbeTos(TUPLE* instr, BLOCK* blk)
{
    TUPLE* l = instr->u.instr.dst;

    if (SsaLeafIsUnaliasedInl(l))
        return ssaOptUnaliasedRenameStack[ssaHshMap[(unsigned)SSA_WORD(l) >> 2]];
    return 0;
}

// 0x10be6020 regs: l eax. Pop leaf l's definition from its rename stack in the global renamer; returns the node
OPTRENAME* __fastcall SsaGoptPopDef(TUPLE* l, TUPLE* instr, BLOCK* blk)
{
    OPTRENAME** stk;
    int h;
    OPTRENAME* n;
    int unaliased;

    if (NoCodeGenPass != 0)
        unaliased = (l->u.h.kind == TK_REG || (l->u.h.kind == TK_SYM && (SYM_BYTE40(l->u.sym.u.sym) & 4)));
    else if (l->u.h.kind == TK_REG)
        unaliased = !(l->u.reg.reg->kind == SK_REG && TY_CLASS(l->u.h.type) == TYC_FLOAT);
    else if (l->u.h.kind == TK_SYM) {
        SYM* s = l->u.sym.u.sym;
        unaliased = s->base->equivNext == 0 &&
                    (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA) &&
                    (!(s->fl5 & 2) || !(s->fl6 & 0x80));
    } else
        unaliased = 0;

    if (unaliased)
        stk = ssaOptUnaliasedRenameStack;
    else {
        stk = ssaOptAliasedRenameStack;
        if ((l->u.h.iflags & 1) || l->u.h.kind == TK_EA)
            stk = ssaOptMachineOpsRenameStack;
        else if (l->u.h.kind == TK_ICONST) {    // hash proxy: the number is in the leaf
            if (!(SSA_LVAL(l)->u.h.iflags & 8))
                stk = ssaOptMachineOpsRenameStack;
            h = (int)l->u.icon.value;
            n = stk[h];
            stk[h] = n->prev;
            return n;
        }
    }
    h = ssaHshMap[(unsigned)SSA_WORD(l) >> 2];
    n = stk[h];
    stk[h] = n->prev;
    return n;
}

// 0x10be6120 regs: phi eax, idx ebx. Wire argument idx of phi to the current definition of its variable
#pragma inline_depth(0)
__declspec(noinline) void __fastcall SsaOptRenamePhiArg(TUPLE* phi, int idx)
{
    TUPLE* a = phi->u.instr.src;
    OPTRENAME* n;

    if (a->u.h.kind == TK_ICONST) {
        int h = (int)a->u.icon.value;
        if (phi->u.h.iflags & 8)
            n = ssaOptAliasedRenameStack[h];
        else
            n = ssaOptMachineOpsRenameStack[h];
    } else {
        int hsh = SsaOptHshLeaf(a);
        n = SsaOptTos(hsh, a);
    }
    if (n != 0 && n->state != 3) {
        int i = idx;
        while (i--)
            a = a->u.h.next;
        SSA_LVAL(a) = n->def;
        n->uses++;
    }
}
#pragma inline_depth()

// 0x10be6190 regs: arc ecx. For the edge a into its sink block, rename the phi arguments that belong to it
void __fastcall SsaGoptRenamePhis(ARC* a)
{
    BLOCK* d = (BLOCK*)a->e.dst;
    GREDGE* p;
    int idx = 0;
    TUPLE* t;

    for (p = d->n.preds; p != 0 && (GREDGE*)a != p; p = p->next_pred)
        idx++;
    t = d->first->u.h.next;
    if (t != d->end) {
        do {
            if (t->u.h.opcode == OPPHI)
                SsaOptRenamePhiArg(t, idx);
            else if (t->u.h.kind != TK_LABEL)
                return;
            t = t->u.h.next;
        } while (t != d->end);
    }
}

// 0x10be61f0 regs: entry edi. Push the entry's formal parameters (unaliased ones) as the first definitions
static __forceinline int SsaLeafIsUnaliasedInl(TUPLE* l);
void __fastcall SsaLoptPushEntryTup(TUPLE* entry, BLOCK* blk, int unused)
{
    TUPLE* l;

    for (l = (TUPLE*)entry->u.ins.x24.formals; l != 0; l = l->u.h.next) {
        if (SsaLeafIsUnaliasedInl(l)) {
            int hsh = SsaOptHshLeaf(l);
            SsaOptPushDef(l, SSA_USE, entry, hsh, blk);
        }
    }
}

// 0x10be62a0 regs: f eax. Local (per block) renaming over the whole function; with flag also SsaOptEnd per block
void __fastcall SsaLoptRename(FUNC* f, int unused, int flag)
{
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (t->u.h.kind == TK_ENTRY)
                SsaLoptPushEntryTup(t, b, 0);
            if (SsaInstrIsInteresting(t))
                SsaLoptRenameInstrUnaliased(t, b, SsaInstrIsInteresting(t));
        }
        if (SsaWantOpRhos)
            SsaLoptTerminatePartials(b, 0);
        if (flag != 0)
            SsaOptEnd(b, 0, 0);
        SbvFreeListInl(ssaOptUnaliasedBv);
    }
    freememInl(0x18);
}

// 0x10be64a0 regs: leaf eax, node esi. A use of leaf that sees a phi definition is renamed through the phi
// (a use node is pushed) unless leaf is unaliased; then the link is cleared
static __forceinline int SsaLeafIsUnaliasedInl(TUPLE* l);
void __fastcall SsaGoptCseWithPhi(BLOCK* blk, TUPLE* instr, TUPLE* leaf, OPTRENAME* node)
{
    if ((SSA_WORD(node->def) & 3) == SSA_DEF && SSA_LVAL(node->def)->u.h.opcode == OPPHI) {
        if (!SsaLeafIsUnaliasedInl(leaf)) {
            SsaOptPushDef(leaf, SSA_USE, instr, node->hsh, blk);
            return;
        }
    }
    SSA_WORD(leaf) = 0;
}

// 0x10be6550 regs: instr edi. Rename an operation (instr) itself: an instruction that has an SSA ordinal
void __fastcall SsaGoptRenameOperation(TUPLE* instr, BLOCK* blk)
{
    __declspec(noinline) OPTRENAME* __fastcall SsaOptTos(int hsh, TUPLE* l);
    unsigned w, o, w2;
    int hsh;
    OPTRENAME* n;

    if (!SsaOptIgnoreOperation(instr)) {
        w = SSA_WORD(instr);
        o = w >> 2;

        if (o != 0) {
            if ((w & 3) == 0) {
                w2 = SSA_WORD((TUPLE*)w);
                if ((w2 & 3) == 0)
                    w2 = SSA_WORD((TUPLE*)w2);
                o = w2 >> 2;
            }
            hsh = ssaHshMap[o];
            n = SsaOptTos(hsh, instr);
            if (n != 0 && n->state != 3) {
                SSA_WORD(instr) = (int)n->def;
                n->uses++;
            } else {
                n = SsaOptPushDef(instr, SSA_USE, instr, hsh, blk);
                SsaThreadKillActions(instr, n, SSA_DEF);
            }
        }
    }
}

// 0x10be65d0 regs: instr edi. Push definitions for instr's destinations. flag 0: the unaliased scalars only;
// otherwise every renameable destination (and a phi's hash-number constant)
void __fastcall SsaGoptRenameLvals(BLOCK* blk, TUPLE* instr, int flag)
{
    __forceinline int SsaLeafIsUnaliased(TUPLE* l);
    TUPLE* l = instr->u.instr.dst;

    if (flag == 0) {
        for (; l != 0; l = l->u.h.next)
            if (SSA_RENAMEABLE(l) && SsaLeafIsUnaliased(l))
                SsaOptPushDef(l, SSA_DEF, instr, ssaHshMap[(unsigned)SSA_WORD(l) >> 2], blk);
    } else {
        for (; l != 0; l = l->u.h.next) {
            unsigned bit = TKBIT(l);
            if ((bit & 6) == 0 || l->u.reg.sym->def == 0 || l->u.h.kind == TK_REG) {
                if ((bit & 6) == 0 && (bit & 0x60) == 0) {
                    if (l->u.h.kind == TK_ICONST) {
                        SsaOptPushDef(l, SSA_DEF, instr, (int)l->u.icon.value, blk);
                        return;
                    }
                } else
                    SsaOptPushDef(l, SSA_DEF, instr, ssaHshMap[(unsigned)SSA_WORD(l) >> 2], blk);
            }
        }
    }
}

// 0x10be6730 regs: leaf edi. Rename the use leaf in instr of blk by its definition's hash number
void __fastcall SsaGoptRenameRval(BLOCK* blk, TUPLE* instr, TUPLE* leaf, int flag)
{
    TUPLE* d = SSA_LVAL(leaf);
    unsigned o;
    int hsh;
    OPTRENAME* n;

    if (d != 0) {
        if ((SSA_WORD(d) & 3) == SSA_DEF)
            return;
        o = (unsigned)SSA_WORD(d) >> 2;
        if (o == 0)
            o = (unsigned)SSA_WORD(SSA_LVAL(d)) >> 2;
    } else
        o = (unsigned)SSA_WORD(leaf) >> 2;
    hsh = ssaHshMap[o];
    n = SsaOptTos(hsh, leaf);
    if (n != 0 && n->state != 3 && SSA_DOMINATES(n->blk, blk)) {
        SsaOptWireRvalUse(leaf, instr, hsh, blk, n);
        SsaGoptCseWithPhi(blk, instr, leaf, n);
        return;
    }
    if (flag != 0 && !SsaLeafIsUnaliased(leaf))
        SsaOptPushDef(leaf, SSA_USE, instr, hsh, blk);
}

// 0x10be6850 regs: flag eax. Rename (flag) or just wire (no flag) the uses of instr
static __forceinline int SsaLeafIsUnaliasedInl(TUPLE* l)
{
    unsigned char k = l->u.h.kind;
    if (NoCodeGenPass != 0)
        return k == TK_REG || (k == TK_SYM && (SYM_BYTE40(l->u.sym.u.sym) & 4));
    if (k == TK_REG)
        return !(l->u.reg.reg->kind == SK_REG && TY_CLASS(l->u.h.type) == TYC_FLOAT);
    if (k == TK_SYM) {
        SYM* s = l->u.sym.u.sym;
        return s->base->equivNext == 0 &&
               (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA) &&
               (!(s->fl5 & 2) || !(s->fl6 & 0x80));
    }
    return 0;
}
void __fastcall SsaGoptRenameRvals(BLOCK* blk, TUPLE* instr, int flag)
{
    TUPLE* l;

    if (instr->u.h.opcode == 0x1cd)
        return;
    if (flag != 0) {
        for (l = instr->u.instr.src; l != 0; l = l->u.h.next)
            if (SSA_RENAMEABLE(l))
                SsaGoptRenameRval(blk, instr, l, flag);
    } else {
        for (l = instr->u.instr.src; l != 0; l = l->u.h.next) {
            if (SSA_RENAMEABLE(l) && SsaLeafIsUnaliasedInl(l)) {
                int hsh = SsaOptHshLeaf(l);
                OPTRENAME* n = SsaOptTos(hsh, l);
                if (n != 0 && n->state != 3 && FbvTestBit(n->blk->number, blk->dom)) {
                    SsaOptWireRvalUse(l, instr, hsh, blk, n);
                    SSA_WORD(l) = 0;
                }
            }
        }
    }
}

// 0x10be69d0. Pop the definitions instr pushed (global renamer, with the aliased kinds); returns the last
// destination's node
OPTRENAME* __fastcall SsaGoptPopTup(TUPLE* instr, BLOCK* blk)
{
    OPTRENAME* r = 0;
    TUPLE* l;

    if (instr->u.h.opcode != OPPHI) {
        if ((SSA_WORD(instr) & 3) != 0)
            SsaGoptPopDef(instr, instr, blk);
        for (l = instr->u.instr.src; l != 0; l = l->u.h.next)
            if (SSA_RENAMEABLE(l) && (SSA_WORD(l) & 3) != 0 && !SsaLeafIsUnaliasedInl(l))
                SsaGoptPopDef(l, instr, blk);
    }
    for (l = instr->u.instr.dst; l != 0; l = l->u.h.next) {
        unsigned bit = TKBIT(l);
        if (((bit & 6) == 0 || l->u.reg.sym->def == 0 || l->u.h.kind == TK_REG) &&
            ((bit & 6) || (bit & 0x60) || (instr->u.h.opcode == OPPHI && l->u.h.kind == TK_ICONST)) &&
            (SSA_WORD(l) & 3) != 0)
            r = SsaGoptPopDef(l, instr, blk);
    }
    return r;
}

// 0x10be6b30 regs: instr eax. Pop instr's unaliased destinations
OPTRENAME* __fastcall SsaGoptPopUnaliased(TUPLE* instr, BLOCK* blk)
{
    OPTRENAME* r = 0;
    TUPLE* l;

    for (l = instr->u.instr.dst; l != 0; l = l->u.h.next)
        if (SSA_RENAMEABLE(l) && (SSA_WORD(l) & 3) != 0)
            r = SsaGoptPopDef(l, instr, blk);
    return r;
}

// 0x10be6b80 regs: blk eax. Pop, in reverse order, the definitions of every instruction of blk
void __fastcall SsaOptPop(BLOCK* blk, int flag)
{
    TUPLE* first = blk->first;
    TUPLE* t = blk->end->u.ins.prev;

    while (t != first) {
        TUPLE* prev = t->u.ins.prev;
        if (SsaInstrIsInteresting(t)) {
            OPTRENAME* r = flag != 0 ? SsaGoptPopTup(t, blk) : SsaGoptPopUnaliased(t, blk);
            if (r != 0 && t->u.h.opcode == OPPHI && r->uses == 0) {
                OPTRENAME* p = SsaGoptProbeTos(t, blk);
                if (p != 0)
                    p->uses--;
            }
        }
        t = prev;
    }
}

// 0x10be6c60 regs: blk ecx. The global renamer: walk blk's instructions (rename uses, kill, push defs), recurse
// into unvisited successors (paging phis in and wiring the edge's phi arguments), then pop. flag: rename
// aliased operands too
void __fastcall SsaGoptOptimize(BLOCK* blk, int unused, int flag)
{
    TUPLE* t;
    GREDGE* e;

    for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
        if (!SsaInstrIsInteresting(t))
            continue;
        if (t->u.h.opcode == OPPHI) {
            TUPLE* l = t->u.instr.dst;
            int hsh;
            SSA_LVAL(l) = t;
            if (l->u.h.kind == TK_ICONST)
                hsh = (int)l->u.icon.value;
            else
                hsh = SsaOptHshLeaf(l);
            SsaOptPushDef(l, SSA_DEF, t, hsh, blk);
        } else if (flag == 0) {
            SsaGoptRenameRvals(blk, t, 0);
            SsaGoptRenameLvals(blk, t, 0);
        } else {
            SsaGoptRenameRvals(blk, t, flag);
            SsaGoptRenameOperation(t, blk);
            SsaOptKillReaching(t, blk);
            SsaGoptRenameLvals(blk, t, flag);
        }
    }
    for (e = blk->n.succs; e != 0; e = e->next_succ) {
        BLOCK* s = (BLOCK*)e->dst;
        if (!(s->n.flags & 1))
            SsaGoptPageInPhis(s, 0, flag);
        if (s->n.flags & 2)
            SsaGoptRenamePhis((ARC*)e);
        if (!(s->n.flags & 1)) {
            s->n.flags |= 1;
            SsaGoptOptimize(s, unused, flag);
        }
    }
    SsaOptPop(blk, flag);
}

// 0x10be6de0 regs: kind of reset: free the rename-stack pool and make a fresh unaliased stack
__declspec(noinline) void __fastcall SsaGoptResetStack(int unused)
{
    freememInl(0x17);
    ssaOptUnaliasedRenameStack = (OPTRENAME**)getmem(0x17, SsaUnaliasedHshTableSize * 4);
    SbvFreeList(ssaOptUnaliasedBv);
}

// 0x10be6e40 regs: f eax. Push the entry's formal parameters (unaliased) for the global renamer
static __forceinline int SsaLeafIsUnaliasedInl(TUPLE* l);
void __fastcall SsaGoptPushEntry(FUNC* f, int unused)
{
    BLOCK* b = (BLOCK*)f->fg->g.first;
    TUPLE* entry;
    TUPLE* l;

    // first TK_ENTRY of the entry block (the stream from b->first on); 0 if none
    {
        TUPLE* e = (TUPLE*)b->first;
        entry = 0;
        while (e != 0 && e->u.h.kind != TK_ENTRY)
            e = e->u.h.next;
        if (e != 0)
            entry = e;
    }
    for (l = (TUPLE*)entry->u.ins.x24.formals; l != 0; l = l->u.h.next) {
        if (SsaLeafIsUnaliasedInl(l)) {
            SSA_LVAL(l) = entry;
            SsaOptPushDef(l, SSA_USE, entry, ssaHshMap[(unsigned)SSA_WORD(l) >> 2], b);
        }
    }
}

// 0x10be6f10 regs: f esi, a edi. Rename the whole function: the local pass, then the global one from the entry
void __fastcall SsaGoptRename(FUNC* f, int a, int unused)
{
    SsaCurrentFunc = f;
    SsaLoptRename(f, 0, a);
    SsaFormIsValid = 1;
    if (SsaOptPhiCnt >= SsaDefTableSize / 2)
        SsaRealloc(0);
    SsaGoptResetStack(0);
    SsaGoptPushEntry(f, 0);
    ((BLOCK*)f->fg->g.first)->n.flags |= 1;
    SsaGoptOptimize((BLOCK*)f->fg->g.first, a, 0);
}

// 0x10be6f70 regs: f edi. Set up the rename state: stacks, bit vectors, hash tables, maps; clear block marks
void __fastcall SsaOptRenameInit(FUNC* f, int unused)
{
    BLOCK* b;

    freememInl(0x17);
    ssaOptUnaliasedRenameStack = (OPTRENAME**)getmem(0x17, SsaUnaliasedHshTableSize * 4);
    SsaComPlusDontRename = SbvCreateInl(0x16);
    ssaOptUnaliasedBv = SbvCreateInl(0x16);
    ssaOptAliasedBv = SbvCreateInl(0x16);
    ssaOptMachineOpsBv = SbvCreateInl(0x16);
    ssaOptUnaliasedHsh = (SSAHSHNODE**)getmem(0x16, 0xd3 * 4);
    ssaHshMap = (int*)getmem(0x16, SsaDefTableSize * 4);
    ssaDefMap = (OPTRENAME**)getmem(0x16, SsaDefTableSize * 4);
    ssaDefOrdinal = 0;
    SsaAliasedHshNo = 0;
    SsaUnaliasedHshNo = 0;
    SsaMachineOpsHshNo = 0;
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
        b->n.flags &= ~1u;
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
        BLK_PHISET(b, SSA_PHIS_UNALIASED) = 0;
}

/* ============================================================================================================
 * Table growth, useless phis, initialization, driver, use vectors
 * ========================================================================================================== */

// 0x10be7100. Grow the def/hash/rename tables by SsaOptPhiCnt entries (phis added after the first estimate)
void __fastcall SsaRealloc(int unused)
{
    int* oldHsh = ssaHshMap;
    OPTRENAME** oldDef = ssaDefMap;
    OPTRENAME** oldStk = ssaOptUnaliasedRenameStack;
    int phis = SsaOptPhiCnt;

    ssaHshMap = (int*)getmem(0x16, (SsaDefTableSize + phis) * 4);
    ssaDefMap = (OPTRENAME**)getmem(0x16, (SsaDefTableSize + phis) * 4);
    ssaOptUnaliasedRenameStack = (OPTRENAME**)getmem(0x17, (SsaUnaliasedHshTableSize + phis) * 4);
    memcpy(ssaHshMap, oldHsh, SsaDefTableSize * 4);
    memcpy(ssaDefMap, oldDef, SsaDefTableSize * 4);
    memcpy(ssaOptUnaliasedRenameStack, oldStk, SsaUnaliasedHshTableSize * 4);
}

// 0x10be71c0 regs: x eax, leaf stack. If x is not marked (seqno low byte 0), look the leaf up among x's
// sources; either way (partly) unwire the leaf: clear its ssa word (unmarked) or its lval link (marked)
__declspec(noinline) void __fastcall SsaPotentialPRE(TUPLE* x, TUPLE* leaf)
{
    if (*(u8*)&x->u.ins.seqno != 0) {
        SSA_LVAL(leaf) = 0;
        return;
    }
    {
        TUPLE* a;
        for (a = x->u.instr.src; a != 0 && SSA_LVAL(a) != leaf; a = a->u.h.next)
            ;
        SSA_WORD(leaf) = 0;
    }
}

// 0x10be71f0 regs: l esi. Redirect the lval link of l past a def that is a use node (or a phi marked useless)
void __fastcall SsaEditEdge(TUPLE* l, TUPLE* instr)
{
    TUPLE* v = 0;

    if ((SSA_WORD(l) & 3) == SSA_USE) {
        TUPLE* d = SSA_LVAL(SSA_LVAL(l));
        if (*(u8*)&d->u.ins.seqno == 0) {
            TUPLE* a;
            for (a = d->u.instr.src; a != 0; a = a->u.h.next) {
                if (SSA_LVAL(a) == l) {
                    SSA_WORD(l) &= ~3;
                    return;
                }
            }
            SSA_WORD(l) = 0;
            return;
        }
    } else {
        TUPLE* d = SSA_LVAL(l);
        if ((TKBIT(d) & 0x1ffe) && (SSA_WORD(d) & 3) == SSA_USE && SSA_LVAL(d) != 0 &&
            SSA_LVAL(d)->u.h.kind != TK_ENTRY)
            SsaPotentialPRE(SSA_LVAL(d), d);
        if ((SSA_WORD(SSA_LVAL(l)) & 3) != 0)
            return;
        v = SSA_LVAL(SSA_LVAL(l));
    }
    SSA_LVAL(l) = v;
}

// 0x10be7270 regs: f eax. For every operand in the function: cut links to phis marked useless
__declspec(noinline) void __fastcall SsaEditEdge(TUPLE* l, TUPLE* instr);
void __fastcall SsaGoptPartial(FUNC* f)
{
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.last; b != 0; b = (BLOCK*)b->n.prev) {
        TUPLE* first = b->first;
        TUPLE* t = b->end->u.ins.prev;

        while (t != first) {
            TUPLE* prev = t->u.ins.prev;
            if ((t->u.h.iflags & 1) &&
                !(t->u.h.kind == TK_TUPLIST && t->u.h.opcode == OPASM) &&
                t->u.h.opcode != 0x2c7 && t->u.h.opcode != 0x2c5 &&
                t->u.h.opcode != 0x2c0 && t->u.h.opcode != 0x2c6 &&
                (t->u.h.opcode == 0x2d9 || t->u.h.opcode == 0x2d6 ||
                 t->u.h.opcode == 0x2f1 || t->u.h.opcode == 0x2e5 ||
                 t->u.h.kind != TK_EHINSTR ||
                 t->u.h.opcode == 0x2d3 || t->u.h.opcode == 0x2d1 ||
                 t->u.h.opcode == 0x2d5)) {
                TUPLE* l;
                unsigned w;
                for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                    if ((TKBIT(l) & 0x66) || (t->u.h.opcode == OPPHI && l->u.h.kind == TK_ICONST)) {
                        TUPLE* d;
                        TUPLE* p;
                        if (SSA_LVAL(l) != 0)
                            SsaEditEdge(l, t);
                        d = SSA_LVAL(l);
                        if (d != 0 && (SSA_WORD(d) & 3) == SSA_DEF && (p = SSA_LVAL(d)) != 0 &&
                            p->u.h.opcode == OPPHI && *(u8*)&p->u.ins.seqno != 0)
                            SSA_LVAL(l) = 0;
                    }
                }
                w = SSA_WORD(t);
                if ((w & 3) == 0 && w != 0 && (SSA_WORD((TUPLE*)w) & 3) == SSA_DEF) {
                    TUPLE* p = SSA_LVAL((TUPLE*)w);
                    if (p != 0 && p->u.h.opcode == OPPHI && *(u8*)&p->u.ins.seqno != 0)
                        SSA_WORD(t) = 0;
                }
            }
            t = prev;
        }
    }
}

// 0x10be73f0 regs: f eax. A phi with an argument that has no definition is useless: mark it (seqno low byte 1)
void __fastcall SsaMarkInitialUselessPhis(FUNC* f)
{
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.last; b != 0; b = (BLOCK*)b->n.prev) {
        TUPLE* t;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (t->u.h.opcode == OPPHI) {
                TUPLE* a;
                for (a = t->u.instr.src; a != 0; a = a->u.h.next) {
                    if (SSA_LVAL(a) == 0) {
                        *(u8*)&t->u.ins.seqno = 1;
                        break;
                    }
                }
            }
        }
    }
}

// 0x10be7450. Is phi's web useless (reaches a marked phi / an undefined argument)? seen: blocks visited
int __fastcall SsaMarkWeb(TUPLE* phi, SBV* seen)
{
    unsigned n;

    if (*(u8*)&phi->u.ins.seqno != 0)
        goto ret1;
    n = phi->u.ins.x24.bb->number;
    if (!SbvTestBit(seen, n)) {
        SbvSetBitGInl(n, seen);
        if (phi->u.instr.src != 0) {
            TUPLE* d = SSA_LVAL(phi->u.instr.src);
            if (d == 0)
                goto ret1;
            if ((SSA_WORD(d) & 3) == SSA_DEF && (d = SSA_LVAL(d)) != 0 && d->u.h.opcode == OPPHI)
                return SsaMarkWeb(d, seen) != 0;
        }
    }
    return 0;
ret1:
    return 1;
}

// 0x10be74e0. Depth first over b and its successors: mark the webs of the not yet marked phis (last first)
void __fastcall SsaMarkWebsOfUselessPhis(BLOCK* b, SBV* seen)
{
    GREDGE* e;
    TUPLE* t;

    b->n.flags |= 1;
    for (e = b->n.succs; e != 0; e = e->next_succ)
        if (!(((BLOCK*)e->dst)->n.flags & 1))
            SsaMarkWebsOfUselessPhis((BLOCK*)e->dst, seen);
    for (t = b->end->u.ins.prev; t != b->first; t = t->u.ins.prev) {
        if (t->u.h.opcode == OPPHI && *(u8*)&t->u.ins.seqno == 0) {
            TUPLE* a;
            SbvFreeListInl(seen);
            for (a = t->u.instr.src; a != 0; a = a->u.h.next)
                if (SsaMarkWeb(t, seen))
                    *(u8*)&t->u.ins.seqno = 1;
        }
    }
}

// 0x10be75b0 regs: f eax. Remove (and free) the phis marked useless
void __fastcall SsaRemoveDeadPhis(FUNC* f)
{
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* first = b->first;
        TUPLE* end = b->end;
        TUPLE* t = first->u.h.next;
        while (t != end) {
            TUPLE* next = t->u.h.next;
            if (t->u.h.opcode == OPPHI && *(u8*)&t->u.ins.seqno != 0) {
                if (t->u.ins.prev != 0)
                    t->u.ins.prev->u.h.next = t->u.h.next;
                if (t->u.h.next != 0)
                    t->u.h.next->u.ins.prev = t->u.ins.prev;
                t->u.ins.prev = 0;
                t->u.h.next = 0;
                TupFree(t);
            }
            t = next;
        }
    }
}

// 0x10be7620 regs: f esi. Find the phis that are not partially available (useless webs) and remove them
void __fastcall SsaPartiallyAvailable(FUNC* f, int unused)
{
    BLOCK* b;
    SBV* seen;

    SsaMarkInitialUselessPhis(f);
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
        b->n.flags &= ~1u;
    seen = SbvCreateInl(0x18);
    SsaMarkWebsOfUselessPhis((BLOCK*)f->fg->g.first, seen);
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
        b->n.flags &= ~1u;
    SsaGoptPartial(f);
    SsaRemoveDeadPhis(f);
}

// 0x10be76a0 regs: instr eax. Count the SSA names instr needs and clear its SSA links; mark every symbol an
// intrinsic's points-at sets can touch as possibly aliased
void __fastcall SsaOptInitializeInstr(TUPLE* instr, int unused)
{
    int pass;
    TUPLE* l;

    SSA_WORD(instr) = 0;
    for (pass = 0; pass < 2; pass++) {
        for (l = pass == 0 ? instr->u.instr.src : instr->u.instr.dst; l != 0; l = l->u.h.next) {
            if (TKBIT(l) & 0x1ffe) {
                SSA_LVAL(l) = 0;
                SSA_WORD(l) = 0;
            }
            if (l->u.h.kind == TK_DATAADDR) {
                SYM* e;
                for (e = l->u.sym.u.sym->base; e != 0; e = e->equivNext)
                    e->fl6 |= 0x80;
            }
            if (l->u.h.kind == TK_REG)
                SsaDefTableSize++;
            else if (l->u.h.kind == TK_SYM) {
                SYM* s = l->u.sym.u.sym;
                if (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA ||
                    (NoCodeGenPass != 0 && (SYM_BYTE40(s) & 4)))
                    SsaDefTableSize++;
            }
        }
    }
    if (instr->u.h.kind == TK_INTRINSIC &&
        (instr->u.intrin.intrin == 0xdb || instr->u.intrin.intrin == 0x11e || instr->u.intrin.intrin == 0x14c)) {
        for (l = instr->u.instr.dst; l != 0; l = l->u.h.next) {
            if (l->u.h.kind == TK_SYMSET) {
                unsigned pas = l->u.set.value;
                PASNODE* node;
                PASNODE* outer = 0;
                if (NextPasIndex <= pas)
                    pas = PASMap[pas - NextPasIndex].pas;
                node = PointsAtSets[pas];
                while (node != 0) {
                    SYM* e = node->sym;
                    PASNODE* cur = node;
                    if (e->kind == SK_12) {
                        cur = e->pasList;
                        outer = node;
                        if (cur == 0) {
                            node = node->next;
                            continue;
                        }
                        e = cur->sym;
                    }
                    do {
                        e->fl6 |= 0x80;
                        e = e->equivNext;
                    } while (e != 0);
                    node = cur->next;
                    if (node == 0 && outer != 0) {
                        node = outer->next;
                        outer = 0;
                    }
                }
            }
        }
    }
}

// 0x10be77f0. Per function set-up for SSA: initialize every instruction, count names, size the tables.
// *hasMerge: some block has two or more predecessors; *ssatos: number of dominator-tree roots (ssapdl)
void __fastcall SsaOptInitialize(FUNC* f, int* ssatosOut, int* hasMerge, int unused)
{
    BLOCK* b;
    int formals = 0;

    ssatos = 0;
    ssaPhis = 0;
    *hasMerge = 0;
    SsaOptPhiCnt = 0;
    SsaDefTableSize = 0;
    SsaAliasedHshTableSize = 0;
    SsaMachineOpsHshTableSize = 0;
    SsaCurrentVarLimit = 0x20000;
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        BLK_AT(b, 0x130) = 0;
        BLK_AT(b, 0x138) = 0;
        BLK_AT(b, 0x134) = 0;
        if (b->n.preds != 0 && b->n.preds->next_pred != 0)
            *hasMerge = 1;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (t->u.h.iflags & 1) {
                TUPLE* u;
                SsaOptInitializeInstr(t, 0);
                if (t->u.h.kind == TK_TUPLIST) {
                    for (u = t->u.tl.list; u != 0; u = u->u.h.next)
                        if (u->u.h.iflags & 1)
                            SsaOptInitializeInstr(u, 0);
                }
                if (t->u.h.opcode == OPASSUME) {
                    for (u = (TUPLE*)t->u.eh.aux; u != 0; u = u->u.h.next)
                        if (u->u.h.iflags & 1)
                            SsaOptInitializeInstr(u, 0);
                }
            }
            if (t->u.h.kind == TK_ENTRY) {
                TUPLE* l;
                for (l = (TUPLE*)t->u.ins.x24.formals; l != 0; l = l->u.h.next) {
                    SSA_LVAL(l) = 0;
                    SSA_WORD(l) = 0;
                    if (TKBIT(l) & 0x66)
                        formals++;
                }
            }
        }
    }
    SsaDefTableSize = (SsaDefTableSize + formals) * 2 + 0x40;
    SsaUnaliasedHshTableSize = SsaDefTableSize / 2;
    SsaFormIsValid = 0;
    *ssatosOut = 0;
    if (*hasMerge != 0) {
        ssapdl = (BLOCK**)getmem(0x16, FgBlockCount * 4);
        ssaBlockUniv = (BLOCK**)getmem(0x16, FgBlockCount * 4);
        ssaDomTreeChildren = (void**)getmem(0x16, FgBlockCount * 4);
        ssaIDF = SbvCreateInl(0x16);
        for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
            b->n.flags &= ~1u;
        for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
            b->n.flags &= ~2u;
        SsaDeriveDomTree((BLOCK*)f->fg->g.first);
        for (b = (BLOCK*)f->fg->g.last; b != 0; b = (BLOCK*)b->n.prev) {
            if (BLK_AT(b, 0x134) == 0) {
                ssapdl[ssatos] = b;
                ssatos++;
            }
        }
        *ssatosOut = ssatos;
    }
}

// 0x10be7a40. Grow the aliased and machine-op rename stacks by 0x20000 entries
void __fastcall SsaIncreaseCurrentVarLimit(void)
{
    int newLimit = SsaCurrentVarLimit + 0x20000;
    OPTRENAME** old;

    old = ssaOptAliasedRenameStack;
    if (old != 0) {
        ssaOptAliasedRenameStack = (OPTRENAME**)getmem(0x17, newLimit * 4);
        memcpy(ssaOptAliasedRenameStack, old, SsaCurrentVarLimit * 4);
    }
    old = ssaOptMachineOpsRenameStack;
    if (old != 0) {
        ssaOptMachineOpsRenameStack = (OPTRENAME**)getmem(0x17, newLimit * 4);
        memcpy(ssaOptMachineOpsRenameStack, old, SsaCurrentVarLimit * 4);
    }
    SsaCurrentVarLimit = newLimit;
}

// 0x10be7ad0 regs: f eax. After renaming: remove useless phis, then give every use its definition (lval link)
void __fastcall SsaPostPass(FUNC* f, int unused1, int unused2)
{
    BLOCK* b;

    SsaPartiallyAvailable(f, 0);
    for (b = (BLOCK*)f->fg->g.last; b != 0; b = (BLOCK*)b->n.prev) {
        TUPLE* first = b->first;
        TUPLE* end = b->end;
        TUPLE* t = first->u.h.next;
        while (t != end) {
            TUPLE* next = t->u.h.next;
            if (t->u.h.iflags & 1) {
                TUPLE* l;
                for (l = t->u.instr.src; l != 0; l = l->u.h.next)
                    if ((TKBIT(l) & 0x66) && (SSA_WORD(l) & 3) == SSA_USE)
                        SSA_LVAL(l) = t;
            } else if (t->u.h.kind == TK_ENTRY) {
                TUPLE* l;
                for (l = (TUPLE*)t->u.ins.x24.formals; l != 0; l = l->u.h.next)
                    if (SsaLeafIsUnaliased(l))
                        SSA_LVAL(l) = t;
            }
            t = next;
        }
    }
}

// 0x10be7c00 regs: f eax. Finish the SSA build: post pass, free the pools of the SSA tables
void __fastcall SsaOptShit(FUNC* f, int unused1, int unused2)
{
    SsaPostPass(f, 0, 0);
    freememInl(0x15);
    freememInl(0x16);
    freememInl(0x17);
    freememInl(0x18);
    freememInl(0x19);
    SsaFormIsValid = 1;
}

// 0x10be7d40 regs: f eax. Mark the base of every unaliased use that has no definition as "don't rename"
void __fastcall SsaOptIncludeAllUnaliasedUses(FUNC* f)
{
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (SsaInstrIsInteresting(t)) {
                TUPLE* l;
                for (l = t->u.instr.src; l != 0; l = l->u.h.next)
                    if (SsaLeafIsUnaliased(l) && SSA_LVAL(l) == 0)
                        SbvSetBitGInl(l->u.reg.sym->base->key, SsaComPlusDontRename);
            }
        }
    }
}

// 0x10be7ee0 regs: f ecx, wantOpRhos eax, shit stack. Build SSA form for f
#pragma inline_depth(0)
void __fastcall SsaOptimize(FUNC* f, int wantOpRhos, int shit, int unused)
{
    int ssatosCount;
    int hasMerge;

    SsaFormIsValid = 0;
    SsaWantOpRhos = wantOpRhos;
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    FgFindDominatorsGraph(f->fg);
    freememInl(0x15);
    freememInl(0x16);
    freememInl(0x17);
    freememInl(0x18);
    freememInl(0x19);
    SsaOptInitialize(f, &ssatosCount, &hasMerge, 0);
    SsaConstructIDF(f, ssatosCount);
    SsaOptRenameInit(f, 0);
    SsaGoptRename(f, hasMerge, 0);
    if (shit != 0) {
        SsaOptShit(f, 0, 0);
        SsaComputeForwardEdges(f);
        return;
    }
    SsaOptIncludeAllUnaliasedUses(f);
    SsaComputeForwardEdges(f);
}
#pragma inline_depth()

// 0x10be8090 regs: f eax. Leave SSA: colour (SsaColor), clear the links and free the SSA pools
void __fastcall SsaOptimizeEnd(FUNC* f)
{
    BLOCK* b;

    SsaColor(f);
    SsaFormIsValid = 0;
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
        b->cpropPending = 0;
    for (b = (BLOCK*)f->fg->g.last; b != 0; b = (BLOCK*)b->n.prev) {
        TUPLE* t;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (t->u.h.kind == TK_ENTRY) {
                TUPLE* l;
                for (l = (TUPLE*)t->u.ins.x24.formals; l != 0; l = l->u.h.next)
                    SSA_LVAL(l) = 0;
            }
            if (t->u.h.iflags & 1) {
                TUPLE* l = t->u.instr.dst;
                int pass = 0;
                for (;;) {
                    if (l == 0) {
                        if (pass++)
                            break;
                        l = t->u.instr.src;
                        if (l == 0)
                            break;
                    }
                    SSA_LVAL(l) = 0;
                    l = l->u.h.next;
                }
            }
        }
    }
    freememInl(0x15);
    freememInl(0x16);
    freememInl(0x17);
    freememInl(0x18);
    freememInl(0x19);
}

// 0x10be8260 regs: ord eax. Record that the use link `slot` in instr uses the definition with ordinal ord
void __fastcall SsaAddUse(unsigned ord, TUPLE** slot, TUPLE* instr)
{
    SSAUSEVEC* v = &SsaUseVector[ord];
    int n = v->count;

    if (n == v->cap) {
        int nc = 1;
        SSAUSE* p;
        if (n != 0)
            nc = n * 2;
        p = (SSAUSE*)getmem(0x19, nc * 8);
        memcpy(p, v->uses, n * 8);
        v->cap = nc;
        v->uses = p;
    }
    v->count = n + 1;
    {
        SSAUSE* use = &v->uses[n];
        use->slot = slot;
        use->instr = instr;
    }
}

// 0x10be82d0 regs: instr eax. Remove the use records of all of instr's sources
void __fastcall SsaRemoveAllUses(TUPLE* instr)
{
    TUPLE** slot = &instr->u.instr.src;
    TUPLE* l = *slot;

    while (l != 0) {
        if ((TKBIT(l) & 0x66) && SSA_LVAL(l) != 0) {
            SSAUSEVEC* v = &SsaUseVector[(unsigned)SSA_WORD(SSA_LVAL(l)) >> 2];
            int n = v->count;
            int i = 0;
            SSAUSE* p;
            for (p = v->uses; p->slot != slot; p++)
                i++;
            memmove(p, p + 1, (n - i) * 8 - 8);
            v->count = n - 1;
        }
        slot = (TUPLE**)*slot;
        l = *slot;
    }
}

// 0x10be8350 regs: instr edi. Add use records for all of instr's sources that have a definition
void __fastcall SsaAddAllUses(TUPLE* instr)
{
    TUPLE** slot = &instr->u.instr.src;
    TUPLE* l = *slot;

    while (l != 0) {
        if ((TKBIT(l) & 0x66) && SSA_LVAL(l) != 0)
            SsaAddUse((unsigned)SSA_WORD(SSA_LVAL(l)) >> 2, slot, instr);
        slot = (TUPLE**)*slot;
        l = *slot;
    }
}

// 0x10be8390. Count, per definition ordinal, the uses in b and every block reachable from it
void __fastcall SsaComputeForwardVectSizes(BLOCK* b)
{
    TUPLE* t;
    GREDGE* e;

    for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
        if (SsaInstrIsInteresting(t)) {
            TUPLE* l;
            for (l = t->u.instr.src; l != 0; l = l->u.h.next)
                if ((TKBIT(l) & 0x66) && SSA_LVAL(l) != 0)
                    SsaUseVector[(unsigned)SSA_WORD(SSA_LVAL(l)) >> 2].cap++;
        }
    }
    for (e = b->n.succs; e != 0; e = e->next_succ) {
        BLOCK* s = (BLOCK*)e->dst;
        unsigned f = s->n.flags;
        if (!(f & 1)) {
            s->n.flags = f | 1;
            SsaComputeForwardVectSizes(s);
        }
    }
}

// 0x10be8490. Allocate each definition's use array (one spare slot)
void __fastcall SsaAllocateForwardVects(void)
{
    unsigned i = 0;

    do {
        if (SsaUseVector[i].cap != 0) {
            SsaUseVector[i].cap++;
            SsaUseVector[i].uses = (SSAUSE*)getmem(0x19, SsaUseVector[i].cap * 8);
        }
        i++;
    } while (i <= ssaDefOrdinal);
}

// 0x10be84e0 regs: f eax. Fill the use arrays
void __fastcall SsaFillForwardVects(FUNC* f)
{
    __declspec(noinline) void __fastcall SsaAddUse(unsigned ord, TUPLE** slot, TUPLE* instr);
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.last; b != 0; b = (BLOCK*)b->n.prev) {
        TUPLE* t;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (SsaInstrIsInteresting(t)) {
                TUPLE** slot = &t->u.instr.src;
                TUPLE* l = *slot;
                while (l != 0) {
                    if ((TKBIT(l) & 0x66) && SSA_LVAL(l) != 0)
                        SsaAddUse((unsigned)SSA_WORD(SSA_LVAL(l)) >> 2, slot, t);
                    slot = &l->u.h.next;
                    l = l->u.h.next;
                }
            }
        }
    }
}

// 0x10be85d0 regs: f esi. Build the per-definition use vectors of f
void __fastcall SsaComputeForwardEdges(FUNC* f)
{
    BLOCK* b;

    ssaAllocOrdinal = ssaDefOrdinal + 2;
    SsaUseVector = (SSAUSEVEC*)getmem(0x19, ssaAllocOrdinal * sizeof(SSAUSEVEC));
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
        b->n.flags &= ~1u;
    SsaComputeForwardVectSizes((BLOCK*)f->fg->g.first);
    SsaAllocateForwardVects();
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
        b->n.flags &= ~1u;
    SsaFillForwardVects(f);
}
