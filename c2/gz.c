// c2.dll gz.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\gz.obj): the /RTC runtime-check support of the
// optimizer back end: RTC init segments, the frame descriptor table, uninitialised-variable checks (/RTCu), the
// shortening-conversion check (/RTCc) and the alloca padding (/RTCs). First draft: see gz.md. The code builds
// IL tuples with the Tup* constructors; where Ghidra lost an argument the disassembly was read.
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"gz.c"

// LTCG inlining brackets (docs/c2/decomp.md): the probe has far fewer call sites than c2, so callers that c2 left
// out of line would otherwise be folded in. NOINL before a function, INL after it.
#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

/* ---- module data ---- */
static SSR* RtcISeg;                    // 0x10d0d854 .rtc$IMZ
static SSR* RtcTSeg;                    // 0x10d0d858 .rtc$TMZ
unsigned RtcInitEmitted;         // 0x10d0d73c bit0 init symbol emitted, bit4 shutdown symbol emitted
RTCFRAMEDESC* RtcFuncFrameDesc;  // 0x10d0d850
SBV* sbvVars;                    // set of the SSR keys that have a descriptor
SSR* RtcAllocaListHead;          // 0x10d11fbc "__$AllocaPad$"
TUPLE* tuFDlab;                  // the frame-descriptor table label
RTCUNINIT* RtcUninitSyms;
unsigned RtcUninitCount;
unsigned RtcUninitMaxKey;
static TUPLE** RtcUninitFlags;          // per tracked symbol: the SYM leaf of its "initialised" flag variable
static char RtcGetOverflowFnName_fnname[32] = "@_RTC_Check_#_to_#@#";   // 0x10d0d85c

#define T_OP(t)     ((t)->u.h.opcode)
#define T_KIND(t)   ((t)->u.h.kind)
#define T_SRC(t)    ((t)->u.instr.src)
#define T_DST(t)    ((t)->u.instr.dst)
#define T_NEXT(t)   ((t)->u.h.next)
#define T_PREV(t)   ((t)->u.ins.prev)
#define IS_LEAF(t)  ((1 << (T_KIND(t) & 0x1f)) & TK_LEAF_MASK)
#define IS_SYMREF(t) ((1 << (T_KIND(t) & 0x1f)) & TK_SYMREF_MASK)

int RtcUninitInit;

// New TK_ICONST leaf (the original open-codes TupAlloc + field stores at every site).
static TUPLE* RtcIntConst(TY ty, __int64 v)
{
    TUPLE* c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = ty;
    c->u.icon.value = v;
    return c;
}

// Insert a labelled tuple before `where` in the stream.
static void RtcLinkBefore(TUPLE* t, TUPLE* where)
{
    T_PREV(t) = T_PREV(where);
    T_PREV(where) = t;
    T_NEXT(t) = where;
    T_NEXT(T_PREV(t)) = t;
}

// New TK_LABEL tuple for a fresh label.
static TUPLE* RtcNewLabelTuple(void)
{
    SSR_LABEL* lab = newlabel();
    TUPLE* t = TupAlloc(TK_LABEL);
    t->u.label.i.h.opcode = OPLABEL;
    t->u.label.i.x24.label = lab;
    lab->tuple = t;
    t->u.label.i.line = 0;
    return t;
}

// 10b5cdb0 regs: none. Create the .rtc$IMZ and .rtc$TMZ sections once.
void __fastcall RtcInitSeg(void)
{
    if (RtcISeg == 0) {
        int k;
        if (Key == 0)
            fatal(0x37);
        k = Key++;
        RtcISeg = newseg(".rtc$IMZ", "CONST", k, 4);
        *(u32*)((char*)RtcISeg + 0x43) = 1;
        *((u8*)RtcISeg + 0x4c) = 0;
        RtcISeg->seg = (SSR*)NogroupRec;
        *((u8*)RtcISeg + 0x4b) = 0;
        if (Key == 0)
            fatal(0x37);
        k = Key++;
        RtcTSeg = newseg(".rtc$TMZ", "CONST", k, 4);
        *(u32*)((char*)RtcTSeg + 0x43) = 1;
        *((u8*)RtcTSeg + 0x4c) = 0;
        RtcTSeg->seg = (SSR*)NogroupRec;
        *((u8*)RtcTSeg + 0x4b) = 0;
    }
}

