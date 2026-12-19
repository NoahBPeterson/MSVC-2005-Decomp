// c2.dll mdmiscw.obj (F:\SP\vctools\compiler\utc\src\p2\wvm\mdmiscw.c): the /clr (managed, MSIL) back end's
// miscellany: signature/local-variable encoding (CorSig blobs), stack-level calculation, branch shortening,
// the "can this function be compiled to MSIL / inlined" checks, CSE undoing, lifetime renaming, local overlaying
// (stack packing), register pressure estimation and a few retyping helpers. FIRST DRAFT: written from the Ghidra
// decompilation; see mdmiscw.md for per-function status and the [I] (inferred) places.
// Built as C, /O2 /Gr, /GL + /LTCG.
#include "c2.h"

#define ICE_FILE L"F:\\SP\\vctools\\compiler\\utc\\src\\p2\\wvm\\mdmiscw.c"

/* ---- mdmiscw.obj helpers: to merge into tuple.h / il.h (same set as lowerw.c) ---- */
#ifndef LSYM
#define LSYM(t)  ((SYM*)(t)->u.sym.u.sym)
#define SRC(t)   ((t)->u.instr.src)
#define DST(t)   ((t)->u.instr.dst)
#define KIND(t)  ((t)->u.h.kind)
#define TYP(t)   ((t)->u.h.type)
#endif
#define TF(p, off, type) (*(type*)((char*)(p) + (off)))      // raw field access where no struct member is known yet
#define BNUM(b)      TF(b, 0x178, int)          // BLOCK block number [I]
#define FIRSTBLK(f)  ((BLOCK*)(f)->fg->g.first)
#define SYM_WA(s)    TF(s, 0x34, int)         // il.h SYM: wvm per-pass scratch dwords [I]
#define SYM_WB(s)    TF(s, 0x38, int)
#define SYM_WC(s)    TF(s, 0x3c, int)
#define SYM_WD(s)    TF(s, 0x40, int)
#define SYM_WCNT(s)  TF(s, 0x3c, unsigned)
#define SYM_UNDO(s)  TF(s, 0x34, WVMUNDOINFO*)
#define SYM_LIFE(s)  TF(s, 0x34, WVMLIFE*)
#define SYM_LIVE(s)  TF(s, 0x34, SBV*)
#define SYM_ORD(s)   TF(s, 0x40, unsigned)
#define SYM_NEXTLOCAL(s)   TF(s, 0x30, SYM*)
#define SYM_NEXTOVERLAY(s) TF(s, 0x30, SYM*)
#define FUNC_MAXSTACK(f)   TF(f, 0x90, int)
#define SSR_LEVEL(s)       SSR_FIELD(s, 0x37, int)

/* ---- mdmiscw.obj types: to merge into il.h ---- */

enum { ELEMENT_TYPE_VOID = 1, ELEMENT_TYPE_I1 = 4, ELEMENT_TYPE_U1, ELEMENT_TYPE_I2, ELEMENT_TYPE_U2, ELEMENT_TYPE_I4, ELEMENT_TYPE_U4,
       ELEMENT_TYPE_I8, ELEMENT_TYPE_U8, ELEMENT_TYPE_R4, ELEMENT_TYPE_R8, ELEMENT_TYPE_PTR = 0xf, ELEMENT_TYPE_BYREF = 0x10,
       ELEMENT_TYPE_FNPTR = 0x1b };

/* ---- mdmiscw.obj externs: to merge into c2.h (unprototyped where the argument list is still a guess [I]) ---- */

 

/* ---- mdmiscw.obj's own functions: to merge into c2.h where other modules call them ---- */

// ======================================================================================================
// Functions, in address order
// ======================================================================================================

// 10c82630: number the formal parameters (SSR offset = index; a hidden struct-return slot takes index 0)
void __fastcall WvmAllocParams(FUNC* f)
{
    TUPLE* t;
    SSR* fs;
    unsigned idx;

    for (t = FIRSTBLK(f)->first->u.h.next; t != 0 && KIND(t) != TK_ENTRY; t = t->u.h.next)
        ;
    fs = *(SSR**)t->u.ins.x20.entryInfo;
    idx = 0;
    if (MscHasStructParam(SSR_FIELD(fs, 0x3c, int), fs->flags & 0x1c, p2type(fs->attr & 0x1f, SSR_FIELD(fs, 0x3c, int))) != 0)
        idx = 1;
    for (t = (TUPLE*)t->u.ins.x24.formals; t != 0; t = t->u.h.next) {
        if (KIND(t) == TK_SYM && LSYM(t)->kind == SK_PARAM) {
            SSR* ssr = LSYM(t)->base->ssr;
            if (ssr == 0)
                ICE(0x87);
            ssr->offset = idx;
            idx++;
            if (Module->flags44c & MODFLAG_ZI)
                WvmAttachTypeSigSym(ssr);
        }
    }
}

// 10c826f0: write the one-byte CEE element type of a primitive type (esi = buffer, ax = type) and return the length
int __fastcall WvmWriteCEEType(unsigned char* buf, int unused, unsigned short ty)
{
    switch (TyGetIndex(ty)) {
    case 1:  *buf = ELEMENT_TYPE_I1; return 1;   // case bodies in original's source order (by emitted byte)
    case 7:  *buf = ELEMENT_TYPE_U1; return 1;
    case 2:  *buf = ELEMENT_TYPE_I2; return 1;
    case 8:  *buf = ELEMENT_TYPE_U2; return 1;
    case 4:  *buf = ELEMENT_TYPE_I4; return 1;
    case 10: *buf = ELEMENT_TYPE_U4; return 1;
    case 6:  *buf = ELEMENT_TYPE_I8; return 1;
    case 12: *buf = ELEMENT_TYPE_U8; return 1;
    case 13: *buf = ELEMENT_TYPE_R4; return 1;
    case 14: *buf = ELEMENT_TYPE_R8; return 1;
    default: __assume(0);
    }
}

// 10c827a0: the OpenMP parameter kind -> CorSig (jump table over kinds 1..0x1c; 13..24 are the pointer forms)
CORSIG* __fastcall WvmEncodeOmpArg(unsigned char kind)
{
    SIGBUF* b = (SIGBUF*)getmem(7, 0xc);
    CORSIG* r;

    b->len = 0;
    b->cap = 0x10;
    b->data = (unsigned char*)getmem(7, 0x10);
    switch (kind) {
    case 13: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 1: IMetaEncodeElementType(b, 0x18); break;
    case 14: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 2: IMetaEncodeElementType(b, 0x4); break;
    case 15: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 3: IMetaEncodeElementType(b, 0x6); break;
    case 16: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 4: IMetaEncodeElementType(b, 0x8); break;
    case 17: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 5: IMetaEncodeElementType(b, 0xa); break;
    case 18: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 6: IMetaEncodeElementType(b, 0x19); break;
    case 19: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 7: IMetaEncodeElementType(b, 0x5); break;
    case 20: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 8: IMetaEncodeElementType(b, 0x7); break;
    case 21: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 9: IMetaEncodeElementType(b, 0x9); break;
    case 22: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 10: IMetaEncodeElementType(b, 0xb); break;
    case 23: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 11: IMetaEncodeElementType(b, 0xc); break;
    case 24: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 12: IMetaEncodeElementType(b, 0xd); break;
    case 26: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 25: IMetaEncodeElementType(b, ELEMENT_TYPE_PTR);
    case 28:
        IMetaCheckSize(b, 1);
        b->data[b->len] = ELEMENT_TYPE_VOID;
        b->len++;
        break;
    case 27: IMetaEncodeElementType(b, ELEMENT_TYPE_FNPTR); break;
    default: __assume(0);
    }
    r = (CORSIG*)getmem(0, b->len + 4);
    memcpy(r->data, b->data, b->len);
    r->len = (u8)b->len;
    return r;
}

// 10c82960: encode each of n OpenMP parameter kinds
CORSIG** __fastcall WvmEncodeOmpParams(char* kinds, unsigned long n)
{
    CORSIG** r = (CORSIG**)getmem(7, n * 4);
    unsigned long i;

    for (i = 0; i < n; i++)
        r[i] = WvmEncodeOmpArg(kinds[i]);
    return r;
}

// 10c829a0: append the CorSig of every leaf of a tuple list to the builder (grows by doubling); returns the count
unsigned long __fastcall WvmGetCorsigFromTupleList(SIGBUF* b, TUPLE* unused, TUPLE* list)
{
    unsigned long n = 0;

    for (; list != 0; list = list->u.h.next) {
        CORSIG* cs = WvmGetCorsigFromLeafTuple(list);
        unsigned clen = cs->len;
        unsigned char* cdata = cs->data;
        unsigned room = b->cap - b->len;
        unsigned char* nd;

        while (room < clen) {
            b->cap *= 2;
            room = b->cap - b->len;
        }
        nd = (unsigned char*)getmem(7, b->cap);
        memcpy(nd, b->data, b->len);
        b->data = nd;
        memcpy(b->data + b->len, cdata, clen);
        b->len += clen;
        n++;
    }
    return n;
}

// 10c82a30: a call argument that is a /clr "FE basetype 0xc" variable goes through a void* temporary
void __fastcall WvmCastArgumentToVoidPtr(TUPLE* call)
{
    TUPLE* arg = SRC(call);

    if (LSYM(arg) != 0 && (LSYM(arg)->fl6 & 0x40) != 0) {
        CORSIG* sig = (CORSIG*)getmem(0, 6);
        SSR* ssr = newnametab(Symtab, iltype(0x3004), 4, 1, 0, 4, 0, 0);
        SYM* uv = SymMakeUserVar(ssr);
        unsigned opcode = SymExtractOpcode[uv->kind];
        TY ty = uv->ty;
        TUPLE* v = TupAlloc(TK_SYM);

        v->u.h.opcode = opcode;
        v->u.h.type = ty;
        v->u.sym.u.sym = uv;

        TupMakeUnary(OPASSIGN, TYP(arg), v, arg, TupInsertBefore, call);
        TupReplaceSrc(call, arg, v);
        sig->data[0] = ELEMENT_TYPE_PTR;        // len 2: PTR VOID
        sig->data[1] = ELEMENT_TYPE_VOID;
        sig->len = 2;
        ssr->flags |= 0x2000000;
        SSR_FIELD(ssr, 0x4f, CORSIG*) = sig;
    }
}

// 10c82b20: "dst = src" of a void*-typed local back to the original variable; the assignments are chained on
// the GCCastTuples list
void __fastcall WvmCastArgumentFromVoidPtr(TUPLE** unused, SSR* ssr, SYM* from, SYM* to)
{
    CORSIG* sig = (CORSIG*)getmem(0, 6);
    TUPLE* src;
    TUPLE* dst;

    sig->data[0] = ELEMENT_TYPE_PTR;
    sig->data[1] = ELEMENT_TYPE_VOID;
    sig->len = 2;
    ssr->flags |= 0x2000000;
    SSR_FIELD(ssr, 0x4f, CORSIG*) = sig;
    src = TupAlloc(TK_SYM);
    src->u.h.opcode = SymExtractOpcode[from->kind];
    src->u.h.type = from->ty;
    src->u.sym.u.sym = from;
    if (GCCastTuples == 0) {
        dst = TupAlloc(TK_SYM);
        dst->u.h.opcode = SymExtractOpcode[to->kind];
        dst->u.h.type = to->ty;
        dst->u.sym.u.sym = to;
        GCCastTuples = TupMakeUnary(OPASSIGN, to->ty, dst, src, 0, GCCastTuples);
        return;
    }
    dst = TupAlloc(TK_SYM);
    dst->u.h.opcode = SymExtractOpcode[to->kind];
    dst->u.h.type = to->ty;
    dst->u.sym.u.sym = to;
    TupMakeUnary(OPASSIGN, to->ty, dst, src, TupInsertListAfter, GCCastTuples);
}

// 10c82c00: write the CorSig of a symbol into buf (esi) and return its length; cap is the room left
int __fastcall WvmWriteSig(unsigned char* buf, SYM* s, unsigned long cap)
{
    SSR* ssr = s->base->ssr;
    CORSIG* sig;

    if (ssr != 0 && (ssr->flags & 0x2000000) != 0) {
        sig = ModGetCorSig(ssr, 0);
        if (sig->len < cap) {
            memcpy(buf, sig->data, sig->len);
            return sig->len;
        }
        ICE(0x208);
    }
    if (TY_CLASS(s->base->ty) != 6 && TY_CLASS(s->base->ty) != 7)
        return WvmWriteCEEType(buf, 0, s->ty);
    sig = (CORSIG*)getmem(0, 9);
    IMetaCreateUniqStruct((CILMETASCOPE*)((char*)Module + 0x2dc), sig, s->base->size, 0);   // [I] struct token of the block type
    if (sig->len < cap) {
        memcpy(buf, sig->data, sig->len);
        return sig->len;
    }
    ICE(0x218);
}

// 10c82ce0: a never-referenced auto of the function still gets a local slot (/Zi without optimization)
__declspec(noinline) void __fastcall WvmAllocUnrefLocal(SSR* ssr)
{
    if (ssr->cls == 1 && (ssr->attr & 0x1c000) == 0x4000 && ssr->subcls != '&' && (ssr->flags & 0x800) == 0) {
        SYM* s = ssr->sym;

        if (s == 0)
            s = SymMakeUserVar(ssr);
        if (s->kind == SK_AUTO) {
            ssr->fl32 |= 4;
            WvmAllocLocal(s);
        }
    }
}

// 10c82d30: append the symbol's type to the LocalVarSig blob and give it the next local index
void __fastcall WvmAllocLocal(SYM* s)
{
    SSR* ssr = s->base->ssr;
    unsigned room;

    if (ssr != 0 && (ssr->flags & 0x2000000) != 0) {
        room = *SSR_FIELD(ssr, 0x4f, unsigned*);
    } else {
        unsigned c = TY_CLASS(s->base->ty);
        room = (c == 6 || c == 7) ? 5 : 1;
    }
    if ((unsigned)VarSigByteCount + room >= (unsigned)VarSigMaxCount) {
        do {
            unsigned char* nb;
            unsigned old;

            VarSigMaxCount += 0x400;
            nb = (unsigned char*)getmem(7, VarSigMaxCount);
            old = VarSigByteCount;
            memcpy(nb, VarSig, old);
            VarSig = nb;
        } while ((unsigned)VarSigByteCount + room >= (unsigned)VarSigMaxCount);
    }
    VarSigByteCount += WvmWriteSig(VarSig + VarSigByteCount, s, VarSigMaxCount - VarSigByteCount);
    if ((unsigned)VarSigByteCount >= (unsigned)VarSigMaxCount)
        ICE(0x279);
    if (s->kind == SK_TMP)
        s->u28.frameOff = LocalsCount;
    else
        s->ssr->offset = LocalsCount;
    LocalsCount++;
    if (Module->flags44c & MODFLAG_ZI)
        WvmAttachTypeSigSym(ssr);
}

// 10c82e50: finish the LocalVarSig: prefix 0x07 + compressed count, enter it in the metadata, remember the token
void __fastcall WvmVarSigEnd(void)
{
    unsigned local_4;
    int n, off, r;
    SSR* s;
    int key;
    MODULE* m;
    void* emit;

    if (LocalsCount == 0) {
        SSR_FIELD(Entry, 0xa4, u32) = 0;
        return;
    }
    local_4 = 0;
    n = IMetaSigCompressData(LocalsCount, (unsigned char*)&local_4);
    off = 4 - n;
    memcpy(VarSig + 1 + off, &local_4, n);
    VarSig[off] = 7;                    // LOCAL_SIG
    key = SSR_FIELD(Entry, 0xa4, int);
    m = Entry->module;
    s = symlookglobal(key, m);
    if (s == 0) {
        if (Ltcg == 0 || (key != 0 && Entry->module == m))
            s = symlooklocal(key, 0, m);
    }
    if (s == 0) {
        int tab4 = Ltcg != 0 ? 4 : 0;

        s = newnametab(tab4 != 0 ? Symtab0 : Symtab, 7, 0, 2, tab4, 4, 0x200000, 0);
        SSR_FIELD(Entry, 0xa4, u32) = s->key;
    }
    emit = *(void**)((char*)Module + 0x2f8);
    r = (*(int (__stdcall**)(void*, unsigned char*, int, unsigned*))(*(char**)emit + 0x5c))
            (emit, VarSig + off, VarSigByteCount - off, &local_4);   // IMetaDataEmit::GetTokenFromSig
    if (r < 0) {
        Nerrors++;
        fatal(1, C2_SRCDIR L"imeta.cpp", 0x196);
    }
    SSR_FIELD(s, 0x47, unsigned) = local_4;
}

