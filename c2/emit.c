// c2.dll emit.obj (F:\SP\vctools\compiler\utc\src\P2\emit.cpp): COFF object-file driver of the back end: the emit
// list of symbols still to be written, object comments, FPO records, initializer emission, segment creation
// (newseg/newcomdat and the predefined .text/.data/.bss/$$SYMBOLS/$$TYPES/.tls segments) and obj_start, which
// installs the COFF writer entry points (or the no-op stubs when no object file is written).
// First draft: see emit.md. Field accesses use byte offsets (SSR +0x4d segment type, +0x43 alignment ...) because
// il.h only names the common SSR prefix.
// modules.h declares newseg with two dummy leading args; the real c2 newseg takes 4 (__fastcall -> @newseg@16).
// Rename the header declaration only, so this module can define/call the true 4-arg signature.
#define newseg emit_hdr_newseg
#define add_sect_completer emit_hdr_add_sect_completer
#define GetSegmentAlign emit_hdr_GetSegmentAlign
#include "c2.h"
#undef newseg
#undef add_sect_completer
#undef GetSegmentAlign

#define ICE_FILE C2_SRCDIR L"emit.c"

#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

// raw field access (offset in bytes) on SSR / MODULE records
#define F8(p, o)    (*(unsigned char*)((char*)(p) + (o)))
#define F32(p, o)   (*(unsigned*)((char*)(p) + (o)))
#define FPTR(p, o)  (*(void**)((char*)(p) + (o)))
#define I32(p, o)   (*(int*)((char*)(p) + (o)))

// the zero pad bytes the debug section writers append (dbg.obj's 0x10cf7c00)
static const unsigned char EmitPad[8];

// the three byte LTCG comment prefix (0x10cf798c)
static const char LtcgPrefix[3];

// the comment list (0x10d0d6c0 Comment_list), COMMENT as types.h has it
#define EmitAppend(a, b)                                                         \
    do {                                                                         \
        struct COMMENT** pp_ = &Comment_list;                                    \
        struct COMMENT* c_;                                                      \
        for (c_ = Comment_list; c_; c_ = c_->next)                               \
            pp_ = &c_->next;                                                     \
        c_ = (struct COMMENT*)getmem(0, 0xc);                                    \
        *pp_ = c_;                                                               \
        (*pp_)->type = (a);                                                      \
        (*pp_)->text = (char*)(b);                                               \
    } while (0)

     
  

/* ---- no-op writer stubs (obj_start installs them when no object file is written) ---- */

// 10c08070
void __fastcall enop_v(void) {}
void __fastcall enop_func(FUNC* f) {}
void __fastcall enop_pc_ui(const char* s, unsigned n) {}
void __fastcall enop_pcomment(struct COMMENT* c) {}
void __fastcall enop_psym(SSR* s) {}
void __fastcall enop_psym_pc_i_l(SSR* s, int i) {}
void __fastcall enop_ul_psym(unsigned long u, SSR* s) {}
void __fastcall WvmMdModuleEnd(void) {}

// 10c08080
void __fastcall enop_ul_psym_bool(unsigned long u, SSR* s, unsigned char b) {}
void __fastcall enop_ul_psym_psym(unsigned long u, SSR* s, SSR* t) {}
void __fastcall enop_ul_psym_us(unsigned long u, SSR* s, unsigned short w) {}

// 10c08090
long __fastcall enop_pinitil_psym_psym_i(void* init, SSR* a, SSR* b, int i) { return 0; }

// 10c080a0
void __fastcall enop_psym_psym_i_u(SSR* a, SSR* b, int i, unsigned u) {}

// 10c080b0 regs: none. The default library names (/DEFAULTLIB comments, type 4) for the module's CRT choice.
char* __fastcall add_default_libs(void)
{
    char* lib;

    lib = default_lib();
    if (lib != 0)
        add_comment(4, lib);
    if (AnsiFlg == 0)
        add_comment(4, "OLDNAMES");
    if ((char)F32(ModulePtr, 0x454) < 0 && FWvmSafeFlag == 0) {
        if (F32(ModulePtr, 0x454) & 0x40) {
            lib = (LibTd == 0 && LibDd == 0 && LibLd == 0) ? "MSVCURT" : "MSVCURTD";
        } else if (LibDd != 0) {
            lib = "MSVCMRTD";
        } else if (LibD != 0) {
            lib = "MSVCMRT";
        } else {
            lib = 0;
        }
        if (lib)
            add_comment(4, lib);
    }
    if (HaveOpenMP != 0)
        add_comment(4, (LibTd != 0 || LibDd != 0 || LibLd != 0) ? "VCOMPD" : "VCOMP");
    if (FWvmSafeFlag == 0 && (F32(ModulePtr, 0x454) & 0x80))
        add_comment(4, "MSCOREE");
    return 0;
}

// 10c081a0 regs: none.
void __fastcall obj_add_comments(void)
{
    struct COMMENT* c;
    struct COMMENT** pp;

    if ((F32(ModulePtr, 0x44c) & 0x40000) && CilToObjPass == 0)
        add_default_libs();
    if (EnC_build != 0 || EnC_rebuild != 0) {
        pp = &Comment_list;
        for (c = Comment_list; c; c = c->next)
            pp = &c->next;
        *pp = (struct COMMENT*)getmem(0, 0xc);
        (*pp)->type = 10;
        (*pp)->text = "/EDITAND" "CONTINUE";
    }
    if (DoFastCapProbes != 0 || DoCallCapProbes != 0 || DoCapProbes != 0) {
        pp = &Comment_list;
        for (c = Comment_list; c; c = c->next)
            pp = &c->next;
        *pp = (struct COMMENT*)getmem(0, 0xc);
        (*pp)->type = 10;
        (*pp)->text = "/INCREMENTAL:NO";
    }
}