// 10b5ce50 regs: none. Emit the __RTC_InitBase and __RTC_Shutdown marker symbols once per module.
void __fastcall RtcEmitInitialization(void)
{
    if (!(RtcInitEmitted & 1)) {
        RtcEmitSymb("__RTC_InitBase", ".rtc$IMZ", RtcISeg);
        RtcInitEmitted |= 1;
    }
    if (!(RtcInitEmitted & 0x10)) {
        RtcEmitSymb("__RTC_Shutdown", ".rtc$TMZ", RtcTSeg);
        RtcInitEmitted |= 0x10;
    }
}

// 10b5cea0 regs: all on the stack. A comdat in section `seg` holding one pointer to the function name1: the symbol
// is named name1 ## name2 (a data symbol in the .rtc$ section), its initializer is the address of name1.
void __fastcall RtcEmitSymb(char* name1, char* name2, SSR* seg)
{
    SSR** tab = CurFunc->symtab;
    unsigned ptrsz = TyPtrType & 0xfff;
    int k;
    SSR* comdat;
    SSR* fn;
    struct INITIL* ini;
    struct INITIL* sbi;
    struct SSR* dsr;
    char* full;
    size_t n;

    if (Key == 0)
        fatal(0x37);
    k = Key++;
    comdat = newcomdat(seg, 2, name2, "CONST", k, 4);   // eax = seg, ebx = 2 (selection type) in the original
    fn = libentry(name1, 0, 0);
    if (InitFreeList) {
        ini = InitFreeList;
        InitFreeList = ini->next;
        memset(ini, 0, 0x1e);
    } else {
        ini = (INITIL*)getmem(4, 0x1e);
    }
    ini->kind = 0;
    dsr = newnametabwithname(0, tab, 3, ptrsz, 2, 0, 4, 0x80, 0);
    n = strlen(name1) + strlen(name2) + 1;
    full = (char*)getmem(4, n);
    strcpy_s(full, n, name1);
    strcat_s(full, n, name2);
    *(u32*)((char*)comdat + 0x43) = ptrsz;
    dsr->flags |= 0x20;
    dsr->seg = comdat;
    dsr->name = full;                     // SSR.name
    ini->f10 = dsr->key;
    SsrSegmap(dsr);
    if (InitFreeList) {
        sbi = InitFreeList;
        InitFreeList = sbi->next;
        memset(sbi, 0, 0x1e);
    } else {
        sbi = (INITIL*)getmem(4, 0x1e);
    }
    sbi->kind = 2;
    ini->sub = sbi;
    sbi->f0c = 0;
    *(u8*)&sbi->f10 = (u8)ptrsz;
    sbi->next = (INITIL*)fn->key;       // the initializer value: the function's key
    put_init(ini);
    to_be_emitted_aux(dsr, 0);
}

// 10b5d060 regs: t stack. A narrowing convert is replaced by a call to the overflow-check helper.
int __fastcall RtcConvertCheck(TUPLE* t)
{
    TUPLE* src = T_SRC(t);
    if (RTC_ShorteningConvert && (t->u.h.type & 0xfff) < (src->u.h.type & 0xfff)) {
        TUPLE* fn = RtcGetOverflowFnName(t);
        TUPLE* owner = 0;
        TUPLE *arg, *call, *res, *reg;
        SYM* tmp;

        if (T_KIND(src) == TK_INDIR) {
            if (src->u.mem.base == 0 || (owner = LoFindLinkedAddrReg1(src->u.mem.base, t, 0)) == 0) {
                if (src->u.mem.index != 0)
                    owner = LoFindLinkedAddrReg1(src->u.mem.index, t, 0);
            }
        }
        arg = TupMakeTmpUnary(OPARG, src->u.h.type, src, TupInsertBefore, t);
        if (TupReadsVolatile(src))
            TupVolatilize(arg, 1);
        if (owner) {
            TupAppendDst(arg, owner);
            owner->u.reg.sym->def = arg;
        }
        call = TupMakeCall(OPCALL, 0x1004, 0, fn, 4, TupInsertAfter, arg);
        TupAppendSrc(call, T_DST(arg));
        tmp = SymMakeTmpReg(t->u.h.type);
        reg = TupAlloc(TK_REG);
        T_OP(reg) = OPREG;
        reg->u.h.type = t->u.h.type;
        reg->u.reg.sym = tmp;
        reg->u.reg.reg = tmp;
        TupAppendDst(call, reg);
        res = T_DST(call);
        if (res->u.reg.sym->base->equivNext == 0)
            res->u.reg.sym->def = call;
        else
            SymSetSyDef(res->u.reg.sym, call);
        TupReplaceSrc(t, src, T_DST(call));
        T_OP(t) = OPASSIGN;
        LoLowerTuple(call);
        LoLowerTuple(t);
        return 1;
    }
    return 0;
}