// 10c82f80: lay out the managed frame: locals by use count, overlay packing, then the LocalVarSig
void __fastcall WvmStackAlloc(FUNC* f)
{
    TUPLE* stop;
    TUPLE* t;
    SYM* list = 0;
    SYM* sorted;
    SYM* s;
    WVMOVERLAY* ov;
    int ix;

    walk_syms_with_context(WALK_EACH, 1, WvmFreeLocal);
    Alloc_local = 0;
    WvmAllocParams(f);
    stop = ((BLOCK*)f->fg->g.last)->end;
    VarSig = VarSigBuf;
    VarSigMaxCount = 0x400;
    VarSigByteCount = 5;
    LocalsCount = 0;
    t = FIRSTBLK(f)->first->u.h.next;
    while (t != stop) {
        TUPLE* next = t->u.h.next;

        if ((t->u.h.iflags & 1) != 0 && SRC(t) != 0 && ((1 << (KIND(SRC(t)) & 0x1f)) & 0xc) != 0) {
            SYM* b = LSYM(SRC(t))->base;

            if (b->kind == SK_TMP || b->kind == SK_AUTO) {
                if ((b->fl5 & 0x20) == 0) {
                    if (b->kind == SK_AUTO) {
                        SSR* ssr = b->ssr;

                        if (ssr == 0)
                            ICE(0x2ec);
                        if ((ssr->attr & 0x200000) != 0 && (ssr->flags & 0x800) != 0) {
                            SSR* o = symtablook(Symtab0, ssr->key);

                            if (o != 0)
                                o->flags &= ~0x800u;
                        }
                        if ((b->ssr->flags & 0x800) != 0)
                            ICE(0x306);
                        b->ssr->flags |= 0x800;
                    }
                    b->fl5 |= 0x20;
                    b->hshIndirNext = list;
                    SYM_WCNT(b) = 1;
                    list = b;
                } else if (t->u.h.opcode != 0x3f1) {
                    SYM_WCNT(b)++;
                }
            }
        }
        t = next;
    }
    // insertion sort, most used first
    while (list != 0) {
        SYM* nx = list->hshIndirNext;
        SYM** pp = &sorted;

        if (sorted != 0) {
            SYM* c = sorted;

            do {
                if (SYM_WCNT(c) < SYM_WCNT(list))
                    break;
                pp = &c->hshIndirNext;
                c = *pp;
            } while (c != 0);
        }
        list->hshIndirNext = *pp;
        *pp = list;
        list = nx;
    }
    for (s = WvmStackPack(f, sorted, &ov); s != 0; s = s->hshIndirNext)
        WvmAllocLocal(s);
    if ((Globopt_flag == 0 || FWvmSafe != 0) && (Module->flags44c & MODFLAG_ZI) != 0 && Symtab != 0) {
        for (ix = 0; ix < 0x400; ix++) {
            SSR* o = Symtab[ix];

            if (o != 0) {
                while (o != 0) {
                    SSR* nx = o->hashNext;

                    WvmAllocUnrefLocal(o);
                    o = nx;
                }
                break;
            }
        }
    }
    WvmAllocOverlayedSyms(ov);
    WvmVarSigEnd();
    freelst(&Pools[7]);
    Pools[7].head = 0; Pools[7].f04 = 0; Pools[7].f08 = 0; Pools[7].f0c = 0; Pools[7].f10 = 0;
    WvmDat10d0d4cc = 0;
    WvmDat10d0d53c = 0;
    WvmDat10d0d5ac = 0;
}

// 10c83220: a synthetic parameter symbol and its OPLOCAL leaf
TUPLE* __fastcall WvmMdCreateParam(FUNC* f, char const* name, unsigned int index)
{
    SSR* ssr = newnametabwithname(0, (SSR**)f->symtab, 3, 0, 3, 4, 1, 0x100, 0);
    unsigned len;
    char* copy;
    SYM* v;

    if (Key == 0)
        fatal(0x37);
    ssr->key = Key++;
    len = strlen(name) + 1;
    copy = (char*)getmem(4, len);
    memcpy(copy, name, len);
    ssr->name = copy;
    ssr->size = 4;
    v = SymMakeUserVar(ssr);
    v->ssr->offset = index;
    return TupMakeSym(0x27a, 0x3004, v);
}

// 10c832e0: the evaluation-stack depth after the instruction (level before it in eax)
int __fastcall WvmGetStackLevelAfterInstruction(TUPLE* t, int level)
{
    int op = t->u.h.opcode;

    if (KIND(t) == TK_CALL) {
        CALLSIG* cs = TF(TF(t, 0x34, char*), 4, CALLSIG*);

        if (op == 0x376)
            level--;
        level -= cs->nargs;
        if (level < 0)
            ICE(0x3ae);
        if (cs->rty != 0x8000)
            level++;
    } else if (op == 0x3f5) {
        level--;
        if (level < 0)
            ICE(0x3bd);
    } else if (KIND(t) == TK_RETURN) {
        if (MSILLowered != 0) {
            if (level > 0)
                return level - 1;
        } else {
            if (TYP(t) != 0x8000)
                level--;
            if (level < 0)
                ICE(0x3d7);
        }
    } else {
        signed char pop = (signed char)WvmStackPop[op - OP_FIRSTWVM];
        signed char push = (signed char)WvmStackPush[op - OP_FIRSTWVM];
        int r;

        if (pop < 0)
            ICE(0x3dd);
        if (push < 0)
            ICE(0x3de);
        r = level - pop;
        if (r < 0)
            ICE(0x3e3);
        return r + push;
    }
    return level;
}

// 10c83400: maximum stack depth of the lowered stream; a stack overflow in the recursion is a fatal error
int __fastcall WvmGetMaxStackLevel(TUPLE* t, int unused, int quitOnLeave)
{
    int r = 0;

    QuitOnLeave = quitOnLeave;
    // the original wraps this in __try/__except (GetExceptionCode() == STATUS_STACK_OVERFLOW) { fatal(0x138); };
    // the link-time probe's link.exe crashes (LNK1000) on __try in this module, so the handler is only described here [I]
    r = WvmGetMaxStackLevelRecurse(t, 0);
    return r;
}

// 10c83490: walk the stream from t with the given stack level, checking the level at every label/branch and
// returning the maximum; visited tuples carry the mark in the low byte of the sequence number (+0x1c)
int __fastcall WvmGetMaxStackLevelRecurse(TUPLE* t, int level)
{
    int cur = level;
    int max = level;

    for (;;) {
        unsigned op;

        if (t == 0) {
            if (Module->flags444 & 4)
                fatal_sz(0x160, Function->entry->name, Module->name);
            if ((Function->entry->attr & 0x1f) != 0xe)
                ICE(0x4fa);
            return max;
        }
        op = t->u.h.opcode;
        if (op < 0x316 || op > 0x476) {
            switch (op) {
            case 0x2c2: case 0x2c6: case 0x2ca: case 0x2cf: case 0x2d0: case 0x2d1: case 0x2d3: case 0x2d4:
            case 0x2d5: case 0x2d6: case 0x2da: case 0x2db: case 0x2dc: case 0x2df: case 0x2e0: case 0x2e1:
            case 0x2e3: case 0x2e8: case 0x2eb: case 0x2ed:
                break;
            case 0x2c3: case 0x2d2: case 0x2d7: case 0x2e9: case 0x2ee:
                if (cur != 0)
                    ICE(0x43d);
                if (Module->flags444 & 4)
                    goto done;
                break;
            case 0x2c4: case 0x2c5:
                cur = 0;
                break;
            default:
                if (t->u.h.iflags & 1)
                    ICE(0x449);
            }
        } else {
            TF(t, 0x1d, char) = (char)cur;
            cur = WvmGetStackLevelAfterInstruction(t, cur);
            if (max <= cur)
                max = cur;
        }
        if (KIND(t) == TK_LABEL) {
            if (TF(t, 0x1c, char) != 0)
                return max;
            SSR_LEVEL(t->u.ins.x24.label) = cur;
            TF(t, 0x1c, char) = 1;
            t = t->u.h.next;
            continue;
        }
        if (KIND(t) == TK_BRANCH) {
            TUPLE* tgt;
            SSR_LABEL* ls;

            if (KIND(SRC(t)) != TK_CODEADDR || SRC(t)->u.sym.u.ssr->cls != 3 ||
                (tgt = ((SSR_LABEL*)SRC(t)->u.sym.u.ssr)->tuple) == 0)
                ICE(0x462);
            ls = tgt->u.ins.x24.label;
            if (TF(tgt, 0x1c, char) == 0) {
                int r;

                if (t->u.h.opcode == 0x408) {
                    if (QuitOnLeave != 0)
                        goto done;
                    cur = 0;
                }
                r = WvmGetMaxStackLevelRecurse(tgt, cur);
                if (max <= r)
                    max = r;
            } else {
                if (t->u.h.opcode == 0x408) {
                    if (QuitOnLeave != 0) {
                        if (SSR_LEVEL(ls) != 0)
                            ICE(0x46d);
                        return max;
                    }
                    cur = 0;
                }
                if (SSR_LEVEL(ls) != cur)
                    ICE(0x476);
            }
            if (KIND(t) == TK_BRANCH && t->u.br.ccsetters == 0 && t->u.h.opcode != 0x2c6) {
                unsigned o = t->u.h.opcode;

                if (o < 0x316 || o > 0x476 || o == 0x381 || o == 0x399 || o == 0x408 || o == 0x409)
                    goto done;
            }
            TF(t, 0x1c, char) = 1;
            t = t->u.h.next;
            continue;
        }
        if (KIND(t) == TK_SWITCH) {
            TUPLE* c = t->u.sw.cases;

            if (c != 0) {
                do {
                    TUPLE* lab = c->u.cs.label;

                    if (TF(lab, 0x1c, char) == 0) {
                        int r = WvmGetMaxStackLevelRecurse(lab, cur);

                        if (max <= r)
                            max = r;
                    } else if (SSR_LEVEL(lab->u.ins.x24.label) != cur) {
                        ICE(0x4a5);
                    }
                    c = c->u.h.next;
                } while (c != 0);
            }
            TF(t, 0x1c, char) = 1;
            t = t->u.h.next;
            continue;
        }
        if (KIND(t) == TK_RETURN) {
            if ((Module->flags444 & 4) == 0) {
                if (cur != 0 && (t->u.h.opcode != 0x406 || cur != 1))
                    ICE(0x4c6);
            } else if (cur != 0 && (t->u.h.opcode != 0x406 || cur != 1)) {
                fatal(0x160, SSGetUnameW((SSR*)Function->entry), Module->name);
            }
            goto done;
        }
        if (t->u.h.opcode == 0x3cf) {
            if (cur != 0 && (Module->flags444 & 4) == 0)
                ICE(0x4cf);
            goto done;
        }
        if (t->u.h.opcode == 0x302) {
            if (cur != 0)
                ICE(0x4d7);
        } else if (t->u.h.opcode == 0x2f5) {
            TUPLE* p;

            for (p = t->u.ins.prev; p != 0 && KIND(p) != TK_BLOCK; p = p->u.ins.prev)
                ;
            if (p->u.ins.x20.bb == 0 || (p->u.ins.x20.bb->n.next != 0 && Globopt_flag != 0)) {
                SSR* fs = Function->entry;

                if (Module->flags444 & 4)
                    fatal_sz(0x160, Function->entry->name, Module->name);
                if ((fs->attr & 0x1f) != 0xe && WvmFuncReturnsByRef(fs) == 0)
                    ICE(0x4e9);
            }
            return max;
        }
        TF(t, 0x1c, char) = 1;
        t = t->u.h.next;
        continue;
    done:
        TF(t, 0x1c, char) = 1;
        return max;
    }
}

// 10c83910: the function's maximum evaluation-stack depth (FUNC+0x90), over the main stream, each
// catch/finally handler entry and any code not reached by the walk
#pragma inline_depth(0)
void __fastcall WvmCalculateStackLevels(FUNC* f)
{
    TUPLE* t;
    unsigned lev;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next)
        TF(t, 0x1c, char) = 0;
    FUNC_MAXSTACK(f) = WvmGetMaxStackLevel(FIRSTBLK(f)->first, 0, 0);
    if ((f->flags & 0x140000) != 0 || (f->entry->flags & 0x1000) != 0) {
        for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
            unsigned op = t->u.h.opcode;

            if (op == 0x2d3 || op == 0x2e0) {
                lev = (unsigned short)WvmGetMaxStackLevel(t->u.h.next, 0, 1);
                if (FUNC_MAXSTACK(f) < lev)
                    FUNC_MAXSTACK(f) = lev;
            }
        }
        if ((f->flags & 0x100000) != 0 && (unsigned)FUNC_MAXSTACK(f) < 4u)
            FUNC_MAXSTACK(f) = 4;
    }
    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        if (TF(t, 0x1c, char) == 0 && ((t->u.h.iflags & 1) != 0 || KIND(t) == TK_LABEL)) {
            lev = (unsigned short)WvmGetMaxStackLevel(t, 0, 0);
            if (FUNC_MAXSTACK(f) < lev)
                FUNC_MAXSTACK(f) = lev;
        }
    }
}
#pragma inline_depth()

// 10c83a00: every branch goes to its short form first; each instruction's encoded length is cached at +0x1c
void __fastcall WvmMdPrepAdjustBranchLength(FUNC* f)
{
    unsigned char buf[0x48];
    TUPLE* t;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        if ((t->u.h.iflags & 1) != 0) {
            if (KIND(t) == TK_BRANCH) {
                unsigned n = t->u.h.opcode;

                if (KIND(SRC(t)) == TK_CODEADDR && SRC(t)->u.sym.u.ssr->cls == 3) {
                    switch (n) {
                    case 0x384: n = 0x38e; break;
                    case 0x385: n = 0x38f; break;
                    case 0x389: n = 0x394; break;
                    case 0x386: n = 0x390; break;
                    case 0x38a: n = 0x395; break;
                    case 0x387: n = 0x391; break;
                    case 0x38b: n = 0x396; break;
                    case 0x388: n = 0x392; break;
                    case 0x38c: n = 0x397; break;
                    case 0x38d: n = 0x398; break;
                    case 0x381: n = 0x399; break;
                    case 0x382: n = 0x39a; break;
                    case 0x383: n = 0x39b; break;
                    case 0x408: n = 0x409; break;
                    }
                    t->u.h.opcode = n;
                }
            }
            TF(t, 0x1c, unsigned char) = WvmDecode(t, buf, 0, 0);
        } else {
            if (KIND(t) == TK_LABEL)
                TF(t, 0x1c, char) = 0;
        }
    }
}

// 10c83bc0: a short branch whose target is out of the signed-byte range becomes the long form (3 bytes longer);
// returns 3 when it changed. pos/limit: the branch's own offset and the offset bias of labels not yet laid out
long __fastcall WvmMdAdjustBranchLength(TUPLE* t, long pos, unsigned char pass, long bias)
{
    SSR_LABEL* ls;

    if (SRC(t)->u.h.kind != TK_CODEADDR)
        return 0;
    ls = (SSR_LABEL*)SRC(t)->u.sym.u.ssr;
    if (ls->cls == 3) {
        long off = ls->offset;

        if (TF(ls->tuple, 0x1c, unsigned char) != pass)
            off += bias;
        if ((unsigned)(off - pos + 0x80) > 0xff) {
            unsigned n;

            switch (t->u.h.opcode) {
            case 0x38e: n = 0x384; break;
            case 0x38f: n = 0x385; break;
            case 0x394: n = 0x389; break;
            case 0x390: n = 0x386; break;
            case 0x395: n = 0x38a; break;
            case 0x391: n = 0x387; break;
            case 0x396: n = 0x38b; break;
            case 0x392: n = 0x388; break;
            case 0x397: n = 0x38c; break;
            case 0x398: n = 0x38d; break;
            case 0x399: n = 0x381; break;
            case 0x39a: n = 0x382; break;
            case 0x39b: n = 0x383; break;
            case 0x409: n = 0x408; break;
            default: return 0;
            }
            TF(t, 0x1c, char) += 3;
            t->u.h.opcode = n;
            return 3;
        }
    }
    return 0;
}

// 10c83da0: per-function WVM state at the start of a function (ssr = the function's symbol)
void __fastcall WvmInitFuncFlags(SSR* ssr)
{
    int flags = Module->flags454;

    FWvmMapSsrEntrys = 0;
    if ((flags & 0x80) != 0) {
        Wvm_flag = 1;
        FWvmCanCompileFunc = 1;
        FWvmMgdTypesUsed = 0;
        FWvmAppDomainVarUsed = 0;
        FWvmAlignedTypesUsed = 0;
        FWvmNonNativePtrUsed = 0;
        WvmUnsupportedCode = 0;
        if ((flags & 0x40) != 0 || (ssr->attr & 0x80000) == 0)
            return;
        FWvmCanCompileFunc = 0;
        FWvmMapSsrEntrys = 1;
    }
    Wvm_flag = 0;
}

// 10c83e10
__declspec(noinline) void __fastcall WvmSetFuncFlagState(WVMFUNCFLAGSSTATE* st)
{
    Wvm_flag = st->wvmFlag;
    FWvmCanCompileFunc = st->canCompile;
    FWvmMapSsrEntrys = st->mapSsrEntrys;
    FWvmMgdTypesUsed = st->mgdTypesUsed;
    FWvmAppDomainVarUsed = st->appDomainVarUsed;
    FWvmAlignedTypesUsed = st->alignedTypesUsed;
    FWvmNonNativePtrUsed = st->nonNativePtrUsed;
    WvmUnsupportedCode = st->unsupportedCode;
}

// 10c83e60: merge a callee's state into the current one (AND for the "can" flags, OR for the "used" flags)
void __fastcall WvmAddFuncFlagState(WVMFUNCFLAGSSTATE* st)
{
    if (Wvm_flag == 0 || st->wvmFlag == 0)
        Wvm_flag = 0;
    else
        Wvm_flag = 1;
    if (FWvmCanCompileFunc == 0 || st->canCompile == 0)
        FWvmCanCompileFunc = 0;
    else
        FWvmCanCompileFunc = 1;
    if (FWvmMapSsrEntrys != 0 || st->mapSsrEntrys != 0)
        FWvmMapSsrEntrys = 1;
    else
        FWvmMapSsrEntrys = 0;
    if (FWvmMgdTypesUsed != 0 || st->mgdTypesUsed != 0)
        FWvmMgdTypesUsed = 1;
    else
        FWvmMgdTypesUsed = 0;
    if (FWvmAppDomainVarUsed != 0 || st->appDomainVarUsed != 0)
        FWvmAppDomainVarUsed = 1;
    else
        FWvmAppDomainVarUsed = 0;
    if (FWvmAlignedTypesUsed != 0 || st->alignedTypesUsed != 0)
        FWvmAlignedTypesUsed = 1;
    else
        FWvmAlignedTypesUsed = 0;
    if (FWvmNonNativePtrUsed == 0 && st->nonNativePtrUsed == 0) {
        FWvmNonNativePtrUsed = 0;
        WvmUnsupportedCode |= st->unsupportedCode;
    } else {
        FWvmNonNativePtrUsed = 1;
        WvmUnsupportedCode |= st->unsupportedCode;
    }
}

