// c2.dll sdsu.obj (F:\SP\vctools\compiler\utc\src\P2\sdsu.c): "single-def single-use" expression trees.
// A temp with exactly one defining tuple (SYM.def) and one use is a tree edge: the leaf that reads it stands for
// the whole defining tuple. This module replicates, moves, hoists and removes such trees (SduRemoveNoEffect is the
// dead-code remover the optimizers call; SduUnnestTrees flattens trees that overlap in the stream).
// Functions in original address order; status per function in sdsu.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4305)
#define ICE_FILE C2_SRCDIR L"sdsu.c"

/* ---- helpers ---- */
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define KIND(t)     ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define LSYM(l)     ((l)->u.reg.sym)
#define IS_SYMREF(l) ((1 << KIND(l)) & TK_SYMREF_MASK)
// a leaf that reads a single-def temp: a tree edge to the defining tuple
#define IS_TREE(l)  (IS_SYMREF(l) && LSYM(l)->def != 0)
#define TREEDEF(l)  (LSYM(l)->def)
#define IS_LEAF(t)  ((1 << KIND(t)) & TK_LEAF_MASK)
#define TK_CALL_    15
#define TK_BRANCH_  18
#define TK_INTRIN_  19

// take t out of the stream (a leaf used as a statement keeps its links in the same slots)
__forceinline static void SduUnlink(TUPLE* t)
{
    if (PREV(t) != 0)
        NEXT(PREV(t)) = NEXT(t);
    if (NEXT(t) != 0)
        PREV(NEXT(t)) = PREV(t);
    PREV(t) = 0;
    NEXT(t) = 0;
}

// a statement-less OPSIDEEFFECT tuple that keeps `leaf`'s value alive
__forceinline static TUPLE* SduMakeSideEffect(TUPLE* leaf)
{
    TUPLE* se = TupAlloc(TK_EHINSTR);
    se->u.h.iflags |= 1;
    OPC(se) = OPSIDEEFFECT;
    se->u.h.type = 0x1004;
    se->u.ins.line = (u16)LineOffset;
    TupAppendSrc(se, leaf);
    return se;
}

// 10bde700  copy the defining tree of `leaf` (the single use is `user`); when the tree has a side effect or can't
// be replicated, instead materialise a copy of its value in a new temp. *first/*last: the new tuples' span.
TUPLE* __fastcall SduReplicateDeftree(TUPLE* leaf, TUPLE* user, TUPLE** first, TUPLE** last)
{
    TUPLE* sl = leaf;
    TUPLE* r;
    TUPLE* defdst;
    TUPLE* tl;
    TUPLE* ins;
    TUPLE* m;
    TUPLE* p;
    TY ty;

    if (KIND(leaf) == TK_INDIR)
        sl = leaf->u.mem.base;
    if (!TupQuerySideEffectHelper(leaf, 1) && !cant_replicate(leaf)) {
        r = SduReplicatePureTree(LSYM(sl), first, last);
        if (KIND(leaf) == TK_INDIR) {
            r = TupMakeIndir(OPC(leaf), leaf->u.h.type, 0, 0, r, 0, (unsigned)leaf->u.mem.pas, leaf->u.mem.align);
            if (leaf->u.h.iflags & 0x80)
                r->u.h.iflags |= 0x80;
            return r;
        }
    } else {
        defdst = DST(TREEDEF(sl));
        ty = defdst->u.h.type;
        tl = TupAlloc(TK_SYM);
        OPC(tl) = OPLOCAL;
        tl->u.h.type = ty;
        tl->u.reg.sym = SymMakeTmpReg(ty);
        ins = TupMakeUnary(OPASSIGN, ty, tl, defdst, 0, 0);
        *last = ins;
        *first = ins;
        if (KIND(leaf) == TK_INDIR) {
            m = TupMakeIndir(OPC(leaf), leaf->u.h.type, 0, 0, tl, 0, (unsigned)leaf->u.mem.pas, leaf->u.mem.align);
            if (user != 0) {
                for (p = DST(user); p != 0; p = NEXT(p)) {
                    if (p == leaf) {
                        TupReplaceDst(user, leaf, m);
                        return TupCopy(m);
                    }
                }
                TupReplaceSrc(user, leaf, m);
                m = TupCopy(m);
            }
            return m;
        }
        r = TupCopy(tl);
        r->u.h.type = leaf->u.h.type;
    }
    return r;
}

// 10bde860  1 if the tree below `leaf` can't be copied: a side effect, a register/symbol that changed between the
// def and the use, or a symbol whose address is taken
int __fastcall cant_replicate(TUPLE* leaf)
{
    TUPLE* def;
    TUPLE* l;

    if (KIND(leaf) == TK_INDIR)
        leaf = leaf->u.mem.base;
    def = TREEDEF(leaf);
    if (TupQuerySideEffectHelper(def, 1))
        return 1;
    for (l = DST(def); l != 0; l = NEXT(l)) {
        if (IS_TREE(l)) {
            SYM* s = LSYM(l);
            if (l->u.reg.reg->base != s->base)
                return 1;
            if (l->u.reg.reg->offset != s->offset)
                return 1;
        }
    }
    for (l = SRC(def); l != 0; l = NEXT(l)) {
        if (IS_TREE(l)) {
            SYM* s = LSYM(l);
            if (l->u.reg.reg->base != s->base || l->u.reg.reg->offset != s->offset)
                return 1;
            if (cant_replicate(l))
                return 1;
        } else if (KIND(l) == TK_SYM) {
            if ((LSYM(l)->fl7 & 2) != 0)
                return 1;
        }
    }
    return 0;
}

