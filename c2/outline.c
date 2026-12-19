// c2.dll outline.obj (F:\SP\vctools\compiler\utc\src\P2\outline.c): outlining. Blocks delimited by OPBLKSTART/OPBLKEND
// tuples are split out of a function into a new function (the "outlinee") that is queued after the original. The
// tuples, local symbols, line records and per-function flags move over. Functions in original address order; status per
// function in outline.md. First draft: written from the disassembly and Ghidra C, compiled, not tuned. Fields of
// FUNC, SSR_FUNC, SYM and TUPLE that the shared headers do not name are reached through the D/W/B/P offset macros below
// (the offset is the comment). Parameters that are in dead registers (Ghidra's unused ecx/edx) are left out.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4100 4101 4189)
#define ICE_FILE C2_SRCDIR L"outline.c"
#include <stdio.h>
#include <string.h>
#include <intrin.h>

// c2.h: raw field access by byte offset, for the fields outline.obj touches that no header names yet
#define B(p, o)  (*(u8*)((char*)(p) + (o)))
#define W(p, o)  (*(u16*)((char*)(p) + (o)))
#define D(p, o)  (*(u32*)((char*)(p) + (o)))
#define I(p, o)  (*(int*)((char*)(p) + (o)))
#define P(p, o)  (*(void**)((char*)(p) + (o)))

// il.h: tuple link/header fields (TUPLE: next 0, opcode 4, kind 8, flags 9, ty 0xa, prev 0x10, line 0x14)
#define T_NEXT(t)   P(t, 0x00)
#define T_OP(t)     I(t, 0x04)
#define T_KIND(t)   B(t, 0x08)
#define T_FLAGS(t)  B(t, 0x09)
#define T_TY(t)     W(t, 0x0a)
#define T_PREV(t)   P(t, 0x10)
#define T_LINE(t)   W(t, 0x14)

// il.h: FUNC fields (0 SSR_FUNC, 8 fg, 0x14 symtable, 0x24 line records, 0x5c arg SSR, 0xac/0xb0 flag words, 0xc0 outline rec)
#define F_ENTRY(f)    P(f, 0x00)
#define F_FG(f)       P(f, 0x08)
#define F_SYMTAB(f)   P(f, 0x14)
#define F_LINES(f)    P(f, 0x24)
#define F_FLAGS(f)    D(f, 0xac)
#define F_FLAGS2(f)   D(f, 0xb0)

#define SSRF_OUTREC(e)  ((OUTLINEREC*)P(e, 0xc0))

// il_sym.h: byte fields of SYM that the outliner overlays on SYM 0x34..0x3f (the former pad)
#define SYM_SCOPE(s)     B(s, 0x34)   // BLKNEST id of the block the local is declared in (1 = none)
#define SYM_SHARED(s)    B(s, 0x35)   // used by both pieces (or a parameter): is split with a pointer
#define SYM_USED_NEW(s)  B(s, 0x36)   // referenced in the outlined part
#define SYM_USED_OLD(s)  B(s, 0x37)   // referenced in the remainder (it must live through)
#define SYM_FL38(s)      B(s, 0x38)   // address-taken other than by the args intrinsic 0x6f9
#define SYM_NEWSYM(s)    P(s, 0x3c)   // the counterpart SYM in the other function

// intrinsic numbers and tuple opcodes outline.obj tests (opt.h)
#define OPBLKSTART    0x2fa
#define OPBLKEND      0x2fb
#define OPINLINECTRL  0x2fc

#pragma intrinsic(_BitScanForward)
__forceinline static int OtlBitScan64(unsigned __int64 w)
{
    unsigned lo = (unsigned)w, hi = (unsigned)(w >> 32);
    int add = 0;
    unsigned long i;
    if (lo == 0) { add = 32; lo = hi; }
    if (_BitScanForward(&i, lo))
        return i + add;
    return -1;
}
__forceinline static unsigned OtlSbvNextEx(SBV* v, SBVITER* it)
{
    int bit;
    unsigned r;
    SBVNODE* n;
    if (v) {
        n = v->head;
        it->node = n;
        it->bits = n ? n->bits : 0;
    } else if (it->bits == 0) {
        if (!it->node) return (unsigned)-1;
        n = it->node->next;
        it->node = n;
        if (!n) return (unsigned)-1;
        it->bits = n->bits;
    }
    bit = OtlBitScan64(it->bits);
    if (bit == -1) return (unsigned)-1;
    r = it->node->base + bit;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}
__forceinline static SYM* OtlSymKeyToSym(u32 key)
{
    return &BESymTab->keyMap[key >> 5]->slot[key & 31];
}

static void __fastcall OtlFillBlkNestLookup(BLKNEST* b);

/* ===== functions ===== */

// 10bb7bf0 regs: f eax. Number the OPBLKSTART/OPBLKEND pragmas, build the BLKNEST tree and the lookup by number.
void __fastcall OtlPrepareOutlinePass(FUNC* f)
{
    SYMPOOL* pool;
    TUPLE* t;
    void* lineRec;
    struct { BLKNEST* next; BLKNEST* child; BLKNEST* lastChild; BLKNEST* parent; TUPLE* begin; TUPLE* end; int id; void* lineBegin; void* lineEnd; u32 eh; } top;
    BLKNEST* topPtr = (BLKNEST*)&top;
    BLKNEST* cur;
    int depth, n;

    OutlineTail = 0;
    OutlineList = 0;
    OutlineCount = 0;
    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        SYM* s;
        for (s = pool->slot; s < pool->bump; s++)
            if (s->kind != SK_FREE && s->kind == 4)
                SYM_SCOPE(s) = 1;       // locals start outside any block
    }
    lineRec = 0;
    if (F_LINES(f))
        lineRec = P(F_LINES(f), 0x14);
    depth = 1;
    n = 0;
    memset(&top, 0, sizeof(top));
    topPtr->id = 1;
    OutlineInlineCtrl = -1;
    cur = topPtr;
    for (t = (TUPLE*)P(((FGRAPH*)F_FG(f))->g.first, 0x1c); t; t = (TUPLE*)T_NEXT(t)) {
        if (T_KIND(t) != TK_PRAGMA)
            continue;
        if (T_OP(t) == OPBLKSTART) {
            BLKNEST* nb;
            TUPLE* p;
            void* sl;
            n++;
            W(t, 0x1c) = (u16)n;
            nb = (BLKNEST*)getmem(7, sizeof(BLKNEST));
            depth++;
            nb->id = depth;
            nb->parent = cur;
            nb->begin = t;
            nb->hasEh = cur->hasEh;
            // an EH/SEH try statement right before the block (skipping line pragmas 0x303) makes it an EH block
            for (p = (TUPLE*)T_PREV(t); p && T_OP(p) == 0x303; p = (TUPLE*)T_PREV(p))
                ;
            if (T_KIND(p) == TK_INSTR && (T_OP(p) == 0x2cf || T_OP(p) == 0x2df))
                nb->hasEh = 1;
            if (!cur->child)
                cur->child = nb;
            else
                cur->lastChild->next = nb;
            cur->lastChild = nb;
            for (sl = P(t, 0x20); sl; sl = P(sl, 0))      // the block's declared locals get the new scope
                if (P(P(sl, 4), 0x10))
                    B(P(P(sl, 4), 0x10), 0x34) = (u8)depth;
            if (lineRec) {
                if (P(t, 0x24)) {
                    P(P(t, 0x24), 0x10) = lineRec;
                    lineRec = P(t, 0x24);
                }
                nb->lineBegin = lineRec;
            }
            cur = nb;
        } else if (T_OP(t) == OPBLKEND) {
            n++;
            W(t, 0x1c) = (u16)n;
            cur->lineEnd = lineRec;
            cur->end = t;
            depth--;
            cur = cur->parent;
        } else if (T_OP(t) == OPINLINECTRL) {
            OutlineInlineCtrl = I(t, 0x20);
        }
    }
    BlkNestRoot = topPtr->child;
    BlkNestRoot->parent = 0;
    BlkNestLookup = (BLKNEST**)getmem(7, n * 4 + 4);
    BlkNestLookupLen = n + 1;
    {
        void (*fill)(BLKNEST*) = OtlFillBlkNestLookup;
        fill(BlkNestRoot);
    }
}