// 10c83f30: managed/native decision for the function being compiled (Entry), from its flags and the ambient state
void __fastcall WvmMdInitEntry(void)
{
    u32 fl;
    u32* mf2;
    SSR* e;

    if (Wvm_flag != 0 && FWvmCanCompileFunc == 0)
        Wvm_flag = 0;
    e = Entry;
    fl = e->flags;
    mf2 = &Module->flags454;
    FWvmManagedNative = FWvmAmbientManaged;
    if ((fl & 0x1000000) == 0) {
        if ((fl & 0x800000) == 0) {
            if ((*(unsigned char*)mf2 & 0x80) == 0) {
                if (NoCodeGenPass == 0)
                    e->flags = (FWvmAmbientManaged != 0 ? 0x1000000 : 0x800000) | fl;
            } else {
                if (FWvmCanCompileFunc == 0) {
                    Wvm_flag = 0;
                    FWvmMapSsrEntrys = 1;
                    e->flags = (fl & 0xfeffffff) | 0x800000;
                } else {
                    Wvm_flag = 1;
                    FWvmMapSsrEntrys = 0;
                }
                if (NoCodeGenPass == 0)
                    e->flags |= 0x1000000;
            }
        } else if ((signed char)*mf2 < 0) {
            if ((*mf2 & 0x40) != 0)
                WvmUnsupportedCode = 0x80;
        } else {
            FWvmManagedNative = 0;
        }
    } else if ((*(unsigned char*)mf2 & 0x80) == 0) {
        FWvmManagedNative = 1;
    } else if (FWvmCanCompileFunc == 0) {
        Wvm_flag = 0;
        FWvmMapSsrEntrys = 1;
        e->flags = (fl & 0xfeffffff) | 0x800000;
    } else {
        Wvm_flag = 1;
        FWvmMapSsrEntrys = 0;
    }
    if ((*(unsigned char*)mf2 & 0x80) != 0) {
        RTC_GZFlag = 0;
        RTC_Uninit = 0;
        RTC_StackVerify = 0;
        RTC_ShorteningConvert = 0;
        Runtime_checks = 0;
        EnC_rebuild = 0;
        EnC_build = 0;
    }
}

// 10c84090: the descriptor symbol for a call from f to s; warns for an unmanaged call from managed code and
// moves the call-graph edge to the descriptor
SSR* __fastcall WvmMdMapSsrEntry(SSR* s, FUNC* f)
{
    SSR* d = CiGetFormalDescrSym(s, 0);

    if (TF(SSR_FIELD(s, 0x4c, METAINFO*), 0x14, unsigned char) == 7 && FromInlining == 0) {
        if (s->attr & 0x400)
            get_nonimport(s);
        MultiByteToWideChar(0xfde9, 0, und_name_aux(s, 0, 1), -1, Tmp_wbufname, 0x1020);
        warning(3, 0x318, Tmp_wbufname);
    }
    if (f->entry->cg != 0 && (d->attr & 0x4000) != 0) {
        CgRemoveCallee(f->entry->cg, s);
        CgAddCallee(f->entry->cg, d, 0);
    }
    if ((d->attr & 0x4000) != 0 && (d->attr & 0x10000) != 0 && (SSR_FIELD(d, 0x8e, u8) & 0x80) != 0) {
        if (SSR_FIELD(d, 0x9c, SSR*) == 0) {
            WvmMdMakeUnmanagedThunkNativeEntry(d);
            return SSR_FIELD(d, 0x9c, SSR*);
        }
        return SSR_FIELD(d, 0x9c, SSR*);
    }
    return d;
}

// 10c84170: replace the managed body with a jump to the native thunk target
void __fastcall WvmMdMakeUnmanagedThunk(FUNC* f, TUPLE* where)
{
    SYM* sym = SymMakeUserVar(SSR_FIELD(f->entry, 0x94, SSR*));
    TUPLE* v = TupAlloc(TK_SYM);

    v->u.sym.u.sym = sym;
    v->u.h.opcode = SymExtractOpcode[sym->kind];
    v->u.h.type = sym->ty;
    TupMakeBranch(0x10, 0, v, 0, 0, TupInsertAfter, where);
    Wvm_flag = 0;
    FWvmManagedNative = 0;
}

// 10c841e0: the native entry copy ("&5" + name) of an unmanaged function, made once and kept at SSR+0x9c
void __fastcall WvmMdMakeUnmanagedThunkNativeEntry(SSR* s)
{
    if (SSR_FIELD(s, 0x9c, SSR*) == 0) {
        SSR* d = dupsym(s, 4);
        SSR* r;

        d->fl32 &= 0xfa;
        d->attr = (d->attr & 0xfffebe9f) | 0x80;
        SSR_FIELD(d, 0x24, u32) = 0;
        SsrSegmap(d);
        if (Key == 0)
            fatal(0x37);
        d->key = Key++;
        d->name = pstrconcatdup("", d->name + 6, 4);
        r = putsym(Symtab0, d);
        SSR_FIELD(s, 0x9c, SSR*) = r;
        if (s->fl32 & 4)
            to_be_emitted_aux(r, 1);
    }
}

// 10c84280: __asm { int 3 } statements become the debug-break intrinsic; only done when every __asm block is
// exactly that (any other instruction leaves the function's inline asm alone)
void __fastcall WvmConvertInlineAsm(FUNC* f)
{
    TUPLE* first;
    TUPLE* t;
    TUPLE* c;
    TUPLE* stop;
    TUPLE* nx;

    if ((f->flags & FUNCF_ASM) == 0)
        return;
    first = FIRSTBLK(f)->first;
    for (t = first; t != 0; t = t->u.h.next) {
        if (KIND(t) == TK_TUPLIST && t->u.h.opcode == OPASM) {
            for (c = t->u.tl.list; c != 0; c = c->u.h.next) {
                if (c->u.h.opcode != 7)
                    return;
                if (KIND(SRC(c)) != TK_ICONST)
                    return;
                if (SRC(c)->u.icon.value != 3)      // int 3
                    return;
            }
        }
    }
    stop = ((BLOCK*)f->fg->g.last)->end;
    for (t = first->u.h.next; t != stop; t = nx) {
        nx = t->u.h.next;
        if (KIND(t) == TK_TUPLIST && t->u.h.opcode == OPASM) {
            for (c = t->u.tl.list; c != 0; c = c->u.h.next) {
                TUPLE* n = TupAlloc(TK_INTRINSIC);

                n->u.h.iflags |= 1;
                n->u.h.opcode = OPINTRINSIC;
                n->u.h.type = 0x8000;
                n->u.intrin.intrin = 0x21f;
                TupAppendSrcInstrMemRefRegs(n);
                n->u.ins.prev = t->u.ins.prev;
                t->u.ins.prev = n;
                n->u.h.next = t;
                n->u.ins.prev->u.h.next = n;
                n->u.ins.line = (u16)LineOffset;
            }
            t->u.ins.prev->u.h.next = t->u.h.next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
        }
    }
    f->flags &= ~FUNCF_ASM;
}

// 10c84400: decide whether the function can stay managed: unsupported MSIL/native constructs are reported
// and the function falls back to a native entry (always returns 1)
int __fastcall WvmCheckFunc(FUNC* f)
{
    SSR* e = f->entry;
    u32 a = e->attr;
    unsigned unsup;
    int managedOnly;
    unsigned masked = 0;

    if ((a & 0x10000) != 0) {
        if (strcmp(e->name, "_DllMain@12") == 0) {
            u16 w[100];

            MultiByteToWideChar(0xfde9, 0, "_DllMain@12", 0xb, w, 100);
            w[11] = 0;
            warning(1, 0x2eb, w);
        }
        return 1;
    }
    if ((SSR_FIELD(Entry, 0x50, u32) & 0x10000) == 0 && (a & 0x80000) == 0) {
        CiCreateNativeEntrySymbol(e, 1);
        CiChangeManagedEntryToUnmanaged(e, 0, 1);
        if (SSR_FIELD(e, 0xa0, u32) != 0)
            IMetaDeleteMethodDef((char*)Module + 0x2dc, 0, SSR_FIELD(e, 0xa0, u32));
        return 0;
    }
    managedOnly = (a >> 0x13) & 1;
    if (managedOnly == 0) {
        WvmUnsupportedCode |= WvmGetUnsupportedMSIL(f);
        if ((WvmUnsupportedCode & 0x2c7e9) == 0)
            return 1;
    }
    unsup = WvmUnsupportedCode;
    if ((Module->flags454 & 0x40) == 0) {
        masked = WvmUnsupportedCode & 0x2c7e9;
        WvmUnsupportedCode = (unsup & 0xfffd3816) | WvmGetUnsupportedNativeFromMSIL(f);
        unsup = WvmUnsupportedCode;
        if ((WvmUnsupportedCode & 0x50810) == 0) {
            if (managedOnly == 0) {
                CiCreateNativeEntrySymbol(e, 1);
                CiChangeManagedEntryToUnmanaged(e, 0, 1);
                if (SSR_FIELD(e, 0xa0, u32) != 0)
                    IMetaDeleteMethodDef((char*)Module + 0x2dc, 0, SSR_FIELD(e, 0xa0, u32));
                WvmMessage(1, masked, e);
                return 0;
            }
            return 1;
        }
        if ((Entry->attr & 0x80000) == 0) {
            int lvl = GetWarnLevel(0x319);

            SetUserWarningLevel(1, 0x319);
            WvmMessage(1, masked, e);
            ResetUserWarningLevel(lvl, 0x319);
            unsup = WvmUnsupportedCode;
        }
    }
    WvmMessage(0, unsup, e);
    if ((e->attr & 0x80000) == 0 && (unsup & 0x50810) == 0) {
        CiCreateNativeEntrySymbol(e, 1);
        CiChangeManagedEntryToUnmanaged(Entry, 0, 0);
    }
    SSR_FIELD(e, 0x50, u32) &= ~0x20u;
    if ((Module->flags454 & 0x40) == 0 && (unsup & 0x50810) == 0 && SSR_FIELD(e, 0x94, SSR*) != 0)
        RemoveReloc(SSR_FIELD(e, 0x94, SSR*));
    return 0;
}

// 10c84640: report each unsupported-construct bit of mask against ssr (warn when warnOnly, else error; some
// bits are fatal for the managed version and fall back to native)
static __forceinline void WvmFatalMessage(int id)
{
    error(0x15a, Tmp_wbufname, GetMsgW(id));
    SSR_FIELD(Entry, 0x50, u32) = (SSR_FIELD(Entry, 0x50, u32) & ~0x20u) | 0x800000;
    RemoveReloc(SSR_FIELD(Entry, 0x94, SSR*));
}

void __fastcall WvmMessage(int warnOnly, int mask, SSR* ssr)
{
    unsigned left = (unsigned)mask & 0xffffcfff;
    unsigned bit = 1;

    while (left != 0) {
        int sel = bit & left;

        if (sel != 0) {
            const u16* msg;
            int asError = warnOnly == 0;

            if (ssr->attr & 0x400)
                get_nonimport(ssr);
            MultiByteToWideChar(0xfde9, 0, und_name_aux(ssr, 0, 1), -1, Tmp_wbufname, 0x1020);
            switch (sel) {              // no other bit is ever set: the original tests none of the leftover values
            case 1:
                msg = GetMsgW(0xe6);
                break;
            case 2: case 4: case 0x10:
                msg = GetMsgW(0xe2);
                asError = 1;
                break;
            case 8:
                msg = GetMsgW(0xdf);
                break;
            case 0x20:
                WvmFatalMessage(0xe3);
                return;
            case 0x40:
                msg = GetMsgW(0xe8);
                break;
            case 0x80: case 0x200:
                msg = GetMsgW(0xdd);
                break;
            case 0x100:
                msg = GetMsgW(0xe0);
                break;
            case 0x400: {
                const MSGENT* m;

                preload_msgs();
                for (m = MSGTAB; m->id != 0 && m->id != 0xe1; m++)
                    ;
                msg = m->str != 0 ? m->str : L"";
                break;
            }
            case 0x800:
                WvmFatalMessage(0xe4);
                return;
            case 0x4000:
                msg = GetMsgW(0xe7);
                break;
            case 0x8000:
                msg = GetMsgW(0xea);
                break;
            case 0x10000:
                WvmFatalMessage(0xed);
                return;
            case 0x20000:
                msg = GetMsgW(0xf5);
                break;
            case 0x40000:
                WvmFatalMessage(0xf6);
                return;
            default:
                __assume(0);
            }
            if (asError)
                error((Module->flags454 & 0x40) ? 0x1d8 : 0x15d, Tmp_wbufname, msg);
            else
                warning(3, 0x319, msg, Tmp_wbufname);
            left &= ~bit;
        }
        bit += bit;
    }
}

// 10c84880: does the function call anything that has a declarative security check (needs a security stub)?
int __fastcall WvmContainsSecurityCheckedCall(FUNC* f)
{
    SSR* e = f->entry;
    CGNODE* n;
    CGCALL* c;

    n = CGnodes;
    if (n == 0)
        return 0;
    do {
        if (n->entry == (SSR_FUNC*)e)
            break;
        n = n->next;
    } while (n != 0);
    for (c = n->rawCalls; c != 0; c = c->next) {
        SSR* s;

        if ((c->flags & 1) != 0) {
            s = (SSR*)c->keyOrSym;
        } else {
            unsigned key = (unsigned)c->keyOrSym;
            MODULE* mod;

            if (key == 0)
                continue;
            mod = e->module;
            s = symlookglobal(key, mod);
            if (s == 0 && (Ltcg == 0 || ((unsigned)c->keyOrSym != 0 && (Entry == 0 || TF(Entry, 0x8, void*) == mod))))
                s = symlooklocal(key, 0, mod);
        }
        if (s != 0 && s->cls == 4 && (s->flags & 0x200000) != 0) {
            unsigned isDef = (s->attr >> 14) & 1;

            if (isDef == 0 || SSR_FIELD(s, 0xa0, u32) != 0) {
                if (isDef == 0)
                    return 1;
                if (IMetaHasSecurityCheck((char*)Module + 0x2dc, SSR_FIELD(s, 0xa0, u32)) != 0)
                    return 1;
            }
        }
    }
    return 0;
}

// 10c84960: members of System.Object (Equals, GetType, ToString, .ctor) and anything of System.Console may be
// referenced from inlined code
int __fastcall WvmIsKnownPublicMember(CILMETASCOPE* scope, unsigned int token, unsigned int unused)
{
    char* cls;
    char* name = IMetaGetName(scope, token, &cls);

    if (!strcmp(cls, "System.Object")) {
        if (!strcmp(name, "Equals"))
            return 1;
        else if (!strcmp(name, "GetType"))
            return 1;
        else if (!strcmp(name, "ToString"))
            return 1;
        else if (!strcmp(name, ".ctor"))
            return 1;
    }
    return !strcmp(cls, "System.Console");
}

// 10c849f0: is B's constructor the base-class constructor call made from A's constructor?
int __fastcall WvmIsBaseClassInitialization(CILMETASCOPE* scopeA, unsigned classA, unsigned memberA,
                                            CILMETASCOPE* scopeB, unsigned classB, unsigned memberB)
{
    if ((classA & 0xffffff) != 0 && (classB & 0xffffff) != 0) {
        if (IMetaIsDirectAncestor(scopeB, classB, scopeA, classA) != 0) {
            if (IMetaIsConstructor(scopeA, memberA) != 0) {
                if (IMetaIsConstructor(scopeB, memberB) != 0)
                    return 1;
            }
        }
    }
    return 0;
}

// 10c84a40: may the callee (an /clr method) be inlined into the caller: access rules, remoting, class
// constructors, and every member the callee references must be visible from the caller's class
int __fastcall WvmCanInlineManagedTypeMethod(SSR* caller, SSR* callee)
{
    unsigned tCallee = SSR_FIELD(callee, 0xa0, u32);
    unsigned tCaller = SSR_FIELD(caller, 0xa0, u32);
    CILMETASCOPE* scopeCallee = (CILMETASCOPE*)((char*)callee->module + 0x2dc);
    CILMETASCOPE* scopeCaller = (CILMETASCOPE*)((char*)caller->module + 0x2dc);
    unsigned calleeClass, callerClass, flags;
    int hasCctor;

    if (IMetaCanInlineSecurity(scopeCaller, tCaller, scopeCallee, tCallee) == 0)
        return 0;
    calleeClass = IMetaGetClassFromMember(tCallee, scopeCallee);
    callerClass = IMetaGetClassFromMember(tCaller, scopeCaller);
    if (ooTypeMightRemote(TF(callee->module, 0x310, OOHASH*), calleeClass) != 0)
        return 0;
    if (callerClass != 0x2000000) {
        unsigned mapped = callerClass;

        if (scopeCallee != scopeCaller)
            mapped = IMetaFindTypeFromScope(scopeCallee, scopeCaller, callerClass);
        if (calleeClass == mapped)
            return 1;
        if (WvmIsBaseClassInitialization(scopeCaller, callerClass, tCaller, scopeCallee, mapped, tCallee) != 0 &&
            FWvmSafe != 0)
            return 0;
    }
    hasCctor = ooTypeHasCCtor(TF(callee->module, 0x310, OOHASH*), calleeClass);
    if ((IMetaIsConstructor(scopeCallee, tCallee) == 0 || hasCctor == 0) &&
        (((flags = IMetaGetMemberFlags(scopeCallee, tCallee)) & 0x10) == 0 || hasCctor == 0)) {
        if (calleeClass != 0x2000000) {
            CGNODE* n;
            CGCALL* c;

            if (CGnodes == 0)
                return 0;
            n = CgFindNode(callee);
            for (c = n->rawCalls; c != 0; c = c->next) {
                SSR* s;
                CILMETASCOPE* scope;
                unsigned tok, t2, mf;
                unsigned char b;

                if ((c->flags & 1) == 0) {
                    if (c->keyOrSym == 0)
                        continue;
                    s = symlook((unsigned)c->keyOrSym, callee->module);
                } else {
                    s = (SSR*)c->keyOrSym;
                }
                scope = (CILMETASCOPE*)((char*)s->module + 0x2dc);
                if ((s->flags & 0x200000) == 0)
                    continue;
                if (s->cls == 4)
                    tok = SSR_FIELD(SSR_FIELD(s, 0x4c, char*), 0x10, u32);
                else
                    tok = SSR_FIELD(s, 0x47, u32);
                if (IMetaIsTypeToken(tok) != 0)
                    continue;
                t2 = tok;
                if ((tok & 0xff000000) == 0x0a000000) {         // memberref
                    t2 = IMetaGetTokenFromMemberRef(scope, tok);
                    if (t2 == 0) {
                        if (IMetaGetClassFromMember(tok, scope) != 0 && WvmIsKnownPublicMember(scope, tok, 0) == 0)
                            return 0;
                        continue;
                    }
                    if (t2 == 0x1b000000)
                        continue;
                }
                if ((t2 & 0xff000000) != 0x04000000 && (t2 & 0xff000000) != 0x06000000)
                    continue;
                mf = IMetaGetInlineeMemberFlags(scope, callerClass, callerClass);
                if (mf == 0)
                    return 0;
                b = (unsigned char)mf;
                if ((b & 6) == 6 || (b & 3) == 3)
                    continue;
                if ((b & 5) == 5) {
                    if ((IMetaGetClassFromMember(t2, scope) & 0x1000000) == 0)
                        continue;
                    goto vis;
                } else if ((mf & 6) != 0) {
                vis:
                    {
                        unsigned cc = IMetaGetClassFromMember(tCaller, scopeCaller);
                        unsigned ct = calleeClass;

                        if (FWvmSafe == 0)
                            ct = IMetaGetClassFromMember(t2, scope);
                        if (TF(Module, 0x310, int) == 0)
                            return 0;
                        if (scopeCallee != scopeCaller && ((cc = IMetaFindTypeFromScope(scopeCallee, scopeCaller, cc)) & 0xffffff) == 0)
                            return 0;
                        if (ooIsAncestorToken(TF(callee->module, 0x310, OOHASH*), ct, cc) == 0)
                            return 0;
                    }
                }
                if ((mf & 1) != 0)
                    return 0;
            }
        }
        return 1;
    }
    return 0;
}

