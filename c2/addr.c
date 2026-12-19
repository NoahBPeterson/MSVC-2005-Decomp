// c2.dll addr.obj (F:\SP\vctools\compiler\utc\src\P2\addr.c): address-mode formation. AddrModes walks the function
// backwards and, for every memory operand (and every 4-byte integer instruction with a register destination),
// BuildAddr follows the definitions of expression temps through assignments, adds, subtract-of-constant, multiply by
// 1/2/4/8 and shift-left-by-1..3 and absorbs them into one address (OPBASED/OPINDEXED/OPSCALED/... leaf, or an
// add/lea instruction). Spec: docs/c2/isel.md section 2. Functions in original address order; status in addr.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4305 4306 4702)

// local macros: operand access (il.h overlays)
#define NEXT(t)   ((t)->u.h.next)
#define OPC(t)    ((t)->u.h.opcode)
#define KIND(t)   ((t)->u.h.kind)
#define TYP(t)    ((t)->u.h.type)
#define SRC(t)    ((t)->u.instr.src)
#define DST(t)    ((t)->u.instr.dst)
#define LSYM(l)   ((l)->u.reg.sym)          // TK_REG/TK_SYM/TK_DATAADDR: SYM* at +0x18
#define LREG(l)   ((l)->u.reg.reg)          // TK_REG +0x1c
#define LF(l)     ((l)->u.leaf.lflags)
#define LF2(l)    ((l)->u.leaf.lflags2)
#define ICV(l)    ((int)(l)->u.icon.value)  // TK_ICONST value, low dword
#define ISRS(t)   (TKBIT(t) & 6)            // leaf kind 1 (reg) or 2 (sym)
#define DEFOF(l)  (LSYM(l)->def)            // single defining tuple of an expression temp, 0 for a variable
#define PREV(t)   ((t)->u.ins.prev)
#define COPYBITS(d, s, f, mask) ((d)->u.leaf.f ^= ((d)->u.leaf.f ^ (s)->u.leaf.f) & (mask))
#define SETSCALE(l, scale) ((l)->u.leaf.lflags ^= ((l)->u.leaf.lflags ^ ((scale) >= 8 ? 3 : (scale) >> 1)) & 0xf)

// 0x10c09cf0 AddrModes
void __fastcall AddrModes(FUNC* f)
{
    BLOCK* last = (BLOCK*)f->fg->g.last;            // the exit block
    TUPLE* t = last->end;                           // walk the whole function backwards from the exit block's end
    for (;;) {
        TUPLE* leaf;
        TUPLE* def;
        TUPLE* (__fastcall* repl)(TUPLE*, TUPLE*, TUPLE*);
        long disp;
        unsigned size, m;

        if (t == 0) {
            if (GlobMemSym != 0)
                MscVolatileCleanup(f);
            return;
        }
        if (t->u.h.iflags & 1) {
            if (t->u.ins.line != 0) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            leaf = DST(t);
            if (leaf != 0) {
                if (KIND(leaf) == 6 && OPC(leaf) != 0x282) {
                    size = TYP(leaf) & 0xfff;
                    m = size - 1;
                    if (m > 7 || (size & m) != 0)
                        goto L_d90;
                    def = leaf->u.mem.base;
                    if (def == 0 || !ISRS(def) || (def = DEFOF(def)) == 0)
                        goto L_dc3;
                    disp = leaf->u.mem.disp;
                    repl = TupReplaceDst;
                } else {
L_d90:
                    if (!((1u << (TYP(t) >> 12)) & 0x1e) || (TYP(t) & 0xfff) != 4 || KIND(leaf) != 1)
                        goto L_dc3;
                    BuildAddr(t, t, 0, 0, 0);
                    goto L_dc3;
                }
                BuildAddr(def, t, leaf, disp, repl);
            }
L_dc3:
            leaf = SRC(t);
            if (leaf != 0) {
                if (KIND(leaf) == 6 && OPC(leaf) != 0x282) {
                    size = TYP(leaf) & 0xfff;
                    m = size - 1;
                    if (m <= 7 && (size & m) == 0 && (def = leaf->u.mem.base) != 0 && ISRS(def)
                        && (def = DEFOF(def)) != 0)
                        BuildAddr(def, t, leaf, leaf->u.mem.disp, TupReplaceSrc);
                }
                leaf = NEXT(SRC(t));
                if (leaf != 0 && KIND(leaf) == 6 && OPC(leaf) != 0x282) {
                    size = TYP(leaf) & 0xfff;
                    m = size - 1;
                    if (m <= 7 && (size & m) == 0 && (def = leaf->u.mem.base) != 0 && ISRS(def)
                        && (def = DEFOF(def)) != 0)
                        BuildAddr(def, t, leaf, leaf->u.mem.disp, TupReplaceSrc);
                }
            }
        }
        t = PREV(t);
    }
}