// 10bde930  copy the tuple defining temp `s` and, recursively, the trees feeding it; each copied tree's
// destination gets a fresh single-def temp. *first/*last: span of the copy. Returns a leaf for the root's value.
TUPLE* __fastcall SduReplicatePureTree(SYM* s, TUPLE** first, TUPLE** last)
{
    TUPLE* c = TupCopy(s->def);
    TUPLE* l = SRC(c);
    TUPLE* nx;
    TUPLE* rr;
    TUPLE* r;
    TUPLE* f2;
    TUPLE* l2;
    TUPLE* rest;
    TUPLE* tail;
    TUPLE* p;

    *first = c;
    *last = c;
    while (l != 0) {
        nx = NEXT(l);
        if (IS_TREE(l)) {
            r = SduReplicatePureTree(LSYM(l), &f2, &l2);
            if (l->u.h.type != r->u.h.type) {
                r->u.h.type = l->u.h.type;
                r->u.reg.sym = SymMakeEquiv(r->u.reg.sym, r->u.h.type, TY_SIZE(r->u.h.type), 0);
            }
            TupReplaceSrc(*last, l, r);
            rest = NEXT(l2);
            NEXT(l2) = *first;
            PREV(*first) = l2;
            if (rest != 0) {
                tail = *first;
                for (p = NEXT(tail); p != 0; p = NEXT(p))
                    tail = p;
                NEXT(tail) = rest;
                PREV(rest) = tail;
            }
            *first = f2;
        }
        l = nx;
    }
    rr = 0;
    for (l = DST(*last); l != 0; l = NEXT(l)) {
        if (IS_TREE(l)) {
            SYM* old = LSYM(l);
            SYM* n = SymMakeTmpReg(l->u.h.type);
            l->u.reg.sym = n;
            l->u.reg.reg = n;
            n->def = *last;
            if (old->base == s->base) {
                rr = TupCopy(l);
                if (rr->u.h.type != s->ty) {
                    rr->u.h.type = s->ty;
                    rr->u.reg.sym = SymMakeEquiv(rr->u.reg.sym, rr->u.h.type, TY_SIZE(rr->u.h.type), 0);
                }
            }
        }
    }
    return rr;
}

// 10bdea90  src leaf `leaf` of t reads a physical-register-like "BLT" symbol (a block-local temp defined by an
// earlier tuple): drop the use, and if it was the last one, delete the definition too
void __fastcall SduRemoveBLTUse(TUPLE* t, TUPLE* leaf)
{
    SYM* s = LSYM(leaf);
    TUPLE* defLeaf;
    TUPLE* useLeaf = 0;
    TUPLE* firstDef = TupFindFirstBLTDef(s, t, &defLeaf);
    TUPLE* lastDef = firstDef;
    TUPLE* cur = firstDef;
    TUPLE* nu;
    TUPLE* d;
    TUPLE* nx;
    TUPLE* se;
    TUPLE* tmp;
    TUPLE* user;
    TUPLE* ul;
    TUPLE* r;

    for (;;) {
        nu = TupFindNextBLTUse(s, cur, &useLeaf);
        if (nu != 0 && TupFindDstSym(nu, s) != 0) {
            lastDef = nu;
            cur = nu;
            continue;
        }
        if (lastDef != nu && (nu != t || useLeaf != leaf))
            break;
        cur = nu;
    }
    if (leaf->u.leaf.lflags & 0x20) {
        TY ty = leaf->u.h.type;
        tmp = TupAlloc(TK_SYM);
        OPC(tmp) = OPLOCAL;
        tmp->u.h.type = ty;
        tmp->u.reg.sym = SymMakeTmpReg(ty);
        TupReplaceSrc(t, leaf, tmp);
    } else {
        TupRemoveSrc(t, leaf);
    }
    if (nu != 0)
        return;
    if (!SduCheckSafeToRemove(lastDef, defLeaf)) {
        se = SduMakeSideEffect(defLeaf);
        TupInsertAfter(lastDef, se);
        return;
    }
    for (d = DST(lastDef); d != 0; d = nx) {
        nx = NEXT(d);
        if (d != defLeaf && (KIND(d) != 1 || LSYM(d)->kind != SK_REG)) {
            if (!IS_TREE(d))
                break;
            user = TupFindUseSym(lastDef, LSYM(d), &ul);
            if (OPC(user) == OPSIDEEFFECT) {
                TupRemoveDst(lastDef, d);
                TupRemove(user);
            } else {
                r = TupFindReg(SRC(lastDef), d->u.reg.reg);
                TupReplaceSrc(user, ul, r);
                TupRemoveDst(lastDef, d);
                TupReplaceSrc(lastDef, r, TupMakeBLT(r->u.h.type));
            }
        }
    }
    /* orig: the last call's relocation is TupRemove but its ABI passes a second
       arg in edx (xor edx,edx); reproduce with a 2-arg cast. */
    TupRemove(lastDef);
}