// 10bb7e00 regs: b eax. BlkNestLookup[number of a block's two pragmas] = the block, for the whole tree.
static void __fastcall OtlFillBlkNestLookup(BLKNEST* b)
{
    do {
        BlkNestLookup[W(b->begin, 0x1c)] = b;
        BlkNestLookup[W(b->end, 0x1c)] = b;
        if (b->child)
            OtlFillBlkNestLookup(b->child);
        b = b->next;
    } while (b);
}

// 10bb7e40 regs: f ecx. Chain the outlined functions made for f into the entry list (Eentry_list); returns BottomOpt.
int __fastcall OtlEnqueueOutlinedFuncs(FUNC* f)
{
    SSR_FUNC* e = (SSR_FUNC*)F_ENTRY(f);
    SSR_FUNC* first;

    if (OutlineCount == 0)
        return 0;
    if (BottomOpt != 0) {
        SSR_FUNC* tail = OutlineTail;
        P(tail, 0x80) = e;
        D(e, 0x50) &= ~2u;
        OutlineCount++;
        P(e, 0x84) = (char*)tail + 0x80;
        SSRF_OUTREC(e)->func = f;
        OutlineTail = e;
        SSRF_OUTREC(e)->symtab = BESymTab;
        F_FLAGS2(f) |= 0x200000;
        FgBuildNullFlowGraph(f, P(P(F_FG(f), 0), 0x1c), P(P(F_FG(f), 4), 0x20), 0);
    } else {
        char* rec = (char*)P(e, 0xc0);
        char flt = *(char*)(rec + 0x10);
        Fltused = flt;
        WvmUnsupportedCode = *(int*)(rec + 8);
        P(e, 0xc0) = 0;
    }
    first = OutlineList;
    if (Eentry_list) {
        P(OutlineTail, 0x80) = Eentry_list;
        P(Eentry_list, 0x84) = (char*)first + 0x80;
    }
    Eentry_list = first;
    P(first, 0x84) = &Eentry_list;
    OutlinedCount = OutlineCount;
    return BottomOpt;
}

// 10bb7f30 stack args. Make the SSR of an outlined copy of orig: name "<orig>$omp$<n>" (or "$<n>" form for ?-mangled
// names), a new function SSR, its COMDAT section when orig has one, the outline record, then register it.
SSR_FUNC* __fastcall OtlMakeOutlineEntry(SSR_FUNC* orig, int n)
{
    char* name;
    SSR_FUNC* e;
    char* at;
    unsigned sz;
    int len;
    SSR* section;

    static char ompstr[] = "omp";
    len = (int)strlen((char*)P(orig, 4)) + (int)strlen(ompstr) + 0x10;
    name = (char*)alloca(len);
    if (*(char*)P(orig, 4) == '?' && (at = strchr((char*)P(orig, 4), '@')) != 0) {
        int pre = (int)(at - (char*)P(orig, 4));
        strncpy_s(name, len, (char*)P(orig, 4), pre);
        sprintf_s(name + pre, len - pre, "$%s$%d%s", "omp", n, at);
    } else {
        sprintf_s(name, len, "%s$%s$%d%s", (char*)P(orig, 4), "omp", n, "");
    }
    sz = ssr_sizeof(0xe);
    if (SsrFreeList[0xe]) {
        e = (SSR_FUNC*)SsrFreeList[0xe];
        SsrFreeList[0xe] = (SSR*)P(e, 0);
        memset(e, 0, sz);
    } else {
        e = (SSR_FUNC*)getmem(4, sz);
    }
    B(e, 0x30) = 0xe;
    P(e, 8) = Module;
    if (D(Module, 0x454) & 0x80)
        P(e, 0x4c) = getmem(4, 0x1d);                   // managed-method info
    D(e, 0x37) |= 0x4000;
    B(e, 0x30) = 4;
    if (Key == 0)
        fatal(0x37);
    P(e, 0x28) = (void*)Key++;
    P(e, 4) = memcpy(getmem(4, (int)strlen(name) + 1), name, strlen(name) + 1);
    B(e, 0x32) &= 0xfc;
    D(e, 0x37) = (D(e, 0x37) & 0xfffffe67) | 0x67;
    P(e, 0x3c) = 0;
    D(e, 0x50) = 0x20;
    D(e, 0x20) = 0;
    B(e, 0x31) = B(orig, 0x31);
    D(e, 0x37) = ((D(orig, 0x37) ^ D(e, 0x37)) & 0x80000) ^ D(e, 0x37);
    if (Wvm_flag) {
        char* sig = (char*)getmem(0, 5);
        B(sig, 4) = 1;
        *(u32*)sig = 1;
        P(P(e, 0x4c), 8) = sig;
    }
    B(e, 0x8e) ^= (B(orig, 0x8e) ^ B(e, 0x8e)) & 0x20;
    D(e, 0x37) ^= (D(e, 0x37) ^ D(orig, 0x37)) & 0x100000;
    D(e, 0x20) |= D(orig, 0x20) & 0x8fa10220;
    D(e, 0x50) |= D(orig, 0x50) & 0x14808;
    if (P(orig, 0x88))
        CgAddNode(e);
    P(e, 0xc0) = getmem(4, 0x14);                       // FUNC-side record is the one in orig; this one is a stub
    B(P(e, 0xc0), 0x11) = 1;
    P(P(e, 0xc0), 8) = 0;
    if (P(orig, 0xc0) == 0) {
        OUTLINEREC* r = (OUTLINEREC*)getmem(-(BottomOpt != 0) & 4, sizeof(OUTLINEREC));
        P(orig, 0xc0) = r;
        r->isEntryPoint = FIsEntryPoint;
        r->fltused = Fltused;
        r->wvmUnsupported = WvmUnsupportedCode;
    }
    if (D(orig, 0x20) & 0x20) {                         // the original is in its own COMDAT: so is the copy
        SSR* sec = (SSR*)P(orig, 0xc);
        if (Key == 0)
            fatal(0x37);
        section = newcomdat((SSR*)P(sec, 0x57), 1, (char*)P(e, 4), "CODE", Key++, (char)B(sec, 0x4d));
        D(section, 0x43) = D(sec, 0x43);
    } else {
        section = (SSR*)P(orig, 0xc);
    }
    P(e, 0xc) = section;
    P(e, 8) = Module;
    if (!Ltcg) {
        P(e, 0) = Symtab0[D(e, 0x28) & 0x3ff];
        Symtab0[D(e, 0x28) & 0x3ff] = (SSR*)e;
    } else {
        e = (SSR_FUNC*)ModPutSsr(e);
    }
    SsrFixAaAddressed(e);
    if (B(e, 0x30) == 4)
        SsrTryAddEntryPredefinedInfo(e);
    return e;
}