// 10c08260 regs: none. Finish the object file: write the symbols, close metadata and the debug info.
void __fastcall obj_end(void)
{
    MODULE* saved;

    SsrEmitDelayedInit();
    obj_symbols();
    if (CilToObjPass == 0) {
        for (ModulePtr = ModListHead; ModulePtr != 0; ModulePtr = *(void**)ModulePtr) {
            Modulename = (u16*)FPTR(ModulePtr, 4);
            if (F8(ModulePtr, 0x454) & 0x80)
                CoffCloseMetaData();
        }
    }
    if (CilToObjPass == 0)
        pdb_end();
    pob_end();
    saved = ModulePtr;
    for (ModulePtr = ModListHead; ModulePtr != 0; ModulePtr = *(void**)ModulePtr) {
        Modulename = (u16*)FPTR(ModulePtr, 4);
        FPTR(ModulePtr, 0x18) = 0;
        FPTR(ModulePtr, 0x1c) = 0;
    }
    ModulePtr = saved;
    if (EnC_rebuild != 0)
        OCRelease(EncFile);
}

// 10c08320 regs: sym stack, atEnd stack. Queue sym on its module's emit list (head or tail); initialised data goes to
// the initializer list as well.
void __fastcall to_be_emitted_aux(SSR* sym, int atEnd)
{
    MODULE* m;
    void** node;

    if (NoCodeGenPass != 0)
        return;
    if (F8(sym, 0x32) & 5)
        return;
    if (F8(sym, 0x30) == 1 && (F32(sym, 0x20) & 0x4000) && !(F32(sym, 0x20) & 0x800)) {
        F8(sym, 0x32) |= 4;
        initializers_available(sym);
        F8(sym, 0x32) &= 0xfb;
        return;
    }
    F8(sym, 0x32) |= 4;
    node = (void**)getmem(0, 8);
    node[1] = sym;
    m = (MODULE*)FPTR(sym, 8);
    if (m == 0)
        m = ModulePtr;
    if (atEnd != 0) {
        if (FPTR(m, 0x18) == 0)
            FPTR(m, 0x1c) = node;
        node[0] = FPTR(m, 0x18);
        FPTR(m, 0x18) = node;
    } else {
        node[0] = 0;
        if (FPTR(m, 0x1c) != 0)
            *(void**)FPTR(m, 0x1c) = node;
        if (FPTR(m, 0x18) == 0)
            FPTR(m, 0x18) = node;
        FPTR(m, 0x1c) = node;
    }
    if (F8(sym, 0x30) == 1 && (F32(sym, 0x20) & 0x480)) {
        if (FPTR(sym, 0x33) == 0)
            FPTR(sym, 0x33) = find_initil(F32(sym, 0x28), m);
        InitAddToEmitList((INITIL*)FPTR(sym, 0x33), m);
    }
}

// 10c083f0 regs: sym ecx. Queues the symbol at the tail of its module's emit list (8-byte aligned frame).
// 10c083f0 regs: sym ecx. Queues the symbol at the tail of its module's emit list (8-byte aligned frame).
__declspec(noinline) void __fastcall to_be_emitted(SSR* sym)
{
    to_be_emitted_aux(sym, 1);
}

// 10c08410 regs: none. Write every module's emit list.
void __fastcall obj_symbols(void)
{
    MODULE* saved = ModulePtr;
    void** n;

    for (ModulePtr = ModListHead; ModulePtr; ModulePtr = *(MODULE**)ModulePtr) {
        Modulename = (u16*)FPTR(ModulePtr, 4);
        for (n = (void**)FPTR(ModulePtr, 0x18); n; n = (void**)*n)
            pob_outputsymbol(n[1]);
        if (F8(ModulePtr, 0x44c) & 1)
            ((void (__fastcall*)(void))FPTR(LiFuncTable, 8))();   // original's ModuleEnd slot is at +8 (header says +4)
    }
    ModulePtr = saved;
}

// 10c08480 regs: none. Drop every module's emit list and clear the "queued" flag of its symbols.
void __fastcall EmitClearEmitList(void)
{
    MODULE* saved = ModulePtr;
    void** n;

    for (ModulePtr = ModListHead; ModulePtr != 0; ModulePtr = *(MODULE**)ModulePtr) {
        Modulename = (char*)FPTR(ModulePtr, 4);
        for (n = (void**)FPTR(ModulePtr, 0x18); n; n = (void**)*n)
            F8(n[1], 0x32) &= 0xfb;
        FPTR(ModulePtr, 0x18) = 0;
        FPTR(ModulePtr, 0x1c) = 0;
    }
    ModulePtr = saved;
}

// 10c084e0 regs: none. Empty the lists without touching the symbols.
__declspec(noinline) void __fastcall EmitResetEmitLists(void)
{
    MODULE* saved = ModulePtr;

    for (ModulePtr = ModListHead; ModulePtr != 0; ModulePtr = *(MODULE**)ModulePtr) {
        Modulename = (char*)FPTR(ModulePtr, 4);
        FPTR(ModulePtr, 0x18) = 0;
        FPTR(ModulePtr, 0x1c) = 0;
    }
    ModulePtr = saved;
}