// 10bdec70  `leaf` reads the single-def temp of tuple def: delete def (its value is unused). Returns the tuple to
// continue from.
TUPLE* __fastcall SduRemoveNoEffectDef(TUPLE* leaf)
{
    TUPLE* def = TREEDEF(leaf);
    TUPLE* dl = TupFindDstSym(def, LSYM(leaf));
    TUPLE* d;
    TUPLE* nx;
    TUPLE* se;
    TUPLE* user;
    TUPLE* ul;
    TUPLE* r;
    TUPLE* tv;
    unsigned op;

    if (!SduCheckSafeToRemove(def, dl)) {
        op = OPC(def);
        if (op == 0 || op >= 0x273 ||
            ((Opcode_dope[op] & 0x40) == 0 &&
             (KIND(def) != TK_INSTR ||
              (IS_TREE(dl) && TupFindReg(SRC(def), dl->u.reg.reg) != 0)))) {
            if (KIND(def) == TK_CALL_ || KIND(def) == TK_INTRIN_) {
                remove_tmpreg(def, dl);
                return def;
            }
            tv = TupMakeTmpVar(dl->u.h.type);
            if (remove_tmpreg(def, dl))
                TupAppendDst(def, tv);
            return def;
        }
        if (KIND(dl) == 1 && dl->u.reg.reg->kind == SK_REG) {
            dl->u.reg.sym = dl->u.reg.reg;
            return def;
        }
        se = SduMakeSideEffect(dl);
        TupInsertAfter(def, se);
        return def;
    }
    for (d = DST(def); d != 0; d = nx) {
        nx = NEXT(d);
        if (d != dl && (KIND(d) != 1 || LSYM(d)->kind != SK_REG)) {
            if (!IS_TREE(d))
                break;
            user = TupFindUseSym(def, LSYM(d), &ul);
            if (OPC(user) == OPSIDEEFFECT) {
                TupRemoveDst(def, d);
                SduUnlink(user);
                TupFree(user);
            } else {
                for (r = SRC(def); r != 0 && (KIND(r) != 1 || r->u.reg.reg != d->u.reg.reg); r = NEXT(r))
                    ;
                TupReplaceSrc(user, ul, r);
                TupRemoveDst(def, d);
                TupReplaceSrc(def, r, TupMakeBLT(r->u.h.type));
            }
        }
    }
    return SduRemoveNoEffect(def, 0);
}

// 10bdee80  delete tuple t (a dead statement) and the trees only it used; force != 0 skips the safety checks.
// Returns the tuple before t, where the caller's backward walk continues.
TUPLE* __fastcall SduRemoveNoEffect(TUPLE* t, int force)
{
    int safe = 1;
    TUPLE* d;
    TUPLE* dn;
    TUPLE* s;
    TUPLE* sn;
    TUPLE* se;
    TUPLE* cur;
    TUPLE* cp;
    TUPLE* tv;
    TUPLE* prev;
    TY ty;

    if (t == 0)
        return 0;
    if (IS_LEAF(t))
        return SduRemoveNoEffectLeaf(t);
    if (!(t->u.h.iflags & 1))
        return t;
    if (force == 0) {
        for (d = DST(t); d != 0; d = NEXT(d)) {
            if (!SduCheckSafeToRemoveDst(d, t)) {
                safe = 0;
                break;
            }
        }
    }
    for (d = DST(t); d != 0; d = dn) {
        dn = NEXT(d);
        if (IS_TREE(d) || (KIND(d) == 1 && (LSYM(d)->fl7 & 0x40))) {
            if (KIND(d) == 1) {
                if (safe) {
                    remove_tmpreg(t, d);
                    continue;
                }
            } else {
                if (OPC(t) != OPMBARG && OPC(t) != OPMBASSIGN)
                    continue;
                if (safe) {
                    TupRemoveDst(t, d);
                    continue;
                }
            }
            se = SduMakeSideEffect(d);
            TupInsertListAfter(t, se);
        }
    }
    if (force == 0) {
        for (s = SRC(t); s != 0; s = NEXT(s))
            if (KIND(s) != 1 || LSYM(s)->kind != SK_REG)
                return t;
        if (TupQuerySideEffectHelper(t, 1)) {
            // a statement kind that must stay (calls, branches, ...)
            if (KIND(t) == 1)
                return t;
            if (DST(t) != 0)
                return t;
            if (TupQuerySideEffectHelper(t, 0)) {
                tv = TupMakeTmpVar(t->u.h.type);
                tv->u.leaf.lflags |= 0x10;
                DST(t) = tv;
                return t;
            }
            // only a dead-store side effect: keep a copy of every operand's value instead
            cur = t;
            for (s = SRC(t); s != 0; s = NEXT(s)) {
                if (!(s->u.leaf.lflags & 0x20)) {
                    ty = s->u.h.type;
                    if (TY_CLASS(ty) == 6 || TY_CLASS(ty) == 7) {
                        TUPLE* sz = TupMakeIntConst(0x1004, TY_SIZE(ty));
                        cp = TupCopy(s);
                        tv = TupMakeTmpVar(ty);
                        cur = TupMakeMbUnary(OPMBASSIGN, ty, tv, cp, sz, TupInsertListAfter, cur);
                    } else {
                        cp = TupCopy(s);
                        tv = TupMakeTmpVar(ty);
                        cur = TupMakeUnary(OPASSIGN, ty, tv, cp, TupInsertListAfter, cur);
                    }
                    if (TupHasVolatileSrc(cur))
                        TupVolatilize(cur, 0);
                    if (OPC(t) != 0 && OPC(t) < 0x273)
                        LoLowerTuple(cur);
                }
            }
            SduUnlink(t);
            TupFree(t);
            return cur;
        }
    }
    for (s = SRC(t); s != 0; s = sn) {
        sn = NEXT(s);
        if (IS_TREE(s))
            SduRemoveNoEffectDef(s);
        else if (KIND(s) == 1 && (LSYM(s)->fl7 & 0x40))
            SduRemoveBLTUse(t, s);
    }
    prev = PREV(t);
    if (PogoFlag != 0 && (t->u.h.iflags & 1) && t->u.ins.x20.pogo != 0) {
        int pk = *(int*)((char*)t->u.ins.x20.pogo + 4);
        if (pk == 0x13)
            PogoTupRemoveBranch(t);
        else if (pk == 0x12)
            PogoTupRemoveCall(t);
        else if (KIND(t) == TK_EHINSTR && OPC(t) == OPPROBE)
            PogoTupRemoveProbe(t);
        t->u.ins.x20.pogo = 0;
    }
    SduUnlink(t);
    TupFree(t);
    return prev;
}