// 10c84d50: can the callee be inlined into the caller as far as managed code is concerned
int __fastcall WvmCanInlineEntry(SSR* callee, SSR* caller)
{
    if (Wvm_flag != 0) {
        METAINFO* mi;

        if ((callee->attr & 0x90000) != 0 || (SSR_FIELD(callee, 0x50, u32) & 0x10000) == 0)
            return 0;
        if ((callee->attr & 0x400) == 0) {
            if (IMetaHasSecurityCheck((char*)callee->module + 0x2dc, SSR_FIELD(callee, 0xa0, u32)) != 0)
                return 0;
            mi = SSR_FIELD(callee, 0x4c, METAINFO*);
            if (mi != 0 && (signed char)TF(mi, 0x14, char) >= 0 && (signed char)TF(mi, 0x14, char) <= 5 &&
                caller != 0 && WvmCanInlineManagedTypeMethod(caller, callee) == 0)
                return 0;
        }
    }
    return 1;
}

// 10c84dc0
int __fastcall WvmCanInlineFunc(FUNC* f)
{
    unsigned u = WvmUnsupportedCode | WvmGetUnsupportedMSIL(f);
    int ok = (u & 0x2c7e9) == 0;

    WvmUnsupportedCode = u;
    if (Wvm_flag == 0 && (Module->flags454 & 0x40) == 0) {
        if (ok)
            return 0;
        if ((f->entry->flags50 & 0x10000) == 0)
            return 1;
        WvmUnsupportedCode = WvmGetUnsupportedNativeFromMSIL(f) | (u & 0xfffd3816);
        ok = (WvmUnsupportedCode & 0x50810) == 0;
    }
    return ok;
}

// 10c84e40: copy the CorSigs of foreign-module locals referenced by the tuples into the function's module scope
void __fastcall WvmFixLocalCorSigsTups(FUNC* dst, FUNC* src, TUPLE* t)
{
    MODULE* m = dst->entry->module;

    for (; t != 0; t = t->u.h.next) {
        if ((t->u.h.iflags & 1) != 0) {
            TUPLE* l = SRC(t);
            int second = 0;

            for (;;) {
                SSR* sym;

                if (l == 0) {
                    if (second)
                        break;
                    l = DST(t);
                    second = 1;
                    if (l == 0)
                        break;
                }
                sym = (SSR*)TupGetFeSym(l);
                if (sym != 0 && (sym->flags & 0x2000000) != 0 && sym->module != m && sym->cls == 1) {
                    u32 a = sym->attr;
                    unsigned k = 1;

                    if ((a & 0x1c000) == 0x4000 || (k = sym->attr & 0x1c000) == 0xc000) {
                        CORSIG* aux = 0;
                        void* from = (char*)sym->module + 0x2dc;
                        void* to = (char*)m + 0x2dc;

                        if (a & 0x40000)
                            aux = IMetaCopyCorSigToScope(SSR_FIELD(sym, 0x6b, CORSIG*), from, to, 0);
                        SSR_FIELD(sym, 0x4f, CORSIG*) = IMetaCopyCorSigToScope(SSR_FIELD(sym, 0x4f, CORSIG*), from, to, 0);
                        if (sym->attr & 0x40000)
                            SSR_FIELD(sym, 0x6b, CORSIG*) = aux;
                        sym->module = m;
                    }
                }
                l = l->u.h.next;
            }
        }
        if (t->u.h.opcode == OPPUSHSTATE && *(TUPLE**)t->u.eh.aux != 0)
            WvmFixLocalCorSigsTups(dst, src, *(TUPLE**)t->u.eh.aux);
    }
}

// 10c84fc0: which unsupported-construct bits an intrinsic call sets in managed code
int __fastcall WvmGetUnsupportedIntrinsicFromMSIL(TUPLE* t)
{
    unsigned r = 0;
    unsigned attrs = Intrin_attrs[t->u.intrin.intrin].flags;
    int ok40 = 0;                       // reaches the "r = 0x40" step

    if ((attrs & 0x1c000000) == 0) {
        ok40 = 1;
    } else {
        switch (t->u.intrin.intrin) {
        case 0x10: case 0x17: case 0x60: case 0x64: case 0x68: case 0x6a: case 0x6e: case 0x72: case 0x7e:
        case 0x80: case 0x82: case 0x84: case 0x86: case 0x87: case 0x88: case 0x89: case 0x8a: case 0x8b:
        case 0xa8: case 0xa9: case 0xaf: case 0xb0: case 0xe0: case 0xe1: case 0xe6: case 0xe7: case 0xe8:
        case 0x150: case 0x5fd: case 0x6f9:
            if (FWvmSafe != 0)
                ok40 = 1;
            break;
        case 0xdc: case 0xdd: case 0x221:
            if ((Module->flags454 & 0x40) == 0)
                r = 0x100;
            break;
        case 0x610:
            if ((Module->flags454 & 0x40) == 0)
                ok40 = 1;
            break;
        default:
            break;
        }
    }
    if (ok40)
        r = 0x40;
    if (attrs & 0x40000)
        r |= 0x800;
    if ((attrs & 0xb) != 0 || (attrs & 0x100000) != 0)
        r |= 0x40;
    return r;
}

// 10c85160: the function-level reasons it cannot stay managed
int __fastcall WvmGetUnsupportedMSIL(FUNC* f)
{
    unsigned r = 0;

    if (f->flags & 0x100)
        r = 0x200;
    if (f->flags & 0x10)
        r |= 8;
    if (f->flags2 & 0x2000)
        r |= 0x8000;
    if (SSR_FIELD(f->entry, 0xa0, u32) == 0 && (f->entry->attr & 0x400) == 0)
        r |= 0x20;
    if (FWvmAlignedTypesUsed != 0)
        r |= 1;
    if (FWvmNonNativePtrUsed != 0)
        r |= 0x20000;
    return r;
}

// 10c851c0: the reasons a function that was managed cannot be compiled as native
int __fastcall WvmGetUnsupportedNativeFromMSIL(FUNC* f)
{
    SSR* e = f->entry;
    unsigned r = 0;

    if ((e->attr & 0x1e0) == 0x60 &&
        (SSR_FIELD(e, 0xc0, void*) == 0 || SSR_FIELD(SSR_FIELD(e, 0xc0, char*), 4, int) == 0))
        r = 0x10;
    if (FWvmMgdTypesUsed != 0)
        r |= 0x800;
    if (FWvmAppDomainVarUsed != 0)
        r |= 0x10000;
    if (f->flags & 0x8000000)
        r |= 0x800;
    if (e->flags & 0x400000)
        r |= 0x40000;
    return r;
}

// 10c85230: zero-initialise every managed-pointer-ish local ("mptr": block-typed excluded) at function entry
void __fastcall WvmInsertMPtrInit(FUNC* f, int flag)
{
    TUPLE* first = FIRSTBLK(f)->first;
    TUPLE* where = 0;
    TUPINSERTFN insert = 0;
    TUPLE* c;
    SYMPOOL* pool;

    for (c = first->u.h.next; c != 0; c = c->u.h.next) {
        if ((c->u.h.iflags & 1) != 0 || KIND(c) == TK_LABEL) {
            insert = TupInsertBefore;
            where = c;
            break;
        }
    }
    if (c == 0) {
        TUPLE* ent = first->u.h.next;
        TUPLE* n;

        while (ent != 0 && KIND(ent) != TK_ENTRY)
            ent = ent->u.h.next;
        where = ent;
        insert = TupInsertAfter;
        for (n = ent->u.h.next; n != 0; n = n->u.h.next) {
            if (KIND(n) == TK_PRAGMA && n->u.h.opcode == 0x2fa) {
                where = n;
                break;
            }
        }
    }
    for (pool = BESymTab->poolHead; pool != 0; pool = pool->next) {
        SYM* s;

        for (s = pool->slot; s < pool->bump; s++) {
            SSR* ssr;
            CORSIG* sig;
            TUPLE *init, *dst, *asg;
            unsigned cls;

            if (s->kind == SK_FREE || s->base->ssr == 0 || TY_CLASS(s->ty) == 6 || TY_CLASS(s->ty) == 7 ||
                s->base != s || s->ssr->subcls == '&')
                continue;
            if ((s->kind != SK_TMP && s->kind != SK_AUTO) || ((s->fl6 & 0x40) == 0 && flag == 0))
                continue;
            ssr = s->ssr;
            sig = SSR_FIELD(ssr, 0x4f, CORSIG*);
            if (sig != 0) {
                int skip = IMetaSkipSigModifier(sig->data, sig->len);

                if (sig->data[skip] == ELEMENT_TYPE_PTR || sig->data[skip] == ELEMENT_TYPE_BYREF)
                    continue;
            }
            cls = s->ty & 0xf000;
            if (cls == 0x5000)
                init = TupMakeFloatConst(s->ty, (const u32*)&Flzero);
            else
                init = TupMakeIntConst(TyPtrType, 0);
            dst = TupMakeSym(0x27a, s->ty, s);
            if (s->fl6 & 0x40) {
                init->u.h.iflags |= 0x80;
                dst->u.h.iflags |= 0x80;
            }
            asg = TupMakeUnary(OPASSIGN, s->ty, dst, init, insert, where);
            if (flag != 0) {
                TF(asg, 0x1d, char) = 1;
                HshEnterAssign(asg, 1);
            }
            asg->u.ins.line = 0;
        }
    }
}

// 10c85440: "tmp = expr; ... use(tmp)" pairs of managed temps/locals with one use and at most two defs are
// removed (the value stays on the evaluation stack). Positions: SYM+0x3c first def, +0x40 last use (tuple
// index), +0x34 def count, +0x38 use count; tuple byte +0x1d counts the nesting depth of removed pairs.
void __fastcall WvmEliminateTmps(FUNC* f)
{
    SYMPOOL* pool;
    SYM* list = 0;
    SYM* sorted = 0;
    SYM* accepted = 0;
    SYM* s;
    TUPLE* t;
    int pos, npos;

    for (pool = BESymTab->poolHead; pool != 0; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            unsigned c = TY_CLASS(s->ty);

            if (s->kind != SK_FREE && s->base == s && (c == 6 || c == 7 || s->size > 3) && c != 5 &&
                ((s->kind == SK_TMP && s->def == 0) ||
                 (s->kind == SK_AUTO && (s->ssr->subcls == '&' || Globopt_flag != 0)))) {
                SYM* e;

                SYM_WA(s) = 0; SYM_WB(s) = 0; SYM_WC(s) = 0; SYM_WD(s) = 0;
                for (e = s; e != 0; e = e->equivNext)
                    e->fl5 &= 0xfd;
                s->hshIndirNext = list;
                list = s;
            }
        }
    }
    if (list == 0)
        return;
    // number the instructions and labels; count defs/uses; mark address-taken
    pos = 1;
    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        if ((t->u.h.iflags & 1) == 0) {
            if (KIND(t) == TK_LABEL) {
                TF(t, 0x34, int) = pos;
                pos++;
            }
            continue;
        }
        switch (t->u.h.opcode) {
        case 0x328: {                                   // store
            SYM* b = LSYM(SRC(t))->base;

            SYM_WA(b)++;
            if (SYM_WC(b) == 0)
                SYM_WC(b) = pos;
            break;
        }
        case 0x2db: {                                   // push-state: scan the handler's code for address-taken
            TUPLE* h;
            TUPLE* st = *(TUPLE**)(TF(t->u.eh.aux, 4, char*) + 0x34);   // [I] the handler's block list

            for (h = ((BLOCK*)(*(FUNC**)((char*)st + 8))->fg->g.first)->first->u.h.next; h != 0; h = h->u.h.next) {
                switch (h->u.h.opcode) {
                case 0x322: case 0x328: case 0x3f1: case 0x3f7: {
                    SYM* b = LSYM(SRC(h))->base;
                    SYM* r = b->base;

                    if (r->ssr != 0 || b->kind == SK_TA) {
                        if (r->equivNext == 0) {
                            b->fl5 |= 2;
                        } else {
                            for (; r != 0; r = r->equivNext)
                                r->fl5 |= 2;
                        }
                    }
                }
                }
            }
            break;
        }
        case 0x322: {                                   // load
            SYM* b = LSYM(SRC(t))->base;

            SYM_WB(b)++;
            SYM_WD(b) = pos;
            break;
        }
        case 0x3f1: case 0x3f7: {                       // address
            SYM* b = LSYM(SRC(t))->base;
            SYM* r = b->base;

            if (r->equivNext == 0) {
                b->fl5 |= 2;
            } else {
                for (; r != 0; r = r->equivNext)
                    r->fl5 |= 2;
            }
            break;
        }
        default:
            break;
        }
        pos++;
    }
    npos = pos;
    // candidates: not address-taken, <= 2 defs, exactly 1 use, shortest live span first
    for (s = list; s != 0;) {
        SYM* nx = s->hshIndirNext;

        if ((s->fl5 & 2) == 0 && SYM_WA(s) < 3 && SYM_WB(s) == 1) {
            SYM** pp = &sorted;
            SYM* c = sorted;

            while (c != 0 && (unsigned)(SYM_WD(c) - SYM_WC(c)) < (unsigned)(SYM_WD(s) - SYM_WC(s))) {
                pp = &c->hshIndirNext;
                c = *pp;
            }
            s->hshIndirNext = *pp;
            *pp = s;
        }
        s = nx;
    }
    if (sorted == 0)
        return;
    {
        TUPLE** arr = (TUPLE**)getmem(7, npos * 4);
        BKTARGET* back = 0;

        pos = 1;
        for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
            if ((t->u.h.iflags & 1) != 0 || KIND(t) == TK_LABEL) {
                arr[pos] = t;
                if (KIND(t) == TK_BRANCH && KIND(SRC(t)) == TK_CODEADDR && SRC(t)->u.sym.u.ssr->cls == 3) {
                    TUPLE* lab = ((SSR_LABEL*)SRC(t)->u.sym.u.ssr)->tuple;

                    if ((unsigned)TF(lab, 0x34, int) < (unsigned)pos) {
                        BKTARGET* b;

                        for (b = back; b != 0; b = b->next)
                            if (b->label == lab)
                                break;
                        if (b == 0) {
                            b = (BKTARGET*)getmem(7, 8);
                            b->label = lab;
                            b->next = back;
                            back = b;
                        }
                    }
                }
                pos++;
            }
        }
        for (s = sorted; s != 0;) {
            SYM* nx = s->hshIndirNext;
            unsigned usePos = SYM_WD(s);
            unsigned defPos = SYM_WC(s);
            TUPLE* use = arr[usePos];
            TUPLE* def = arr[defPos];
            TUPLE* qdef = 0;
            TUPLE* qout = 0;
            SYM* a;
            TUPLE* p;
            int depth;

            if ((use->u.h.next->u.h.opcode != 0x37b || Globopt_flag != 0) && TF(use, 0x1d, char) == 0 &&
                ((use->u.h.iflags & 1) == 0 || (SRC(use)->u.leaf.lflags & 0x40) == 0) && SYM_WA(s) != 0) {
                if (SYM_WA(s) == 2) {
                    qdef = WvmGetQuestionOpDef(s, def, &qout);
                    if (qdef == 0)
                        goto next;
                }
                for (a = accepted; a != 0; a = a->hshIndirNext) {
                    unsigned ad = SYM_WC(a);
                    unsigned au = SYM_WD(a);

                    if (ad <= usePos && defPos <= au &&
                        ((defPos < ad && usePos < au) || (ad < defPos && au < usePos)))
                        goto next;
                }
                depth = 0;
                p = def;
                if (def != use) {
                    do {
                        if (KIND(p) == TK_BRANCH) {
                            if (KIND(SRC(p)) == TK_CODEADDR && SRC(p)->u.sym.u.ssr->cls == 3) {
                                TUPLE* lab = ((SSR_LABEL*)SRC(p)->u.sym.u.ssr)->tuple;
                                unsigned lp = TF(lab, 0x34, unsigned);

                                if (lp < defPos || usePos < lp)
                                    goto barrier;
                                depth++;
                            }
                        } else {
                            unsigned o = p->u.h.opcode;

                            if (KIND(p) == TK_RETURN || o == 0x2c4 || o == 0x2ca || o == 0x2e3 || o == 0x2dc || o == 0x32e) {
                            barrier:
                                if (p != use)
                                    goto next;
                                break;
                            }
                            if (KIND(p) == TK_LABEL) {
                                BKTARGET* b;
                                TUPLE* r;

                                for (b = back; b != 0; b = b->next)
                                    if (b->label == p)
                                        goto barrier;
                                for (r = SRC(p); r != 0; r = r->u.h.next)
                                    depth--;
                            }
                        }
                        p = p->u.h.next;
                    } while (p != use);
                    if (depth != 0 && qdef == 0)
                        goto next;
                }
                for (p = def->u.h.next; p != use; p = p->u.h.next) {
                    if ((p->u.h.iflags & 1) != 0)
                        TF(p, 0x1d, char)++;
                }
                s->hshIndirNext = accepted;
                accepted = s;
                if (qdef != 0) {
                    qdef->u.ins.prev->u.h.next = qdef->u.h.next;
                    qdef->u.h.next->u.ins.prev = qdef->u.ins.prev;
                    TupFree(qdef);
                    if (qout != 0) {
                        TUPLE* n = TupAlloc(TK_INSTR);

                        n->u.h.iflags |= 1;
                        n->u.h.opcode = 0x3cb;
                        n->u.h.type = 0x8000;
                        SRC(n) = 0;
                        DST(n) = 0;
                        TupAppendSrcInstrMemRefRegs(n);
                        n->u.h.next = qout->u.h.next;
                        qout->u.h.next = n;
                        n->u.ins.prev = qout;
                        n->u.h.next->u.ins.prev = n;
                        n->u.ins.line = (u16)LineOffset;
                    }
                }
            }
        next:
            s = nx;
        }
        if (accepted != 0) {
            unsigned mx = FUNC_MAXSTACK(f);

            for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
                if ((t->u.h.iflags & 1) != 0 && (int)mx < (int)(unsigned char)TF(t, 0x1d, char))
                    mx = (unsigned char)TF(t, 0x1d, char);
            }
            FUNC_MAXSTACK(f) = mx;
            for (s = accepted; s != 0; s = s->hshIndirNext) {
                TUPLE* d = arr[SYM_WC(s)];
                TUPLE* u = arr[SYM_WD(s)];

                d->u.ins.prev->u.h.next = d->u.h.next;
                d->u.h.next->u.ins.prev = d->u.ins.prev;
                TupFree(d);
                u->u.ins.prev->u.h.next = u->u.h.next;
                u->u.h.next->u.ins.prev = u->u.ins.prev;
                TupFree(u);
            }
        }
    }
}