// 10b5d1d0 regs: t ecx. The leaf for the helper "@_RTC_Check_<from>_to_<to>@<bytes>" of the convert t.
TUPLE* __fastcall RtcGetOverflowFnName(TUPLE* t)
{
    unsigned short from = T_SRC(t)->u.h.type;
    SSR* fn;
    TUPLE* leaf;

    RtcGetOverflowFnName_fnname[0xc] = (char)from + '0';
    RtcGetOverflowFnName_fnname[0x11] = (char)t->u.h.type + '0';
    RtcGetOverflowFnName_fnname[0x13] = (char)(((from & 0xfff) > 4) * 4 + '4');
    fn = libentry(RtcGetOverflowFnName_fnname, 0, 0);
    leaf = TupAlloc(TK_CODEADDR);
    T_OP(leaf) = OPEXTERNAL;
    leaf->u.sym.u.ssr = fn;
    leaf->u.h.type = TyPtrType;
    return leaf;
}

// 10b5d240 regs: s eax. The frame descriptor of a local, created on first use.
RTCFRAMEDESC* __fastcall RtcFindOrCreateSymDesc(SSR* s)
{
    RTCFRAMEDESC* d;
    SSR_LABEL* lab;
    TUPLE* tup;
    unsigned key = s->key;

    if (sbvVars != 0) {
        if (SbvTestBit(sbvVars, key)) {
            for (d = RtcFuncFrameDesc; d; d = d->next)
                if (d->ssr->key == key)
                    return d;
            return d;
        }
    } else {
        sbvVars = SbvCreateInl(0);
    }
    // The original has SbvSetBit inlined here (SbvGetOrAddNode stays a call). Open-code the same
    // 64-bit OR so bitvect.h's helper does not change this function's register convention.
    {
        SBVNODE* node = SbvGetOrAddNode(sbvVars, key);
        unsigned bit = key & 63;
        ((unsigned __int64*)((char*)node + 4))[0] |= BIT_masks[bit];
    }
    d = (RTCFRAMEDESC*)getmem(0, 0x10);
    d->ssr = s;
    d->next = RtcFuncFrameDesc;
    lab = newlabel();
    tup = TupAlloc(TK_LABEL);
    T_OP(tup) = OPLABEL;
    tup->u.label.i.x24.label = lab;
    lab->tuple = tup;
    tup->u.label.i.line = 0;
    d->label = tup;
    RtcFuncFrameDesc = d;
    return d;
}

// 10b5d330 regs: s esi. Give an address-taken local its frame slot (with guard words around it) and remember it.
// c2 calls RtcReallocateLocal out of line here; the probe's single call site would inline it.
NOINL
void __fastcall RtcAllocateAddrTaken(SSR* s)
{
    allotemp(4, 0);
    s->flags |= 0x800;
    s->offset = allotemp(s->size, 1 << ((s->attr >> 25) & 0xf));
    allotemp(4, 0);
    RtcReallocateLocal(s);
}
INL

// 10b5d370 regs: s eax. Locals that can be reached through pointers need a frame descriptor entry.
void __fastcall RtcReallocateLocal(SSR* s)
{
    SYM* sym;
    unsigned short cls;             // the original keeps the type class in 16 bits (mov cx / shr cx)

    if (s == RtcAllocaListHead)
        goto mark;
    if (s->name == 0)                   // no name
        return;
    if ((sym = s->sym) != 0) {
        if (sym->base->ssr == 0)
            return;
        if (sym->fl5 & 2)
            goto mark;
        cls = sym->ty >> 12;
        if (cls == 6 || cls == 7)
            goto mark;
        return;
    } else if (s->flags & 0x2000) {
        goto mark;
    } else if ((s->attr & 0x1f) != 6) {
        return;
    }
mark:
    RtcFindOrCreateSymDesc(s)->isAlloca = 1;
}