// 10bb8270 regs: Ghidra shows (cur, newEntry, blk, decl). Split block blk out of cur into a new FUNC for newEntry: build
// the skeleton (two OPBLKSTART-like 0x2f3 heads, 0x2f4 and 0x2f5 markers, an optional inline-control pragma), the flow
// graph, and move debug info, symbols and flags over. Returns the new FUNC.
FUNC* __fastcall OtlMakeOutlineFunction(FUNC* cur, SSR_FUNC* newEntry, BLKNEST* blk, void* decl)
{
    FUNC* nf;
    TUPLE *head, *tail, *start, *end, *t;
    TUPLE* after;
    void* first;
    void* bstart = blk->begin;
    void* bend = blk->end;

    nf = (FUNC*)getmem(0, 0xc4);
    F_ENTRY(nf) = newEntry;
    P(nf, 0x14) = getmem(0, 0x1000);                    // the new function's symbol table
    GCCastTuples = 0;
    // inherit these flags from the original function
    D(nf, 0x1c) = D(cur, 0x1c);
    F_FLAGS(nf) ^= (F_FLAGS(nf) ^ F_FLAGS(cur)) & 8;
    F_FLAGS(nf) ^= (F_FLAGS(nf) ^ F_FLAGS(cur)) & 0x800;
    F_FLAGS2(nf) ^= (F_FLAGS2(nf) ^ F_FLAGS2(cur)) & 0x1000000;
    F_FLAGS(nf) ^= (F_FLAGS(nf) ^ F_FLAGS(cur)) & 0x10000000;
    F_FLAGS2(nf) ^= (F_FLAGS2(nf) ^ F_FLAGS2(cur)) & 0x1000;
    F_FLAGS(nf) ^= (F_FLAGS(nf) ^ F_FLAGS(cur)) & 2;
    F_FLAGS(nf) = ((F_FLAGS(cur) ^ F_FLAGS(nf)) & 4) ^ F_FLAGS(nf);

    head = TupAlloc(0x17);
    T_OP(head) = 0x2f3;
    T_LINE(head) = 0;
    tail = TupAlloc(0x17);
    T_OP(tail) = 0x2f3;
    T_LINE(tail) = 0;
    // head -> tail (two sentinels of the new list)
    first = T_NEXT(head);
    T_NEXT(head) = tail;
    T_PREV(tail) = head;
    if (first) {
        TUPLE* e = (TUPLE*)T_NEXT(tail);
        TUPLE* l = tail;
        while (e) { l = e; e = (TUPLE*)T_NEXT(e); }
        T_NEXT(l) = first;
        T_PREV(first) = l;
    }
    // unlink the block's tuples [bstart .. bend] from the old list and hang them between the sentinels
    {
        TUPLE* bs = (TUPLE*)bstart;
        TUPLE* be = (TUPLE*)bend;
        TUPLE* pb = (TUPLE*)T_PREV(bs);
        if (pb)
            T_NEXT(pb) = T_NEXT(be);
        if (T_NEXT(be))
            T_PREV(T_NEXT(be)) = pb;
        T_PREV(bs) = T_PREV(tail);
        T_PREV(tail) = be;
        T_NEXT(be) = tail;
        T_NEXT(T_PREV(bs)) = bs;
        LineOffset = T_LINE(bs);
        start = TupAlloc(0x19);
        T_LINE(start) = (u16)LineOffset;
        T_OP(start) = 0x2f4;
        P(start, 0x20) = nf;
        T_NEXT(start) = T_NEXT(head);
        T_NEXT(head) = start;
        T_PREV(start) = head;
        T_PREV(T_NEXT(start)) = start;
        LineOffset = T_LINE(be);
        end = TupAlloc(0x19);
        T_LINE(end) = (u16)LineOffset;
        T_OP(end) = 0x2f5;
        P(end, 0x20) = nf;
        T_PREV(end) = T_PREV(tail);
        T_PREV(tail) = end;
        T_NEXT(end) = tail;
        T_NEXT(T_PREV(end)) = end;
    }
    if (OutlineInlineCtrl != -1) {
        t = TupAlloc(0x17);
        I(t, 0x20) = OutlineInlineCtrl;
        T_OP(t) = OPINLINECTRL;
        T_LINE(t) = 0;
        T_NEXT(t) = T_NEXT(head);
        T_NEXT(head) = t;
        T_PREV(t) = head;
        T_PREV(T_NEXT(t)) = t;
    }
    FgBuildNullFlowGraph(nf, head, tail, 0);
    if (F_LINES(cur))
        OtlSplitDebugInfo(blk, nf);
    {
        void* tab = OtlSplitSymbolTable(cur, nf, blk, decl);
        SSRF_OUTREC(newEntry)->func = nf;
        SSRF_OUTREC(newEntry)->symtab = tab;
    }
    OtlFinalizeFuncSplit(cur, nf);
    if (blk->hasEh)
        OtlMakeVolatile((TUPLE*)P(P(F_FG(nf), 0), 0x1c), (TUPLE**)&blk->end);
    if (Wvm_flag) {
        OtlInsertProperArgumentCasts(nf);
        OtlCreateMetadataForOutlinee(nf, cur);
    }
    return nf;
}

// 10bb8510 regs: b eax, nf on the stack. Give nf its own line-record list (id 0 head, id 1 tail) and move the records
// of the block's range [lineBegin..lineEnd) from the original to it.
void __fastcall OtlSplitDebugInfo(BLKNEST* b, FUNC* nf)
{
    u16* head = (u16*)getmem(0, 0x18);
    u16* tail = (u16*)getmem(0, 0x18);
    u16* from;
    u16* to;
    BLKNEST* p;
    u16 base;

    *head = 0;
    P(head, 0x14) = tail;
    *tail = 1;
    P(tail, 0x10) = head;
    F_LINES(nf) = head;
    from = (u16*)b->lineBegin;
    to = (u16*)b->lineEnd;
    if (P(b->begin, 0x24) == 0) {
        if (from == to)
            return;
        from = (u16*)P(from, 0x14);
    }
    // blocks that end at the end record now end at the one before (it is being moved out)
    p = b->parent;
    while (p->lineEnd == to) {
        BLKNEST* nx;
        p->lineEnd = P(from, 0x10);
        if (p->lineBegin == to)
            p->lineBegin = P(from, 0x10);
        nx = p->next;
        if (!nx && !(nx = p->parent))
            break;
        p = nx;
    }
    P(P(from, 0x10), 0x14) = P(to, 0x14);
    if (P(to, 0x14))
        P(P(to, 0x14), 0x10) = P(from, 0x10);
    P(from, 0x10) = 0;
    P(to, 0x14) = 0;
    P(tail, 0x14) = from;
    base = *from;
    {
        u16 delta = base - 2;
        do {
            *from = *from - delta;
            from = (u16*)P(from, 0x14);
        } while (from);
    }
}