// 10c85b70: for a temp with two defs ("a = c ? x : y" lowered as branch + two stores), return the second def
// and (in *out) the tuple after which to leave a stub; 0 when the shape does not fit
TUPLE* __fastcall WvmGetQuestionOpDef(SYM* s, TUPLE* def, TUPLE** out)
{
    TUPLE* t = def->u.h.next;
    TUPLE* br = 0;
    TUPLE* lab = 0;
    TUPLE* p;

    if (t == 0)
        return 0;
    for (; t != 0; t = t->u.h.next) {
        unsigned o = t->u.h.opcode;

        if (KIND(t) == TK_BRANCH) {
            if (br != 0)
                return 0;
            br = t;
        } else if (KIND(t) == TK_LABEL) {
            if (lab != 0)
                return 0;
            lab = t;
        } else {
            if (KIND(t) == TK_RETURN || o == 0x2c4 || o == 0x2ca || o == 0x2e3 || o == 0x2dc || o == 0x32e)
                return 0;
            if (o == 0x322 && LSYM(SRC(t))->base == s)
                return 0;
            if (o == 0x328 && LSYM(SRC(t))->base == s)
                break;
        }
    }
    if (br == 0 || KIND(SRC(br)) != TK_CODEADDR)
        return 0;
    if (br->u.h.opcode == 0x381 || br->u.h.opcode == 0x399) {
        if (lab == 0)
            return 0;
    } else if (lab != 0) {
        return 0;
    }
    p = t->u.h.next;
    if (p == 0)
        return 0;
    for (;;) {
        unsigned o = p->u.h.opcode;

        if (KIND(p) == TK_BRANCH || KIND(p) == TK_RETURN || o == 0x2c4 || o == 0x2ca || o == 0x2e3 || o == 0x2dc ||
            o == 0x32e)
            return 0;
        if (KIND(p) == TK_LABEL)
            break;
        p = p->u.h.next;
        if (p == 0)
            return 0;
    }
    if ((SSR*)p->u.ins.x24.label != SRC(br)->u.sym.u.ssr)
        return 0;
    if (lab == 0) {
        *out = br;
        return t;
    }
    p = def->u.ins.prev;
    if (p != 0) {
        while (KIND(p) != TK_BRANCH) {
            unsigned o = p->u.h.opcode;

            if (KIND(p) == TK_LABEL || KIND(p) == TK_RETURN || o == 0x2c4 || o == 0x2ca || o == 0x2e3 || o == 0x2dc ||
                o == 0x32e)
                return 0;
            p = p->u.ins.prev;
            if (p == 0)
                return 0;
        }
        if (KIND(SRC(p)) == TK_CODEADDR && SRC(p)->u.sym.u.ssr->cls == 3 &&
            ((SSR_LABEL*)SRC(p)->u.sym.u.ssr)->tuple == lab && lab->u.label.refs->u.h.next == 0) {
            *out = 0;
            return t;
        }
    }
    return 0;
}

#define WVM_POOL7_RESET() \
    do { freelst(&Pools[7]); Pools[7].head = 0; Pools[7].f04 = 0; Pools[7].f08 = 0; Pools[7].f0c = 0; \
         Pools[7].f10 = 0; WvmDat10d0d4cc = 0; WvmDat10d0d53c = 0; WvmDat10d0d5ac = 0; } while (0)

// 10c85d70: give back the common subexpressions the optimizer made (managed code keeps them on the stack
// instead): rebuild SSA, undo canonical assignments and address CSEs, break LEAs apart again
void __fastcall WvmUndoCSEs(FUNC* f)
{
    SYMPOOL* pool;
    TUPLE* t;
    TUPLE* nx;

    WVM_POOL7_RESET();
    FgBuildFlowGraph(f);
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    FgFindDominatorsGraph(f->fg);
    WvmUndoCanonAssigns(f);
    SsaOptimize(f, 0, 0, 0);
    WvmUndoRemoveDeadPhis(f);
    WvmRenameLifetimes(f);
    for (pool = BESymTab->poolHead; pool != 0; pool = pool->next) {
        SYM* s;

        for (s = pool->slot; s < pool->bump; s++)
            if (s->kind != SK_FREE)
                SYM_WA(s) = 0;
    }
    WvmUndoGetInfo(f);
    WvmUndoAddrCSEs(f);
    WvmUndoRecalcs(f);
    SsaOptimizeEnd(f);
    for (t = FIRSTBLK(f)->first; t != 0; t = nx) {
        nx = t->u.h.next;
        if (t->u.h.opcode == OP_LEA) {
            if (t->u.ins.line != 0) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + t->u.ins.line;
            }
            WvmUndoBreakupLEA(t);
        }
    }
    MscVolatileCleanup(f);
    WVM_POOL7_RESET();
}

// 10c85ec0: canonical-assignment tuples back to ordinary IL opcodes, folding "a = op; b = a" pairs
void __fastcall WvmUndoCanonAssigns(FUNC* f)
{
    TUPLE* t;
    TUPLE* nx;

    for (t = ((BLOCK*)f->fg->g.last)->end; t != 0; t = t->u.ins.prev) {
        TUPLE* d;

        if ((t->u.h.iflags & 1) != 0 && (d = DST(t)) != 0 && ((1 << KIND(d)) & 6) != 0) {
            unsigned cb = 1u << TY_CLASS(TYP(d));

            if ((cb & 0x1e) != 0 && TY_SIZE(TYP(d)) == 4) {
                if (t->u.ins.line != 0) {
                    LineOffset = t->u.ins.line;
                    LineNumber = f->baseLine + LineOffset;
                }
                BuildAddr(t, t, 0, 0, 0);
            }
        }
    }
    for (t = FIRSTBLK(f)->first; t != 0; t = nx) {
        unsigned o;

        nx = t->u.h.next;
        if ((t->u.h.iflags & 1) == 0)
            continue;
        o = t->u.h.opcode;
        switch (o) {
        case 1:    t->u.h.opcode = OPASSIGN; break;
        case 0x2d: t->u.h.opcode = OPADD; break;
        case 0x32: t->u.h.opcode = OPSUB; break;
        case 0x2a: t->u.h.opcode = 0x2a9; break;
        case 0x12: break;
        default:
            if (o > 0 && o < 0x273)
                ICE(0x1259);
            break;
        }
        if (t->u.h.opcode == OPASSIGN && KIND(DST(t)) == TK_SYM && ((1 << KIND(SRC(t))) & 6) != 0) {
            SYM* sym = LSYM(SRC(t));
            TUPLE* def = sym->def;

            if (def != 0 && def->u.h.next == t && KIND(def) != TK_INTRINSIC && LSYM(DST(def)) == sym) {
                TupReplaceDstMemOpt(def, DST(def), DST(t));
                TYP(DST(def)) = TYP(def);
                if (def->u.ins.line == 0)
                    def->u.ins.line = t->u.ins.line;
                TupRemove(t);
            }
        }
    }
}

#define UNDO_CANDIDATE(sym) (((sym)->kind == SK_TMP || (sym)->kind == SK_AUTO || (sym)->kind == SK_PARAM || \
                              (sym)->kind == SK_TA) && ((sym)->fl5 & 2) == 0)

// 10c86090: per-candidate-variable def/use information for the undo passes: a forward walk numbers the
// defs (WVMUNDOINFO chained on SYM+0x34), a backward walk counts the uses and records the live ranges
void __fastcall WvmUndoGetInfo(FUNC* f)
{
    TUPLE* t;
    BLOCK* cur = 0;
    unsigned pos = 0;
    WVMNODE* head;
    int counter;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        if ((t->u.h.iflags & 1) == 0) {
            if (KIND(t) == TK_BLOCK) {
                if (t->u.ins.x20.bb != 0)
                    cur = t->u.ins.x20.bb;
            } else if (KIND(t) == TK_ENTRY) {
                TUPLE* p;

                for (p = (TUPLE*)t->u.ins.x24.formals; p != 0; p = p->u.h.next) {
                    if ((LSYM(p)->fl5 & 2) == 0) {
                        SYM* s;

                        for (s = LSYM(p)->base; s != 0; s = s->equivNext) {
                            WVMUNDOINFO* in = (WVMUNDOINFO*)getmem(7, 0x30);

                            in->def = t;
                            in->f0c = cur;
                            in->f10 = cur;
                            in->pos = pos;
                            in->lastUse = pos;
                            SYM_UNDO(s) = in;
                        }
                    }
                }
                pos++;
            }
        } else if (t->u.h.opcode != OPPHI || TF(t, 0x1c, char) != 0) {
            TUPLE* d = DST(t);

            if (d != 0 && KIND(d) == TK_SYM) {
                SYM* s = LSYM(d);

                if (UNDO_CANDIDATE(s)) {
                    WVMUNDOINFO* in = (WVMUNDOINFO*)getmem(7, 0x30);
                    WVMUNDOINFO* h;

                    in->def = t;
                    in->f0c = cur;
                    in->f10 = cur;
                    in->pos = pos;
                    in->lastUse = pos;
                    h = SYM_UNDO(s);
                    if (h == 0) {
                        SYM_UNDO(s) = in;
                    } else {
                        WVMUNDOINFO* n;

                        for (n = h->next; n != 0; n = n->next)
                            h = n;
                        h->next = in;
                    }
                }
            }
            pos++;
        }
    }
    cur = (BLOCK*)f->fg->g.last;
    pos--;
    head = 0;
    for (t = cur->end; t != 0; t = t->u.ins.prev) {
        if ((t->u.h.iflags & 1) == 0) {
            if (KIND(t) == TK_BLOCK) {
                if (t->u.ins.x20.bb != 0)
                    cur = (BLOCK*)t->u.ins.x20.bb->n.prev;
            } else if (KIND(t) == TK_ENTRY) {
                TUPLE* p;

                for (p = (TUPLE*)t->u.ins.x24.formals; p != 0; p = p->u.h.next) {
                    SYM* s = LSYM(p);

                    if (((1 << TY_CLASS(s->ty)) & 0x1e) != 0 && (s->fl5 & 2) == 0 && s->base->equivNext == 0) {
                        WVMUNDOINFO* in;

                        for (in = SYM_UNDO(s); in != 0 && in->def != t; in = in->next)
                            ;
                        if (in->uses != 0) {
                            WVMNODE* n = (WVMNODE*)getmem(7, 0xc);

                            counter--;
                            n->next = head;
                            n->id = counter;
                            in->f14 = n;
                            head = n;
                        }
                    }
                }
                pos--;
            }
        } else {
            TUPLE* p;

            if (KIND(t) == TK_CALL && head != 0)
                head->flags |= 1;
            if (t->u.h.opcode == OPPHI && TF(t, 0x1c, char) == 0)
                continue;
            if (DST(t) != 0 && KIND(DST(t)) == TK_SYM) {
                SYM* s = LSYM(DST(t));

                if (UNDO_CANDIDATE(s) && ((1 << TY_CLASS(s->ty)) & 0x1e) != 0 && s->base->equivNext == 0) {
                    WVMUNDOINFO* in;

                    for (in = SYM_UNDO(s); in != 0 && in->def != t; in = in->next)
                        ;
                    if (in->uses != 0) {
                        WVMNODE* n = (WVMNODE*)getmem(7, 0xc);

                        counter--;
                        n->next = head;
                        n->id = counter;
                        in->f14 = n;
                        head = n;
                    }
                }
            }
            for (p = SRC(t); p != 0; p = p->u.h.next) {
                SYM* s;
                TUPLE* dl;

                if (KIND(p) != TK_SYM)
                    continue;
                s = LSYM(p);
                if (!UNDO_CANDIDATE(s) || p->u.leaf.pair == 0)
                    continue;
                dl = p->u.leaf.pair->u.ins.prev;                // the defining instruction [I]
                if (dl->u.h.opcode == OPPHI && TF(dl, 0x1c, char) == 0)
                    continue;
                {
                    SYM* key = KIND(dl) != TK_ENTRY ? LSYM(DST(dl)) : s;
                    WVMUNDOINFO* in;

                    for (in = SYM_UNDO(key); in != 0 && in->def != dl; in = in->next)
                        ;
                    if (t->u.h.opcode == OPPHI)
                        in->flags |= 1;
                    if (in->pos < pos) {
                        if (in->uses == 0) {
                            in->lastUse = pos;
                            in->f10 = cur;
                            if (((1 << TY_CLASS(s->ty)) & 0x1e) != 0 && s->base->equivNext == 0) {
                                WVMNODE* n = (WVMNODE*)getmem(7, 0xc);

                                counter++;
                                n->next = head;
                                n->id = counter;
                                in->f18 = n;
                            }
                        }
                        in->uses++;
                        if (((p->u.leaf.lflags & 0x20) == 0 || t->u.h.opcode == OP_LEA) && WvmUndoUsedInAddr(t, p, in) == 0)
                            in->addrUses++;
                    } else {
                        in->flags |= 1;
                    }
                }
            }
            pos--;
        }
    }
}

// 10c86460: undo single-def address expressions that have several uses
void __fastcall WvmUndoAddrCSEs(FUNC* f)
{
    TUPLE* t = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* nx;

    for (; t != 0; t = nx) {
        TUPLE* d;

        nx = t->u.ins.prev;
        if ((t->u.h.iflags & 1) != 0 && t->u.h.opcode != OPPHI && (d = DST(t)) != 0 && KIND(d) == TK_SYM &&
            ((1 << TY_CLASS(TYP(d))) & 0x1e) != 0) {
            SYM* s = LSYM(d);

            if (UNDO_CANDIDATE(s) && s->base->equivNext == 0) {
                WVMUNDOINFO* in = WvmUndoGetUndoInfo(s, t);

                if (in->uses >= 2u && in->addrUses == 0 && (in->flags & 1) == 0) {
                    if (t->u.ins.line != 0) {
                        LineOffset = t->u.ins.line;
                        LineNumber = f->baseLine + t->u.ins.line;
                    }
                    WvmUndoAttemptUndo(s, t, in, 0);
                }
            }
        }
    }
}

// log2(alignment)+1 the way WvmUndoAttemptUndo works it out for a new temp of the given type
static unsigned char WvmUndoAlignCode(unsigned ty)
{
    unsigned size = ty & 0xfff;
    unsigned char c;
    unsigned u;

    if (size == 0) {
        c = 0;
        for (u = 4; (u >>= 1) != 0; )
            c++;
        c += 2;
    } else {
        c = 0;
        for (u = size * 2 - 1; (u >>= 1) != 0; )
            c++;
        c += 1;
    }
    if ((TY_CLASS(ty) == 6 || TY_CLASS(ty) == 7) && (1LL << c) > 8) {
        c = 0;
        for (u = 4; (u >>= 1) != 0; )
            c++;
        c += 2;
    }
    return c;
}