// 10c08510 regs: sym ecx. No object is written: only tag the symbol as "emitted".
void __fastcall ob_nopsymbol(SSR* sym)
{
    unsigned char cls = sym->cls;

    if (cls == 1 || cls == 4)
        sym->fl32 |= 1;
}

// 10c08520 regs: init stack. Write one initializer record list (an `initil`): a chain of {kind, next, key/size, ...}
// items into the data symbol's segment, using the COFF writer's initrec callback.
void __fastcall obj_initializer(int* init)
{
    MODULE* m = ModulePtr;
    SSR* sym;
    SSR* seg;
    int isBss = 0;
    unsigned oldPos;
    int* it;
    int kind;

    sym = (SSR*)init[5];
    if (sym == 0) {
        // inlined symlook: the original's cross-module LTCG folded this
        unsigned key = (unsigned)init[4];
        sym = symlookglobal(key, m);
        if (sym == 0 && (Ltcg == 0 || (key != 0 && (Entry == 0 || FPTR(Entry, 8) == m))))
            sym = symlooklocal(key, 0, m);
    }
    if (sym && (F8(sym, 0x30) == 4 || F8(sym, 0x30) == 1) && (F32(sym, 0x37) & 0x400))
        sym = get_nonimport(sym);

    kind = init[0];
    if (kind == 0) {
        seg = (SSR*)sym->seg;
    } else if (kind == 10) {
        seg = *(SSR**)((char*)m + 0x2d4);
    } else if (kind == 0x15) {
        isBss = 1;
        seg = (SSR*)sym->seg;
    } else {
        Nerrors++;
        fatal(1, ICE_FILE, 0x237);
    }
    oldPos = seg ? F32(seg, 0x18) : 0;
    ImpFixupTable = 0;
    for (it = init;; it = (int*)it[1]) {
        if (it[0] == 0 || it[0] == 0x15) {
            if (seg)
                F32(seg, 0x18) = it[3] + F32(sym, 0x18);
        } else if (it[0] != 10) {
            if (sym && sym->module)
                ModulePtr = sym->module;
            if (seg) {
                if (isBss == 0 && EmitWvmCompressInitRelocs((int**)&it, 0, (int**)&it, sym, seg) != 0) {
                    // the run was written as one compressed relocation: no initrec
                } else {
                    F32(seg, 0x18) += pob_initrec(seg, isBss);
                }
            }
            ModulePtr = m;
        }
        if (it[1] == 0)
            break;
    }
    if (seg && F8(seg, 0x4d) != 0x14)
        F32(seg, 0x18) = oldPos;
    init[6] |= 1;
}

// 10c08690 regs: clear stack. Send every queued comment to the writer.
void __fastcall obj_comments(int clear)
{
    struct COMMENT* c;
    for (c = Comment_list; c; c = c->next)
        pob_comment(c);
    if (clear)
        Comment_list = 0;
}

// 10c086d0 regs: clear stack. The LTCG comments go through coff_ltcg_comment after a three byte prefix.
NOINL
void __fastcall obj_ltcg_comments(int clear)
{
    void (__fastcall *saved)(COMMENT*) = pob_comment;
    int n;
    const char* p;

    pob_comment = coff_ltcg_comment;
    n = 3;
    p = LtcgPrefix;
    if (DirectivesWrite != 0) {
        while (n-- != 0) {
            LtcgCommentBuf[LtcgCommentLen++] = (unsigned char)*p++;
        }
    } else {
        LtcgCommentLen += 3;
    }
    obj_comments(clear);
    pob_comment = saved;
}
INL

// 10c08750 regs: type stack, text stack. Append a comment record to the tail of the list.
__declspec(noinline) void __fastcall add_comment(int type, const char* text)
{
    EmitAppend(type, text);
}

// 10c08790 regs: f eax (FPO frame description), hasEbp ebx, stk stack. The .debug$F FPO record of one function.
void __fastcall obj_fpo_dbg_table(FPOREC* f, int hasEbp, int stk)
{
    int hasEh;
    unsigned char saved;

    if (Wvm_flag != 0)
        return;
    if (f->f70 < 0x100) {
        hasEh = (stk != 0 || hasEbp != 0) ? 1 : 0;
        saved = (unsigned char)BvBitCount((unsigned __int64)(int)F32(Function, 0x80));
        emit_fpo_record(0, f->f64, (f->f60 >> 2) + (hasEbp != 0), f->f44 >> 2, f->f70,
                        (unsigned char)(F8(Function, 0x84) + F8(Function, 0x54) - saved), 0, hasEbp, hasEh, (SSR*)f);
        return;
    }
    Nerrors++;
    fatal(1, ICE_FILE, 0x2ce);
}

// 10c08830 regs: nine stack arguments (record fields). Write one 16 byte FPO_DATA record.
void __fastcall emit_fpo_record(unsigned ulOffStart, unsigned cbProcSize, unsigned cdwLocals, unsigned short cdwParams,
                                unsigned char cbProlog, unsigned char cbRegs, int fHasSEH, int nonFpo, int fUseBP, SSR* s)
{
    unsigned char rec[16];

    if (Obj_name != 0 && Wvm_flag == 0) {
        obj_setcurrent(Fpo_table);
        *(unsigned*)(&rec[0]) = ulOffStart;
        *(unsigned*)(&rec[4]) = cbProcSize;
        *(unsigned*)(&rec[8]) = cdwLocals;
        *(unsigned short*)(&rec[12]) = cdwParams;
        rec[14] = cbProlog;
        rec[15] = (unsigned char)(((((nonFpo ? 3 : 0) << 2 | (unsigned char)fUseBP) << 1 | (unsigned char)fHasSEH) << 3)
                                  | (unsigned char)cbRegs);
        obj_mbyte(rec, 0x10);
        obj_FPOfixoffset(-0x10, s);
        F32(Fpo_table, 0x18) += 0x10;
    }
}