// 10bb85d0 regs: nf esi. Scan the outlinee's tuples (and leaves) for the things that restrict the function; if any
// found that make the original's flags wrong, clear them and scan again.
void __fastcall OtlFinalizeFuncSplit(FUNC* cur, FUNC* nf)
{
    SSR_FUNC* e = (SSR_FUNC*)F_ENTRY(cur);
    volatile u32 oldFl20 = D(e, 0x20);
    u32 oldFl50 = D(e, 0x50);
    volatile int leaves;
    volatile unsigned found;
    TUPLE* tl;

    leaves = 0;
    if ((F_FLAGS(cur) & 0x20) || (B(cur, 0xb0) & 9) || (F_FLAGS(cur) & 0xe0000000))
        leaves = 1;
    found = OtlScanTuplist(nf, cur, (TUPLE*)P(P(F_FG(nf), 0), 0x1c), oldFl50);
    if (leaves)
        found |= OtlScanFuncLeaves(nf, (TUPLE*)P(P(F_FG(nf), 0), 0x1c));
    if (found) {
        if ((D(e, 0x50) & 0x2000) && (D(e, 0x50) & 0x40)) {
            void* sym = (D(e, 0x37) & 0x400) ? get_nonimport(e) : e;
            warning(4, 0x2ca, und_namew(sym, 1));
        }
        D(e, 0x20) = oldFl20 & 0xffffeeff;
        _ReadWriteBarrier();
        D(e, 0x50) = oldFl50 & 0xfffbf8bf;
        SSRF_OUTREC(e)->fltused = 0;
        SSRF_OUTREC(e)->wvmUnsupported = 0;
        F_FLAGS(cur) &= 0x17cbecdf;
        F_FLAGS2(cur) &= 0xfffebfb6;
        OtlScanTuplist(cur, 0, (TUPLE*)P(P(F_FG(cur), 0), 0x1c), oldFl50);
        if (leaves)
            OtlScanFuncLeaves(cur, (TUPLE*)P(P(F_FG(cur), 0), 0x1c));
    }
}

// 10bb8700 regs: nf eax, cur on the stack. Managed (/clr) outlinee: build its MethodDef from the original's token.
void __fastcall OtlCreateMetadataForOutlinee(FUNC* nf, FUNC* cur)
{
    struct { void* data; u32 len; u32 kind; } sig, *psig;
    SSR_FUNC* ne;
    SSR_FUNC* oe;
    TUPLE* t;
    unsigned parent, tok, nparams;
    u32* corsig;
    char* hdr;
    char c;

    psig = (void*)getmem(7, 12);
    psig->len = 0;
    psig->kind = 0x10;
    psig->data = getmem(7, 0x10);
    for (t = (TUPLE*)T_NEXT(P(P(F_FG(nf), 0), 0x1c)); t; t = (TUPLE*)T_NEXT(t))
        if (T_KIND(t) == 0x18)
            break;
    nparams = WvmGetCorsigFromTupleList((SIGBUF*)psig, 0, P(t, 0x24));
    corsig = (u32*)getmem(7, 5);
    B(corsig, 4) = 1;
    *corsig = 1;
    oe = (SSR_FUNC*)F_ENTRY(cur);
    ne = (SSR_FUNC*)F_ENTRY(nf);
    parent = IMetaGetMethodParentToken((CILMETASCOPE*)((char*)Module + 0x2dc), D(oe, 0xa0));
    hdr = (char*)getmem(7, psig->len + 4);
    memcpy(hdr + 4, psig->data, psig->len);
    *(u32*)hdr = psig->kind;
    tok = IMetaAddNewMemberDef((CILMETASCOPE*)((char*)Module + 0x2dc), (char*)P(ne, 4), nparams, 0, (struct tagCORSIG*)corsig, (struct tagCORSIG*)hdr, 0, 0, parent);
    D(ne, 0xa0) = tok;
    D(P(ne, 0x4c), 0x10) = tok;
    if (P(oe, 0x4c) && !((c = (char)B(P(oe, 0x4c), 0x14)) & 0x80) && c <= 5) {
        B(P(ne, 0x4c), 0x14) = 3;
        IMetaAddCustomAttribute((CILMETASCOPE*)((char*)Module + 0x2dc), D(P(ne, 0x4c), 0x10),
                                (unsigned*)((char*)Module + 800), 0, L"System.Runtime.CompilerServices.SuppressMergeCheckAttribute", 0);
        return;
    }
    B(P(ne, 0x4c), 0x14) = 6;
}

// 10bb8860 regs: nf ecx. Put the cast tuples collected in GCCastTuples (WvmCastArgumentFromVoidPtr) right after the
// entry tuple's first instruction of the outlinee.
void __fastcall OtlInsertProperArgumentCasts(FUNC* nf)
{
    TUPLE* casts = GCCastTuples;
    TUPLE* t;
    TUPLE* after;
    void* rest;

    if (!casts)
        return;
    for (t = (TUPLE*)T_NEXT(P(P(F_FG(nf), 0), 0x1c)); t && T_KIND(t) != 0x18; t = (TUPLE*)T_NEXT(t))
        ;
    for (t = (TUPLE*)T_NEXT(t); t; t = (TUPLE*)T_NEXT(t))
        if (T_FLAGS(t) & 1)
            break;
    after = (TUPLE*)T_PREV(t);                          // insert before the first instruction
    rest = T_NEXT(after);
    T_NEXT(after) = casts;
    T_PREV(casts) = after;
    if (rest) {
        TUPLE* last = casts;
        for (;;) {
            TUPLE* nx = (TUPLE*)T_NEXT(last);
            if (!nx)
                break;
            last = nx;
        }
        T_NEXT(last) = rest;
        T_PREV(rest) = last;
    }
}