// 10c86530: undo a CSE: the definition t of sym (an ADD/SUB/LEA of one or two variables) is re-evaluated at each
// of its uses instead of keeping the result live (flag: called from WvmUndoRecalcs)
void __fastcall WvmUndoAttemptUndo(SYM* sym, TUPLE* t, WVMUNDOINFO* info, int flag)
{
    TUPLE* l;
    SYM* chain = 0;
    WVMUNDOINFO* infos = 0;
    WVMUNDOINFO* ci;
    WVMUNDOINFO* p;
    WVMNODE* stop;
    TUPLE* u;
    int remaining;
    unsigned op = t->u.h.opcode;
    int ok;

    if (op == OP_LEA) {
        if (flag == 0 && (SRC(t)->u.leaf.lflags & 0xf) != 0 && (info->flags & 4) != 0)
            return;
    } else if (op != OPADD) {
        if (op != OPSUB)
            return;
        if (KIND(SRC(t)->u.h.next) != TK_ICONST)
            return;
    }
    for (l = SRC(t); l != 0; l = l->u.h.next) {
        int bad;

        if (((1 << (KIND(l) & 0x1f)) & 6) != 0) {
            SYM* s = LSYM(l);

            if (s->def != 0 || (s->fl5 & 2) != 0)
                return;
            if (s->kind != SK_TMP && s->kind != SK_AUTO && s->kind != SK_PARAM && s->kind != SK_TA)
                return;
            if (TY_CLASS(s->base->ty) == 6)
                return;
            bad = TY_CLASS(s->base->ty) == 7;
        } else {
            bad = KIND(l) == TK_INDIR;
        }
        if (bad)
            return;
    }
    for (l = SRC(t); l != 0; l = l->u.h.next) {
        if (KIND(l) == TK_SYM && LSYM(l)->base->equivNext == 0) {
            SYM* s = LSYM(l);
            SYM* c;
            TUPLE* dl;
            SYM* key;
            WVMUNDOINFO* in;

            for (c = chain; c != 0; c = c->hshIndirNext)
                if (c == s)
                    break;
            if (c != 0)
                continue;
            s->hshIndirNext = chain;
            if (l->u.leaf.pair == 0)
                return;
            dl = l->u.leaf.pair->u.ins.prev;                    // defining instruction [I]
            key = KIND(dl) != TK_ENTRY ? LSYM(DST(dl)) : s;
            for (in = SYM_UNDO(key); in != 0 && in->def != dl; in = in->next)
                ;
            in->link = infos;
            chain = s;
            infos = in;
        }
    }
    if (chain == 0)
        return;
    ci = infos;
    ok = 1;
    if (chain->hshIndirNext != 0) {
        int hit = 0;

        for (p = infos; p != 0; p = p->link) {
            if (info->lastUse <= p->lastUse || p->f10 == info->f10 ||
                (p->next != 0 && p->next->blk0c == info->f10)) {
                hit = 1;
                break;
            }
        }
        if (!hit && flag != 0)
            return;
        if (!hit || flag == 0) {
            if ((info->flags & 2) != 0)
                return;
        }
    }
    (void)ok;
    do {
        if (ci->next != 0 && ci->next->pos < info->lastUse)
            return;
        chain = chain->hshIndirNext;
        ci = ci->link;
    } while (chain != 0);
    stop = info->f18->next;
    for (p = infos; p != 0; p = p->link) {
        p->uses += info->uses;
        if (flag == 0)
            p->addrUses--;
        if (p->lastUse < info->lastUse) {
            WVMNODE* n;

            p->lastUse = info->lastUse;
            p->f10 = info->f10;
            for (n = p->f18->next; n != stop; n = n->next)
                n->id++;
            p->f18 = info->f18;
        }
    }
    {
        WVMNODE* n;

        for (n = info->f14; n != stop; n = n->next)
            n->id--;
    }
    remaining = info->uses;
    LineOffset = 0;
    for (u = t->u.h.next; u != 0; u = u->u.h.next) {
        if ((u->u.h.iflags & 1) != 0 && u->u.h.opcode != OPPHI) {
            TUPLE* leaf = TupFindSrcSym(u, sym);

            while (leaf != 0 && leaf->u.leaf.pair != 0 && leaf->u.leaf.pair->u.ins.prev == t) {
                TUPLE* c;
                TUPLE* nl;
                SYM* ns;
                TY ty;

                remaining--;
                c = TupCopy(t);
                c->u.ins.line = 0;
                c->u.ins.prev = u->u.ins.prev;
                u->u.ins.prev = c;
                c->u.h.next = u;
                c->u.ins.prev->u.h.next = c;
                ty = TYP(c);
                ns = SymAlloc(SK_TMP);
                ns->ty = ty;
                ns->size = ty & 0xfff;
                ns->kind = SK_TMP;
                ns->base = ns;
                ns->alignCode = WvmUndoAlignCode(ty);
                nl = TupMakeReg(OPREG, ty, ns, ns);
                TupReplaceDst(c, DST(c), nl);
                LSYM(nl)->def = c;
                TupReplaceSrc(u, leaf, nl);
                leaf = TupFindSrcSym(u, sym);
            }
            if (remaining == 0)
                break;
        }
    }
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
}

// 10c86970: break an lea (base + index*scale + sym + disp) into mul/add tuples ending in a plain assignment
void __fastcall WvmUndoBreakupLEA(TUPLE* t)
{
    TUPLE* ea = SRC(t);
    TUPLE* idx = ea->u.mem.index;
    TUPLE* sum;
    TUPLE* r;
    TUPLE* asg;
    TY ty = TYP(t);

    if (idx != 0 && (ea->u.leaf.lflags & 0xf) != 0) {
        TUPLE* k = TupMakeIntConst(ty, 1LL << (ea->u.leaf.lflags & 0xf));

        r = TupMakeTmpBinary(OPMUL, ty, idx, k, TupInsertBefore, t);
        idx = DST(r);
    }
    sum = idx;
    if (ea->u.mem.base != 0) {
        sum = ea->u.mem.base;
        if (idx != 0) {
            r = TupMakeTmpBinary(OPADD, ty, idx, sum, TupInsertBefore, t);
            sum = DST(r);
        }
    }
    if (ea->u.mem.sym != 0) {
        SYM* s = ea->u.mem.sym;
        TUPLE* a = TupAlloc(TK_DATAADDR);

        a->u.h.opcode = SymAddressOpcode[s->kind];
        a->u.h.type = TyPtrType;
        a->u.sym.u.sym = s;
        if (sum != 0) {
            r = TupMakeTmpBinary(OPADD, ty, sum, a, TupInsertBefore, t);
            sum = DST(r);
        } else
            sum = a;
    }
    if (ea->u.mem.disp != 0) {
        if (ea->u.mem.disp > 0)
            r = TupMakeTmpBinary(OPADD, ty, sum, TupMakeIntConst(ty, ea->u.mem.disp), TupInsertBefore, t);
        else
            r = TupMakeTmpBinary(OPSUB, ty, sum, TupMakeIntConst(ty, -ea->u.mem.disp), TupInsertBefore, t);
        sum = DST(r);
    }
    if (((1 << KIND(sum)) & 6) != 0 && LSYM(sum)->def != 0) {
        asg = LSYM(sum)->def;
        TupReplaceDst(asg, DST(asg), DST(t));
    } else {
        asg = TupMakeUnary(OPASSIGN, ty, DST(t), sum, TupInsertBefore, t);
    }
    if (((1 << KIND(DST(asg))) & 6) != 0 && LSYM(DST(asg))->def != 0)
        LSYM(DST(asg))->def = asg;
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
}

// 10c86b20: the undo record of the definition t of s (a parameter's record hangs off the entry tuple)
WVMUNDOINFO* __fastcall WvmUndoGetUndoInfo(SYM* s, TUPLE* t)
{
    WVMUNDOINFO* in;

    if (KIND(t) != TK_ENTRY)
        s = LSYM(DST(t));
    for (in = SYM_UNDO(s); in != 0 && in->def != t; in = in->next)
        ;
    return in;
}

// 10c86b40: after the undo passes, re-undo 4-byte multi-use temps that stay live over too deep a stack
void __fastcall WvmUndoRecalcs(FUNC* f)
{
    TUPLE* t;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        TUPLE* d;
        SYM* s;
        WVMUNDOINFO* in;
        WVMNODE* n;

        if ((t->u.h.iflags & 1) == 0 || t->u.h.opcode == OPPHI || (d = DST(t)) == 0 || KIND(d) != TK_SYM ||
            ((1 << TY_CLASS(TYP(d))) & 0x1e) == 0 || TY_SIZE(TYP(d)) != 4)
            continue;
        s = LSYM(d);
        if (s->kind != SK_TMP || s->def != 0 || s->base->equivNext != 0)
            continue;
        in = WvmUndoGetUndoInfo(s, t);
        if ((unsigned)in->uses < 2 || (in->flags & 1) != 0)
            continue;
        for (n = in->f14; n != in->f18->next; n = n->next) {
            if (n->id > 6 || ((n->flags & 1) != 0 && n->id > 4)) {
                if (n != in->f18->next) {
                    if (t->u.ins.line != 0) {
                        LineOffset = t->u.ins.line;
                        LineNumber = f->baseLine + LineOffset;
                    }
                    WvmUndoAttemptUndo(s, t, in, 1);
                }
                break;
            }
        }
    }
}

// 10c86c50: phis that nothing live uses lose their mark (byte +0x1c is the "live" mark)
void __fastcall WvmUndoRemoveDeadPhis(FUNC* f)
{
    TUPLE* t;
    int changed;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next)
        if (t->u.h.opcode == OPPHI)
            TF(t, 0x1c, char) = 0;
    do {
        changed = 0;
        for (t = ((BLOCK*)f->fg->g.last)->end; t != 0; t = t->u.ins.prev) {
            if ((t->u.h.iflags & 1) != 0 && (t->u.h.opcode != OPPHI || TF(t, 0x1c, char) != 0)) {
                TUPLE* l;

                for (l = SRC(t); l != 0; l = l->u.h.next) {
                    if (KIND(l) == TK_SYM && l->u.leaf.pair != 0) {
                        TUPLE* d = l->u.leaf.pair->u.ins.prev;

                        if (d->u.h.opcode == OPPHI && TF(d, 0x1c, char) == 0)
                            changed = 1;
                        TF(d, 0x1c, char) = 1;
                    }
                }
            }
        }
    } while (changed);
}

// 10c86ce0: record in info how the use leaf is used by t (as an address operand: needs a register, scaled
// index...); returns 1 when the value is only used through a single address
int __fastcall WvmUndoUsedInAddr(TUPLE* t, TUPLE* leaf, WVMUNDOINFO* info)
{
    unsigned op = t->u.h.opcode;
    TUPLE* local = 0;
    TUPLE* d;

    switch (op) {
    case OP_LEA: {
        TUPLE* ea = SRC(t);
        TUPLE* other = ea->u.mem.base;

        if (leaf == other) {
            if (ea->u.mem.index != 0)
                info->flags |= 2;
        } else if (other != 0) {
            info->flags |= 2;
        }
        if ((ea->u.leaf.lflags & 0xf) != 0)
            info->flags |= 4;
        break;
    }
    case OPADD: {
        TUPLE* a = SRC(t);
        TUPLE* other = (leaf == a) ? a->u.h.next : a;

        if (KIND(other) != TK_ICONST && KIND(other) != TK_DATAADDR)
            info->flags |= 2;
        break;
    }
    case OPSUB:
        if (leaf != SRC(t))
            return 0;
        if (KIND(SRC(t)->u.h.next) != TK_ICONST)
            return 0;
        break;
    default:
        return 0;
    }
    d = DST(t);
    if (d != 0 && ((1 << KIND(d)) & 6) != 0 && LSYM(d)->def != 0) {
        TUPLE* use = TupFindUseSym(t, LSYM(d), &local);

        if ((local->u.leaf.lflags & 0x20) != 0 && use->u.h.opcode != OP_LEA)
            return 1;
    }
    return 0;
}

// 10c86db0: give every lifetime of a multiply-defined temp/local its own symbol
void __fastcall WvmRenameLifetimes(FUNC* f)
{
    SYMPOOL* pool;
    SYM** map;

    for (pool = BESymTab->poolHead; pool != 0; pool = pool->next) {
        SYM* s;

        for (s = pool->slot; s < pool->bump; s++)
            if (s->kind != SK_FREE)
                SYM_WA(s) = 0;
    }
    WvmIdentifyLifetimes(f);
    map = WvmCreateLifetimeSyms(f);
    WvmReplaceSyms(f, map);
}

// 10c86e10: find the lifetimes of the parameters and of every def
void __fastcall WvmIdentifyLifetimes(FUNC* f)
{
    TUPLE* t;

    for (t = ((BLOCK*)f->fg->g.last)->end; t != 0; t = t->u.ins.prev) {
        if ((t->u.h.iflags & 1) == 0) {
            if (KIND(t) == TK_ENTRY) {
                TUPLE* p;

                for (p = (TUPLE*)t->u.ins.x24.formals; p != 0; p = p->u.h.next)
                    WvmCheckForLifeDef(p, t);
            }
        } else if (DST(t) != 0 && KIND(DST(t)) == TK_SYM) {
            WvmCheckForLifeDef(DST(t), t);
        }
    }
}

// 10c86e70: if the def leaf starts a lifetime that has not been found yet, collect all its related defs
void __fastcall WvmCheckForLifeDef(TUPLE* leaf, TUPLE* instr)
{
    if (((1 << TY_CLASS(TYP(leaf))) & 0x1e) != 0) {
        SYM* s = leaf->u.sym.u.sym;
        SYM* b = s->base;

        if (!SbvTestBit(SsaComPlusDontRename, b->key) && b->equivNext == 0 && (s->fl5 & 2) == 0 &&
            (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA) &&
            (leaf->u.leaf.lflags & 0x40) == 0 && (leaf->u.leaf.f0c & 3) != 0) {
            if (WvmGetDefLifetime(s, leaf->u.leaf.f0c / 4u) == 0) {
                SBV* bv = SbvCreate(7);
                WVMLIFE* n;

                SbvSetBit(leaf->u.leaf.f0c / 4u, bv);
                WvmGetRelatedDefs(s, bv, instr);
                n = (WVMLIFE*)getmem(7, 8);
                n->bv = bv;
                n->next = SYM_LIFE(s);
                SYM_LIFE(s) = n;
            }
        }
    }
}

// 10c86f20: add to life every def of s that reaches a use in instr (recursively through single-def copies);
// two lifetimes found to meet are merged
void __fastcall WvmGetRelatedDefs(SYM* s, SBV* life, TUPLE* instr)
{
    TUPLE* l;

    if (KIND(instr) == TK_ENTRY)
        return;
    for (l = SRC(instr); l != 0; l = l->u.h.next) {
        if (((1 << (KIND(l) & 0x1f)) & 6) != 0 && LSYM(l)->def != 0) {
            if ((l->u.leaf.lflags & 0x20) == 0 || instr->u.h.opcode == OP_LEA)
                WvmGetRelatedDefs(s, life, LSYM(l)->def);
        } else if (KIND(l) == TK_SYM && LSYM(l) == s) {
            if (((l->u.leaf.lflags & 0x20) == 0 || instr->u.h.opcode == OP_LEA) && l->u.leaf.pair != 0) {
                TUPLE* d = l->u.leaf.pair;
                unsigned ord = d->u.leaf.f0c / 4u;

                if (!SbvTestBit(life, ord)) {
                    SBV* other = WvmGetDefLifetime(s, ord);

                    if (other == 0) {
                        SbvSetBit(ord, life);
                        WvmGetRelatedDefs(s, life, d->u.ins.prev);
                    } else {
                        SbvOr(other, life);
                        WvmRemoveLifetime(s, other);
                    }
                }
            }
        }
    }
}

// 10c87020: the lifetime of s that contains def ordinal ord
SBV* __fastcall WvmGetDefLifetime(SYM* s, unsigned int ord)
{
    WVMLIFE* n;

    for (n = SYM_LIFE(s); n != 0; n = n->next)
        if (SbvTestBitInl(n->bv, ord))
            return n->bv;
    return 0;
}

// 10c87080: drop (and free) the lifetime bv from s's list
void __fastcall WvmRemoveLifetime(SYM* s, SBV* bv)
{
    WVMLIFE* n = SYM_LIFE(s);
    WVMLIFE* prev = 0;

    while (n != 0 && n->bv != bv) {
        prev = n;
        n = n->next;
    }
    if (bv != 0)
        SbvFreeHInl(bv);
    if (prev == 0)
        SYM_LIFE(s) = n->next;
    else
        prev->next = n->next;
}

// 10c870e0: a new SYM per extra lifetime (the first lifetime of a parameter that holds the entry def keeps the
// original); returns the table def ordinal -> SYM that WvmReplaceSyms applies
// the continuation of an SbvNextEx walk (the first element comes from the real SbvNextEx call)
static __forceinline unsigned WvmNextExInl(SBVITER* it)
{
    unsigned lo, add;
    unsigned long i;
    unsigned r;
    if (it->bits == 0) {
        if (!it->node || !(it->node = it->node->next))
            return (unsigned)-1;
        it->bits = it->node->bits;
    }
    lo = (unsigned)it->bits;
    add = 0;
    if (lo == 0) {
        add = 32;
        lo = (unsigned)(it->bits >> 32);
    }
    if (!_BitScanForward(&i, lo))
        return (unsigned)-1;
    r = it->node->base + i + add;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}