// 0x10c09ea0 BuildAddr: `instr` is the instruction whose address operand `leaf` is being built (leaf == 0: instr is
// itself the add/shift/lea whose result becomes the address); `def` is the tuple that defines the leaf's base temp.
// Locals: p16/p18 are the two leaves collected so far (base, index), inFirst says which slot the walk is filling,
// sym is a data/local address leaf's SYM found on the way, scale 1/2/4/8, disp the accumulated displacement.
// Written from the original's control flow (bug-for-bug: the OPLOCAL kind-3 block pops TupRemove before testing
// the stored leaf, so the result is read back from SRC(cur)); labels keep the original addresses.
void __fastcall BuildAddr(TUPLE* def, TUPLE* instr, TUPLE* leaf, long disp,
                          TUPLE* (__fastcall* repl)(TUPLE*, TUPLE*, TUPLE*))
{
    TUPLE* cur = def;
    TUPLE* p16 = 0;                 // first collected leaf (ebx)
    TUPLE* p18 = 0;                 // second collected leaf (edi)
    TUPLE* lastA = 0;               // local_14: last def followed from p16 (loop guard)
    TUPLE* lastB = 0;               // local_18: last def followed from p18
    int scale = 1;                  // local_2c
    SYM* sym = 0;                   // local_30
    int inFirst = 1;                // bVar8
    int changed = 0;                // bVar10
    TUPLE* localLf = 0;             // local_1c: an OPLOCAL data address leaf was taken
    int size = 0;                   // [esp+0x30]: the memory operand's size
    unsigned ty;
    int form;
    TUPLE* q;
    TUPLE* useList;
    TUPLE* w;
    TUPLE* s0;
    int isRS;
    int bVar20;

    if (leaf != 0)
        size = TYP(leaf) & 0xfff;
    if (cur == 0)
        goto L_ac7a;

    for (;;) {
        p16 = p16;
        p18 = p18;
        switch (OPC(cur)) {
        case 0x28d:                                         // OPASSIGN
            if (cur == instr)
                break;
            switch (KIND(SRC(cur))) {
            case 1:
            case 2:
                if (inFirst) {
                    if (p16 != 0)
                        TupFree(p16);
                    p16 = SRC(cur);
                    if (DEFOF(SRC(cur)) == 0)
                        inFirst = 0;
                } else {
                    TupFree(p18);
                    p18 = SRC(cur);
                    if (DEFOF(SRC(cur)) == 0)
                        inFirst = 1;
                }
                SRC(cur) = 0;
                TupRemove(cur);
                changed = 1;
                goto L_abbc;
            case 3:
                if (OPC(SRC(cur)) == 0x27a) {
                    if (localLf == 0) {
                        if (inFirst && sym == 0) {
                            if (p16 != 0)
                                TupFree(p16);
                            p16 = SRC(cur);
                        } else {
                            if (scale == 1) {
                                TupFree(p18);
                                p18 = SRC(cur);
                            } else {
                                goto L_a051;
                            }
                        }
                        SRC(cur) = 0;
                        TupRemove(cur);
                        localLf = (TUPLE*)1;
                        changed = 1;
                        p16 = p16;
                        p18 = p18;
                        goto L_a051;
                    }
L_a051:
                    inFirst ^= 1;
                    goto L_abbc;
                    if (sym != 0)
                        break;
                    if (inFirst) {
                        if (p16 != 0) {
                            TupFree(p16);
                            p16 = 0;
                        }
                        sym = LSYM(SRC(cur));
L_a09e:
                        TupRemove(cur);
                        changed = 1;
                        inFirst ^= 1;
                        goto L_abbc;
                    }
                    if (scale != 1)
                        break;
                    TupFree(p18);
                    sym = LSYM(SRC(cur));
                    p18 = 0;
                    goto L_a09e;
                }
                if (sym != 0)
                    break;
                if (inFirst) {
                    if (p16 != 0) {
                        TupFree(p16);
                        p16 = 0;
                    }
                    sym = LSYM(SRC(cur));
                    goto L_a09e;
                }
                if (scale != 1)
                    break;
                TupFree(p18);
                sym = LSYM(SRC(cur));
                p18 = 0;
                goto L_a09e;
            default:
                break;
            case 7:
                if (inFirst) {
                    if (p16 != 0) {
                        TupFree(p16);
                        p16 = 0;
                    }
                    disp += ICV(SRC(cur));
                    inFirst = 0;
                    TupRemove(cur);
                    changed = 1;
                    p16 = p16;
                    goto L_abbc;
                }
                TupFree(p18);
                disp += ICV(SRC(cur)) * scale;
                p18 = 0;
                inFirst = 1;
                TupRemove(cur);
                changed = 1;
                goto L_abbc;
            }
            break;
        default:
            break;
        case 0x2a5:                                         // OPADD
            bVar20 = 0;
            switch (KIND(SRC(cur))) {
            case 1:
            case 2:
                if (bVar20 && ISRS(DST(cur)) && DEFOF(DST(cur)) != 0
                    && (q = TupFindUseSym(cur, LSYM(DST(cur)), &useList)) != 0
                    && (OPC(q) == 0x2b6 || OPC(q) == 0x28d || OPC(q) == 0x2a1
                        || (OPC(q) == 0x28a && KIND(SRC(q)) == 1))) {
                    // the use gets the two sources swapped
                    TUPLE* a = SRC(cur);
                    TUPLE* b = NEXT(a);
                    SRC(cur) = b;
                    NEXT(b) = a;
                    NEXT(a) = NEXT(b);
                }
                goto L_caseD_2;
            case 3:
                q = NEXT(SRC(cur));
                if (!ISRS(q) && KIND(q) != 6
                    && KIND(q) != 7)
                    break;
                if (KIND(q) == 7) {
                    // OPLOCAL/OPGLOBAL + constant
                    if (OPC(SRC(cur)) == 0x27a) {
                        if (localLf != 0 || sym != 0 || !inFirst)
                            goto L_a6af;
                        disp += ICV(q);
                        if (p16 != 0)
                            TupFree(p16);
                        p16 = SRC(cur);
                        TupFree(NEXT(p16));
                        NEXT(p16) = 0;
                        goto L_a2e5;
                    }
                    if (sym != 0)
                        goto L_a6af;
                    if (inFirst) {
                        disp += ICV(q);
                        sym = LSYM(SRC(cur));
                        if (Wvm_flag == 0 || SymCheckEquiv(sym, disp) != 0) {
                            if (p16 != 0) {
                                TupFree(p16);
                                p16 = 0;
                            }
                            TupFree(NEXT(SRC(cur)));
                            TupFree(SRC(cur));
                            SRC(cur) = 0;
                            if (cur != instr)
                                TupRemove(cur);
                            changed = 1;
                            inFirst = 0;
                            goto L_a30d;
                        }
                        goto L_a6af;
                    }
                    if (scale != 1)
                        goto L_a6af;
                    sym = LSYM(SRC(cur));
                    disp += ICV(q);
                    TupFree(p18);
                    p18 = 0;
                    TupRemove(cur);
                    changed = 1;
                    inFirst = 1;
                    goto L_abc7;
                }
                // OPLOCAL/OPGLOBAL + a register or memory reference
                if (inFirst) {
                    if (OPC(SRC(cur)) == 0x27a) {
                        if (p18 == 0 && localLf == 0 && sym == 0) {
                            LoadIndirs(cur);
                            if (p16 != 0)
                                TupFree(p16);
                            p16 = SRC(cur);
                            p18 = NEXT(p16);
                            NEXT(p16) = 0;
                            goto L_a2e5;
                        }
                        goto L_a6af;
                    }
                    if (sym != 0)
                        goto L_a6af;
                    LoadIndirs(cur);
                    sym = LSYM(SRC(cur));
                    goto L_a4a0;
                }
                if (scale != 1)
                    goto L_a6af;
                if (OPC(SRC(cur)) != 0x27a) {
                    if (sym != 0)
                        goto L_a6af;
                    LoadIndirs(cur);
                    sym = LSYM(SRC(cur));
                    goto L_a4dc;
                }
                if (p16 != 0)
                    goto L_a6b7;
                if (localLf != 0 || sym != 0)
                    break;
                LoadIndirs(cur);
                p16 = SRC(cur);
                TupFree(p18);
                p18 = NEXT(SRC(cur));
                NEXT(p16) = 0;
                SRC(cur) = 0;
                goto L_a1ef;
            default:
                break;
            case 6:
                bVar20 = 1;
                q = NEXT(SRC(cur));
                goto L_caseD_2;
            case 7:
                q = NEXT(SRC(cur));
L_sel7:
                if (!ISRS(NEXT(SRC(cur))) && KIND(NEXT(SRC(cur))) != 6)
                    break;
                LoadIndirs(cur);
                if (inFirst) {
                    disp += ICV(SRC(cur));
L_a4a0:
                    if (p16 != 0)
                        TupFree(p16);
                    p16 = NEXT(SRC(cur));
                    TupFree(SRC(cur));
                    SRC(cur) = 0;
                    if (cur != instr)
                        TupRemove(cur);
                    bVar20 = DEFOF(p16) == 0;
                    changed = 1;
                    p18 = p18;
                    if (!bVar20)
                        goto L_abc7;
                    inFirst = 0;
                    p16 = p16;
                    goto L_a30d;
                }
                disp += ICV(SRC(cur)) * scale;
L_a4dc:
                TupFree(p18);
                p18 = NEXT(SRC(cur));
                NEXT(SRC(cur)) = 0;
L_a1ef:
                TupRemove(cur);
                bVar20 = DEFOF(p18) == 0;
                changed = 1;
                if (!bVar20)
                    goto L_a30d;
                inFirst = 1;
                goto L_abc7;
            }
            switch (KIND(NEXT(SRC(cur)))) {
            case 1:
                break;
            case 2:
            case 5:
            case 6:
                goto L_caseD_2;
            case 3:
                if (inFirst) {
                    if (OPC(NEXT(SRC(cur))) == 0x27a) {
                        if (p18 == 0 && localLf == 0 && sym == 0) {
                            LoadIndirs(cur);
                            if (p16 != 0)
                                TupFree(p16);
                            p18 = SRC(cur);
                            p16 = NEXT(p18);
                            NEXT(p18) = 0;
L_a2e5:
                            SRC(cur) = 0;
                            if (cur != instr)
                                TupRemove(cur);
                            inFirst = 0;
                            changed = 1;
                            localLf = (TUPLE*)1;
                            goto L_a30d;
                        }
                        goto L_a6af;
                    }
                    if (sym != 0)
                        goto L_a6af;
                    LoadIndirs(cur);
                    sym = LSYM(NEXT(SRC(cur)));
                    if (p16 != 0)
                        TupFree(p16);
                    p16 = SRC(cur);
                    TupFree(NEXT(p16));
                    NEXT(p16) = 0;
                    SRC(cur) = 0;
                    if (cur != instr)
                        TupRemove(cur);
                    bVar20 = DEFOF(p16) == 0;
                    goto L_a1a0;
                }
                if (scale != 1)
                    goto L_a6af;
                if (OPC(NEXT(SRC(cur))) != 0x27a) {
                    if (sym == 0) {
                        LoadIndirs(cur);
                        sym = LSYM(NEXT(SRC(cur)));
                        TupFree(p18);
                        p18 = SRC(cur);
                        TupFree(NEXT(p18));
                        NEXT(p18) = 0;
                        SRC(cur) = 0;
                        TupRemove(cur);
                        changed = 1;
                        if (DEFOF(p18) != 0)
                            goto L_a30d;
                        inFirst = 1;
                        goto L_abc7;
                    }
                    goto L_a6af;
                }
                if (p16 == 0) {
                    if (localLf == 0 && sym == 0) {
                        LoadIndirs(cur);
                        p16 = NEXT(SRC(cur));
                        TupFree(p18);
                        p18 = SRC(cur);
                        NEXT(p18) = 0;
                        SRC(cur) = 0;
                        TupRemove(cur);
                        changed = 1;
                        localLf = (TUPLE*)1;
                        goto L_a30d;
                    }
                    break;
                }
                goto L_a6b7;
            default:
                break;
            }
            break;
        case 0x2a6:                                         // OPSUB
            if (KIND(NEXT(SRC(cur))) != 7 || (!ISRS(SRC(cur)) && KIND(SRC(cur)) != 6))
                break;
            LoadIndirs(cur);
            if (inFirst) {
                disp -= ICV(NEXT(SRC(cur)));
                goto L_a22f;
            }
            disp -= ICV(NEXT(SRC(cur))) * scale;
            TupFree(p18);
            p18 = SRC(cur);
            TupFree(NEXT(p18));
            NEXT(p18) = 0;
            SRC(cur) = 0;
            NEXT(PREV(cur)) = NEXT(cur);                    // TupRemove, inlined
            PREV(NEXT(cur)) = PREV(cur);
            TupFree(cur);
            bVar20 = DEFOF(p18) == 0;
            changed = 1;
            if (!bVar20)
                goto L_a30d;
            inFirst = 1;
            goto L_abc7;
        case 0x2a7:                                         // OPMUL
        case 0x2a9:                                         // OPSHL  (1/2/4/8, shift by 1..3)
            q = NEXT(SRC(cur));
            if (KIND(q) != 7 || (!ISRS(SRC(cur)) && KIND(SRC(cur)) != 6))
                break;
            isRS = ICV(q);
            if (OPC(cur) == 0x2a7) {
                if (isRS != 1 && isRS != 2 && isRS != 4 && isRS != 8)
                    break;
            } else {
                if (isRS != 1 && isRS != 2 && isRS != 3)
                    break;
                isRS = 1 << isRS;
            }
            if (!inFirst) {
                if (scale != 1)
                    break;
                LoadIndirs(cur);
                scale = isRS;
                TupFree(p18);
                p18 = SRC(cur);
                TupFree(NEXT(p18));
                NEXT(p18) = 0;
                SRC(cur) = 0;
                TupRemove(cur);
                bVar20 = DEFOF(p18) == 0;
                changed = 1;
                if (!bVar20)
                    goto L_a30d;
                inFirst = 1;
                goto L_abc7;
            }
            if (p18 != 0 && scale != 1)
                break;
            LoadIndirs(cur);
            scale = isRS;
            if (p16 != 0)
                TupFree(p16);
            p18 = SRC(cur);
            TupFree(NEXT(p18));
            NEXT(p18) = 0;
            SRC(cur) = 0;
            if (cur != instr)
                TupRemove(cur);
            if (DEFOF(p18) == 0)
                break;
            changed = 1;
            inFirst = 0;
            p16 = (TUPLE*)localLf;
            goto L_a30d;
        case 0x28f:                                         // OPLOAD (a register, maybe a memory operand)
            isRS = (TKBIT(SRC(cur)) & 6) != 0 || KIND(SRC(cur)) == 6;
            q = NEXT(SRC(cur));
            switch (KIND(q)) {
            case 1:
                if (!isRS)
                    break;
                if (inFirst) {
                    if (p18 == 0) {
                        LoadIndirs(cur);
                        if (p16 != 0)
                            TupFree(p16);
                        p16 = SRC(cur);
                        p18 = NEXT(p16);
L_a180:
                        NEXT(p16) = 0;
                        SRC(cur) = 0;
                        if (cur != instr)
                            TupRemove(cur);
                        bVar20 = DEFOF(p16) == 0;
                        changed = 1;
                        p18 = p18;
                        if (!bVar20)
                            goto L_abc7;
                        inFirst = 0;
                        p16 = p16;
                        goto L_a30d;
                    }
                    goto L_a6af;
                }
                if (p16 == 0) {
                    if (scale != 1)
                        break;
                    LoadIndirs(cur);
                    p16 = SRC(cur);
                    TupFree(p18);
                    p18 = NEXT(SRC(cur));
                    NEXT(p16) = 0;
                    SRC(cur) = 0;
                    TupRemove(cur);
                    bVar20 = DEFOF(p18) == 0;
                    changed = 1;
                    if (!bVar20)
                        goto L_a30d;
                    inFirst = 1;
                    goto L_abc7;
                }
                goto L_a6b7;
            case 2:
            case 5:
            case 6:
L_caseD_2:
                if (inFirst) {
                    if (p18 == 0) {
                        LoadIndirs(cur);
                        if (p16 != 0)
                            TupFree(p16);
                        p16 = SRC(cur);
                        p18 = NEXT(p16);
                        NEXT(p16) = 0;
                        SRC(cur) = 0;
                        if (cur != instr)
                            TupRemove(cur);
                        bVar20 = DEFOF(p16) == 0;
                        changed = 1;
                        p18 = p18;
                        if (!bVar20)
                            goto L_abc7;
                        inFirst = 0;
                        p16 = p16;
                        goto L_a30d;
                    }
L_a6af:
                    if (p16 == 0)
                        break;
                    goto L_a6b7;
                }
                if (p16 == 0) {
                    if (scale != 1)
                        break;
                    LoadIndirs(cur);
                    p16 = SRC(cur);
                    TupFree(p18);
                    p18 = NEXT(SRC(cur));
                    NEXT(p16) = 0;
                    SRC(cur) = 0;
                    TupRemove(cur);
                    bVar20 = DEFOF(p18) == 0;
                    changed = 1;
                    if (!bVar20)
                        goto L_a30d;
                    inFirst = 1;
                    goto L_abc7;
                }
L_a6b7:
                if (p18 == 0)
                    break;
                s0 = SRC(cur);
                isRS = TKBIT(s0) & 6;
                if (isRS != 0 && DEFOF(s0) != 0) {
                    if (!ISRS(NEXT(s0)) || DEFOF(NEXT(s0)) == 0) {
                        if (scale != 1)
                            break;
                        if (inFirst) {
                            if (ISRS(p18) && DEFOF(p18) != 0 && lastB == DEFOF(p18)) {
                                if (cur != instr) {
                                    for (w = cur; w != instr; w = NEXT(w))
                                        if (w == lastB)
                                            goto L_caseD_4;
                                }
                                NEXT(p18) = NEXT(NEXT(s0));
                                NEXT(NEXT(s0)) = 0;
                                NEXT(SRC(cur)) = p18;
                                inFirst = 0;
                                p18 = NEXT(s0);
                                goto L_a30d;
                            }
                        } else if (ISRS(p16) && DEFOF(p16) != 0 && lastA == DEFOF(p16)) {
                            if (cur != instr) {
                                for (w = cur; w != instr; w = NEXT(w))
                                    if (w == lastA)
                                        goto L_caseD_4;
                            }
                            NEXT(p16) = NEXT(NEXT(s0));
                            NEXT(NEXT(s0)) = 0;
                            NEXT(SRC(cur)) = p16;
                            inFirst = 1;
                            p16 = NEXT(s0);
                            goto L_abc7;
                        }
                        break;
                    }
                    if (scale == 1 && inFirst) {
                        if (ISRS(p18) && DEFOF(p18) != 0 && lastB == DEFOF(p18)) {
                            if (cur != instr) {
                                for (w = cur; w != instr; w = NEXT(w))
                                    if (w == lastB)
                                        goto L_caseD_4;
                            }
                            NEXT(p18) = NEXT(NEXT(s0));
                            SRC(cur) = p18;
                            NEXT(NEXT(s0)) = 0;
                            inFirst = 0;
                            p18 = NEXT(s0);
                            goto L_a30d;
                        }
                    } else if (scale == 1) {
                        if (ISRS(p16) && DEFOF(p16) != 0 && lastA == DEFOF(p16)) {
                            if (cur != instr) {
                                for (w = cur; w != instr; w = NEXT(w))
                                    if (w == lastA)
                                        goto L_caseD_4;
                            }
                            NEXT(p16) = NEXT(NEXT(s0));
                            SRC(cur) = p16;
                            NEXT(NEXT(s0)) = 0;
                            inFirst = 1;
                            p16 = NEXT(s0);
                            goto L_abc7;
                        }
                    }
                    break;
                }
                if (ISRS(NEXT(s0)) && DEFOF(NEXT(s0)) != 0) {
                    if (scale == 1 && inFirst) {
                        if (ISRS(p18) && DEFOF(p18) != 0 && lastB == DEFOF(p18)) {
                            if (cur != instr) {
                                for (w = cur; w != instr; w = NEXT(w))
                                    if (w == lastB)
                                        goto L_caseD_4;
                            }
                            NEXT(p18) = NEXT(NEXT(s0));
                            NEXT(NEXT(s0)) = 0;
                            NEXT(SRC(cur)) = p18;
                            inFirst = 0;
                            p18 = NEXT(s0);
                            goto L_a30d;
                        }
                    } else if (scale == 1) {
                        if (ISRS(p16) && DEFOF(p16) != 0 && lastA == DEFOF(p16)) {
                            if (cur != instr) {
                                for (w = cur; w != instr; w = NEXT(w))
                                    if (w == lastA)
                                        goto L_caseD_4;
                            }
                            NEXT(p16) = NEXT(NEXT(s0));
                            NEXT(NEXT(s0)) = 0;
                            NEXT(SRC(cur)) = p16;
                            inFirst = 1;
                            p16 = NEXT(s0);
                            goto L_abc7;
                        }
                    }
                    break;
                }
                // fall into the leaf-kind switch with the second source
                switch (KIND(NEXT(s0))) {
                case 1:
                case 2:
                case 5:
                case 6:
                    break;
                case 3:
                    if (inFirst) {
                        isRS = TKBIT(p18) & 6;
                        if ((isRS == 0 || DEFOF(p18) == 0)
                            && ((TKBIT(p18) & 0x380) != 0 || (TKBIT(p18) & 0x18) != 0
                                || AdrKilledBetween(cur, p18, instr, 0) == 0)) {
                            q = SRC(cur);
                            NEXT(p18) = NEXT(NEXT(q));
                            SRC(cur) = p18;
                            NEXT(NEXT(q)) = 0;
                            p18 = NEXT(q);
                            p16 = p16;
                            p18 = p18;
                            goto L_abbc;
                        }
                    } else {
                        isRS = TKBIT(p16) & 6;
                        if ((isRS == 0 || DEFOF(p16) == 0)
                            && ((TKBIT(p16) & 0x380) != 0 || (TKBIT(p16) & 0x18) != 0
                                || AdrKilledBetween(cur, p16, instr, 0) == 0)) {
                            q = NEXT(SRC(cur));
                            NEXT(SRC(cur)) = p16;
                            p16 = p18;
                            p18 = q;
                            goto L_a30d;
                        }
                    }
                    break;
                }
                break;
            case 3:
                // the source list is a leaf + a data address: pair them with the collected leaves
                if (inFirst) {
                    isRS = TKBIT(p18) & 6;
                    if ((isRS == 0 || DEFOF(p18) == 0)
                        && ((TKBIT(p18) & 0x380) != 0 || (TKBIT(p18) & 0x18) != 0
                            || AdrKilledBetween(cur, p18, instr, 0) == 0)) {
                        q = SRC(cur);
                        NEXT(p18) = NEXT(NEXT(q));
                        SRC(cur) = p18;
                        NEXT(NEXT(q)) = 0;
                        p18 = NEXT(q);
                        p16 = p16;
                        p18 = p18;
                        goto L_abbc;
                    }
                } else {
                    isRS = TKBIT(p16) & 6;
                    if ((isRS == 0 || DEFOF(p16) == 0)
                        && ((TKBIT(p16) & 0x380) != 0 || (TKBIT(p16) & 0x18) != 0
                            || AdrKilledBetween(cur, p16, instr, 0) == 0)) {
                        q = NEXT(SRC(cur));
                        NEXT(SRC(cur)) = p16;
                        p16 = p18;
                        p18 = q;
                        goto L_a30d;
                    }
                }
                break;
            default:
                break;
            }
            break;
        case 0x2a1:                                         // an add/multiply of a register and a memory operand
            q = NEXT(SRC(cur));
            if (KIND(q) != 7 || (!ISRS(SRC(cur)) && KIND(SRC(cur)) != 6))
                break;
            isRS = ICV(q);
            if (isRS != 1 && isRS != 2 && isRS != 4 && isRS != 8)
                break;
            if (inFirst) {
                if (p18 != 0 && scale != 1)
                    break;
                LoadIndirs(cur);
                if (p16 != 0)
                    TupFree(p16);
                scale = isRS;
                p16 = p18;
                p18 = SRC(cur);
                TupFree(NEXT(p18));
                NEXT(p18) = 0;
                SRC(cur) = 0;
                TupRemove(cur);
                changed = 1;
                goto L_abbc;
            }
            if (scale != 1)
                break;
            LoadIndirs(cur);
            scale = isRS;
            TupFree(p18);
            p18 = SRC(cur);
            TupFree(NEXT(p18));
            NEXT(p18) = 0;
            SRC(cur) = 0;
            TupRemove(cur);
            bVar20 = DEFOF(p18) == 0;
            changed = 1;
            if (!bVar20)
                goto L_a30d;
            inFirst = 1;
            goto L_abc7;
        }
L_abbc:
        p16 = p16;
        p18 = p18;
        if (inFirst) {
L_abc7:
            if (p16 == 0)
                goto L_ac47;
            cur = DEFOF(p16);
            if (cur == 0 || cur == lastA)
                break;
            ty = TYP(cur);
            lastA = cur;
        } else {
L_a30d:
            if (p18 == 0 || (cur = DEFOF(p18)) == 0 || cur == lastB)
                break;
            ty = TYP(cur);
            lastB = cur;
        }
        if ((ty & 0xfff) != 4)
            break;
    }

    if (p16 != 0) {
        LF(p16) &= 0xef;
        NEXT(p16) = 0;
        if (KIND(p16) == 3) {
            if (p18 != 0) {
                LF(p18) &= 0xef;
                NEXT(p18) = 0;
                form = 0x27e;
            } else {
                form = 0x27a;
            }
        } else if (p18 != 0) {
            LF(p18) &= 0xef;
            NEXT(p18) = 0;
            form = 0x27d;
        } else {
            form = 0x27c;
        }
        goto L_ac7f;
    }
L_ac47:
    if (p18 != 0) {
        LF(p18) &= 0xef;
        NEXT(p18) = 0;
        form = scale < 2 ? 0x27c : 0x27f;
        goto L_ac7f;
    }
    form = 0x27b;
    if (sym != 0)
        goto L_ac7f;
L_ac7a:
    form = 0x275;
L_ac7f:
    if (!changed)
        return;

    if (leaf == 0)
        goto L_lea;

    // ---- the address becomes a memory/symbol operand `leaf`, replaced through repl(instr, leaf, new) ----
    switch (form) {
    case 0x275:                                             // constant only: absolute address
        LF(leaf->u.mem.base) &= 0xdf;
        TupRemoveSrc(instr, leaf->u.mem.base);
        leaf->u.mem.base = 0;
        leaf->u.mem.disp = disp;
        OPC(leaf) = 0x282;
        return;
    case 0x27a:                                             // address of a local: OPLOCAL sym
        if (SymCheckEquiv(LSYM(p16), disp) != 0) {
            q = TupMakeSym(0x27a, TYP(leaf), SymMakeEquiv(LSYM(p16), TYP(leaf), size, disp));
            COPYBITS(q, leaf, lflags2, 0x08);
            COPYBITS(q, leaf, lflags, 0x40);
            repl(instr, leaf, q);
            TupFree(p16);
            return;
        }
        q = TupMakeBinary(0x2a5, 0x1004, leaf->u.mem.base, p16, TupMakeIntConst(0x1004, disp),
                          TupInsertBefore, instr);
        LSYM(leaf->u.mem.base)->def = q;
        return;
    case 0x27b:                                             // global/static: OPGLOBAL sym
        if (SymCheckEquiv(sym, disp) != 0) {
            q = TupMakeSym(0x27b, TYP(leaf), SymMakeEquiv(sym, TYP(leaf), size, disp));
            COPYBITS(q, leaf, lflags2, 0x08);
            COPYBITS(q, leaf, lflags, 0x40);
            repl(instr, leaf, q);
            return;
        }
        q = TupMakeBinary(0x2a5, 0x1004, leaf->u.mem.base, TupMakeDataAddr(0x27b, sym),
                          TupMakeIntConst(0x1004, disp), TupInsertBefore, instr);
        LSYM(leaf->u.mem.base)->def = q;
        return;
    case 0x27c:                                             // [base + disp] (sym kept in the leaf)
        q = TupMakeIndir(0x27c, TYP(leaf), sym, disp, p16, 0, leaf->u.mem.pas, leaf->u.mem.align);
        COPYBITS(q, leaf, lflags2, 0x0f);
        COPYBITS(q, leaf, lflags, 0x40);
        repl(instr, leaf, q);
        return;
    case 0x27d:                                             // [base + index*scale + disp]
        if ((FWvmManagedNative == 0 || Wvm_flag != 0) && scale <= 1 && KIND(p16) != 1 && KIND(p18) != 1) {
            q = TupMakeBinary(0x2d, TYP(p16), leaf->u.mem.base, p16, p18, TupInsertBefore, instr);
            LSYM(leaf->u.mem.base)->def = q;
            leaf->u.mem.disp = disp;
            leaf->u.mem.sym = sym;
            return;
        }
        q = TupMakeIndir(0x27d, TYP(leaf), sym, disp, p16, p18, leaf->u.mem.pas, leaf->u.mem.align);
        SETSCALE(q, scale);
        COPYBITS(q, leaf, lflags2, 0x0f);
        COPYBITS(q, leaf, lflags, 0x40);
        repl(instr, leaf, q);
        return;
    case 0x27e:                                             // [local-address + index*scale + disp]
        q = TupMakeIndir(0x27e, TYP(leaf), LSYM(p16), disp, 0, p18, leaf->u.mem.pas, leaf->u.mem.align);
        SETSCALE(q, scale);
        COPYBITS(q, leaf, lflags2, 0x08);
        COPYBITS(q, leaf, lflags, 0x40);
        repl(instr, leaf, q);
        TupFree(p16);
        return;
    case 0x27f:                                             // [index*scale + disp]
        q = TupMakeIndir(0x27f, TYP(leaf), sym, disp, 0, p18, leaf->u.mem.pas, leaf->u.mem.align);
        SETSCALE(q, scale);
        COPYBITS(q, leaf, lflags2, 0x0f);
        COPYBITS(q, leaf, lflags, 0x40);
        repl(instr, leaf, q);
        return;
    }
    return;

L_lea:
    // ---- no memory operand: `instr` itself (an add/shift/move) is rewritten as mov/lea/add ----
    switch (form) {
    case 0x27a:
        OPC(instr) = 0x12;
        if (disp == 0) {
            TupAppendSrc(instr, p16);
            return;
        }
        if (SymCheckEquiv(LSYM(p16), disp) != 0) {
            TupAppendSrc(instr, TupMakeDataAddr(0x27a, SymMakeEquiv(LSYM(p16), 0x1001, 4, disp)));
            TupFree(p16);
            return;
        }
        OPC(instr) = 0x2a5;
        TupAppendSrc(instr, p16);
        TupAppendSrc(instr, TupMakeIntConst(0x1004, disp));
        return;
    case 0x27b:
        OPC(instr) = 1;
        if (SymCheckEquiv(sym, disp) != 0) {
            if (disp == 0)
                TupAppendSrc(instr, TupMakeDataAddr(0x27b, sym));
            else
                TupAppendSrc(instr, TupMakeDataAddr(0x27b, SymMakeEquiv(sym, sym->ty, 4, disp)));
            return;
        }
        q = TupAlloc(5);                                    // TK_EA: OPSYMOFF sym+disp
        q->u.mem.disp = disp;
        OPC(q) = 0x280;
        TYP(q) = TYP(instr);
        q->u.mem.sym = sym;
        TupAppendSrc(instr, q);
        return;
    case 0x27c:
        if (sym == 0 && disp == 0) {
            OPC(instr) = 1;
            TupAppendSrc(instr, p16);
            return;
        }
        q = DST(instr);
        if (ISRS(q) && DEFOF(q) != 0) {
            if (KIND(p16) != 1 || DEFOF(p16) != 0)
                goto L_b203;
        }
        if (KIND(p16) == 1 && LSYM(p16) == LSYM(q))
            goto L_b203;
        goto L_b277;
L_b203:
        if (sym != 0 && SymCheckEquiv(sym, disp) == 0)
            goto L_b277;
        TupAppendSrc(instr, p16);
        if (sym != 0) {
            OPC(instr) = 0x2d;
            if (disp != 0)
                TupAppendSrc(instr, TupMakeDataAddr(0x27b, SymMakeEquiv(sym, sym->ty, 4, disp)));
            else
                TupAppendSrc(instr, TupMakeDataAddr(0x27b, sym));
            return;
        }
        if (disp > 0) {
            OPC(instr) = 0x2d;
        } else {
            disp = -disp;
            OPC(instr) = 0x32;
        }
        TupAppendSrc(instr, TupMakeIntConst(TYP(instr), disp));
        return;
L_b277:
        OPC(instr) = 0x12;
        TupAppendSrc(instr, TupMakeEa(0x27c, TYP(instr), sym, disp, p16, 0));
        return;
    case 0x27d:
        if (scale <= 1 && disp == 0 && sym == 0) {
            q = DST(instr);
            if (ISRS(q) && DEFOF(q) != 0) {
                if (KIND(p16) != 1 || DEFOF(p16) != 0)
                    goto L_b301;
            }
            if (KIND(p16) == 1 && LSYM(p16) == LSYM(q)) {
L_b301:
                if (!(KIND(p16) == 1 && LREG(p16)->kind == 2 && KIND(p18) == 1 && LREG(p18)->kind == 2
                      && LSYM(p16) != LSYM(q))) {
                    OPC(instr) = 0x2d;
                    TupAppendSrc(instr, p16);
                    TupAppendSrc(instr, p18);
                    if (ISRS(p18) && (q = DEFOF(p18)) != 0 && OPC(q) == 1) {
                        TupReplaceSrc(instr, p18, SRC(q));
                        TupRemove(q);
                    }
                    return;
                }
            }
        }
        OPC(instr) = 0x12;
        q = TupMakeEa(0x27d, TYP(instr), sym, disp, p16, p18);
        SETSCALE(q, scale);
        TupAppendSrc(instr, q);
        return;
    case 0x27e:
        OPC(instr) = 0x12;
        q = TupMakeEa(0x27e, TYP(instr), LSYM(p16), disp, 0, p18);
        SETSCALE(q, scale);
        TupAppendSrc(instr, q);
        TupFree(p16);
        return;
    case 0x27f:
        if (sym == 0 && disp == 0) {
            q = DST(instr);
            if (ISRS(q) && DEFOF(q) != 0) {
                if (KIND(p18) != 1 || DEFOF(p18) != 0)
                    goto L_b3ed;
            }
            if (KIND(p18) == 1 && LSYM(p18) == LSYM(q)) {
L_b3ed:
                OPC(instr) = 0x2a;                          // shift left by log2(scale)
                TupAppendSrc(instr, p18);
                TupAppendSrc(instr, TupMakeIntConst(TYP(instr), scale >= 8 ? 3 : scale >> 1));
                return;
            }
        }
        OPC(instr) = 0x12;
        q = TupMakeEa(0x27f, TYP(instr), sym, disp, 0, p18);
        SETSCALE(q, scale);
        TupAppendSrc(instr, q);
        return;
    }
L_caseD_4: ;
    goto L_abbc;
L_a22f: ;
    goto L_abbc;
L_a1a0: ;
    goto L_abbc;
}