// 10c08a20 regs: fn ecx. Write the exception-handling labels of the function's segment as a CodeView subsection
// (condensed: the original inlines the growable-buffer and the section writer).
// the inlined "if COMDAT, use its group" of build_ehtext_segm's argument: the cmp +0x5b is dead in the original
#define EH_SEG_BASE(s)                                                          \
    do {                                                                        \
        if (F8((s), 0x4c) == 7)                                                 \
            (s) = (SSR*)(F8((s), 0x5b) == 5 ? FPTR((s), 0x57) : FPTR((s), 0x57));\
    } while (0)
unsigned long __fastcall DebugSSectionWriter_EmitSection(DebugSSectionWriter* self);
void __fastcall db_emit_eh_labels(int* fn)
{
    DebugSSectionWriter w;
    SSR* entry;
    SSR* ehseg;
    int* blk;
    unsigned n;
    void** link;
    void** node;

    if (fn[9] == 0)
        return;
    entry = (SSR*)*fn;
    if (F8(entry, 0x20) & 0x20) {
        SSR* base = (SSR*)entry->seg;
        EH_SEG_BASE(base);
        ehseg = build_ehtext_segm(base);
        ehseg = get_assocseg(entry, ehseg);
    } else {
        SSR* base = (SSR*)entry->seg;
        EH_SEG_BASE(base);
        ehseg = build_ehtext_segm(base);
    }
    w.data.b.ptr = w.data.inl;
    w.sym = 0;
    w.data.b.owned = 0;
    w.data.b.len = 0;
    w.data.b.cap = 0x1000;
    w.data.count = 0;
    w.rel.b.owned = 0;
    w.rel.b.len = 0;
    w.rel.b.cap = 0x400;
    w.rel.b.ptr = (u8*)w.rel.inl;
    w.rel.count = 0;
    w.lastSub = -1;
    for (blk = (int*)fn[9]; blk != 0; blk = (int*)blk[5]) {
        link = (void**)((char*)blk + 0xc);
        for (node = (void**)*link; node != 0; node = (void**)*node) {
            SSR* sym = (SSR*)node[1];
            if (sym->cls == 3 && sym->seg == ehseg) {
                DbgEmitEhLabelSym(&w, sym);
                *link = *node;
            } else {
                link = node;
            }
        }
    }
    n = (unsigned)(-(int)w.data.b.len) & 3;
    if (w.data.b.len + n > w.data.b.cap)
        GbAppend0(&w.data.b, EmitPad, n, 0);
    else
        memcpy(w.data.b.ptr + w.data.b.len, EmitPad, n);
    w.data.b.len += n;
    DebugSSectionWriter_EmitSection(&w);
    if (w.rel.b.owned && w.rel.b.ptr != 0)
        w.rel.b.ptr[-8] = 0;
    if (w.data.b.owned && w.data.b.ptr != 0)
        w.data.b.ptr[-8] = 0;
}

// 10c08c40 regs: sym esi, list edi. Queue sym on a debug emit list once (flag 8 = queued).
__declspec(noinline) void __fastcall db_to_be_emitted(SSR* sym, void** list)
{
    if (!(F8(sym, 0x32) & 8)) {
        unsigned char f = F8(sym, 0x32);
        F8(sym, 0x32) = (unsigned char)(f ^ ((f ^ ((FromInlining == 0) << 3)) & 8));
        {
            void** node = (void**)getmem(0, 8);
            node[1] = sym;
            node[0] = *list;
            *list = node;
        }
    }
}

// 10c08f30 regs: seg ecx. Append seg to the module's segment list (or the global one without a module).
void __fastcall addsegment(SSR* seg)
{
    MODULE* m = ModulePtr;

    if (m == 0) {
        if (GlobalSegments != 0) {
            addsegment_lastGlobalSegment->attr = (unsigned)seg;
            addsegment_lastGlobalSegment = seg;
            return;
        }
        GlobalSegments = seg;
        addsegment_lastGlobalSegment = seg;
        return;
    }
    if (F8(m, 0x44c) & 1) {
        if (FPTR(m, 0x238) != 0) {
            FPTR(FPTR(m, 0x23c), 0x37) = seg;
            FPTR(m, 0x23c) = seg;
            return;
        }
        FPTR(m, 0x238) = seg;
        FPTR(m, 0x23c) = seg;
    }
}

// 10c08f90 regs: seg edx. Unlink seg from its module's segment list.
void __fastcall remove_segment(SSR* seg)
{
    void* m = seg->module;
    SSR* cur;
    SSR* prev;

    if ((F8(m, 0x44c) & 1) && FPTR(m, 0x238) != 0) {
        prev = 0;
        cur = (SSR*)FPTR(m, 0x238);
        goto seg_test;
        seg_walk:
            prev = cur;
            cur = (SSR*)FPTR(cur, 0x37);
            if (cur == 0)
                return;
        seg_test:
            if (cur != seg)
                goto seg_walk;
        if (cur != 0) {
            if (prev == 0)
                FPTR(m, 0x238) = FPTR(seg, 0x37);
            else
                FPTR(prev, 0x37) = FPTR(seg, 0x37);
            if (FPTR(m, 0x23c) == seg)
                FPTR(m, 0x23c) = prev;
            FPTR(seg, 0x37) = 0;
        }
    }
}