// 10bdf2b0  a leaf used as a statement (a volatile/indirect read): drop it, keeping the read as a side-effect
// marker or a copy into a temp when it has a side effect
TUPLE* __fastcall SduRemoveNoEffectLeaf(TUPLE* leaf)
{
    TUPLE* prev;
    TUPLE* b;
    TUPLE* idx;
    TUPLE* r;
    TUPLE* se;
    TUPLE* c;
    TUPLE* mb;
    TUPLE* rl;
    TY ty;

    if (!TupQuerySideEffectHelper(leaf, 1)) {
        prev = PREV(leaf);
        SduUnlink(leaf);
        if (KIND(leaf) == TK_INDIR &&
            ((b = leaf->u.mem.base) == 0 || IS_TREE(b)) &&
            ((idx = leaf->u.mem.index) == 0 || IS_TREE(idx)) && b != 0)
            leaf = b;
        if (IS_TREE(leaf)) {
            if (TREEDEF(leaf) == prev) {
                prev = SduRemoveNoEffectDef(leaf);
                TupFree(leaf);
                return prev;
            }
            SduRemoveNoEffectDef(leaf);
        }
        TupFree(leaf);
        return prev;
    }
    prev = PREV(leaf);
    ty = leaf->u.h.type;
    SduUnlink(leaf);
    if (TY_CLASS(ty) != 6 && TY_CLASS(ty) != 7) {
        TUPLE* tl = TupAlloc(TK_SYM);
        OPC(tl) = OPLOCAL;
        tl->u.h.type = ty;
        tl->u.reg.sym = SymMakeTmpReg(ty);
        return TupMakeUnary(OPASSIGN, leaf->u.h.type, tl, leaf, TupInsertListAfter, prev);
    }
    c = TupMakeIntConst(0x1004, TY_SIZE(ty));
    {
        SYM* rs = SymMakeTmpReg(leaf->u.h.type);
        rl = TupAlloc(TK_REG);
        rl->u.reg.sym = rs;
        rl->u.reg.reg = rs;
        OPC(rl) = OPREG;
        rl->u.h.type = leaf->u.h.type;
    }
    mb = TupMakeMbUnary(OPMBASSIGN, leaf->u.h.type, rl, leaf, c, TupInsertListAfter, prev);
    se = TupAlloc(TK_EHINSTR);
    se->u.h.iflags |= 1;
    OPC(se) = OPSIDEEFFECT;
    se->u.h.type = leaf->u.h.type;
    se->u.ins.line = (u16)LineOffset;
    TupAppendSrc(se, DST(mb));
    LSYM(DST(mb))->def = mb;
    TupInsertListAfter(mb, se);
    return se;
}