// 0x10c0b560 LoadIndirs: the memory operands of t's source list are loaded into temps first (regs: t esi)
void __fastcall LoadIndirs(TUPLE* t)
{
    if (KIND(SRC(t)) == 6)
        TupReplaceSrc(t, SRC(t), DST(TupMakeTmpUnary(1, TYP(SRC(t)), SRC(t), TupInsertBefore, t)));
    if (KIND(NEXT(SRC(t))) == 6)
        TupReplaceSrc(t, NEXT(SRC(t)), DST(TupMakeTmpUnary(1, TYP(NEXT(SRC(t))), NEXT(SRC(t)), TupInsertBefore, t)));
}

// 0x10c0b5c0 AdrKilledBetween: does anything in (start, end) write memory/register state `leaf` depends on?
// regs: start eax, leaf/end/reg on the stack (ecx, edx unused)
int __fastcall AdrKilledBetween(TUPLE* start, TUPLE* leaf, TUPLE* end, SYM* reg)
{
    TUPLE* t = NEXT(start);
    TUPLE* d;
    int globopt;

    if (t == end)
        goto L_akb_ret0;
    globopt = Globopt_flag;
    do {
        if (t->u.h.iflags & 1) {
            for (d = DST(t); d != 0; d = NEXT(d)) {
                if (globopt != 0 && FWvmSafe == 0 && ItfPartialInterf(d, leaf) == 0)
                    continue;
                if (reg == 0 || KIND(d) != 6 || d->u.mem.base == 0 || LREG(d->u.mem.base) != reg)
                    return 1;
            }
        }
        t = NEXT(t);
    } while (t != end);
L_akb_ret0:
    return 0;
}