// Allocate a segment SSR: from the free list (0x10d3ebbc) zeroed, or getmem(4, ssr_sizeof(9)).
static SSR* EmitAllocSegment(void)
{
    int sz = ssr_sizeof(9);
    SSR* s = SsrFreeList[9];

    if (s == 0)
        return (SSR*)getmem(4, sz);
    SsrFreeList[9] = *(SSR**)s;
    memset(s, 0, sz);
    return s;
}

// Insert a new segment: the module table under -LTCG, else bucket 0x3ff of the global table; then the predefined
// entry info and the module's segment list.
static SSR* EmitInsertSegment(SSR* s)
{
    SSR* r = s;

    if (Ltcg != 0) {
        r = ModPutSsr(s);
    } else {
        s->hashNext = Symtab0[s->key & 0x3ff];
        Symtab0[s->key & 0x3ff] = s;
    }
    SsrFixAaAddressed(s);
    if (F8(r, 0x30) == 4)
        SsrTryAddEntryPredefinedInfo(r);
    if (r == s)
        addsegment(r);
    return r;
}

// 10c08ff0 regs: ecx/edx unused, name, cls, key, segType on the stack. Create a section SSR.
SSR* __fastcall newseg(const char* name, const char* cls, unsigned key, unsigned char segType)
{
    int sz = ssr_sizeof(9);
    SSR* s = SsrFreeList[9];
    unsigned attrs;

    if (s != 0) {
        SsrFreeList[9] = *(SSR**)s;
        memset(s, 0, sz);
    } else
        s = (SSR*)getmem(4, sz);

    F32(s, 0x28) = key;
    s->name = (char*)name;
    s->module = ModulePtr;
    F8(s, 0x4d) = segType;
    F8(s, 0x30) = 9;
    F32(s, 0x3b) = (unsigned)cls;
    attrs = key;
    SsrMapSectionAttributes(s, (char**)cls, (unsigned long*)&s->attr);
    s->module = ModulePtr;
    F32(s, 0x53) = attrs;

    {
        SSR* r = s;
        unsigned h;
        if (Ltcg != 0) {
            r = ModPutSsr(s);
        } else {
            h = s->key & 0x3ff;
            s->hashNext = Symtab0[h];
            Symtab0[h] = s;
        }
        SsrFixAaAddressed(s);
        if (F8(r, 0x30) == 4)
            SsrTryAddEntryPredefinedInfo(r);
        if (r == s)
            addsegment(r);
        return r;
    }
}

// 10c090d0 regs: group eax, selection ebx (hidden), name/cls/key/segType on the stack. A COMDAT section SSR.
SSR* __fastcall newcomdat(SSR* group, int selection, const char* name, const char* cls, unsigned key,
                          char segType)
{
    int sz = ssr_sizeof(9);
    SSR* s = SsrFreeList[9];
    unsigned attrs;

    if (s != 0) {
        SsrFreeList[9] = *(SSR**)s;
        memset(s, 0, sz);
    } else
        s = (SSR*)getmem(4, sz);
    if (selection == 5)
        F8(group, 0x4e) |= 1;
    s->module = ModulePtr;
    F32(s, 0x28) = key;
    F8(s, 0x30) = 9;
    s->name = (char*)name;
    F32(s, 0x3b) = (unsigned)cls;
    F8(s, 0x4d) = segType;
    F8(s, 0x4c) = 7;
    F8(s, 0x5b) = (unsigned char)selection;
    FPTR(s, 0x57) = group;
    attrs = key;
    SsrMapSectionAttributes(s, (char**)cls, (unsigned long*)&s->attr);
    s->module = ModulePtr;
    F32(s, 0x53) = attrs;

    {
        SSR* r = s;
        unsigned h;
        if (Ltcg != 0) {
            r = ModPutSsr(s);
        } else {
            h = s->key & 0x3ff;
            s->hashNext = Symtab0[h];
            Symtab0[h] = s;
        }
        SsrFixAaAddressed(s);
        if (F8(r, 0x30) == 4)
            SsrTryAddEntryPredefinedInfo(r);
        if (r == s)
            addsegment(r);
        return r;
    }
}

// set up the fields every predefined segment gets: alignment 1, no group, NogroupRec, `flag` at +0x4b
static void EmitSegDefaults(SSR* s, unsigned align, unsigned char flag)
{
    F32(s, 0x43) = align;
    F8(s, 0x4c) = 0;
    s->seg = (SSR*)NogroupRec;
    F8(s, 0x4b) = flag;
}