SYM** __fastcall WvmCreateLifetimeSyms(FUNC* f)
{
    TUPLE* ent;
    SBV* defs;
    TUPLE* p;
    SYM** map;
    SYMPOOL* pool;

    for (ent = FIRSTBLK(f)->first; KIND(ent) != TK_ENTRY; ent = ent->u.h.next)
        ;
    defs = SbvCreateInl(7);
    for (p = (TUPLE*)ent->u.ins.x24.formals; p != 0; p = p->u.h.next) {
        if (SYM_LIFE(LSYM(p)) != 0)
            SbvSetBitInl(p->u.leaf.f0c >> 2, defs);
    }
    map = (SYM**)getmem(7, (ssaDefOrdinal + 1) * 4);
    for (pool = BESymTab->poolHead; pool != 0; pool = pool->next) {
        SYM* s;

        for (s = pool->slot; s < pool->bump; s++) {
            WVMLIFE* list;
            WVMLIFE* keep;
            WVMLIFE* n;
            SSR* ssr;
            int counter;

            if (s->kind == SK_FREE || (list = SYM_LIFE(s)) == 0 || list->next == 0)
                continue;
            keep = list;
            if (s->kind == SK_PARAM) {
                keep = list;
                for (n = list; n != 0; n = n->next) {
                    if (SbvAnyCommon(n->bv, defs)) {
                        keep = n;
                        break;
                    }
                }
            }
            ssr = s->ssr;
            counter = 1;
            for (n = list; n != 0; n = n->next) {
                SYM* ns;
                unsigned b;
                SBVITER it;

                if (n == keep)
                    continue;
                ns = 0;
                if (ssr != 0) {
                    SSR* nssr = newnametab(Symtab, ssr->attr & 0x1f, ssr->size, 1, 0, 4, ssr->flags, 0);

                    if (ssr->name != 0 && ssr->subcls == 0) {
                        size_t len = strlen(ssr->name) + 11;

                        nssr->subcls = 0;
                        nssr->name = (char*)getmem(0, len);
                        sprintf_s(nssr->name, len, "%s$%d", ssr->name, counter);
                        counter++;
                    }
                    if ((ssr->flags & 0x2000000) != 0) {
                        CORSIG* sig = ssr->cls == 1 ? SSR_FIELD(ssr, 0x4f, CORSIG*) : SSR_FIELD(SSR_FIELD(ssr, 0x4c, char*), 8, CORSIG*);
                        CORSIG* use = sig;

                        if (Module != ssr->module && (ssr->cls != 1 || (((ssr->attr >> 14) & 7) != 1 && ((ssr->attr >> 14) & 7) != 3))) {
                            WVMSIGCACHE* c = 0;
                            void* tab = TF(Module, 0x314, void*);
                            unsigned char* out;
                            int olen;

                            if (tab != 0) {
                                for (c = ((WVMSIGCACHE**)tab)[ssr->key & 0x7f]; c != 0; c = c->next)
                                    if (c->key == ssr->key)
                                        break;
                            }
                            if (c != 0 && c->sig != 0) {
                                use = c->sig;
                            } else {
                                IMetaCopySig((char*)ssr->module + 0x2dc, (char*)Module + 0x2dc, sig->data, &out, sig->len, &olen);
                                use = (CORSIG*)getmem(4, olen + 4);
                                memcpy(use->data, out, olen);
                                use->len = olen;
                            }
                        }
                        SSR_FIELD(nssr, 0x4f, CORSIG*) = use;
                    }
                    ns = SymMakeUserVar(nssr);
                }
                if (ns == 0) {
                    ns = SymAlloc(SK_TMP);
                    ns->ty = s->ty;
                    ns->size = s->ty & 0xfff;
                    ns->kind = SK_TMP;
                    ns->base = ns;
                    ns->alignCode = WvmUndoAlignCode(s->ty);
                }
                for (b = SbvNextEx(n->bv, &it); b != 0xffffffff; b = WvmNextExInl(&it))
                    map[b] = ns;
            }
        }
    }
    return map;
}

// 10c87550: rewrite every def/use leaf of a renamed symbol to the lifetime's symbol
void __fastcall WvmReplaceSyms(FUNC* f, SYM** map)
{
    TUPLE* t;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        TUPLE* d;
        TUPLE* l;

        if ((t->u.h.iflags & 1) == 0)
            continue;
        d = DST(t);
        if (d != 0 && KIND(d) == TK_SYM && SYM_LIFE(LSYM(d)) != 0 && map[d->u.leaf.f0c / 4u] != 0)
            d->u.sym.u.sym = map[d->u.leaf.f0c / 4u];
        for (l = SRC(t); l != 0; l = l->u.h.next) {
            if (KIND(l) == TK_SYM && SYM_LIFE(LSYM(l)) != 0 && l->u.leaf.pair != 0 &&
                map[l->u.leaf.pair->u.leaf.f0c / 4u] != 0)
                l->u.sym.u.sym = map[l->u.leaf.pair->u.leaf.f0c / 4u];
        }
    }
}

// 10c875d0: when a function has too many locals for the register candidate limit (50), overlay locals whose
// live ranges never meet; *overlays gets the list of overlaid groups (0 when nothing was done)
SYM* __fastcall WvmStackPack(FUNC* f, SYM* locals, WVMOVERLAY** overlays)
{
    int enabled = Globopt_flag != 0;

    *overlays = 0;
    if (enabled && FWvmSafe == 0 && (TF(f->entry, 0x20, unsigned) & 0x1000) == 0 && (f->flags & 0x140100) == 0) {
        int nlocals = 0;
        int nparams = 0;
        SYM* s;
        TUPLE* ent;
        TUPLE* t;
        TUPLE* p;

        for (s = locals; s != 0; s = SYM_NEXTLOCAL(s)) {
            if ((s->fl5 & 2) == 0 && ((1 << TY_CLASS(s->ty)) & 0x1e) != 0) {
                nlocals++;
                SYM_WB(s) = nlocals;            // candidate number (+0x38)
            } else {
                SYM_WB(s) = 0;
            }
        }
        for (ent = FIRSTBLK(f)->first; KIND(ent) != TK_ENTRY; ent = ent->u.h.next)
            ;
        for (p = (TUPLE*)ent->u.ins.x24.formals; p != 0; p = p->u.h.next) {
            if ((LSYM(p)->fl5 & 2) == 0 && ((1 << TY_CLASS(LSYM(p)->ty)) & 0x1e) != 0)
                nparams++;
        }
        if ((unsigned)(nlocals + nparams) > 0x32) {
            int ord = 0;
            SYM* cands;
            WVMOVERLAY* groups;
            WVMOVERLAY* g;
            int ngroups = 0;
            unsigned i;

            for (t = ((BLOCK*)f->fg->g.last)->end; t != 0; t = t->u.ins.prev) {
                if (t->u.h.opcode == 0x328)
                    SYM_ORD(LSYM(SRC(t))->base) = ord;
                ord++;
            }
            locals = WvmExtractRegCandidates(locals, &cands);
            groups = WvmOverlayLocals(f, cands);
            for (g = groups; g != 0; g = g->next)
                ngroups++;
            for (i = ngroups + nparams; i < 0x32; i++)
                groups = WvmBreakupOneOverlay(groups);
            cands = WvmReinsertRegCandidates(cands, groups);
            *overlays = groups;
        }
    }
    return locals;
}

// 10c87730: unlink the locals that have a candidate number from the list and return them sorted by ordinal
static SYM* __fastcall WvmExtractRegCandidates(SYM* list, SYM** rest)
{
    SYM* sorted = 0;
    SYM** link = &list;
    SYM* s;
    SYM* c;
    SYM** ins;

    if (list != 0) {
        do {
            s = *link;
            if (SYM_WB(s) != 0) {
                *link = SYM_NEXTLOCAL(s);
                ins = &sorted;
                for (c = sorted; c != 0; c = *ins) {
                    if (SYM_ORD(c) < SYM_ORD(s))
                        break;
                    ins = &SYM_NEXTLOCAL(c);
                }
                SYM_NEXTLOCAL(s) = *ins;
                *ins = s;
            } else {
                link = &SYM_NEXTLOCAL(s);
            }
        } while (*link != 0);
    }
    *rest = sorted;
    return list;
}

// 10c877a0: greedily group locals whose live ranges are disjoint (same type, same signature); returns the groups
WVMOVERLAY* __fastcall WvmOverlayLocals(FUNC* f, SYM* locals)
{
    WVMOVERLAY* groups = 0;
    WVMOVERLAY* all = 0;

    WvmComputeLiveOnDef(f, locals);
    while (locals != 0) {
        SYM* s = locals;

        locals = SYM_NEXTLOCAL(s);
        SYM_NEXTLOCAL(s) = 0;
        if (WvmOverlayOneLocal(groups, s) == 0) {
            WVMOVERLAY* g = (WVMOVERLAY*)getmem(7, 0x10);
            SBV* bv = SbvCreateInl(7);

            g->head = s;
            g->live = bv;
            SbvSetBitInl(SYM_WB(s), bv);
            g->next = all;
            all = g;
            groups = all;
        }
    }
    return groups;
}

// 10c878a0: compute, per local, the set of locals live on its definition (SYM+0x34 is its live-on-def set and
// +0x30/+0x4c are rebuilt on entry/exit)
void __fastcall WvmComputeLiveOnDef(FUNC* f, SYM* locals)
{
    BLOCK* b;
    TUPLE* t;
    SBV* gen;
    SBV* kill;
    SYM* s;

    FgBuildFlowGraphMinimal(f);
    b = FIRSTBLK(f);
    gen = SbvCreateInl(7);
    kill = SbvCreateInl(7);
    TF(b, 0x30, SBV*) = gen;
    TF(b, 0x34, SBV*) = kill;
    for (t = b->first; t != 0; t = t->u.h.next) {
        if (KIND(t) == TK_BLOCK) {
            BLOCK* nb = TF(TF(t, 0x20, void*), 4, BLOCK*);

            if (nb != 0) {
                TF(b, 0x30, SBV*) = SbvCreateInl(7);
                TF(b, 0x34, SBV*) = SbvCreateInl(7);
            }
        } else if (t->u.h.opcode == 0x322) {
            unsigned n = SYM_WC(LSYM(SRC(t)));

            if (n != 0)
                SbvSetBitGInl(n, gen);          // use before kill; GetOrAddNode stays a call
        } else if (t->u.h.opcode == 0x328) {
            SYM* d = LSYM(SRC(t));
            unsigned n = SYM_WC(d);

            if (n != 0) {
                SbvSetBitGInl(n, kill);
                SbvClrBit(gen, n);
            }
        }
    }
    GrgPropagateSetsBackwards(f);
    for (s = locals; s != 0; s = SYM_NEXTLOCAL(s))
        SYM_LIVE(s) = SbvCreateInl(7);
    {
        SBV* live = FIRSTBLK(f)->liveOut;

        for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
            if (KIND(t) == TK_BLOCK) {
                if (TF(t, 0x20, void*) != 0 && TF(TF(t, 0x20, void*), 4, BLOCK*) != 0)
                    live = TF(TF(t, 0x20, void*), 4, BLOCK*)->liveOut;
            } else if (t->u.h.opcode == 0x322) {
                unsigned n = SYM_WC(LSYM(SRC(t)));

                if (n != 0)
                    SbvSetBitInl(n, live);          // GetOrAddNode inlined, SbvAlloc stays a call
            } else if (t->u.h.opcode == 0x328) {
                SYM* d = LSYM(SRC(t));

                if (SYM_WC(d) != 0) {
                    SbvOr(live, SYM_LIVE(d));       // everything live at the store is live on its def
                    SbvClrBitInl(live, SYM_WC(d));
                }
            }
        }
    }
}

// 10c87bd0: try to add s to an existing overlay group; 1 when it fits (same type, disjoint live ranges, same
// type signature)
int __fastcall WvmOverlayOneLocal(WVMOVERLAY* groups, SYM* s)
{
    CORSIG* ssig = 0;
    WVMOVERLAY* g;

    if (s->ssr != 0 && (s->ssr->flags & 0x2000000) != 0)
        ssig = SSR_FIELD(s->ssr, 0x4f, CORSIG*);
    for (g = groups; g != 0; g = g->next) {
        SYM* h = g->head;

        if ((short)h->ty == (short)s->ty && h->size == s->size && !SbvTestBit(SYM_LIVE(h), SYM_WB(s)) &&
            !SbvAnyCommon(g->live, SYM_LIVE(s))) {
            CORSIG* hsig = (h->ssr != 0 && (h->ssr->flags & 0x2000000) != 0) ? SSR_FIELD(h->ssr, 0x4f, CORSIG*) : 0;
            int same = 1;

            if (ssig != 0)
                same = hsig != 0 && ssig->len == hsig->len && memcmp(ssig->data, hsig->data, ssig->len) == 0;
            if (same) {
                SBV* live;

                SbvOr(SYM_LIVE(s), SYM_LIVE(h));
                SbvSetBit(SYM_WB(s), g->live);
                live = 0;
                (void)live;
                while (SYM_NEXTOVERLAY(h) != 0)
                    h = SYM_NEXTOVERLAY(h);
                SYM_NEXTOVERLAY(h) = s;
                return 1;
            }
        }
    }
    return 0;
}

// 10c87d80: undo one overlay: split off the member with the widest gap in candidate order into a group of its own
WVMOVERLAY* __fastcall WvmBreakupOneOverlay(WVMOVERLAY* volatile groups)
{
    SYM* cut = (SYM*)groups;
    WVMOVERLAY* g = groups;
    unsigned best = 0;
    SYM* piece = (SYM*)groups;
    WVMOVERLAY* n;

    for (; g != 0; g = g->next) {
        SYM* a = g->head;
        SYM* b;

        for (b = SYM_NEXTOVERLAY(a); b != 0; b = SYM_NEXTOVERLAY(b)) {
            if (SYM_ORD(a) - SYM_ORD(b) > best) {
                best = SYM_ORD(a) - SYM_ORD(b);
                piece = b;
                cut = a;
            }
            a = b;
        }
    }
    n = (WVMOVERLAY*)getmem(7, 0x10);
    n->head = piece;
    n->next = groups;
    SYM_NEXTOVERLAY(cut) = 0;
    return n;
}

// 10c87df0: each group's first member becomes its representative; the sizes of the others are added in and the
// representative goes back onto the sorted candidate list
SYM* __fastcall WvmReinsertRegCandidates(SYM* cands, WVMOVERLAY* groups)
{
    for (; groups != 0; groups = groups->next) {
        SYM* rep = groups->head;
        SYM* m;

        groups->rep = rep;
        groups->head = SYM_NEXTOVERLAY(rep);
        for (m = groups->head; m != 0; m = SYM_NEXTOVERLAY(m))
            SYM_WCNT(rep) += SYM_WCNT(m);
        {
            SYM** link = &cands;

            for (m = cands; m != 0; m = *link) {
                if (SYM_WCNT(m) < SYM_WCNT(rep))
                    break;
                link = &SYM_NEXTLOCAL(m);
            }
            SYM_NEXTLOCAL(rep) = *link;
            *link = rep;
        }
    }
    return cands;
}

// 10c87e50: every member of an overlay group shares the representative's storage (slot/ssr offset)
__declspec(noinline) void __fastcall WvmAttachTypeSigSym(SSR* s);
void __fastcall WvmAllocOverlayedSyms(WVMOVERLAY* groups)
{
    for (; groups != 0; groups = groups->next) {
        SYM* rep = groups->rep;
        void* slot;
        SYM* m;

        slot = rep->kind == SK_TMP ? TF(rep, 0x28, void*) : TF(rep->ssr, 0x18, void*);
        for (m = groups->head; m != 0; m = SYM_NEXTOVERLAY(m)) {
            if (m->kind == SK_TMP) {
                TF(m, 0x28, void*) = slot;
            } else {
                void* mod = Module;
                TF(m->ssr, 0x18, void*) = slot;
                if ((TF(mod, 0x44c, unsigned) & 0x2000) != 0)
                    WvmAttachTypeSigSym(m->ssr);
            }
        }
    }
}

// 10c87ec0: intern the type signature bytes in Module's hash table (0x328) and return its TYPEDEF-like symbol
// token via the metadata scope; creates the token and its SSR on first use
SYM* __fastcall WvmGetTypeSigHash(unsigned char* sig, unsigned len)
{
    unsigned h = len & 0xff;
    unsigned i;
    WVMSIGHASH** tab;
    WVMSIGHASH** link;
    WVMSIGHASH* e;
    WVMSIGHASH* first;
    unsigned char* tmp;
    void* scope;
    SYM* sym;
    int hr;

    for (i = 0; i < len; i++)
        h = ((h & 0x7f) * 2 | h >> 7) ^ (int)(char)sig[i];
    h &= 0x3f;
    if (TF(Module, 0x328, WVMSIGHASH**) == 0)
        TF(Module, 0x328, WVMSIGHASH**) = (WVMSIGHASH**)getmem(4, 0x100);
    tab = TF(Module, 0x328, WVMSIGHASH**);
    first = tab[h];
    link = &tab[h];
    for (e = first; e != 0; link = &e->next, e = e->next) {
        if (len == e->len && memcmp(sig, e->data, len) == 0) {
            if (e != first) {                   // move to front
                *link = e->next;
                e->next = first;
                TF(Module, 0x328, WVMSIGHASH**)[h] = e;
            }
            return (SYM*)e->token;
        }
    }
    tmp = (unsigned char*)_alloca(len + 1);
    tmp[0] = 6;                                 // SIG_TYPE
    memcpy(tmp + 1, sig, len);
    {
    unsigned tok;

    scope = TF(Module, 0x2f8, void*);
    hr = (*(int(__stdcall**)(void*, unsigned char*, unsigned, unsigned*))(*(char**)scope + 0x5c))(scope, tmp, len + 1, &tok);
    if (hr >= 0) {
        sym = WvmHashLookupToken(tok);
        if (sym == 0) {
            SSR* ssr = newnametab(&Symtab0, 3, 4, 2, 4, 1, 0x1200000, 0);

            SSR_FIELD(ssr, 0x47, unsigned) = tok;
            ssr->name = "";
            to_be_emitted(ssr);
            WvmHashStoreToken(tok, ssr);
            sym = (SYM*)ssr;
        }
    } else {
        Nerrors++;
        fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\imeta.cpp", 0x196);
    }
    }
    e = (WVMSIGHASH*)getmem(4, len + 0xc);
    e->len = len;
    e->next = first;
    e->token = (unsigned)sym;
    memcpy(e->data, sig, len);
    TF(Module, 0x328, WVMSIGHASH**)[h] = e;
    return sym;
}

// 10c881a0: remember in the SSR (+0x53) the token symbol of its type's signature
void __fastcall WvmAttachTypeSigSym(SSR* s)
{
    if (s != 0 && (SSR_FIELD(s, 0x31, char) == 0 || (SSR_FIELD(s, 0x31, char) == '&' && (SSR_FIELD(s, 0x37, unsigned) & 0x80000) != 0))) {
        SIGBUF sb;

        if ((s->flags & 0x2000000) != 0) {
            CORSIG* sig = ModGetCorSig(s, 0);

            SSR_FIELD(s, 0x53, SYM*) = WvmGetTypeSigHash(sig->data, sig->len);
            return;
        }
        {
            u8 buf[4];
            sb.data = buf;
        }
        sb.len = WvmWriteCEEType(sb.data, 0, (unsigned short)p2type(SSR_FIELD(s, 0x37, unsigned) & 0x1f, SSR_FIELD(s, 0x1c, unsigned)));
        SSR_FIELD(s, 0x53, SYM*) = WvmGetTypeSigHash(sb.data, sb.len);
    }
}