// 10bdf4e0  may the destination leaf `leaf` of t be dropped without leaving a dangling definition
int __fastcall SduCheckSafeToRemoveDst(TUPLE* leaf, TUPLE* t)
{
    int kind = KIND(leaf);

    if (!IS_TREE(leaf)) {
        if (kind != 1)
            return 0;
        if ((LSYM(leaf)->fl7 & 0x40) == 0)
            goto notBlt;
    }
    if (kind == 1)
        return 1;
    if (OPC(t) == OPMBARG)
        return 1;
    if (OPC(t) == OPMBASSIGN)
        return 1;
notBlt:
    if (kind == 1 && (LSYM(leaf)->kind == SK_REG || LSYM(leaf)->def != 0))
        return 1;
    return 0;
}

// 10bdf550  every destination of t other than `leaf` is a physical register or only feeds a side-effect marker
int __fastcall SduCheckSafeToRemove(TUPLE* t, TUPLE* leaf)
{
    TUPLE* d;
    SYM* s;
    TUPLE* u;

    for (d = DST(t); d != 0; d = NEXT(d)) {
        if (leaf != 0 && d == leaf)
            continue;
        if (KIND(d) != 1)
            return 0;
        s = LSYM(d);
        if (s->kind != SK_REG) {
            if (leaf == 0 || s->def == 0)
                return 0;
            u = TupFindUseSym(t, s, 0);
            if (OPC(u) != OPSIDEEFFECT)
                return 0;
        }
    }
    return 1;
}

// 10bdf5b0  give t's result a home of its own (a user variable for aggregates, else a non-tree temp) so the tree
// edge to its single use is cut: the use now reads the new leaf
void __fastcall SduHoistTuple(TUPLE* t)
{
    TUPLE* dl = DST(t);
    TY ty = t->u.h.type;
    TUPLE* nl;
    TUPLE* user;
    union { TUPLE* p; i64 align8; } useLeaf;
    SYM* s;

    if (TY_CLASS(ty) == 6 || TY_CLASS(ty) == 7) {
        SSR* ssr = newnametabwithname(0, (SSR**)CurFunc->symtab, 6, TY_SIZE(ty), 1, 0, 4, 0, 0);
        s = SymMakeUserVar(ssr);
        nl = TupAlloc(TK_SYM);
        nl->u.reg.sym = s;
        OPC(nl) = SymExtractOpcode[s->kind];
        nl->u.h.type = s->ty;
    } else {
        s = SymMakeTmpReg(dl->u.h.type);
        nl = TupAlloc(TK_SYM);
        nl->u.h.type = dl->u.h.type;
        OPC(nl) = OPLOCAL;
        nl->u.reg.sym = s;
        s->fl7 |= 4;
    }
    user = TupFindUseSym(t, LSYM(dl), &useLeaf.p);
    TupReplaceDst(t, dl, nl);
    if (IS_LEAF(nl)) {
        if (nl->u.leaf.lflags & 0x10)
            nl = TupCopy(nl);
        nl->u.leaf.lflags |= 0x10;
    }
    if (useLeaf.p != 0) {
        nl->u.reg.sym = SymMakeEquiv(nl->u.reg.sym, useLeaf.p->u.h.type, TY_SIZE(useLeaf.p->u.h.type), 0);
        nl->u.h.type = useLeaf.p->u.h.type;
        if (user == 0) {
            // the use is a statement of its own: the new leaf takes its place in the stream
            PREV(nl) = PREV(useLeaf.p);
            PREV(useLeaf.p) = nl;
            NEXT(nl) = useLeaf.p;
            NEXT(PREV(nl)) = nl;
            SduUnlink(useLeaf.p);
            TupFree(useLeaf.p);
            return;
        }
        TupReplaceSrc(user, useLeaf.p, nl);
    }
}

// 10bdf740  delete a plain copy t (dst = src): forward src to the uses of dst
void __fastcall SduRemoveTuple(TUPLE* t)
{
    TUPLE* src = SRC(t);
    TUPLE* d = DST(t);
    TUPLE* user;
    TUPLE* useLeaf;
    TUPLE* m;
    TUPLE* def;
    TY ty;

    if (!IS_TREE(src)) {
        if (d != 0) {
            TupUnlinkDst(t, d);
            TupUnlinkSrc(t, src);
            if (!IS_TREE(d)) {
                ty = t->u.h.type;
                if (TY_CLASS(ty) == 6 || TY_CLASS(ty) == 7) {
                    TUPLE* sz = TupMakeIntConst(0x1004, TY_SIZE(ty));
                    TupMakeMbUnary(OPMBASSIGN, ty, d, src, sz, TupInsertBefore, t);
                } else {
                    TupMakeUnary(OPASSIGN, ty, d, src, TupInsertBefore, t);
                }
            } else {
                useLeaf = 0;
                user = TupFindUseSym(t, LSYM(d), &useLeaf);
                m = useLeaf;
                if ((useLeaf->u.leaf.lflags & 0x20) && KIND(src) == TK_DATAADDR) {
                    m = TupFindMemRef(user, useLeaf, &useLeaf);
                    KIND(src) = TK_SYM;
                    TupChangeLeafType(src, src->u.h.type);
                    if (m->u.mem.disp != 0) {
                        SYM* b = LSYM(src);
                        src->u.reg.sym = SymMakeEquiv(b, b->ty, b->size, m->u.mem.disp);
                    }
                    if (useLeaf != SRC(user)) {
                        TupReplaceDst(user, m, src);
                        goto done;
                    }
                }
                TupReplaceSrc(user, m, src);
            }
        }
    } else {
        if (d == 0) {
            SduRemoveNoEffectDef(src);
        } else {
            TupUnlinkDst(t, d);
            def = TREEDEF(src);
            TupReplaceDst(def, DST(def), d);
            if (IS_TREE(d))
                SymSetSyDef(LSYM(d), def);
        }
    }
done:
    NEXT(PREV(t)) = NEXT(t);
    PREV(NEXT(t)) = PREV(t);
    TupFree(t);
}