// 10bb88d0 regs: f ecx, target edx, t stack, flags stack. Walk a tuple list of the outlinee, accumulating what restricts
// the function into the FUNC/SSR flags (and, when target is set, moving symbols and retargeting branches into it).
// Returns whether anything was found.
unsigned __fastcall OtlScanTuplist(FUNC* f, FUNC* target, TUPLE* t, unsigned flags)
{
    SSR_FUNC* e = (SSR_FUNC*)F_ENTRY(f);
    u32 fl20 = D(e, 0x20);
    u32 fl50 = D(e, 0x50);
    u32 oldFl50 = fl50;
    unsigned found = 0;
    unsigned x;

    for (; t; t = (TUPLE*)T_NEXT(t)) {
        switch (T_OP(t)) {
        case 0x2ce:                                     // nested list, not retargeted
            OutlineScanDepth++;
            found |= OtlScanTuplist(f, 0, (TUPLE*)P(t, 0x30), flags);
            OutlineScanDepth--;
            break;
        case 0x2ef:                                     // nested list, retargeted
            OutlineScanDepth++;
            found |= OtlScanTuplist(f, target, (TUPLE*)P(t, 0x30), flags);
            OutlineScanDepth--;
            break;
        case 0x2db:
            OutlineScanDepth++;
            OtlScanTuplist(f, target, *(TUPLE**)P(t, 0x30), flags);
            F_FLAGS(f) |= 0x200000;
            OutlineScanDepth--;
            fl50 = oldFl50 | 0x400;
            if (flags & 0x100) {
                F_FLAGS(f) |= 0x40000;
                fl50 = oldFl50 | 0x500;
            }
            oldFl50 = fl50;
            found = 1;
            break;
        case 0x2df:
            F_FLAGS(f) |= 0x100000;
            fl50 = oldFl50 | 0x200;
            if (flags & 0x8000) {
                F_FLAGS(f) |= 0x8000000;
                fl50 = oldFl50 | 0x8200;
            }
            oldFl50 = fl50;
            found = 1;
            break;
        case 0x2cf:
            fl20 |= 0x1000;
            found = 1;
            break;
        case 0x2cc: {                                   // intrinsic call
            int id = W(t, 0x30);
            if (id < 0x11f) {
                if (id == 0x11e || id == 0xdb) {
                    fl20 |= 0x100;
                    F_FLAGS(f) |= 0x100;
                    found = 1;
                } else if (id == 0xd8) {
                    F_FLAGS(f) |= 0x200;
                    found = 1;
                }
            } else if (id == 0x14c) {
                fl20 |= 0x100;
                F_FLAGS(f) |= 0x100;
                found = 1;
            } else if ((unsigned)(id - 0x6c2) < 2) {
                F_FLAGS2(f) |= 0x40;
                found = 1;
            }
            if ((D(Module, 0x454) & 0x80) && (x = WvmGetUnsupportedIntrinsicFromMSIL(t)) != 0)
                SSRF_OUTREC(e)->wvmUnsupported |= x;
            break;
        }
        case 0x2f2:                                     // declaration of a label: moves to the target
            if (target) {
                void* sym = P(t, 0x24);
                void* rem;
                symmove((SSR*)sym, (SSR**)P(target, 0x14), (SSR**)P(f, 0x14));
                if (P(target, 0x24) && (rem = SsrRemoveFromSymList((SYMLIST**)((char*)P(target, 0x24) + 0xc), sym)) != 0) {
                    P(rem, 0) = P(P(f, 0x24), 0xc);
                    P(P(f, 0x24), 0xc) = rem;
                }
            }
            break;
        case OPBLKSTART:
            if (target) {
                void* l;
                for (l = P(t, 0x20); l; l = P(l, 0)) {
                    SYM* s = (SYM*)P(l, 4);
                    void* sym = P(s, 0x10);
                    void* rem;
                    symmove((SSR*)s, (SSR**)P(target, 0x14), (SSR**)P(f, 0x14));
                    if (sym && !B(sym, 0x35) && !B(sym, 0x36)) {
                        OtlCopyUnsharedSymbol((SYM*)sym, target, f, (BESYMTAB*)P(P(F_ENTRY(f), 0xc0), 4));
                        SymFree((SYM*)sym);
                    }
                    if ((D(s, 0x37) & 0x200000) && P(target, 0x24) &&
                        (rem = SsrRemoveFromSymList((SYMLIST**)((char*)P(target, 0x24) + 0xc), s)) != 0) {
                        P(rem, 0) = P(P(f, 0x24), 0xc);
                        P(P(f, 0x24), 0xc) = rem;
                    }
                }
                if (P(t, 0x24)) {
                    void* l2;
                    for (l2 = P(P(t, 0x24), 0xc); l2; l2 = P(l2, 0)) {
                        void* s2 = symtablook((SSR**)P(target, 0x14), D(l2, 4));
                        if (s2)
                            symmove((SSR*)P(l2, 4), (SSR**)P(target, 0x14), (SSR**)P(f, 0x14));
                    }
                }
            }
            break;
        case 0x2c9:                                     // switch
            if (!(B(t, 0x3c) & 1)) {
                F_FLAGS2(f) |= 0x1000;
                found = 1;
            }
            break;
        case 0x2e5:
            F_FLAGS2(f) |= 0x10000;
            found = 1;
            break;
        case 0x2c7:                                     // a label that is branched to from outside: via a new label
            if (target) {
                TUPLE* lab = TupFindPrevLabelOrInstrBB(t);
                if (!lab || T_KIND(lab) != TK_LABEL) {
                    TUPLE* nl = TupMakeLabel(newlabel());
                    TUPLE* at = (TUPLE*)P(P(P(P(F_FG(f), 4), 0x20), 0), 0);   // first tuple of the entry block
                    at = (TUPLE*)P(P(P(F_FG(f), 4), 0x20), 0x10);
                    T_PREV(nl) = T_PREV(at);
                    T_PREV(at) = nl;
                    T_NEXT(nl) = at;
                    T_NEXT(T_PREV(nl)) = nl;
                    lab = nl;
                }
                TupReplaceBranchTarget(lab, t, 0);
            }
            break;
        }
        if (T_FLAGS(t) & 1) {                           // an instruction
            if (OutlineScanDepth == 0 && (T_TY(t) & 0xf000) == 0x5000) {   // returns/uses a float
                SSRF_OUTREC(e)->fltused = 1;
                found = 1;
            }
            if ((D(Module, 0x444) & 4) && P(t, 0x2c) && (T_FLAGS(P(t, 0x2c)) & 0x80)) {
                F_FLAGS2(f) |= 0x4000;
                found = 1;
            }
        }
    }
    if (found) {
        D(e, 0x20) = fl20;
        D(e, 0x50) = oldFl50;
    }
    return found;
}

// 10bb8d80 regs: f ecx, t edx. Scan the leaves of the outlinee's instructions (and nested lists) for types that restrict it:
// floats, certain classes, and pointer-sized-above-4 parameters.
unsigned __fastcall OtlScanFuncLeaves(FUNC* f, TUPLE* t)
{
    unsigned found = 0;
    TUPLE* u = t;

    if (t) do {
        void* leaf;
        int pass;
        if (T_FLAGS(u) & 1) {
            switch (T_OP(u)) {
            case 0x2ce:
                found |= OtlScanFuncLeaves(f, (TUPLE*)P(u, 0x30));
                break;
            case 0x2db:
                found |= OtlScanFuncLeaves(f, *(TUPLE**)P(u, 0x30));
                break;
            case 0x2ef:
                found |= OtlScanFuncLeaves(f, (TUPLE*)P(u, 0x30));
                break;
            }
            leaf = P(u, 0x28);                              // dst chain first, then the src chain
            pass = 0;
            for (;;) {
                if (!leaf) {
                    if (pass++)
                        break;
                    leaf = P(u, 0x2c);
                    if (!leaf)
                        break;
                }
                if ((T_TY(leaf) >> 12) == 5) {
                    F_FLAGS(f) |= 0x20;
                    found = 1;
                    F_FLAGS2(f) |= 1;
                } else if ((T_TY(leaf) >> 12) == 0xc) {
                    F_FLAGS(f) |= 0xc0000000;
                    found = 1;
                } else if ((T_TY(leaf) >> 12) == 0xd || (T_TY(leaf) >> 12) == 0xe || (T_TY(leaf) >> 12) == 0xf) {
                    F_FLAGS2(f) |= 8;
                    found = 1;
                }
                if ((T_KIND(leaf) == 2 || T_KIND(leaf) == 3) && (B(P(leaf, 0x18), 7) & 0x10)) {
                    u8 k = B(P(leaf, 0x18), 4);
                    if ((k == 3 || k == 4 || k == 5 || k == 6) && (((__int64)1 << (u8)(B(P(leaf, 0x18), 0x2c) - 1)) > 4)) {
                        F_FLAGS(f) |= 0x20000000;
                        D(F_ENTRY(f), 0x50) |= 0x40000;
                        found = 1;
                    }
                }
                leaf = T_NEXT(leaf);
            }
        }
        u = T_NEXT(u);
    } while (u);
    return found;
}