// 10c88210: remember token -> sym in Module's token hash (0x324)
void __fastcall WvmHashStoreToken(unsigned tok, SYM* sym)
{
    WVMTOKENENT* e;
    unsigned idx = tok & 0x3ff;

    if (TF(Module, 0x324, void*) == 0)
        TF(Module, 0x324, void*) = getmem(4, 0x1000);
    e = (WVMTOKENENT*)getmem(4, sizeof(WVMTOKENENT));
    e->next = TF(Module, 0x324, WVMTOKENENT**)[idx];
    TF(Module, 0x324, WVMTOKENENT**)[idx] = e;
    e->token = tok;
    e->sym = sym;
}

// 10c88280: sym stored for a token, or 0
SYM* __fastcall WvmHashLookupToken(unsigned tok)
{
    if (TF(Module, 0x324, void*) != 0) {
        WVMTOKENENT* e;

        for (e = TF(Module, 0x324, WVMTOKENENT**)[tok & 0x3ff]; e != 0; e = e->next)
            if (e->token == tok)
                return e->sym;
    }
    return 0;
}

// 10c882c0: peak number of simultaneously live register-pressure candidates over the function (0 without globopt)
unsigned char __fastcall WvmComputeRegisterPressure(FUNC* f, void* cb)
{
    unsigned char r;
    void* mem;

    if (Globopt_flag == 0)
        return 0;
    mem = getmem(0x1a, (BNUM(f->fg->g.last) - BNUM(f->fg->g.first) + 1) * 0x1c);
    WvmRPComputeLocalLiveness(f, mem);
    r = WvmRPComputeHighWaterMarks(f, mem, cb);
    freememInl(0x1a);
    return r;
}

// 10c88370: stop at 255; counts the distinct candidate syms mentioned in the function
static __forceinline unsigned char WvmTasInl(unsigned n, SBV* v)
{
    unsigned base = n & ~63u;
    SBVNODE** pp = &v->head;
    SBVNODE* p = *pp;
    while (p) {
        if (p->base >= base) {
            if (p->base == base)
                goto found;
            break;
        }
        pp = &p->next;
        p = *pp;
    }
    p = SbvAlloc(v);
    p->base = base;
    p->next = *pp;
    *pp = p;
found:
    {
        unsigned i = n & 63;
        unsigned* b = (unsigned*)&p->bits;
        unsigned* m = (unsigned*)&BIT_masks[i];
        unsigned lo = b[0], hi = b[1];
        unsigned mlo = m[0], mhi = m[1];
        b[0] = lo | mlo;
        b[1] = hi | mhi;
        return ((lo & mlo) | (hi & mhi)) != 0;
    }
}
unsigned char __fastcall WvmComputeMaxLifeTimes(FUNC* f)
{
    SBV* seen = SbvCreateInl(7);
    unsigned char n = 0;
    TUPLE* t;

    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        TUPLE* l;
        int second = 0;

        if ((t->u.h.iflags & 1) == 0)
            continue;
        l = DST(t);
        for (;;) {
            if (l == 0) {
                if (second || (l = SRC(t)) == 0)
                    break;
                second = 1;
            }
            if (WvmTupIsRPCandidate(l, 0)) {
                unsigned k = LSYM(l)->key;

                if (!WvmTasInl(k, seen) && ++n == 0xff)
                    goto done;
            }
            l = l->u.h.next;
        }
    }
done:
    SbvFreeInl(seen);
    return n;
}

// 10c885c0: per-block use/def/in/out sets (7 sets of the 0x1c-byte record) of RP candidate symbols, then the
// two backwards/forwards fixpoints
static __forceinline int SbvEqInl(SBV* a, SBV* b)
{
    SBVNODE* x = a->head;
    SBVNODE* y = b->head;
    while (y) {
        if (!x || y->base != x->base || y->bits != x->bits)
            return 0;
        y = y->next;
        x = x->next;
    }
    return x == 0;
}
void __fastcall WvmRPComputeLocalLiveness(FUNC* f, WVMRPBLK* rp)
{
    SBV* scratch = SbvCreateInl(0x1a);
    SBV* params = SbvCreateInl(0x1a);
    BLOCK* b;
    BLOCK* first = (BLOCK*)f->fg->g.first;
    BLOCK* last = (BLOCK*)f->fg->g.last;
    TUPLE* t;
    int changed;

    for (t = first->first; t != 0; t = t->u.h.next) {
        if (KIND(t) == TK_ENTRY) {
            TUPLE* p;

            for (p = (TUPLE*)t->u.ins.x24.formals; p != 0; p = p->u.h.next) {
                unsigned k;

                if (WvmTupIsRPCandidate(p, &k))
                    SbvSetBitGInl(k, params);
            }
            break;
        }
    }
    for (b = first; b != 0; b = (BLOCK*)b->n.next) {
        WVMRPBLK* r = &rp[BNUM(b)];
        TUPLE* e;

        r->use = SbvCreateInl(0x1a);
        r->def = SbvCreateInl(0x1a);
        r->liveIn = SbvCreateInl(0x1a);
        r->liveOut = SbvCreateInl(0x1a);
        r->gen = SbvCreateInl(0x1a);
        r->kill = SbvCreateInl(0x1a);
        if (b == first) {
            SbvCopy(params, r->use);
            SbvCopy(params, r->liveIn);
        }
        for (e = b->first; e != b->end; e = e->u.h.next) {
            TUPLE* l;

            if ((e->u.h.iflags & 1) == 0)
                continue;
            for (l = SRC(e); l != 0; l = l->u.h.next) {
                unsigned k;

                if (WvmTupIsRPCandidate(l, &k) && !SbvTestBitInl(r->kill, k))
                    SbvSetBitGInl(k, r->gen);
            }
            for (l = DST(e); l != 0; l = l->u.h.next) {
                unsigned k;

                if (WvmTupIsRPCandidate(l, &k)) {
                    SbvSetBitGInl(k, r->liveIn);
                    if (!SbvTestBitInl(r->gen, k))
                        SbvSetBitGInl(k, r->kill);
                }
            }
        }
        SbvCopy(r->use, r->liveOut);
        SbvCopy(r->liveIn, r->liveOut);
    }
    do {                                                // forward: out(b) = union of preds
        changed = 0;
        for (b = last; b != 0; b = (BLOCK*)b->n.prev) {
            GREDGE* p;

            SbvFreeListInl(scratch);
            for (p = b->n.preds; p != 0; p = p->next_pred)
                SbvOr(rp[BNUM((BLOCK*)p->src)].liveOut, scratch);
            if (!SbvEqInl(scratch, rp[BNUM(b)].use)) {
                changed = 1;
                SbvCopy(scratch, rp[BNUM(b)].use);
                SbvCopy(rp[BNUM(b)].use, rp[BNUM(b)].liveOut);
                SbvMinus(rp[BNUM(b)].kill, rp[BNUM(b)].liveOut);
                SbvOr(rp[BNUM(b)].liveIn, rp[BNUM(b)].liveOut);
            }
        }
    } while (changed);
    do {                                                // backward: in(b) = union of succs
        changed = 0;
        for (b = first; b != 0; b = (BLOCK*)b->n.next) {
            GREDGE* s;

            SbvFreeListInl(scratch);
            for (s = b->n.succs; s != 0; s = s->next_succ)
                SbvOr(rp[BNUM((BLOCK*)s->dst)].def, scratch);
            if (!SbvEqInl(scratch, rp[BNUM(b)].liveIn)) {
                changed = 1;
                SbvCopy(scratch, rp[BNUM(b)].liveIn);
                SbvCopy(rp[BNUM(b)].liveIn, rp[BNUM(b)].def);
                SbvOr(rp[BNUM(b)].gen, rp[BNUM(b)].def);
            }
        }
    } while (changed);
    for (b = first; b != 0; b = (BLOCK*)b->n.next) {
        SbvAnd(rp[BNUM(b)].use, rp[BNUM(b)].liveOut);
        SbvAnd(rp[BNUM(b)].liveIn, rp[BNUM(b)].def);
    }
    SbvFreeInl(scratch);
    SbvFreeInl(params);
}

// 10c89020: walk each block with its live set, tracking the high-water mark; per-block marks go to
// block+0x198, the optional callback sees every instruction's count (capped at 255); returns the maximum
// WvmTupIsRPCandidate/WvmSymIsRPCandidate inlined into both loops by the original (key arg is 0 at both sites)
__forceinline static int WvmRpcCandInl(TUPLE* l, SYM** out)
{
    unsigned k = KIND(l);
    SYM* s = LSYM(l);
    if ((((1u << (k & 0x1f)) & 6) == 0 || s->kind != SK_TMP || s->def != 0) &&
        ((k != 2 && k != 1) || TF(s->base, 0, void*) == 0))
        return 0;
    if (((1u << TY_CLASS(s->ty)) & 0x1e) == 0)
        return 0;
    if (!((s->kind == SK_TMP && s->def == 0) || s->base->ssr == 0 ||
          ((s->base->kind == SK_TMP || s->base->kind == SK_AUTO ||
            s->base->kind == SK_PARAM || s->base->kind == 6) &&
           (s->base->fl5 & 2) == 0)))
        return 0;
    *out = s;
    return 1;
}
// SbvTestAndSetBit as inlined at 0x10c89226 (SbvGetOrAddNode inlined, SbvAlloc still a call)
__forceinline static int SbvTestAndSetBitInl(unsigned n, SBV* v)
{
    SBVNODE** pp = &v->head;
    SBVNODE* p = *pp;
    unsigned base = n & ~63u;
    while (p) {
        if (p->base >= base) {
            if (p->base != base)
                break;
            goto found;
        }
        pp = &p->next;
        p = *pp;
    }
    p = SbvAlloc(v);
    p->base = base;
    p->next = *pp;
    *pp = p;
found:
    {
        unsigned __int64 m = BIT_masks[n & 63];
        int r = (p->bits & m) != 0;
        p->bits |= m;
        return r;
    }
}
unsigned __fastcall WvmRPComputeHighWaterMarks(FUNC* f, WVMRPBLK* rp, void (__cdecl* cb)(unsigned))
{
    BLOCK* b = (BLOCK*)f->fg->g.first;
    BLOCK* end = (BLOCK*)f->fg->g.last->next;
    unsigned maxlive = 0;
    SBV* live = SbvCreateInl(0x1a);

    (void)rp;
    for (; b != end; b = (BLOCK*)b->n.next) {
        unsigned n;
        TUPLE* t;

        SbvCopy(rp[BNUM(b)].liveIn, live);
        n = SbvCount(live);
        if (maxlive < n)
            maxlive = n;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            TUPLE* l;

            if ((t->u.h.iflags & 1) == 0)
                continue;
            for (l = DST(t); l != 0; l = l->u.h.next) {      // the defs end the value's previous life [I]
                SYM* sym;

                if (WvmRpcCandInl(l, &sym) && SbvTestAndClrBit(sym->key, live))
                    n--;
            }
            for (l = SRC(t); l != 0; l = l->u.h.next) {
                SYM* sym;

                if (WvmRpcCandInl(l, &sym) && !SbvTestAndSetBitInl(sym->key, live))
                    n++;
            }
            if (maxlive < n)
                maxlive = n;
            if (cb != 0)
                cb(n > 0xff ? 0xff : n);
        }
        TF(b, 0x198, unsigned char) = (unsigned char)n;
    }
    return maxlive > 0xff ? 0xff : (maxlive & 0xff);
}

// 10c89320: leaf that names a candidate sym (an unaliased 4-byte-or-smaller scalar local)
int __fastcall WvmTupIsRPCandidate(TUPLE* l, unsigned* key)
{
    unsigned char k = KIND(l);

    if ((((1 << k) & 6) == 0 || l->u.sym.u.sym->kind != SK_TMP || l->u.sym.u.sym->def != 0) &&
        ((k != 2 && k != 1) || l->u.sym.u.sym->base->ssr == 0))
        return 0;
    return WvmSymIsRPCandidate(key, l->u.sym.u.sym);
}

// 10c89360: a scalar-class sym that is not address-taken; its bit key goes to *key
int __fastcall WvmSymIsRPCandidate(unsigned* key, SYM* s)
{
    if (((1 << TY_CLASS(s->ty)) & 0x1e) == 0)
        return 0;
    if (!((s->kind == SK_TMP && s->def == 0) || s->base->ssr == 0 ||
          ((s->base->kind == SK_TMP || s->base->kind == SK_AUTO || s->base->kind == SK_PARAM || s->base->kind == 6) &&
           (s->base->fl5 & 2) == 0)))
        return 0;
    if (key != 0)
        *key = s->key;
    return 1;
}

// 10c893c0: mark in the function's direct-substitution mask which register parameters are not usable
void __fastcall WvmCollectDirectSubstCandidates(FUNC* f)
{
    unsigned char* mask = &TF(TF(f->entry, 0x88, void*), 0xb2, unsigned char);
    TUPLE* ent;
    TUPLE* p;
    TUPLE* t;
    int i;

    *mask = 0xff;
    for (ent = FIRSTBLK(f)->first; ent != 0 && KIND(ent) != TK_ENTRY; ent = ent->u.h.next)
        ;
    i = (unsigned)f->retSym != 0;
    for (p = (TUPLE*)ent->u.ins.x24.formals; p != 0; p = p->u.h.next) {
        if ((p->u.sym.u.sym->base->fl5 & 2) != 0)
            *mask &= ~(1 << i);
        if (i == 7)
            break;
        i++;
    }
    for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next) {
        TUPLE* u;

        if ((t->u.h.iflags & 1) == 0)
            continue;
        for (u = SRC(t); u != 0; u = u->u.h.next) {
            SYM* b;

            if (KIND(u) != 2)
                continue;
            b = u->u.sym.u.sym->base;
            if (b->kind != 5)
                continue;
            if ((unsigned)b->ssr == (unsigned)f->retSym) {
                i = 1;
            } else {
                TUPLE* q = (TUPLE*)ent->u.ins.x24.formals;

                i = (unsigned)f->retSym != 0;
                do {
                    i++;
                    if (q == 0 || b == q->u.sym.u.sym->base || i == 8)
                        break;
                    q = q->u.h.next;
                } while (1);
                if (i > 8)
                    continue;
            }
            *mask &= ~(1 << (i - 1));
        }
    }
}

// 10c894e0: turn a single-float local/param into a double: new double temps with a convert (OP 0x279) at each
// def and use; opcode fn is remapped through a table (0x150 -> 0xae)
TUPLE* __fastcall WvmRetypeSingleFloatAsDouble(TUPLE* ins)
{
    unsigned short newop;
    TUPLE* l;
    TUPLE* d;

    if (TF(ins, 0x30, unsigned short) == 0x150) {
        newop = 0xae;
    } else {
        switch (TF(ins, 0x30, unsigned short)) {
        case 0x10:  newop = 0x11; break;
        case 0x60:  newop = 0x61; break;
        case 0xe8: newop = 0xc4; break;
        case 0x17:  newop = 0x18; break;
        case 0x64:  newop = 0x65; break;
        case 0x68:  newop = 0x69; break;
        case 0x6e:  newop = 0x6f; break;
        case 0x6a:  newop = 0x6b; break;
        case 0x72:  newop = 0x73; break;
        case 0x80:  newop = 0x81; break;
        case 0x7e:  newop = 0x7f; break;
        case 0x82: newop = 0x83; break;
        case 0x84: newop = 0x85; break;
        case 0xe7: newop = 0xc3; break;
        case 0xe6: newop = 0x5d; break;
        default: __assume(0);
        }
    }
    TF(ins, 0x30, unsigned short) = newop;
    ins->u.h.type = 0x5008;
    for (l = SRC(ins); l != 0; l = l->u.h.next) {
        TUPLE* def = l->u.sym.u.sym->def;
        SYM* ns = SymAlloc(SK_TMP);
        TUPLE* leaf;
        TUPLE* cv;

        ns->ty = 0x5008;
        ns->size = 8;
        ns->kind = SK_TMP;
        ns->base = ns;
        ns->alignCode = 3;
        leaf = TupAlloc(1);
        leaf->u.sym.u.sym = ns;
        TF(leaf, 0x1c, SYM*) = ns;
        leaf->u.h.opcode = 0x279;
        leaf->u.h.type = 0x5008;
        cv = TupMakeUnary(0x291, 0x5008, leaf, SRC(def), TupInsertBefore, def);
        leaf->u.sym.u.sym->def = cv;
        TupReplaceSrc(def, SRC(def), DST(cv));
        def->u.h.type = 0x5008;
        DST(def)->u.h.type = 0x5008;
        l->u.h.type = 0x5008;
        l->u.sym.u.sym->ty = 0x5008;
        l->u.sym.u.sym->size = 8;
    }
    d = DST(ins);
    if (d != 0) {
        SYM* ns = SymAlloc(SK_TMP);
        TUPLE* leaf;
        TUPLE* cv;

        ns->ty = 0x5008;
        ns->size = 8;
        ns->kind = SK_TMP;
        ns->base = ns;
        ns->alignCode = 3;
        leaf = TupAlloc(1);
        leaf->u.h.opcode = 0x279;
        leaf->u.h.type = 0x5008;
        leaf->u.sym.u.sym = ns;
        TF(leaf, 0x1c, SYM*) = ns;
        cv = TupMakeUnary(0x291, 0x5004, d, leaf, TupInsertBefore, ins);
        if (cv->u.ins.prev != 0)
            cv->u.ins.prev->u.h.next = cv->u.h.next;
        if (cv->u.h.next != 0)
            cv->u.h.next->u.ins.prev = cv->u.ins.prev;
        cv->u.ins.prev = 0;
        cv->u.h.next = 0;
        if (ins->u.h.next == 0) {
            cv->u.h.next = 0;
            ins->u.h.next = cv;
            cv->u.ins.prev = ins;
        } else {
            cv->u.h.next = ins->u.h.next;
            ins->u.h.next = cv;
            cv->u.ins.prev = ins;
            cv->u.h.next->u.ins.prev = cv;
        }
        if (((1 << (KIND(d) & 0x1f)) & 6) != 0 && d->u.sym.u.sym->def != 0) {
            if (d->u.sym.u.sym->base->equivNext == 0)
                d->u.sym.u.sym->def = cv;
            else
                SymSetSyDef(d->u.sym.u.sym, cv);
        }
        TupReplaceDst(ins, d, leaf);
        leaf->u.sym.u.sym->def = ins;
        return cv;
    }
    return ins;
}