// 10bdf900  does the tree rooted at t write memory, call, or read volatile
int __fastcall SduTreeHasSideEffect(TUPLE* t)
{
    TUPLE* l;

    if (t == 0)
        return 0;
    for (l = DST(t); l != 0; l = NEXT(l))
        if (KIND(l) != 1 || l->u.reg.reg->kind != SK_TMP)
            return 1;
    for (l = SRC(t); l != 0; l = NEXT(l))
        if (IS_TREE(l) && SduTreeHasSideEffect(TREEDEF(l)))
            return 1;
    return TupQuerySideEffectHelper(t, 1);
}

// 10bdf980  move the tree rooted at root to just after `where`, subtrees first (before root)
void __fastcall SduMoveTreeAfter(TUPLE* where, TUPLE* root)
{
    TUPLE* l;

    if (PREV(root) != 0)
        NEXT(PREV(root)) = NEXT(root);
    if (NEXT(root) != 0)
        PREV(NEXT(root)) = PREV(root);
    NEXT(root) = 0;
    PREV(root) = 0;
    NEXT(root) = NEXT(where);
    NEXT(where) = root;
    PREV(root) = where;
    PREV(NEXT(root)) = root;
    for (l = SRC(root); l != 0; l = NEXT(l))
        if (IS_TREE(l))
            SduMoveTreeAfter(where, TREEDEF(l));
}

// 10bdf9f0  move the tree rooted at root to just before `where`, subtrees before root
void __fastcall SduMoveTreeBefore(TUPLE* where, TUPLE* root)
{
    TUPLE* l;

    if (PREV(root) != 0)
        NEXT(PREV(root)) = NEXT(root);
    if (NEXT(root) != 0)
        PREV(NEXT(root)) = PREV(root);
    PREV(root) = 0;
    NEXT(root) = 0;
    PREV(root) = PREV(where);
    PREV(where) = root;
    NEXT(root) = where;
    NEXT(PREV(root)) = root;
    for (l = SRC(root); l != 0; l = NEXT(l))
        if (IS_TREE(l))
            SduMoveTreeBefore(root, TREEDEF(l));
}

// 10bdfa60  pull the trees feeding t right in front of it (each subtree before its parent)
TUPLE* __fastcall SduMoveExpr(TUPLE* t)
{
    TUPLE* l;
    TUPLE* d;

    for (l = SRC(t); l != 0; l = NEXT(l)) {
        if (IS_SYMREF(l) && (d = TREEDEF(l)) != 0) {
            if (PREV(d) != 0)
                NEXT(PREV(d)) = NEXT(d);
            if (NEXT(d) != 0)
                PREV(NEXT(d)) = PREV(d);
            PREV(d) = 0;
            NEXT(d) = 0;
            PREV(d) = PREV(t);
            PREV(t) = d;
            NEXT(d) = t;
            NEXT(PREV(d)) = d;
            t = SduMoveExpr(d);
        }
    }
    return t;
}

// 10bdfad0  delete the tree rooted at t (a leaf: delete the tree it points at)
void __fastcall SduRemoveTree(TUPLE* t)
{
    TUPLE* l;
    TUPLE* b;
    TUPLE* i;

    if (IS_LEAF(t)) {
        if (IS_TREE(t)) {
            SduRemoveTree(TREEDEF(t));
        } else if (KIND(t) == TK_INDIR &&
                   ((b = t->u.mem.base) == 0 || IS_TREE(b)) &&
                   ((i = t->u.mem.index) == 0 || IS_TREE(i))) {
            SduRemoveTree(TREEDEF(b));
        }
    } else {
        for (l = SRC(t); l != 0; l = NEXT(l))
            if (IS_TREE(l))
                SduRemoveTree(TREEDEF(l));
    }
    SduUnlink(t);
    TupFree(t);
    _ReadWriteBarrier();
}