// 10c091c0 regs: none. The predefined segments of a module: .text .data .rdata/.const .bss $$SYMBOLS $$TYPES .tls .stls
void __fastcall build_predef(void)
{
    SSR* s;

    if (Ltcg == 0)
        build_Text_seg();
    Data = s = newseg(DataName, "DATA", 2, 1);
    EmitSegDefaults(s, 1, 0);
    Const = s = newseg(ConstName, "CONST", 3, 4);
    EmitSegDefaults(s, 1, 0);
    Bss = s = newseg(BssName, "BSS", 4, 3);
    EmitSegDefaults(s, 1, 0);
    if (Ltcg == 0) {
        build_Symbols_seg();
        if (Ltcg == 0 && (F32(ModulePtr, 0x44c) & 0x2000))
            build_Types_seg();
    }
    Tls = s = newseg("_TLS", "TLS", 9, 0xb);
    EmitSegDefaults(s, 1, 1);
    if (Ltcg != 0 && Fcvtcil == 0) {
        STls = s = newseg(".stls", "STLS", 0x18, 0xb);
        EmitSegDefaults(s, 1, 1);
    }
}

// 10c092e0 regs: seg stack, suffix stack. Section name of `seg` with `suffix` replacing everything after the '$'.
char* __fastcall add_sect_completer(SSR* seg, const char* suffix)
{
    const char* p;
    char* dollar;
    char* r;
    int keep, n;

    dollar = strchr(seg->name, '$');
    if (dollar == 0) {
        r = pstrconcatdup(seg->name, (char*)suffix, 0);
    } else {
        keep = (int)(dollar - seg->name);
        {
            const char* q = suffix + 1;
            p = suffix;
            for (;;) {
                char ch = *p++;
                if (ch == 0)
                    break;
            }
            n = (int)(p - q) + keep + 1;
        }
        r = (char*)getmem(4, n);
        strncpy_s(r, n, seg->name, keep);
        strcpy_s(r + keep, n - keep, suffix);
    }
    return r;
}

// 10c09370 regs: textSeg esi. The dead-text section ("$zz") of a text section under PGO.
SSR* __fastcall build_deadtext_segm(SSR* textSeg)
{
    SSR* r = 0;
    unsigned key;
    unsigned char segType;

    if (PogoMasterFlag == 2) {
        if (FPTR(textSeg, 0x57) == 0) {
            FPTR(textSeg, 0x57) = getmem(4, 0xc);
        } else {
            r = *(SSR**)FPTR(textSeg, 0x57);
            if (r != 0)
                return r;
        }
        key = 0;
        if (textSeg == *(SSR**)((char*)ModulePtr + 0x2cc))
            key = 0x19;
        else if (Key == 0)
            fatal(0x37);
        else
            key = Key++;
        segType = F8(textSeg, 0x4d);
        r = newseg(add_sect_completer(textSeg, "$zz"), (const char*)F32(textSeg, 0x3b), key, segType);
        F8(r, 0x4c) = 0;
        F32(r, 0x43) = 1;
        F8(r, 0x4b) = 1;
        r->seg = (SSR*)NogroupRec;
        *(SSR**)FPTR(textSeg, 0x57) = r;
    }
    return r;
}

// 10c09410 regs: textSeg esi. The separate-text section ("$zy").
SSR* __fastcall build_septext_segm(SSR* textSeg)
{
    SSR* r = 0;
    void** pair;
    unsigned key;

    if (PogoMasterFlag == 2) {
        if (FPTR(textSeg, 0x57) == 0) {
            FPTR(textSeg, 0x57) = getmem(4, 0xc);
        } else {
            r = *(SSR**)((char*)FPTR(textSeg, 0x57) + 4);
            if (r != 0)
                return r;
        }
        pair = (void**)FPTR(textSeg, 0x57);
        if (textSeg == *(SSR**)((char*)ModulePtr + 0x2cc))
            key = 0x16;
        else {
            if (Key == 0)
                fatal(0x37);
            key = Key++;
        }
        r = newseg(add_sect_completer(textSeg, "$zy"), "CODE", key, 0x20);
        F8(r, 0x4c) = 0;
        F32(r, 0x43) = 1;
        F8(r, 0x4b) = 1;
        r->seg = (SSR*)NogroupRec;
        pair[1] = r;
    }
    return r;
}

// 10c094b0 regs: sym eax. The separate-text section of sym's segment, as a COMDAT when sym is one.
SSR* __fastcall build_septext_segm_comdat(SSR* sym)
{
    SSR* textSeg;
    SSR* sep;
    SSR* r;

    textSeg = (SSR*)sym->seg;
    if (F8(textSeg, 0x4c) == 7 && F8(textSeg, 0x5b) != 5)
        textSeg = (SSR*)FPTR(textSeg, 0x57);
    sep = build_septext_segm(textSeg);
    r = sep;

    if (F8(sym, 0x20) & 0x20) {
        void* group = sym->seg;
        unsigned key;

        if (Key == 0)
            fatal(0x37);
        key = Key++;
        r = newcomdat(sym->seg, 5, sep->name, (const char*)F32(sep, 0x3b), key, F8(sep, 0x4d));
        F32(r, 0x43) = F32(sep, 0x43);
        F32(r, 0x53) = F32(sep, 0x53);
        if (F8(sep, 0x4d) == 1)
            r->name = ".data";
        F8(group, 0x4e) |= 1;
        F32(r, 0x43) = 1;
        F8(r, 0x4b) = 1;
    }
    return r;
}

// 10c09540 regs: none. The module's .text section.
__declspec(noinline) void __fastcall build_Text_seg(void)
{
    SSR* s = newseg(TextName, "CODE", 5, 0);

    FPTR(ModulePtr, 0x2cc) = s;
    F8(s, 0x4c) = 0;
    s->seg = (SSR*)NogroupRec;
    F32(s, 0x43) = Seg_align;
    F8(s, 0x4b) = 1;
    build_deadtext_segm(s);
    build_septext_segm(s);
}