// 10b5d3d0 regs: f stack, last stack. Emit the table of frame descriptors (offset, size, name, ...) before the
// function's TK_EXIT, then the stack-variable check call.
// open-code TupAlloc's free-list path at every RtcIntConst site, as the original does
#define FD_ICONST(ty, v, out) do {                                           \
    TUPLE* c_ = TupSizeFreeList[0x20];                                       \
    if (c_) { TupSizeFreeList[0x20] = c_->u.h.next; memset(c_, 0, 0x20); }   \
    else if ((c_ = ((TUPLE**)&TupSizeFreeList1)[0x20]) != 0) {                \
        ((TUPLE**)&TupSizeFreeList1)[0x20] = c_->u.h.next; memset(c_, 0, 0x20); \
    } else {                                                                 \
        c_ = (TUPLE*)getmem(0, 0x20);                                        \
    }                                                                        \
    c_->u.h.kind = TK_ICONST;                                                \
    c_->u.h.opcode = OPICONST;                                               \
    c_->u.h.type = (ty);                                                     \
    c_->u.icon.value = (v);                                                  \
    (out) = c_;                                                              \
} while (0)
TUPLE* __fastcall RtcEmitFrameDescriptor(FUNC* f, TUPLE* last)
{
    RTCFRAMEDESC* d = RtcFuncFrameDesc;
    int count = 0;

    if (RtcFuncFrameDesc != 0 || RtcAllocaListHead != 0) {
        TUPLE* e = f->fg->g.last ? ((BLOCK*)f->fg->g.last)->end : 0;       // the exit block's last tuple
        TUPLE* start;
        TUPLE* lastdata;
        TUPLE* icZero;

        while (T_KIND(e) != TK_EXIT)
            e = T_PREV(e);
        icZero = RtcIntConst(0x1001, 0);
        start = RtcNewLabelTuple();
        *(u32*)((char*)start->u.label.i.x24.label + 0x43) |= 1;
        ((SSR*)start->u.label.i.x24.label)->subcls = 2;
        RtcLinkBefore(start, e);
        lastdata = start;

        for (; d; d = d->next) {
            TUPLE* data = d->label;
            TUPLE* cur;
            const char* p;
            TUPLE* icOff;
            TUPLE* icSize;

            // descriptor: frame offset, size, name bytes, 0
            FD_ICONST(0x1004, d->ssr->offset, icOff);
            FD_ICONST(0x1004, d->ssr->size, icSize);
            cur = TupMakeUnaryNoDst(0xbb, 0x1004, icOff, TupInsertAfter, lastdata);
            cur = TupMakeUnaryNoDst(0xbb, 0x1004, icSize, TupInsertAfter, cur);
            // the descriptor's own label, then the name
            *(u32*)((char*)data->u.label.i.x24.label + 0x43) |= 1;
            ((SSR*)data->u.label.i.x24.label)->subcls = 2;
            RtcLinkBefore(data, e);
            cur = data;
            for (p = (const char*)d->ssr->name + 1; *p; p++) {
                TUPLE* icCh;
                FD_ICONST(0x1001, *p, icCh);
                cur = TupMakeUnaryNoDst(0xbb, 0x1001, icCh, TupInsertAfter, cur);
            }
            cur = TupMakeUnaryNoDst(0xbb, 0x1001, icZero, TupInsertAfter, cur);
            if (d->isAlloca) {
                TUPLE* ptr = TupAlloc(TK_CODEADDR);
                T_OP(ptr) = OPINTERNAL;
                ptr->u.sym.u.ssr = (SSR*)data->u.label.i.x24.label;
                cur = TupMakeUnaryNoDst(0xbb, TyPtrType, ptr, TupInsertAfter, start);
                cur = TupMakeUnaryNoDst(0xbb, 0x1004, icSize, TupInsertAfter, cur);
                cur = TupMakeUnaryNoDst(0xbb, 0x1004, icOff, TupInsertAfter, cur);
                count++;
            }
        }
        if (count != 0) {
            TUPLE* ptr;
            if (tuFDlab == 0)
                tuFDlab = RtcNewLabelTuple();
            *(u32*)((char*)tuFDlab->u.label.i.x24.label + 0x43) |= 1;
            ((SSR*)tuFDlab->u.label.i.x24.label)->subcls = 2;
            T_PREV(tuFDlab) = T_PREV(start);
            T_PREV(start) = tuFDlab;
            T_NEXT(tuFDlab) = start;
            T_NEXT(T_PREV(tuFDlab)) = tuFDlab;
            ptr = TupAlloc(TK_CODEADDR);
            T_OP(ptr) = OPINTERNAL;
            ptr->u.sym.u.ssr = (SSR*)start->u.label.i.x24.label;
            TupMakeUnaryNoDst(0xbb, 0x3004, ptr, TupInsertAfter, tuFDlab);
            TupMakeUnaryNoDst(0xbb, 0x1004, RtcIntConst(0x1004, count), TupInsertAfter, tuFDlab);
            return RtcMDCheckStackVars(last, 1);
        }
        if (RtcAllocaListHead)
            return RtcMDCheckStackVars(last, 0);
    }
    return last;
}
#undef FD_ICONST