// 10bdfbb0  remove register leaf `leaf` (a dst of t): free its temp when nothing else names it, retarget a
// containing OPTUPLIST's destination, and drop the dst (or replace it with the physical register)
int __fastcall remove_tmpreg(TUPLE* t, TUPLE* leaf)
{
    TUPLE* l;
    TUPLE* d;
    TUPLE* nl;
    int key;
    TY ty;

    if (TY_SIZE(leaf->u.h.type) == LSYM(leaf)->base->size) {
        if (leaf != DST(t)) {
            for (l = SRC(t); l != 0; l = NEXT(l))
                if (KIND(l) == 1 && l->u.reg.reg == LSYM(leaf))
                    goto keep;
        }
        SymFree(LSYM(leaf));
        if (leaf->u.reg.reg->kind == SK_GR)
            ColRemoveGlobregFromHashTable((GLOBREG*)leaf->u.reg.reg, 0);
    }
keep:
    if (KIND(t) == TK_TUPLIST) {
        for (l = t->u.tl.list; l != 0; l = NEXT(l)) {
            d = TupFindDstSym(l, LSYM(leaf));
            if (d != 0) {
                if (d->u.reg.reg->kind == SK_REG) {
                    key = leaf->u.reg.reg->key;
                    ty = leaf->u.h.type;
                    nl = TupAlloc(TK_REG);
                    nl->u.h.type = ty;
                    OPC(nl) = OPREG;
                    nl->u.reg.sym = &RegSym[key];
                    nl->u.reg.reg = &RegSym[key];
                    TupReplaceDst(l, d, nl);
                } else {
                    LSYM(d)->def = 0;
                    d->u.reg.reg = 0;
                    KIND(d) = TK_SYM;
                    OPC(d) = SymExtractOpcode[LSYM(d)->kind];
                }
                break;
            }
        }
    }
    if (leaf->u.reg.reg->kind != SK_REG) {
        TupRemoveDst(t, leaf);
        return 1;
    }
    key = leaf->u.reg.reg->key;
    ty = leaf->u.h.type;
    nl = TupAlloc(TK_REG);
    nl->u.h.type = ty;
    OPC(nl) = OPREG;
    nl->u.reg.sym = &RegSym[key];
    nl->u.reg.reg = &RegSym[key];
    TupReplaceDst(t, leaf, nl);
    leaf->u.reg.reg->fl6 &= ~0x40;
    return 0;
}

// 10bdfd40  take temp s off the pending list of SduTreeTop (matched by equivalence base and def); 1 if found
int __fastcall removesym(SYM* s)
{
    SDUTMP* p;
    SDUTMP* q;

    if (treeTopTmps == 0)
        return 0;
    if (treeTopTmps->sym->base == s->base && treeTopTmps->sym->def == s->def) {
        treeTopTmps = treeTopTmps->next;
        return 1;
    }
    p = treeTopTmps;
    while (p->next != 0) {
        if (p->next->sym->base == s->base && p->next->sym->def == s->def) {
            p->next = p->next->next;
            return 1;
        }
        p = p->next;
    }
    return 0;
}

// 10bdfda0  walk backwards from t to the first tuple of the tree it belongs to: the tuple before which every
// temp used by t..tuple has been defined
TUPLE* __fastcall SduTreeTop(TUPLE* t)
{
    int first = 1;
    TUPLE* l;
    TUPLE* d;
    SDUTMP* n;

    treeTopTmps = 0;
    do {
        if (first ||
            ((t->u.h.iflags & 1) && (d = DST(t)) != 0 && IS_SYMREF(d) && LSYM(d)->def != 0 && removesym(LSYM(d)))) {
            first = 0;
            for (l = SRC(t); l != 0; l = NEXT(l)) {
                if (IS_TREE(l)) {
                    SYM* sym = LSYM(l);
                    n = (SDUTMP*)getmem(5, 8);
                    n->sym = sym;
                    n->next = treeTopTmps;
                    treeTopTmps = n;
                }
            }
        }
        t = PREV(t);
    } while (treeTopTmps != 0);
    freememInl(5);
    return t;
}

// 10bdfe90  climb from t to the root of the tree it belongs to: while t's only result is a tree temp, go to the
// tuple that uses it
TUPLE* __fastcall SduTreeRoot(TUPLE* t)
{
    TUPLE* d = DST(t);

    while (d != 0 && IS_TREE(d)) {
        if (NEXT(d) != 0)
            return t;
        t = TupFindUseSym(t, LSYM(d), 0);
        d = DST(t);
    }
    return t;
}

// 10bdfee0  call fn on the root and, until it returns non-zero, every tuple of the tree below it
int __fastcall SduWalkTree2(TUPLE* root, unsigned char (__fastcall* fn)(TUPLE*, int*), int* arg)
{
    TUPLE* l;

    if (fn(root, arg))
        return 1;
    l = SRC(root);
    while (l != 0) {
        TUPLE* nxt = NEXT(l);
        if (IS_TREE(l) && SduWalkTree2(TREEDEF(l), fn, arg))
            return 1;
        l = nxt;
    }
    return 0;
}

// 10bdff40  does anything in the tree (or an indirect leaf's address tree) have a side effect
int __fastcall SduTreeQuerySideEffect2(TUPLE* t)
{
    TUPLE* l;
    TUPLE* b;

restart:
    for (;;) {
        if (!IS_LEAF(t)) {
            for (l = SRC(t); l != 0; l = NEXT(l))
                if (SduTreeQuerySideEffect2(l))
                    return 1;
            return 0;
        }
        if (IS_TREE(t)) {
            TUPLE* def = TREEDEF(t);
            if (TupQuerySideEffectHelper(def, 1))
                return 1;
            t = def;
            goto restart;
        } else {
            if (KIND(t) != TK_INDIR)
                return 0;
            b = t->u.mem.base;
            if (b == 0 || !IS_SYMREF(b))
                return 0;
            b = TREEDEF(b);
            if (b == 0)
                return 0;
            if (TupQuerySideEffectHelper(b, 1))
                return 1;
            t = b;
            goto restart;
        }
    }
}