// 0x10c0b640 AdrFoldLea: fold the add/lea that defines a memory operand's base register into the operand
// regs: mem eax, instr stack. Returns the (possibly re-found) memory operand.
TUPLE* __fastcall AdrFoldLea(TUPLE* mem, TUPLE* instr)
{
    TUPLE* baseLeaf = mem->u.mem.base;                  // local_18
    TUPLE* def;                                         // piVar2: the add/lea defining it
    TUPLE* nbase;                                       // local_2c: new base leaf
    TUPLE* nindex;                                      // local_30: new index leaf
    int ndisp;                                          // local_1c
    unsigned nop;                                       // local_20: the new address form
    SYM* nsym;                                          // local_c
    unsigned char nscale;                               // bVar8
    SYM* reg;                                           // iVar3
    TUPLE* end;                                         // piVar9
    TUPLE* ea;
    TUPLE* p;
    TUPLE* nl;
    TUPLE* memList;
    int found;

    if (KIND(baseLeaf) != 1)
        goto L_af_ret;
    if (LSYM(baseLeaf)->kind != 3)
        goto L_af_ret;
    def = DEFOF(baseLeaf);
    if (def == 0)
        goto L_af_ret;
    if (OPC(def) == 0x2d) {                             // add
        nindex = NEXT(SRC(def));
        if (KIND(nindex) != 7 && KIND(nindex) != 1)
            return mem;
        if ((TYP(def) & 0xfff) != 4)
            return mem;
        nbase = SRC(def);
        if (KIND(NEXT(nbase)) == 7) {
            ndisp = ICV(nindex);
            nindex = 0;
            nop = 0x27c;
            nsym = 0;
            nscale = 0;
        } else {
            ndisp = 0;
            nop = 0x27d;
            nsym = 0;
            nscale = 0;
        }
    } else {
        if (OPC(def) != 0x12)                           // lea
            return mem;
        ea = SRC(def);
        if (KIND(ea) != 5) {
            char k = LSYM(ea)->kind;
            if (k != 3 && k != 4 && k != 5 && k != 6)
                return mem;
            if (mem->u.mem.index != 0)
                return mem;
            if ((LF(mem) & 0xf) != 0)
                return mem;
            if (mem->u.mem.disp != 0)
                return mem;
            KIND(ea) = (KIND(ea) != 3) ? 6 : 2;
            TupChangeLeafType(ea, TYP(ea));
            for (p = SRC(instr);; p = NEXT(p)) {
                if (p == 0) {
                    p = TupReplaceDst(instr, mem, ea);
                    break;
                }
                if (p == mem) {
                    p = TupReplaceSrc(instr, mem, ea);
                    break;
                }
            }
            TupRemove(def);
            return p;
        }
        if (mem->u.mem.sym != 0 && ea->u.mem.sym != 0)
            return mem;
        nindex = ea->u.mem.index;
        nbase = ea->u.mem.base;
        nsym = ea->u.mem.sym;
        ndisp = ea->u.mem.disp;
        nop = OPC(ea);
        nscale = LF(ea) & 0xf;
    }
    reg = LREG(baseLeaf);
    end = instr;
    found = RegFindInDstList(reg, instr);
    goto joined;

L_search:
    for (;;) {
        do {
            end = NEXT(end);
            p = SRC(end);
        } while (p == 0);
        for (; p != 0; p = NEXT(p)) {
            if (KIND(p) == 1 && LREG(p) == reg) {
                if (!(LF(p) & 0x20))
                    return mem;
                found = RegFindInDstList(reg, end);
                goto joined;
            }
        }
    }

joined:
    if (found != 0)
        goto L_search;
    if ((nbase == 0
         || (LREG(nbase)->kind != 1 && KIND(nbase) == 1 && LSYM(nbase)->kind == 3 && DEFOF(nbase) != 0)
         || AdrKilledBetween(def, nbase, end, reg) == 0)
        && (nindex == 0
            || (LREG(nindex)->kind != 1 && KIND(nindex) == 1 && LSYM(nindex)->kind == 3 && DEFOF(nindex) != 0)
            || AdrKilledBetween(def, nindex, end, reg) == 0)) {
L_commit:
        LF(baseLeaf) &= 0xdf;
        TupRemoveSrc(instr, baseLeaf);
        mem->u.mem.base = 0;
        if (nbase != 0) {
            nl = TupAppendSrc(instr, nbase);
            mem->u.mem.base = nl;
            LF(nl) |= 0x20;
        }
        if (nindex != 0) {
            nl = TupAppendSrc(instr, nindex);
            mem->u.mem.index = nl;
            LF(nl) |= 0x20;
            LF(mem) ^= (LF(mem) ^ nscale) & 0xf;
        }
        mem->u.mem.disp += ndisp;
        OPC(mem) = nop;
        if (nsym != 0)
            mem->u.mem.sym = nsym;
        if (instr != end) {
            // later users of the register still read it: give them their own temp register
            TupRemoveDst(instr, (TUPLE*)RegFindInDstList(reg, instr));
            if (nbase != 0 && KIND(nbase) == 1 && LSYM(nbase)->kind == 3 && DEFOF(nbase) != 0) {
                nl = TupMakeReg(0x279, TYP(nbase), SymMakeTmpReg(TYP(nbase)), LREG(nbase));
                LSYM(nl)->def = instr;
                LSYM(nbase) = LSYM(nl);
                TupAppendDst(instr, nbase);
            }
            if (nindex != 0 && KIND(nindex) == 1 && LSYM(nindex)->kind == 3 && DEFOF(nindex) != 0) {
                nl = TupMakeReg(0x279, TYP(nindex), SymMakeTmpReg(TYP(nindex)), LREG(nindex));
                LSYM(nl)->def = instr;
                LSYM(nindex) = LSYM(nl);
                TupAppendDst(instr, nindex);
            }
            for (;;) {
                do {
                    instr = NEXT(instr);
                    p = SRC(instr);
                } while (p == 0);
                for (; p != 0; p = NEXT(p)) {
                    if (KIND(p) == 1 && LREG(p) == reg) {
                        mem = TupFindMemRef(instr, p, &memList);
                        baseLeaf = mem->u.mem.base;
                        goto L_commit;
                    }
                }
            }
        }
        NEXT(PREV(def)) = NEXT(def);                    // TupRemove(def), inlined
        PREV(NEXT(def)) = PREV(def);
        TupFree(def);
    }
L_af_ret:
    return mem;
}