// 10b5d870 regs: sym esi. Remember a local whose uses need an "initialised" check.
void __fastcall RtcUninitAddSym(SYM* sym)
{
    RTCUNINIT* n = (RTCUNINIT*)getmem(0, 0xc);
    n->next = RtcUninitSyms;
    n->idx = RtcUninitCount;
    n->sym = sym;
    RtcUninitSyms = n;
    RtcUninitCount++;
    if (RtcUninitMaxKey < sym->key)
        RtcUninitMaxKey = sym->key;
}

// Does the flag set `bv` hold the tracked index of sym `s` (RtcUninit state of one function)?
static int RtcTracked(FBV* bv, unsigned* idxOf, SYM* s, unsigned* out)
{
    unsigned i;
    if (s->key > RtcUninitMaxKey)
        return 0;
    i = idxOf[s->key];
    if (i == 0xffffffff || !(bv->bits[i >> 6] & BIT_masks[i & 63]))
        return 0;
    *out = i;
    return 1;
}

// 10b5d8b0 regs: f stack. Insert the runtime flag assignments and checks of /RTCu into function f: a flag per
// tracked local, cleared at its scope pragma, set before every definition, and tested before every use that no
// definition reaches in the same block.
// the original's IS_SYMREF test does not mask the byte kind with 0x1f (shl cl already does)
#undef IS_SYMREF
#define IS_SYMREF(t) ((1 << T_KIND(t)) & TK_SYMREF_MASK)

// open-code TupAlloc's free-list path at every RtcIntConst site, as the original does
#define RTC_ICONST(v, out) do {                                              \
    TUPLE* c_ = TupSizeFreeList[0x20];                                       \
    if (c_) { TupSizeFreeList[0x20] = c_->u.h.next; memset(c_, 0, 0x20); }   \
    else if ((c_ = ((TUPLE**)&TupSizeFreeList1)[0x20]) != 0) {                \
        ((TUPLE**)&TupSizeFreeList1)[0x20] = c_->u.h.next; memset(c_, 0, 0x20); \
    } else {                                                                 \
        c_ = (TUPLE*)getmem(0, 0x20);                                        \
    }                                                                        \
    c_->u.h.kind = TK_ICONST;                                                \
    c_->u.h.opcode = OPICONST;                                               \
    c_->u.h.type = 0x1001;                                                   \
    c_->u.icon.value = (v);                                                  \
    (out) = c_;                                                              \
} while (0)