// 10c09590 regs: none.
void __fastcall build_Symbols_seg(void)
{
    SSR* s = newseg("$$SYMBOLS", "DEBSYM", 7, 0x13);

    FPTR(ModulePtr, 0x2d0) = s;
    F32(s, 0x43) = 1;
    F8(FPTR(ModulePtr, 0x2d0), 0x4c) = 0;
    ((SSR*)FPTR(ModulePtr, 0x2d0))->seg = (SSR*)NogroupRec;
    F8(FPTR(ModulePtr, 0x2d0), 0x4b) = 1;
}

// 10c095e0 regs: none.
void __fastcall build_Types_seg(void)
{
    SSR* s = newseg("$$TYPES", "DEBTYP", 8, 0x14);

    FPTR(ModulePtr, 0x2d4) = s;
    F32(s, 0x43) = 1;
    F8(FPTR(ModulePtr, 0x2d4), 0x4c) = 0;
    ((SSR*)FPTR(ModulePtr, 0x2d4))->seg = (SSR*)NogroupRec;
    F8(FPTR(ModulePtr, 0x2d4), 0x4b) = 1;
}

// 10c09630 regs: pit stack, ?, it stack, sym, seg. For managed code, a run of consecutive function-pointer
// initializers (kinds 2/0x14/0x16 naming dllimport'd functions with the 0x200000 flag) is written as one compressed
// relocation run. Returns the number of entries written (0: none), and moves *it to the last one.
unsigned __fastcall EmitWvmCompressInitRelocs(int** pit, int unused, int** it, SSR* sym, SSR* seg)
{
    int* cur;
    unsigned n = 0;
    int* last = (int*)pit;
    void* m = ModulePtr;
    int kind;
    unsigned rel;
    unsigned i;

    if (!(F8(ModulePtr, 0x454) & 0x80) && FWvmAmbientManaged == 0)
        return 0;
    cur = *it;
    last = (int*)pit;
    if (cur) {
        for (;;) {
            SSR* s;
            SSR* t;
            unsigned key;

            kind = cur[0];
            if (!(kind == 2 || kind == 0x14 || kind == 0x16))
                break;
            key = (unsigned)cur[2];
            s = symlookglobal(key, (MODULE*)m);
            if ((F8(s, 0x30) == 4 || F8(s, 0x30) == 1) && (F32(s, 0x37) & 0x400)
                && (m == 0 || !(F8(m, 0x454) & 0x80) || F8(s, 0x30) != 4)) {
                void** l;
                t = 0;
                for (l = (void**)DAT_10d3db70; l; l = (void**)*l)
                    if (l[1] == s) {
                        t = (SSR*)l[2];
                        break;
                    }
                s = t;
            }
            if (F8(s, 0x30) != 4 || !(F32(s, 0x20) & 0x200000))
                break;
            n++;
            if (n & 0xffff0000)
                break;
            last = cur;
            cur = (int*)cur[1];
            if (cur == 0)
                break;
        }
        if (n != 0) {
            if (Entry == 0 || !(F8(Entry, 0x39) & 1) || *(int*)*it == 0x14)
                rel = 0;
            else
                rel = (InitialAppDomain == 0) * 4 + 4;
            if (*(int*)*it != 0x14)
                pob_funcptrreloc(n, rel);
            for (i = n; i != 0; i--)
                F32(seg, 0x18) += pob_initrec(seg, 0);
            *it = last;
            return n;
        }
    }
    return 0;
}

static int EmitSegNameIs(const char* name, const char* want, int len)
{
    return strncmp(name, want, len) == 0 && (name[len] == 0 || name[len] == '$');
}

// 10c09860 regs: seg eax. The section type of seg: 4 for the read-only data names, 0 for .text, 10 for .drectve.
int __fastcall GetSegmentType(SSR* seg)
{
    int type = (char)F8(seg, 0x4d);
    const char* name;

    if (type == 1 || type == 0x1d) {
        if (F8(seg, 0x4c) == 7 && F8(seg, 0x5b) != 5)
            seg = (SSR*)FPTR(seg, 0x57);
        name = seg->name;
        if (strncmp(name, ".rdata", 6) == 0 && (name[6] == 0 || name[6] == '$')) return 4;
        if (strncmp(name, ".xdata", 6) == 0 && (name[6] == 0 || name[6] == '$')) return 4;
        if (strncmp(name, ".const", 6) == 0 && (name[6] == 0 || name[6] == '$')) return 4;
        if (strncmp(name, ".text", 5) == 0 && (name[5] == 0 || name[5] == '$')) return 0;
        if (strncmp(name, ".drectve", 8) == 0 && (name[8] == 0 || name[8] == '$')) return 10;
    }
    return type;
}

// 10c09990 regs: type eax, seg stack. The alignment of a section of the given type.
int __fastcall GetSegmentAlign(int type, SSR* seg)
{
    switch (type) {
    case 0:
        if (Wvm_flag != 0)
            return 4;
        if (Speed == 0 && ForceFuncAlign == 0 && (PogoMasterFlag != 2 || PogoSavedFuncSpeedFlag == 0))
            return (F32(ModulePtr, 0x44c) & 0x400000) ? 2 : 1;
        break;
    case 0x1b:
    case 0x20:
        return 1;
    case 0x12:
        if (Speed == 0)
            return F32(seg, 0x43);
        break;
    case 10:
        return F32(Drectve, 0x43);
    default:
        return F32(seg, 0x43);
    }
    return Seg_align;
}