// 10bb8ec0 regs: Ghidra shows (_, _, cur, nf, blk, decl). Split the symbol table: mark which locals each piece uses
// (SymWalkTuples over the new and the old body), then give the shared ones a pointer symbol in the outlinee and copy the
// ones used only there; finally rewrite the outlinee's leaves to the new symbols and free the ones left behind.
// Returns the outlinee's BESymTab.
void* __fastcall OtlSplitSymbolTable(FUNC* cur, FUNC* nf, BLKNEST* blk, void* decl)
{
    BESYMTAB* oldTab = BESymTab;
    BESYMTAB* newTab;
    SYMPOOL* pool;
    SYMWALKDATA wd;
    SYM* tailSym = 0;
    SYM* last;
    SBV* gone;

    SymInit();
    newTab = BESymTab;
    if (oldTab) {
        BESymTab = oldTab;
    } else {
        SymInit();
        BESymTab = newTab;
        oldTab = newTab;
    }
    // clear the marks of every symbol of the original
    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        SYM* s;
        for (s = pool->slot; s < pool->bump; s++) {
            if (s->kind != SK_FREE) {
                SYM_SHARED(s) = (s->kind == 5);
                SYM_USED_NEW(s) = 0;
                SYM_USED_OLD(s) = 0;
                SYM_FL38(s) = 0;
                P(s, 0x3c) = 0;
            }
        }
    }
    if (P(cur, 0x5c))
        SYM_SHARED((SYM*)P(P(cur, 0x5c), 0x10)) = 1;
    // pass 1: the outlined part (nf's tuples) marks what it uses
    memset(&wd, 0, sizeof(wd));
    SymWalkTuples((TUPLE*)P(P(F_FG(nf), 0), 0x1c), OtlSplitSymtabCallbackNew, &wd);
    if (PogoFlag && PogoLocalStorage) {
        memset(&wd, 0, sizeof(wd));
        wd.sym = &PogoLocalStorage;
        OtlSplitSymtabCallbackNew(&wd);
    }
    // pass 2: the remainder of the original marks what it keeps using
    memset(&wd, 0, sizeof(wd));
    SymWalkTuples((TUPLE*)P(P(F_FG(cur), 0), 0x1c), OtlSplitSymtabCallbackOld, &wd);
    if (PogoFlag && PogoLocalStorage) {
        memset(&wd, 0, sizeof(wd));
        wd.sym = &PogoLocalStorage;
        if (PogoLocalStorage->kind != 1)
            SYM_SHARED(PogoLocalStorage->base) = 1;
    }
    last = 0;
    for (last = (SYM*)decl ? *(SYM**)((char*)decl + 0x28) : 0; last && *(SYM**)last; last = *(SYM**)last)
        tailSym = last;
    gone = SbvCreateInl(7);
    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        SYM* s;
        for (s = pool->slot; s < pool->bump; s++) {
            if (s->kind == SK_FREE || s->base != s || !SYM_USED_NEW(s))
                continue;
            if ((s->kind == 3 || s->kind == 4 || s->kind == 5 || s->kind == 6) &&
                (SYM_SHARED(s) || (s->kind == 4 && (int)B(s, 0x34) < blk->id))) {
                OtlSplitSharedSymbol(s, nf, newTab, decl, tailSym ? &tailSym : 0);
            } else {
                OtlCopyUnsharedSymbol(s, cur, nf, newTab);
                if (!SYM_SHARED(s))
                    SbvSetBitInl(s->key, gone);         // the original no longer needs it
            }
        }
    }
    // pass 3: rewrite the outlinee's leaves to the new symbols
    memset(&wd, 0, sizeof(wd));
    BESymTab = newTab;
    SymWalkTuples((TUPLE*)P(P(F_FG(nf), 0), 0x1c), OtlSplitSymtabCallbackRewrite, &wd);
    if (PogoFlag && PogoLocalStorage) {
        memset(&wd, 0, sizeof(wd));
        wd.sym = &PogoLocalStorage;
        OtlSplitSymtabCallbackRewrite(&wd);
    }
    BESymTab = oldTab;
    {
        SBVITER it;
        unsigned k;
        for (k = OtlSbvNextEx(gone, &it); k != (unsigned)-1; k = OtlSbvNextEx(gone, &it))
            SymFree(OtlSymKeyToSym(k));
    }
    SbvFreeInl(gone);
    return newTab;
}

// 10bb9300 regs: d ecx. First pass: a symbol seen in the outlined part is marked used-new; a leaf that is a pointer
// and not the tuple of the args intrinsic 0x6f9 also gets FL38 (its address escapes).
__declspec(noinline) void __fastcall OtlSplitSymtabCallbackNew(SYMWALKDATA* d)
{
    SYM* s = *d->sym;
    if (s->kind != 1) {
        SYM* b = s->base;
        SYM_USED_NEW(b) = 1;
        if (d->isDst) {
            SYM_USED_OLD(b) = 1;
            return;
        }
        if (d->leaf && T_KIND(d->leaf) == 3) {
            TUPLE* u;
            SYM_USED_OLD(b) = 1;
            if (T_OP(d->instr) != 0x28a ||
                ((u = TupFindUseSym(d->instr, (TUPLE*)P(P(d->instr, 0x2c), 0x18), 0)), T_KIND(u) != 0x13 || W(u, 0x30) != 0x6f9))
                SYM_FL38(b) = 1;
        }
    }
}

// 10bb9360 regs: d ecx. Second pass over the remainder: a symbol seen is used-old; the address of a local is also noted.
__declspec(noinline) void __fastcall OtlSplitSymtabCallbackOld(SYMWALKDATA* d)
{
    SYM* s = *d->sym;
    if (s->kind != 1) {
        SYM* b = s->base;
        SYM_SHARED(b) = 1;
        if (d->leaf && T_KIND(d->leaf) == 3) {
            SYM_FL38(b) = 1;
            SYM_USED_OLD(b) = 1;
        }
    }
}