void __fastcall RtcUninitMakeChecks(FUNC* f)
{
    FBV* bv;
    unsigned* idxOf;
    unsigned i;
    RTCUNINIT* n;
    TUPLE *t, *end;
    int depth = 0;

    if (RtcUninitCount == 0)
        return;
    bv = FbvCreate(7, RtcUninitCount);
    RtcUninitFlags = (TUPLE**)getmem(7, RtcUninitCount * 4);
    idxOf = (unsigned*)_alloca((RtcUninitMaxKey + 1) * 4);
    for (i = 0; i <= RtcUninitMaxKey; i++)
        idxOf[i] = 0xffffffff;
    for (n = RtcUninitSyms; n; n = n->next) {
        bv->bits[n->idx >> 6] |= BIT_masks[n->idx & 63];
        idxOf[n->sym->key] = n->idx;
    }
    for (i = 0; i < RtcUninitCount; i++) {
        SSR* s = newnametab(Symtab, 2, 0, 0, 0, 4, 1, 1);
        SYM* v = SymMakeUserVar(s);
        TUPLE* leaf = TupAlloc(TK_SYM);
        T_OP(leaf) = SymExtractOpcode[v->kind];
        leaf->u.h.type = v->ty;
        leaf->u.sym.u.sym = v;
        RtcUninitFlags[i] = leaf;
    }

    end = f->fg->g.last ? ((BLOCK*)f->fg->g.last)->end : 0;
    t = T_NEXT(((BLOCK*)f->fg->g.first)->first);
    while (t != end) {
        TUPLE* cur = t;
        t = T_NEXT(cur);
        if (cur->u.ins.line != 0) {
            LineOffset = cur->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if (T_KIND(cur) == TK_PRAGMA && T_OP(cur) == 0x2fa) {
            // scope start: every tracked local of the pragma's list is "uninitialised" again
            struct PL { struct PL* next; SSR* ssr; } *pl;
            for (pl = (struct PL*)cur->u.ins.x20.operand; pl; pl = pl->next) {
                SYM* s;
                for (s = pl->ssr->sym; s; s = s->equivNext) {
                    unsigned k;
                    if (RtcTracked(bv, idxOf, s, &k)) {
                        TUPLE* icon;
                        RTC_ICONST(0, icon);
                        TupMakeUnary(OPASSIGN, 0x1001, RtcUninitFlags[k], icon, TupInsertAfter, cur);
                    }
                }
            }
        } else if (cur->u.h.iflags & 1) {
            TUPLE* inner = cur;
            if (T_KIND(cur) == TK_TUPLIST && T_OP(cur) == OPASM)
                inner = cur->u.tl.list;
            do {
                if (inner->u.h.iflags & 1) {
                    TUPLE* l;
                    for (l = T_SRC(inner); l; l = T_NEXT(l)) {
                        if (T_KIND(l) == TK_SYM) {
                            SYM* s = l->u.sym.u.sym;
                            unsigned k;
                            if (s->base != s || (l->u.h.type != 0x6001
                                                 && ((l->u.h.type >> 12 != 6 && l->u.h.type >> 12 != 7)
                                                     || (l->u.h.type & 0xfff) != 1))) {
                                if (RtcTracked(bv, idxOf, s, &k)) {
                                    int found = 0;
                                    int cnt = depth;
                                    TUPLE* o;
                                    TUPLE* p;
                                    for (o = T_SRC(inner); o && o != l; o = T_NEXT(o))
                                        if (IS_SYMREF(o) && o->u.reg.sym->def)
                                            cnt++;
                                    for (p = T_PREV(cur); p && cnt; p = T_PREV(p)) {
                                        TUPLE* q;
                                        if (TupFindDstSym(p, s))
                                            found = 1;
                                        if (p->u.h.iflags & 1) {
                                            for (q = T_SRC(p); q; q = T_NEXT(q))
                                                if (IS_SYMREF(q) && q->u.reg.sym->def)
                                                    cnt++;
                                            for (q = T_DST(p); q; q = T_NEXT(q))
                                                if (IS_SYMREF(q) && q->u.reg.sym->def)
                                                    cnt--;
                                        }
                                    }
                                    if (!found)
                                        RtcUninitUse(cur, k, s);
                                }
                                goto uses_next;
                            }
                            if (s->def)
                                depth--;
                        } else if (T_KIND(l) == TK_DATAADDR) {
                            // the address escapes: the variable (and its overlays) count as initialised
                            SYM* e;
                            for (e = l->u.sym.u.sym->base; e; e = e->equivNext) {
                                unsigned k;
                                if (RtcTracked(bv, idxOf, e, &k)) {
                                    TUPLE* icon;
                                    RTC_ICONST(1, icon);
                                    TupMakeUnary(OPASSIGN, 0x1001, RtcUninitFlags[k], icon,
                                                 TupInsertBefore, cur);
                                }
                            }
                        }
                    uses_next:
                        if (IS_SYMREF(l) && l->u.reg.sym->def)
                            depth--;
                    }
                    for (l = T_DST(inner); l; l = T_NEXT(l)) {
                        if (IS_SYMREF(l) && l->u.reg.sym->def)
                            depth++;
                        if (T_KIND(l) == TK_SYM) {
                            SYM* s = l->u.sym.u.sym;
                            SYM* e;
                            for (e = s->base; e; e = e->equivNext) {
                                unsigned k;
                                if (e->key > RtcUninitMaxKey)
                                    continue;
                                if (s != e && (e->size + e->offset <= s->offset || s->size + s->offset <= e->offset))
                                    continue;
                                if (RtcTracked(bv, idxOf, e, &k)) {
                                    TUPLE* icon;
                                    RTC_ICONST(1, icon);
                                    TupMakeUnary(OPASSIGN, 0x1001, RtcUninitFlags[k], icon,
                                                 TupInsertBefore, cur);
                                }
                            }
                        }
                    }
                }
            } while (T_KIND(cur) == TK_TUPLIST && T_OP(cur) == OPASM && (inner = T_NEXT(inner)) != 0);
        }
    }
    // return the bit vector to its free list
    {
        int kind = bv->kind;
        *(SBV**)bv = rgbvFreeList[kind];
        rgbvFreeList[kind] = (SBV*)bv;
    }
    RtcUninitSyms = 0;
    RtcUninitCount = 0;
    RtcUninitMaxKey = 0;
}
#undef RTC_ICONST
#undef IS_SYMREF
#define IS_SYMREF(t) ((1 << (T_KIND(t) & 0x1f)) & TK_SYMREF_MASK)

// 10b5e0b0 regs: where stack, idx stack. Before `where`: if (flag[idx] == 0) call the "uninitialised use" helper
// with the variable's descriptor.
void __fastcall RtcUninitUse(TUPLE* where, int idx, SYM* sym)
{
    TUPLE* zero = RtcIntConst(0x1001, 0);
    TUPLE* cond;
    TUPLE* lab;
    TUPLE* br;
    RTCFRAMEDESC* d;
    SSR_LABEL* ls;
    SYM* ds;
    TUPLE *addr, *reg, *arg, *fn, *call;
    SSR* helper;

    cond = TupMakeTmpCompare(OPCMP, 0x1001, RtcUninitFlags[idx], zero, TupInsertBefore, where);
    lab = RtcNewLabelTuple();
    br = TupMakeBranch(OPBRANCH, CC_NE, lab, T_DST(cond), 0, TupInsertBefore, where);
    if (PogoFlag)
        PogoHandleLateIntrinsicBranch(br, 0, 1);
    d = RtcFindOrCreateSymDesc((sym->base != sym ? sym->base : sym)->ssr);
    d->isAlloca = 0;
    ls = lab == 0 ? 0 : d->label->u.label.i.x24.label;
    ds = ls->sym;
    if (ds == 0) {
        ds = SymAlloc(SK_LABEL);
        ls->sym = ds;
        ds->ssr = (SSR*)ls;
        ds->kind = SK_LABEL;
        ds->base = ds;
    }
    addr = TupAlloc(TK_DATAADDR);
    T_OP(addr) = OPGLOBAL;
    addr->u.h.type = TyPtrType;
    addr->u.sym.u.sym = ds;
    reg = TupAlloc(TK_REG);
    {
        SYM* tmp = SymMakeTmpReg(TyPtrType);
        T_OP(reg) = OPREG;
        reg->u.h.type = TyPtrType;
        reg->u.reg.sym = tmp;
        reg->u.reg.reg = tmp;
    }
    arg = TupMakeUnary(OPARG, TyPtrType, reg, addr, TupInsertBefore, where);
    reg->u.reg.sym->def = arg;
    helper = libentry("@_RTC_UninitUse@4", 0, 0);
    fn = TupAlloc(TK_CODEADDR);
    T_OP(fn) = OPEXTERNAL;
    fn->u.h.type = TyPtrType;
    fn->u.sym.u.ssr = helper;
    call = TupAlloc(TK_CALL);
    call->u.h.iflags |= 1;
    T_OP(call) = OPCALL;
    call->u.h.type = 0x8000;
    call->u.call.callflags = 0;
    if (IS_LEAF(fn)) {
        if (fn->u.leaf.lflags & 0x10)
            fn = TupCopy(fn);
        fn->u.leaf.lflags |= 0x10;
    }
    T_SRC(call) = fn;
    TupAppendSrcInstrMemRefRegs(call);
    if (TupInsertBefore != 0) {
        T_PREV(call) = T_PREV(where);
        T_PREV(where) = call;
        T_NEXT(call) = where;
        T_NEXT(T_PREV(call)) = call;
    }
    call->u.ins.line = (u16)LineOffset;
    TupAppendSrc(call, T_DST(arg));
    RtcLinkBefore(lab, where);
}

// 10b5e2b0 regs: f stack. /RTCs: pad every alloca by 0x20 bytes and have the helper check the pad.
// the original's IS_SYMREF test does not mask the byte kind with 0x1f (shl cl already does)
#undef IS_SYMREF
#define IS_SYMREF(t) ((1 << T_KIND(t)) & TK_SYMREF_MASK)
void __fastcall RtcInsertAllocaChecks(FUNC* f)
{
    TUPLE* t;
    TUPLE* pad = 0;

    if (!(f->flags & 0x200))
        return;
    RtcAllocaListHead = 0;
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = T_NEXT(t)) {
        if (T_KIND(t) == TK_INTRINSIC && t->u.intrin.intrin == 0xd8 && T_DST(t) != 0) {
            TUPLE* next;
            TUPLE* size;
            TUPLE *sum, *tmp, *newleaf, *a1, *a2, *a3, *call, *fn, *leaf2;
            SYM* sym;
            TY ty;
            SSR* helper;

            if (RtcAllocaListHead == 0) {
                TUPLE* entry;
                for (entry = T_NEXT(((BLOCK*)f->fg->g.first)->first); entry && T_KIND(entry) != TK_ENTRY;
                     entry = T_NEXT(entry))
                    ;
                RtcAllocaListHead = newnametab(Symtab, 3, 4, 1, 0, 4, 0, 0);
                RtcAllocaListHead->name = "__$AllocaPad$";
                pad = TupMakeUserVar(RtcAllocaListHead);
                TupMakeUnary(OPASSIGN, TyPtrType, pad, TupMakeIntConst(0, 0), TupInsertAfter, entry);
            }
            next = T_NEXT(t);
            {
                TUPLE* def = T_SRC(t)->u.reg.sym->def;      // the instruction computing the size
                ty = T_SRC(def)->u.h.type;
                sym = SymMakeTmpReg(ty);
                newleaf = TupAlloc(TK_SYM);
                newleaf->u.sym.u.sym = sym;
                T_OP(newleaf) = OPLOCAL;
                newleaf->u.h.type = ty;
                tmp = TupMakeTmpUnary(OPASSIGN, ty, T_SRC(def), TupInsertBefore, def);
                sum = TupMakeBinary(OPADD, ty, newleaf, T_DST(tmp), TupMakeIntConst(ty, 0x24), TupInsertBefore, def);
                TupReplaceSrc(def, T_SRC(def), newleaf);
                size = T_DST(t);
                if (IS_SYMREF(size) && size->u.reg.sym->def)
                    TupChangeSDSUtoSDMU(t);
                leaf2 = TupAlloc(TK_DATAADDR);
                T_OP(leaf2) = SymExtractOpcode[pad->u.reg.sym->kind];
                leaf2->u.sym.u.sym = pad->u.reg.sym;
                leaf2->u.h.type = TyPtrType;
                a1 = TupMakeTmpUnary(OPARG, TyPtrType, leaf2, TupInsertBefore, next);
                a2 = TupMakeTmpUnary(OPARG, newleaf->u.h.type, newleaf, TupInsertBefore, next);
                a3 = TupMakeTmpUnary(OPARG, def->u.h.type, def, TupInsertBefore, next);
                helper = libentry("@_RTC_AllocaHelper@12", 0, 0);
                fn = TupAlloc(TK_CODEADDR);
                T_OP(fn) = OPEXTERNAL;
                fn->u.h.type = TyPtrType;
                fn->u.sym.u.ssr = helper;
                call = TupMakeCall(OPCALL, 0x8000, 0, fn, 4, TupInsertBefore, next);
                TupAppendSrc(call, T_DST(a1));
                TupAppendSrc(call, T_DST(a2));
                TupAppendSrc(call, T_DST(a3));
                TupMakeBinary(OPADD, def->u.h.type, def, def, TupMakeIntConst(def->u.h.type, 0x20), TupInsertBefore, next);
            }
        }
    }
}
#undef IS_SYMREF
#define IS_SYMREF(t) ((1 << (T_KIND(t) & 0x1f)) & TK_SYMREF_MASK)