// 10bdffd0  does the tree contain an unmatched "begin" intrinsic (0xdf nests, 0xde closes one)
int __fastcall SduHasMballo(TUPLE* t, int depth)
{
    TUPLE* l;

    if (KIND(t) == TK_INTRIN_ && t->u.intrin.intrin == 0xdf)
        depth++;
    if (KIND(t) == TK_INTRIN_ && t->u.intrin.intrin == 0xde) {
        if (depth != 0)
            depth--;
        else
            return 1;
    }
    for (l = SRC(t); l != 0; l = NEXT(l))
        if (IS_TREE(l) && SduHasMballo(TREEDEF(l), depth))
            return 1;
    return 0;
}

// 10be0040  before `limit`, spill the argument trees of call/intrinsic `call` into OPARGPLACE temps so they are
// evaluated before it; returns 1 if any was moved
int __fastcall SduHoistArgs(TUPLE* call, TUPLE* limit)
{
    unsigned changed = 0;
    int idx = 1;
    SSR* fe = 0;
    TUPLE* l;
    TUPLE* def;
    TUPLE* ex;
    TUPLE* tv;
    TUPLE* opnd;

    if (call == limit || call->u.ins.seqno < limit->u.ins.seqno)
        return 0;
    if (KIND(call) == TK_CALL_ || KIND(call) == TK_INTRIN_) {
        if (KIND(call) == TK_CALL_) {
            fe = TupGetCallFeSym(call);
            if (fe != 0 && (fe->cls != 4 || (fe->attr & 0x4000) == 0 || (*(u8*)((char*)fe + 0xbc) & 1) == 0))
                fe = 0;
        }
        for (l = SRC(call); l != 0; l = NEXT(l)) {
            if (IS_SYMREF(l) && (def = TREEDEF(l)) != 0 && (OPC(def) == OPARG || OPC(def) == OPMBARG)) {
                if (fe == 0 || idx >= 32 || (*(u32*)((char*)fe + 0xbc) & (1u << idx))) {
                    idx++;
                    if (def->u.ins.seqno < limit->u.ins.seqno &&
                        (KIND(SRC(def)) != 2 || (LSYM(SRC(def))->fl7 & 8) == 0)) {
                        ex = TupMakeExcept(OPARGPLACE, def->u.h.type);
                        opnd = SRC(def);
                        TupUnlinkSrc(def, opnd);
                        TupAppendSrc(ex, opnd);
                        tv = TupMakeTmpVar(def->u.h.type);
                        LSYM(tv)->fl7 |= 0xc;
                        TupAppendDst(ex, tv);
                        TupAppendSrc(def, tv);
                        PREV(ex) = PREV(def);
                        PREV(def) = ex;
                        NEXT(ex) = def;
                        NEXT(PREV(ex)) = ex;
                        changed = 1;
                    }
                } else {
                    idx++;
                }
            }
        }
    }
    for (l = SRC(call); l != 0; l = NEXT(l))
        if (IS_TREE(l))
            changed |= SduHoistArgs(TREEDEF(l), limit);
    return changed;
}

// 10be0220  statements whose trees overlap (a tree temp live across another statement) are flattened: the trees
// feeding a later statement are moved right before it
void __fastcall SduUnnestTrees(FUNC* f)
{
    TUPLE* t = ((BLOCK*)f->fg->g.first)->first;
    TUPLE* l;
    int count = 0;
    int open = 0;
    int hasDst;
    TUPLE* root;

    if (t != 0) {
      do {
        if (t->u.h.iflags & 1) {
            if (t->u.ins.line != 0) {
                _ReadWriteBarrier();
                LineNumber = t->u.ins.line + f->baseLine;
            }
            for (l = SRC(t); l != 0; l = NEXT(l))
                if (IS_TREE(l))
                    count--;
            hasDst = 0;
            for (l = DST(t); l != 0; l = NEXT(l)) {
                if (IS_TREE(l)) {
                    count++;
                    hasDst = 1;
                }
            }
            if (!hasDst) {
                if (open) {
                    if (KIND(t) == TK_BRANCH_) {
                        if (NEXT(SRC(t)) != 0 && IS_SYMREF(NEXT(SRC(t)))) {
                            root = TREEDEF(NEXT(SRC(t)));
                            if (root != 0)
                                SduMoveExpr(root);
                        }
                    } else {
                        SduMoveExpr(t);
                    }
                    if (count == 0)
                        open = 0;
                } else if (count > 0) {
                    open = 1;
                }
            }
        }
        t = NEXT(t);
      } while (t != 0);
    }
    LineOffset = 0;
}