// 10bb9390 regs: Ghidra shows (_, _, s, nf, newTab, call, tail). A symbol that both the outlined part and the remainder
// use is passed to the outlinee: make its parameter (a by-value one when the remainder never touches it, else a
// pointer), the matching local of the original, and append the argument to the call tuple's argument list. tail is the
// last tuple of that list (or 0 when it is empty).
void __fastcall OtlSplitSharedSymbol(SYM* s, FUNC* nf, void* newTab, TUPLE* call, TUPLE** tail)
{
    SSR* ssr = s->ssr;
    int wvmPtr = Wvm_flag ? ((B(s, 6) >> 6) & 1) : 0;
    int needPtr;
    unsigned size, algn;
    int cls;
    SSR *pssr, *pssr2;
    SYM *p1, *p2, *m, *tmp;
    TUPLE *entry, *ta, *tb, *tc, *arg, *u;
    BESYMTAB* save;
    char* nm;
    u16 ty;
    char lg;

    SYM_SHARED(s) = 1;
    // not read in the remainder and a plain scalar: it can be passed by value
    if (!SYM_USED_OLD(s) && ssr && !P(P(s, 8), 0xc) && (s->ty >> 12) != 6 && (s->ty >> 12) != 7 && !wvmPtr &&
        s->size == (int)(TyPtrType & 0xfff)) {
        needPtr = 0;
    } else {
        needPtr = 1;
    }
    SYM_USED_OLD(s) = (u8)needPtr;
    for (m = (SYM*)s->equivNext; m; m = m->equivNext) {
        SYM_SHARED(m) = SYM_SHARED(s);
        SYM_USED_NEW(m) = SYM_USED_NEW(s);
        SYM_USED_OLD(m) = SYM_USED_OLD(s);
    }
    if (needPtr) {
        algn = 3;
        size = TyPtrType & 0xfff;
        cls = 0;
    } else {
        algn = ssr ? (D(ssr, 0x37) & 0x1f) : 3;
        size = ssr ? D(ssr, 0x1c) : 0;
        cls = (ssr && (B(ssr, 0x3b) & 0x10)) ? (int)(((D(ssr, 0x37) >> 0x19) & 0xf) + 1) : 0;
    }
    if (!wvmPtr) {
        pssr = (SSR*)newnametabwithname(0, (SSR**)P(nf, 0x14), algn, size, 3, 0, 4, 0x100, (unsigned char)cls);
        pssr2 = pssr;
    } else {
        pssr = (SSR*)newnametabwithname(0, (SSR**)P(nf, 0x14), algn, size, 1, 0, 4, 0x100, (unsigned char)cls);
        pssr2 = (SSR*)newnametabwithname(0, (SSR**)P(nf, 0x14), algn, size, 3, 0, 4, 0x100, (unsigned char)cls);
        B(pssr, 0x31) = 0;
    }
    B(pssr2, 0x31) = 0;
    if (ssr && P(ssr, 4)) {
        char* src = (char*)P(ssr, 4);
        size_t n = strlen(src) + 1;
        nm = (char*)getmem(0, n);
        memcpy(nm, src, n);
    } else {
        nm = 0;
    }
    P(pssr, 4) = nm;
    if (needPtr && B(s, 0x38) == 0 && !wvmPtr)
        D(pssr, 0x37) |= 0x2000;
    if (ssr && P(ssr, 0x2c)) {
        if (needPtr) {
            if (RefTIHashTable) {
                int found;
                unsigned long ti = get_hashtab(RefTIHashTable, D(ssr, 0x2c), &found);
                if (found)
                    D(pssr, 0x2c) = ti;
            }
        } else {
            P(pssr, 0x2c) = P(ssr, 0x2c);
        }
    }
    save = BESymTab;
    if (!newTab)
        SymInit();
    else
        BESymTab = (BESYMTAB*)newTab;
    p1 = SymMakeUserVar(pssr);
    p2 = SymMakeUserVar(pssr2);
    BESymTab = save;
    if (F_LINES(nf)) {                                  // declare the parameter in the outlinee's outermost scope
        u8 f32 = B(pssr, 0x32);
        void** head = (void**)((char*)P(F_LINES(nf), 0x14) + 0xc);
        if (!(f32 & 8)) {
            void** cell;
            B(pssr, 0x32) = (u8)((((FromInlining == 0) << 3) ^ f32) & 8 ^ f32);
            cell = (void**)getmem(0, 8);
            cell[1] = pssr;
            cell[0] = *head;
            *head = cell;
        }
    }
    if (ssr && (D(ssr, 0x37) & 0x100000))
        D(pssr, 0x37) |= 0x100000;
    for (m = s; m; m = m->equivNext)
        P(m, 0x3c) = p1;
    W(F_ENTRY(nf), 0x56)++;                             // one more parameter
    for (entry = (TUPLE*)T_NEXT(P(P(F_FG(nf), 0), 0x1c)); entry && T_KIND(entry) != 0x18; entry = (TUPLE*)T_NEXT(entry))
        ;
    if (Wvm_flag && wvmPtr) {
        LineNumber = 0;
        LineOffset = 0;
        WvmCastArgumentFromVoidPtr(0, pssr, p1, p2);
        p1 = p2;
    }
    // the parameter as a leaf on the entry tuple's list
    ta = TupAlloc(TK_SYM);
    T_KIND(ta) = 2;
    T_OP(ta) = SymExtractOpcode[p1->kind];
    T_TY(ta) = (u16)p1->ty;
    P(ta, 0x18) = p1;
    T_NEXT(ta) = P(entry, 0x24);
    P(entry, 0x24) = ta;
    B(ta, 0x14) |= 0x10;
    LineOffset = W(call, 0x14);
    if (Wvm_flag) {                                     // the managed signature of the new parameter
        void* sig = WvmGetCorsigFromSymbol(s, (unsigned char)needPtr);
        if (!sig) {
            int* p = (int*)getmem(0, 5);
            int len = WvmWriteCEEType((unsigned char*)(p + 1), 0, (unsigned short)s->ty);
            *p = len;
            sig = p;
            if (needPtr) {
                int* q = (int*)getmem(0, len + 5);
                char* skip;
                int k, n;
                *q = *p + 1;
                skip = (char*)WvmCorsigSkipCMod((CORSIG*)p);
                k = (int)(skip - (char*)p);
                n = k - 4;
                *((char*)q + k) = 0xf;
                if (n > 0)
                    memcpy(q + 1, p + 1, n);
                memcpy((char*)q + k + 1, skip, *p - n);
                sig = q;
            }
        }
        D(pssr, 0x20) |= 0x2000000;
        P(pssr, 0x4f) = sig;
    }
    // the argument as the call sees it: the address of the local (pointer) or the local itself
    if (needPtr) {
        tb = TupAlloc(TK_SYM);
        T_KIND(tb) = 3;
        T_OP(tb) = OPLOCAL;
        T_TY(tb) = (u16)TyPtrType;
        P(tb, 0x18) = s;
    } else {
        tb = TupAlloc(TK_SYM);
        T_KIND(tb) = 2;
        T_OP(tb) = SymExtractOpcode[s->kind];
        T_TY(tb) = (u16)s->ty;
        P(tb, 0x18) = s;
    }
    ty = T_TY(tb);
    tmp = SymAlloc(3);                                  // the temporary holding it
    tmp->ty = ty;
    tmp->size = ty & 0xfff;
    tmp->kind = 3;
    tmp->base = tmp;
    if ((ty & 0xfff) == 0) {
        unsigned v = 4;
        lg = 0;
        do { v >>= 1; lg++; } while (v);
        lg = (char)(lg + 1);
    } else {
        unsigned v = (ty & 0xfff) * 2 - 1;
        lg = 0;
        while (v >>= 1)
            lg++;
        lg++;
    }
    if (((ty >> 12) == 6 || (ty >> 12) == 7) && ((__int64)(ty & 0xfff) << 3) > 8) {
        unsigned v = 4;
        lg = 0;
        do { v >>= 1; lg++; } while (v);
        lg = (char)(lg + 1);
    }
    B(tmp, 0x2c) = (u8)lg;
    tc = TupAlloc(TK_REG);
    T_OP(tc) = OPREG;
    T_TY(tc) = ty;
    P(tc, 0x18) = tmp;
    P(tc, 0x1c) = tmp;
    arg = TupMakeUnary(OPASSIGN, ty, tc, tb, 0, 0);
    P(P(tc, 0x18), 0x14) = arg;                         // the temporary's definition
    if (needPtr)
        B(P(P(P(arg, 0x2c), 0x18), 0), 7) |= 0x20;
    u = (TUPLE*)P(arg, 0x2c);
    if (!tail) {
        if ((1 << (T_KIND(u) & 0x1f)) & 0x1ffe) {
            if (B(u, 0x14) & 0x10)
                u = TupCopy(u);
            B(u, 0x14) |= 0x10;
        }
        T_NEXT(u) = P(call, 0x28);
        P(call, 0x28) = u;
        B(P(P(P(arg, 0x2c), 0x18), 0), 0x35) = 1;
        return;
    }
    if ((1 << (T_KIND(u) & 0x1f)) & 0x1ffe) {
        if (B(u, 0x14) & 0x10)
            u = TupCopy(u);
        B(u, 0x14) |= 0x10;
    }
    T_NEXT(u) = *tail;
    *tail = u;
    {
        unsigned bit = 1u << (T_KIND(u) & 0x1f);
        if ((bit & 0x1ffe) && (bit & 0x60) && !(B(u, 0x15) & 0x20)) {
            if (P(u, 0x2c)) {
                B(P(u, 0x2c), 0x14) &= 0xef;
                TupAppendMemRefReg(u, (TUPLE*)P(u, 0x2c));
            }
            if (P(u, 0x30)) {
                B(P(u, 0x30), 0x14) &= 0xef;
                TupAppendMemRefReg(u, (TUPLE*)P(u, 0x30));
            }
        }
    }
    B(P(P(P(arg, 0x2c), 0x18), 0), 0x35) = 1;
}