// 10c09a60 regs: none. Install the object-file writer: COFF entry points, or the no-op stubs without an object.
void __fastcall obj_start(void)
{

    DGroupName = "FLAT";
    if (Msdos == 0)
        DGroupName = "DGROUP";
    if (Obj_name == 0) {
        obj_entry = (void (__fastcall*)(void*))enop_psym;
        obj_entryend = (void (__fastcall*)(void*))enop_psym;
        obj_setcurrent = (void (__fastcall*)(void*))enop_psym;
        obj_fixoffset = (void (__fastcall*)(void*))enop_ul_psym;
        obj_fixrelative = (void (__fastcall*)(void*))enop_ul_psym;
        obj_fixbase = (void (__fastcall*)(void*))enop_ul_psym;
        obj_FPOfixoffset = (void (__fastcall*)(int, int))enop_ul_psym;
        obj_fixfaroffset48 = (void (__fastcall*)(void*))enop_ul_psym;
        dbg_entry = (void (__fastcall*)(void*))enop_func;
        pdb_end = (void (__fastcall*)(void))enop_v;
        obj_initfunc = (void (__fastcall*)(void*))enop_psym_pc_i_l;
        obj_mbyte = (void (__fastcall*)(void*, int))enop_pc_ui;
        obj_mbyteTarget = (void (__fastcall*)(void*, int))enop_pc_ui;
        obj_fixup = (void (__fastcall*)(unsigned, SSR*, int))enop_ul_psym_bool;
        obj_fix2faroffsets48 = (void (__fastcall*)(unsigned, SSR*, int))enop_ul_psym_psym;
        obj_fixTokenOffset = (void (__fastcall*)(unsigned, SSR*, int))enop_ul_psym_us;
        obj_startcode = (void (__fastcall*)(void))enop_v;
        obj_stopcode = (void (__fastcall*)(void))enop_v;
        pob_end = (void (__fastcall*)(void))enop_v;
        pob_initrec = (int (__fastcall*)(void*, int))enop_pinitil_psym_psym_i;
        pob_funcptrreloc = (void (__fastcall*)(unsigned, int))enop_psym_psym_i_u;
        pob_tokenfuncptrreloc = (void (__fastcall*)(unsigned, int))enop_psym_psym_i_u;
        pob_comment = (void (__fastcall*)(void*))enop_pcomment;
        pob_outputsymbol = (void (__fastcall*)(void*))ob_nopsymbol;
        return;
    }
    dbg_entry = (void (__fastcall*)(void*))0x10c08f20;      // a return stub inside emit.obj
        pdb_end = (void (__fastcall*)(void))FUN_10c08ca0;
        obj_entry = (void (__fastcall*)(void*))coff_entry;
        obj_entryend = (void (__fastcall*)(void*))coff_entryend;
        obj_initfunc = (void (__fastcall*)(SSR_FUNC*, int))coff_initfunc;
        obj_mbyte = (void (__fastcall*)(const void*, unsigned))CoffWriteMbyte;
        obj_mbyteTarget = (void (__fastcall*)(unsigned char*, int))CoffWriteMbyte;
        obj_setcurrent = coff_setsection;
        obj_startcode = (void (__fastcall*)(void))CoffStartChecksum;
        obj_stopcode = (void (__fastcall*)(void))CoffStopChecksum;
        obj_fixup = (void (__fastcall*)(unsigned, SSR*, int))coff_fixup;
        obj_fixoffset = coff_fixoffset;
        obj_fixrelative = (void (__fastcall*)(int, SSR*))coff_fixrelative;
        obj_fixbase = (void (__fastcall*)(int, SSR*))coff_fixbase;
        obj_FPOfixoffset = (void (__fastcall*)(int, SSR*))coff_FPOfixoffset;
        obj_fixfaroffset48 = (void (__fastcall*)(int, SSR*))coff_fixfaroffset48;
        obj_fix2faroffsets48 = (void (__fastcall*)(int, SSR*, SSR*))coff_fix2faroffsets48;
        obj_fixTokenOffset = (void (__fastcall*)(int, SSR*, int))coff_fixTokenOffset;
        pob_end = (void (__fastcall*)(void))coff_end;
        pob_initrec = (int (__fastcall*)(void*, int))coff_initrec;
        pob_comment = coff_comment;
        pob_outputsymbol = (void (__fastcall*)(void*))coff_symbol;
        pob_funcptrreloc = (void (__fastcall*)(unsigned, int))coff_funcptrreloc;
        pob_tokenfuncptrreloc = (void (__fastcall*)(unsigned, int))coff_tokenfuncptrreloc;
        if (P2IsCOM == 0) {
            for (ModulePtr = ModListHead; ModulePtr; ModulePtr = *(void**)ModulePtr) {
                Modulename = FPTR(ModulePtr, 4);
                if (F8(ModulePtr, 0x444) & 2)
                    obj_add_comments();
            }
        }
        if (EnC_rebuild != 0)
            EncFile = GetEnCFile();
        coff_start();
        for (ModulePtr = ModListHead; ModulePtr; ModulePtr = *(void**)ModulePtr) {
            Modulename = FPTR(ModulePtr, 4);
            if ((F8(ModulePtr, 0x444) & 2) && CilToObjPass == 0)
                DbgInitModuleDebugInfo();
        }
}