// 10bb9b00 regs: Ghidra shows (s, _, _, _, target). A local used only by the outlinee: copy it (and its equivalence
// chain) to the outlinee's symbol table; with the module flag 0x400000, bring the initializer's globals along too.
void __fastcall OtlCopyUnsharedSymbol(SYM* s, FUNC* from, FUNC* to, BESYMTAB* tab)
{
    SYM* m;
    SYM* copy;
    SSR* ssr;

    for (m = (SYM*)s->equivNext; m; m = m->equivNext) {
        SYM_SHARED(m) = SYM_SHARED(s);
        SYM_USED_NEW(m) = SYM_USED_NEW(s);
        SYM_USED_OLD(m) = SYM_USED_OLD(s);
    }
    copy = SymCopyToSymtab(s, tab);
    ssr = s->ssr;
    if ((D(Module, 0x44c) & 0x400000) && ssr) {
        if (!(D(ssr, 0x20) & 0x400)) {
            if ((char)D(ssr, 0x20) < 0) {               // has an initializer: its referenced statics come along
                void* it = find_initil(D(ssr, 0x28), (MODULE*)P(ssr, 8));
                for (it = P(it, 4); it; it = P(it, 4)) {
                    void* a = P(ssr, 8);
                    void* b = P(it, 8);
                    void* g = symlookglobal((unsigned long)b, (MODULE*)a);
                    if (!g) {
                        if (Ltcg && !(b && (!Entry || P(Entry, 8) == a)))
                            continue;
                        g = symlooklocal((unsigned long)b, 0, (MODULE*)a);
                    }
                    if (g && (D(g, 0x20) & 0x400)) {
                        if (!symlookglobal(D(g, 0x28), (MODULE*)P(g, 8))) {
                            void** to14 = (void**)P(to, 0x14);
                            unsigned bkt = D(g, 0x28) & 0x3ff;
                            void* d = dupsym((SSR*)g, 0);
                            P(d, 0) = to14[bkt];
                            to14[bkt] = d;
                        }
                    }
                }
            }
        } else if (!symlookglobal(D(ssr, 0x28), (MODULE*)P(ssr, 8))) {
            symmove(ssr, (SSR**)P(from, 0x14), (SSR**)P(to, 0x14));
        }
    }
    m = s;
    do {
        P(m, 0x3c) = copy;
        m = m->equivNext;
        copy = copy->equivNext;
    } while (m);
}

// 10bb9c60 regs: d ecx. Third pass over the outlinee: a leaf on a split symbol is replaced by one on its counterpart; a
// shared one that went by pointer becomes an indirection (through a copy when the old leaf was a volatile base).
__declspec(noinline) void __fastcall OtlSplitSymtabCallbackRewrite(SYMWALKDATA* d)
{
    SYM* s = *d->sym;
    SYM* repl;
    TUPLE* nl;
    TY ty;
    unsigned cls;

    repl = (SYM*)P(s, 0x3c);
    if (s->kind == 1 || !repl)
        return;
    if (SYM_SHARED(s) && (s->kind == 3 || s->kind == 4 || s->kind == 5 || s->kind == 6) && SYM_USED_OLD(s)) {
        ty = T_TY(d->leaf);
        if (T_KIND(d->leaf) == 3) {
            if ((unsigned)(ty & 0xfff) != (unsigned)repl->size)
                repl = SymMakeEquiv(repl, ty, ty & 0xfff, 0);
            nl = TupMakeSym(OPLOCAL, ty, repl);
        } else {
            nl = TupMakeSymSimple(repl);
        }
        if (s->offset)
            nl = TupMakeTmpBinary(OPADD, T_TY(nl), nl, TupMakeIntConst(T_TY(nl), s->offset), TupInsertBefore, d->instr);
        if (T_KIND(d->leaf) != 3) {
            unsigned pas;
            if (!(B(d->leaf, 9) & 0x80) && (ty >> 12) != 3 && (ty >> 12) != 4)
                pas = ((ty >> 12) != 5) - 1 & 2;
            else
                pas = 1;
            nl = TupMakeIndir(OPBASED, ty, 0, 0, nl, 0, pas, (u8)B(s, 0x2c));
            if (B(d->leaf, 0x14) & 0x20)
                nl = (TUPLE*)P(TupMakeTmpUnary(OPASSIGN, ty, nl, TupInsertBefore, d->instr), 0x2c);
        }
        if (d->isDst)
            TupReplaceDst(d->instr, d->leaf, nl);
        else
            TupReplaceSrc(d->instr, d->leaf, nl);
        return;
    }
    *d->sym = repl;
}

// 10bb9dd0 regs: none. The reverse of the split on the way back: reinstate the outlined function recorded on Entry as
// the current function (symbols, flags) and return it.
FUNC* __fastcall OtlRetrieveOutlinedProc(SSR* s)
{
    SSR_FUNC* e = Entry;
    OUTLINEREC* r;

    OutlinedCount--;
    BESymTab = (BESYMTAB*)SSRF_OUTREC(e)->symtab;
    SymReset();
    r = SSRF_OUTREC(e);
    CurFunc = (FUNC*)r->func;
    Symtab = (SSR**)F_SYMTAB(CurFunc);
    FIsEntryPoint = r->isEntryPoint;
    WvmUnsupportedCode = r->wvmUnsupported;
    Fltused = r->fltused;
    walk_syms_with_context(WALK_EACH, 1, OtlReallocLocals);
    return CurFunc;
}

// 10bb9e40 regs: s ecx. A local that the split turned into a plain frame variable gets its stack slot allocated again.
void __fastcall OtlReallocLocals(SYM* s)
{
    if (B(s, 0x30) == 1 && (D(s, 0x37) & 0x1c000) == 0x4000) {
        D(s, 0x20) &= 0xfffff7ff;
        datalloc(s);
    }
}

// 10bb9e70 regs: t eax, the block's end tuple on the stack. Mark every memory operand in the tuples up to the end of the
// block volatile, so an EH block's variables stay in memory.
void __fastcall OtlMakeVolatile(TUPLE* t, TUPLE** end)
{
    TUPLE* cur = t;
    while (cur != *end) {
        if (T_FLAGS(cur) & 1) {
            TUPLE* l;
            for (l = (TUPLE*)P(cur, 0x2c); l; l = (TUPLE*)T_NEXT(l)) {
                if (!((1 << T_KIND(l)) & 6) || B(P(l, 0x18), 4) != 3) {
                    B(l, 0x14) |= 0x40;
                    TupVolatilize(cur, 1);
                }
            }
        }
        cur = (TUPLE*)T_NEXT(cur);
    }
}
