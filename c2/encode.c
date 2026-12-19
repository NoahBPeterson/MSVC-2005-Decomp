// c2.dll encode.obj (F:\SP\vctools\compiler\utc\src\P2\encode.c): per-function encoding driver. EncEmitFunc runs the
// back-end tail of one function (stack levels, condition-code encoding, symbol processing, offset assignment, branch
// lengthening, emission through the obj_* hooks); EncInit/EncEmitGlobalInitializers emit the module-level
// initializers. Functions in original address order; status in encode.md.
// FIRST DRAFT: written from the Ghidra C and the disassembly (jump-table cases and register-argument callees read
// from the disassembly); every function is here, none is tuned for bytes.
// CgiExpandHardIntrin takes (TUPLE*, FUNC*) in the original (@CgiExpandHardIntrin@8); modules.h's
// one-argument prototype is wrong. Hide that declaration and redeclare with both arguments here.
#define CgiExpandHardIntrin CgiExpandHardIntrin_hdrskip
#define GetSegmentAlign GetSegmentAlign_hdrskip
#include "c2.h"
#undef CgiExpandHardIntrin
#undef GetSegmentAlign
extern void __fastcall CgiExpandHardIntrin(FUNC* f, TUPLE* t);
extern int __fastcall GetSegmentAlign(int type, SSR* seg);
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4305 4306 4702)
#define ICE_FILE C2_SRCDIR L"encode.c"


// the C++ EH text segment that goes with a function's own segment (its COMDAT parent's, for a comdat copy)
static __forceinline SSR* EncEhTextSeg(void* fn)
{
    char* s = (char*)((SSR*)fn)->seg;

    if (*(unsigned char*)(s + 0x4c) == 7)
        s = *(char**)(s + 0x57);
    return (SSR*)build_ehtext_segm((SYM*)s);
}

// raw field access for structures il.h has not named yet (FUNC +0x48.., SSR +0x4d/+0x57/+0x64.., MODULE +0x18..0x34)
#define AT(p, off, type) (*(type*)((char*)(p) + (off)))

// local macros: operand access (il.h overlays)
#define NEXT(t)   ((t)->u.h.next)
#define OPC(t)    ((t)->u.h.opcode)
#define KIND(t)   ((t)->u.h.kind)
#define TYP(t)    ((t)->u.h.type)
#define SRC(t)    ((t)->u.instr.src)
#define DST(t)    ((t)->u.instr.dst)
#define PREV(t)   ((t)->u.ins.prev)
#define FIRSTTUP(f)  (((BLOCK*)(f)->fg->g.first)->first)
#define LASTTUP(f)   (((BLOCK*)(f)->fg->g.last)->end)
#define FPARAMREG(f) AT(f, 0x60, SYM*)      // FUNC +0x60/+0x64 (il.h paramFrameReg/localFrameReg), +0x68/+0x6c: the EH-text pair
#define FLOCALREG(f) AT(f, 0x64, SYM*)
#define SEG_OFFSET(s) AT(s, 0x18, unsigned) // SSR (segment, label, function): current offset

// 0x10b23410 EncPutEntryInitOnGlobalEmitList: move the module-list node of this function's initializer onto the
// global emit list (regs: entry eax)
void __fastcall EncPutEntryInitOnGlobalEmitList(SSR_FUNC* entry)
{
    unsigned long key = entry->key;
    MODULE* m;
    struct { void* next; SSR* sym; }* p;
    void* rec = entry;
    ENCEMIT* n;

    if (Ltcg != 0)
        key = ModGetL1KeyFromL2Key(key);
    m = Module;
    p = AT(m, 0x24, void*);                                 // MODULE.initList
    while (p != 0 && ((rec = AT(p->sym, 0x33, void*)) == 0 || AT(AT(rec, 4, void*), 8, unsigned long) != key))
        p = p->next;
    n = AT(m, 0x30, ENCEMIT*);                              // the module's emit list
    if (n == 0)
        return;
    do {
        if ((void*)n->init == rec)
            break;
        n = n->next;
    } while (n != 0);
    if (n == 0)
        return;
    // unlink n from the module's list (head +0x30, tail +0x34)
    if (n->next != 0)
        n->next->prev = n->prev;
    else
        AT(m, 0x34, ENCEMIT*) = n->prev;
    if (n->prev != 0)
        n->prev->next = n->next;
    else
        AT(m, 0x30, ENCEMIT*) = n->next;
    n->prev = GlobInitEmitListEnd;
    if (GlobInitEmitListEnd != 0) {
        GlobInitEmitListEnd->next = n;
        GlobInitEmitListEnd = n;
        n->mod = m;
        n->next = 0;
        return;
    }
    GlobInitEmitList = n;
    GlobInitEmitListEnd = n;
    n->prev = 0;
    n->mod = m;
    n->next = 0;
}

// 0x10b234d0 EncEmitGlobalInitializers: emit every initializer queued on the global list, one module at a time
void __fastcall EncEmitGlobalInitializers(void)
{
    ENCEMIT* n = GlobInitEmitList;

    while (n != 0) {
        ENCEMIT* next = n->next;
        MODULE* m;
        SYMLIST* syms;
        SYMLIST* s;

        if (next != 0)
            next->prev = 0;
        m = n->mod;
        n->next = 0;
        n->prev = 0;
        n->mod = 0;
        AT(m, 0x2c, ENCEMIT*) = n;
        AT(m, 0x28, ENCEMIT*) = n;
        GlobInitEmitList = next;
        Module = ModListHead;
        if (ModListHead != 0) {
            syms = EncAllocInitSymbols(0, 0);
            obj_startcode();
            data_cache_opt(AT(Module, 0x18, void*));
            obj_symbols();
            for (s = syms; s != 0; s = s->next)
                obj_initializer(AT(s->sym, 0x33, void*));
            LiPrintInitSyms(syms);
            obj_stopcode();
            for (m = ModListHead; m != 0; m = m->next) {
                AT(m, 0x18, int) = 0;
                AT(m, 0x1c, int) = 0;
                Modulename = m->name;
            }
            Module = ModListHead;
        }
        n = next;
    }
}

// 0x10b235a0 EncInit: object start, per-module segment initializers, then emit all module-level data
void __fastcall EncInit(void)
{
    MODULE* saved = Module;
    MODULE* m;
    SYMLIST* syms;
    SYMLIST* s;

    if (saved == 0)
        saved = ModListHead;
    obj_start();
    for (Module = ModListHead; Module != 0; Module = Module->next) {
        Modulename = Module->name;
        ProcessSegmentInits();
        InitFindGlobalReadySyms();
    }
    Module = saved;
    syms = EncAllocInitSymbols(0, 0);
    obj_startcode();
    for (m = ModListHead; m != 0; m = m->next) {
        Modulename = m->name;
        data_cache_opt(AT(m, 0x18, void*));
    }
    for (Module = ModListHead; Module != 0; Module = Module->next) {
        Modulename = Module->name;
        LiModuleBegin(Modulename);
    }
    obj_symbols();
    for (m = ModListHead; m != 0; m = m->next) {
        Modulename = m->name;
        AT(m, 0x18, int) = 0;
        AT(m, 0x1c, int) = 0;
    }
    Module = saved;
    for (s = syms; s != 0; s = s->next)
        obj_initializer(AT(s->sym, 0x33, void*));
    LiPrintInitSyms(syms);
    Module = ModListHead;
    for (m = ModListHead; m != 0; m = m->next) {
        Modulename = m->name;
        remove_processed_initializers(m->name, 0);          // (ecx = module name; main.c types the first argument MODULE*)
        AT(m, 0x30, void*) = AT(m, 0x28, void*);
        AT(m, 0x34, void*) = AT(m, 0x2c, void*);
        AT(m, 0x2c, void*) = 0;
        AT(m, 0x28, void*) = 0;
    }
    Module = m;                                            // m == 0 at loop exit; original stores the loop variable
    obj_stopcode();
    Module = saved;
}

// 0x10b23700 EncEmitFunc (regs: f esi): the back end's tail for one function
void __fastcall EncEmitFunc(FUNC* f)
{
    SSR_FUNC* entry = f->entry;
    int ehprolog;
    SSR* seg;
    SYMLIST* inits;
    SYMLIST* inits2;

    ehprolog = 0;
    if (Wvm_flag == 0) {
        LiFuncTable = LiMdNativeFuncTable;
        if ((f->flags & 0x400) != 0 || AT(f, 0x4c, int) != 0 || (Module->flags454 & 2) != 0
            || (entry->flags & 0x1000) != 0)
            ehprolog = 1;
    } else {
        LiFuncTable = LiMdWvmFuncTable;
    }
    if (Fltused != 0) {
        unsigned fl = Module->flags454;
        unsigned bit7 = (fl >> 7) & 1;
        if ((bit7 == 0 || (fl & 0x40) == 0) && (bit7 == 0 || (Module->flags44c & 0x40000) != 0))
            libname("__fltused", 1, 4);
    }
    if ((f->flags & 0x10000000) != 0)
        EncExpandLateIntrins(f);
    if ((entry->flags & 0x1000) != 0) {
        SehRemoveExceptNodes(f);
        goto L_9ec;
    }
    if (EhPrologEmitted != 0 || (f->flags & 0x400000) != 0) {
        EhMainstreamFunclet(f);
L_9ec:
        if (EhPrologEmitted != 0 || (f->flags & 0x400000) != 0)
            EhgRegisterFuncinfo(f);
    }
    if ((void*)AT(f, 0x64, void*) == (void*)&RegSym[5]) {   // local frame register is the dummy RegSym
        TUPLE* t;
        for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = NEXT(t))
            AT(t, 0x1c, u8) = 0;
        MdmSetStackLevel(((BLOCK*)f->fg->g.first)->first, 0);
    } else {
        if (Wvm_flag == 0) {
            if (Globopt_flag != 0) {
                if (FWvmSafe == 0 && (Module->flags44c & 0x800000) != 0 && (entry->flags & 0x400) == 0)
                    MdmSetStackLevels(f);
            } else {
                goto L_test10;
            }
        }
        if (Globopt_flag != 0 && FWvmSafe == 0)
            goto L_clear;
L_test10:
        if ((f->flags & 0x10) == 0)
            goto L_afterclear;
L_clear:
        MdmClearStackLevels(f);
    }
L_afterclear:
    EncCondCodes(f);
    if ((f->flags & 0x10) != 0)
        EncMainstreamAsm(f);
    EncProcessSymbols(f);
    if ((f->flags2 & 0x8000) != 0)
        EncPutEntryInitOnGlobalEmitList(entry);
    inits = EncAllocInitSymbols(f, 0);
    SymSetOffsets(f);
    if (Wvm_flag != 0)
        WvmOptimizeOpcodes(f);
    MdmEnsureFuncHotPatchable(f);
    seg = entry->seg;
    AT(seg, 0x43, unsigned) = GetSegmentAlign(GetSegmentType(seg),
        (AT(seg, 0x4c, u8) == 7 && AT(seg, 0x5b, u8) != 5) ? AT(seg, 0x57, SSR*) : seg);
    if (Wvm_flag == 0)
        MdPrepAdjustBranchLength(f);
    else
        WvmMdPrepAdjustBranchLength(f);
    EncSetOffsets(f, 0, 0);
    EncLengthenBranches(f);
    obj_initfunc(entry, ehprolog);
    EncSetOffsets(f, 1, (Module->flags44c >> 0x17) & 1);
    inits2 = EncAllocInitSymbols(f, 1);
    EncEmitSymbols(inits);
    if (inits2 != 0)
        EncEmitSymbols(inits2);
    obj_startcode();
    Encode(f);
    obj_stopcode();
    LiListFunction(f);
    EmitResetEmitLists();
    if ((f->flags & 0x140000) != 0 && (Module->flags44c & 0x2000) != 0)
        db_emit_eh_labels(f);
    dbg_entry(f);
    if (ForceVC6Debug != 0 && Wvm_flag == 0) {
        unsigned dbgbit = (f->flags >> 10) & 1;
        if (dbgbit != 0 || AT(f, 0x4c, int) != 0 || (Module->flags454 & 2) != 0)
            obj_fpo_dbg_table(entry, (dbgbit == 0 && AT(f, 0x4c, int) == 0), (f->flags >> 7) & 1);
    }
    if ((entry->flags & 0x1000) != 0)
        emit_SEH_debug(f);
    resetMD();
}

// helper: CgMarkInstantiateAndPropagate over the callees of a function SSR (EncProcessSymbols, inlined twice)
static void EncMarkCallees(SSR_FUNC* s)
{
    CGNODE* cg = s->cg;
    void** e;

    if (cg == 0)
        return;
    for (e = (void**)cg->callees; e != 0; e = (void**)e[0]) {
        SSR_FUNC* callee = (SSR_FUNC*)AT(e[1], 4, SSR_FUNC*);
        if ((AT(callee, 0x37, unsigned) & 0x400) == 0 && (callee->flags50 & 0x20) == 0)
            CgMarkInstantiateAndPropagate(callee, 0);
    }
}

// 0x10b23a50 EncProcessSymbols: mark every symbol the function references to be emitted; give user labels and
// segment pragmas their label tuples (regs: f ecx)
void __fastcall EncProcessSymbols(FUNC* f)
{
    SSR_FUNC* entry = f->entry;
    int nlabels = 0;
    TUPLE* t = FIRSTTUP(f);
    char name2[0x6c];

    for (;;) {
        unsigned kind;

        if (t == 0)
            return;
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        kind = KIND(t);
        if (kind - 0xd > 0xe)
            goto L_next;
        switch (kind) {
        default: {
            TUPLE* op;
            int pass = 0;
            SSR* s;

            if (Wvm_flag != 0 && kind == 0xf)
                to_be_emitted_aux(AT(t->u.call.descr, 8, SSR*), 1);
            op = DST(t);
            for (;;) {
                if (op == 0) {
                    if (pass++ != 0)
                        break;
                    op = SRC(t);
                    if (op == 0)
                        break;
                }
                s = 0;
                switch (KIND(op)) {
                case 2:
                case 3:
                    s = op->u.reg.sym->base->ssr;
                    goto L_d5f;
                case 4:
                    s = op->u.sym.u.ssr;
                    if (OPC(t) == 0xbb || s->cls != 3 || OPC(op) != 0x284)
                        goto L_d5f;
                    break;
                case 5:
                case 6:
                    if (op->u.mem.sym != 0) {
                        s = op->u.mem.sym->base->ssr;
                        goto L_d5f;
                    }
                    break;
                }
                goto L_nextop;
L_d5f:
                if (s != 0) {
                    to_be_emitted_aux(s, 1);
                    if (s->cls == 4 && (AT(s, 0x37, unsigned) & 0x400) == 0) {
                        unsigned attr = AT(s, 0x37, unsigned);
                        SSR_FUNC* sf = (SSR_FUNC*)s;
                        if ((attr & 0x4000) == 0) {
                            SSR_FUNC* def;
                            if (AT(s, 0x4c, SSR_FUNC**) != 0 && (attr & 0x10000) == 0
                                && (def = *AT(s, 0x4c, SSR_FUNC**)) != 0
                                && (AT(def, 0x37, unsigned) & 0x4000) != 0 && (def->flags50 & 0x810020) == 0
                                && (AT(def, 0x37, unsigned) & 0x10000) == 0 && (def->flags50 & 0x20) == 0) {
                                def->flags50 |= 0x20;
                                if (CGnodes != 0)
                                    EncMarkCallees(def);
                            }
                        } else if ((sf->flags50 & 0x20) == 0) {
                            sf->flags50 |= 0x20;
                            if (CGnodes != 0)
                                EncMarkCallees(sf);
                        }
                    }
                }
L_nextop:
                op = NEXT(op);
            }
            break;
        }
        case 0x17:                                                      // pragma
            if (OPC(t) == 0x301) {                                      // OPSEGMENT
                SSR* seg = t->u.ins.x20.operand;
                if (AT(seg, 0x4d, char) == ' ') {
                    TUPLE* next = TupFindNextLabelOrInstr(t);
                    TUPLE* lt = next;
                    if (next == 0 || KIND(next) != 0x1b) {
                        SSR_LABEL* lbl = newlabel();
                        lt = TupAlloc(0x1b);
                        OPC(lt) = 0x2f2;
                        lt->u.ins.x24.label = lbl;
                        lbl->tuple = lt;
                        lt->u.ins.line = 0;
                        NEXT(lt) = NEXT(t);                             // insert after t
                        NEXT(t) = lt;
                        PREV(lt) = t;
                        PREV(NEXT(lt)) = lt;
                    }
                    if ((entry->module->flags44c & 0x2000) != 0)
                        to_be_emitted_aux((SSR*)lt->u.ins.x24.label, 1);
                }
            } else if (OPC(t) == 0x300) {                               // OPUSERLABEL
                SSR* ssr = t->u.ins.x20.operand;
                TUPLE* lt;
                if (AT(ssr, 0x33, TUPLE*) == 0) {
                    lt = TupAlloc(0x1b);
                    OPC(lt) = 0x2f2;
                    lt->u.ins.x24.label = (SSR_LABEL*)ssr;
                    AT(ssr, 0x33, TUPLE*) = lt;
                } else {
                    SSR* d = dupsym(ssr, 0);
                    int nl;
                    int total;
                    char* nm;
                    nlabels++;
                    AT(d, 0x33, void*) = 0;
                    name2[0] = '_';
                    nl = our_ltoa(name2 + 1, 0, nlabels, 99);
                    total = (int)strlen(ssr->name) + nl + 2;
                    nm = (char*)getmem(0, total);
                    d->name = nm;
                    strcpy_s(nm, total, ssr->name);
                    strcat_s(d->name, total, name2);
                    lt = TupAlloc(0x1b);
                    OPC(lt) = 0x2f2;
                    lt->u.ins.x24.label = (SSR_LABEL*)d;
                    AT(d, 0x33, TUPLE*) = lt;
                }
                lt->u.ins.line = 0;
                NEXT(lt) = NEXT(t);                                     // lt takes t's place
                NEXT(t) = lt;
                PREV(lt) = t;
                PREV(NEXT(lt)) = lt;
                NEXT(PREV(t)) = NEXT(t);                                // unlink t
                PREV(NEXT(t)) = PREV(t);
                TupFree(t);
                t = lt;
                goto L_label;
            }
            break;
        case 0x18:
            to_be_emitted_aux(*(SSR**)t->u.ins.x20.entryInfo, 1);
            break;
        case 0x19:
        case 0x1a:
            break;
        case 0x1b:
L_label: {
            SSR* lbl = (SSR*)t->u.ins.x24.label;
            if ((Module->flags44c & 0x2000) == 0) {
                if ((AT(lbl, 0x43, u8) & 1) == 0)
                    break;
            } else {
                char cls = AT(lbl, 0x31, char);
                if (cls != 0) {
                    if (cls != 2 && cls != 'Z' && (AT(lbl, 0x43, u8) & 1) == 0)
                        break;
                    db_to_be_emitted(lbl, 0);
                }
            }
            to_be_emitted_aux(lbl, 1);
            break;
        }
        }
L_next:
        t = NEXT(t);
    }
}

// 0x10b23ea0 EncAllocInitSymbols: assign homes (segments, offsets) to the data symbols still waiting; returns the
// list of those to emit with the function (regs: f eax, keepAll stack)
SYMLIST* __fastcall EncAllocInitSymbols(FUNC* f, int keepAll)
{
    SSR_FUNC* ent;
    MODULE* m;
    SYMLIST* head;
    SYMLIST* n;
    SYMLIST* cur;
    SYMLIST* p;

    ent = f != 0 ? f->entry : 0;
    MscAllocateSegments(0);
    m = Module;
    head = identify_initsyms(0);
    Modulename = m->name;
    Module = m;
    n = head;
    for (;;) {
        SSR* sym;
        int move;
        unsigned cnt;
        char segc;

        cur = n;
        if (cur == 0) {
            MscAllocateSegments((TUPLE*)head);
            return head;
        }
        n = cur->next;
        sym = (SSR*)cur->sym;
        if (!((keepAll != 0 || sym->cls != 1 || (AT(sym, 0x3b, u8) & 0x40) == 0) && (sym->flags & 0x800) == 0)) {
            if (cur == head) {
                cur->next = 0;
                head = n;
            } else {
                for (p = head; p->next != cur; p = p->next)
                    ;
                p->next = n;
                cur->next = 0;
            }
            continue;
        }
        if (ent != 0 && (ent->flags & 0x20) != 0 && is_inlocalsymtab(sym) != 0) {
            SSR* sg = sym->seg;
            SSR* rec = AT(sg, 0x57, SSR*);
            char c;
            if (rec == 0 || ((c = AT(rec, 0x4d, char)) != ' ' && c != 0x1b))
                sym->seg = get_assocseg((SSR_FUNC*)sym, sg);
        }
        segc = AT(sym->seg, 0x4d, char);
        cnt = DataSortIndex + 1;
        if (segc == 0x1d || (sym->flags & 0x400000) != 0 || ((sym->flags & 0x20) != 0 && segc == 0x0b)) {
            move = 0;
        } else if (MdmGetShortSegment(sym, sym->seg) == 0) {
            if (NoDataSort != 0 || DataSortHigh < cnt || cnt < DataSortLow)
                move = 0;
            else
                move = 1;
        } else {
            move = 1;
        }
        datalloc(sym);
        if (move) {
            if (cur == head) {
                head = cur->next;
            } else {
                for (p = head; p->next != cur; p = p->next)
                    ;
                p->next = cur->next;
            }
            cur->next = 0;
        }
    }
}

// 0x10b24040 EncEmitSymbols: emit one symbol list through the object writer (regs: l edi)
__declspec(noinline) void __fastcall EncEmitSymbols(SYMLIST* l)
{
    SYMLIST* s;

    obj_startcode();
    data_cache_opt(AT(Module, 0x18, void*));
    obj_symbols();
    for (s = l; s != 0; s = s->next)
        obj_initializer(AT(s->sym, 0x33, void*));
    LiPrintInitSyms(l);
    obj_stopcode();
}

// 0x10b24080 Encode (regs: f ecx): walk the function's tuples, encode each instruction into the current segment
void __fastcall Encode(FUNC* f)
{
    SSR_FUNC* entry = f->entry;
    SSR* seg = entry->seg;
    SYM* savedParam = FPARAMREG(f);
    SYM* savedLocal = FLOCALREG(f);
    TUPLE* t = FIRSTTUP(f);
    SSR* curSeg = 0;                    // iVar9
    unsigned off = 0xffffffff;          // uVar8
    SSR* ehLabel = 0;                   // local_6c
    TUPLE* startLabel = 0;              // local_74
    int lastLine = 0;                   // local_70
    u16* file;
    int hashbuf[4];
    unsigned char buf[0x44];

    LineNumber = 0;
    for (; t != 0; t = NEXT(t)) {
        unsigned lo = 0;
        unsigned line = t->u.ins.line;

        if (line != 0) {
            lo = line;
            LineNumber = f->baseLine + lo;
            LineOffset = lo;
        }
        if ((t->u.h.iflags & 1) != 0 && line != 0) {
            LineNumber = line + f->baseLine;
            if (lastLine != LineNumber) {
                lastLine = LineNumber;
                LinVirtualToPhysicalExtended(LineNumber, &file, (struct tagSOURCEHASH**)hashbuf);
                if (curSeg != seg && startLabel == 0) {
                    obj_setcurrent(seg);
                    curSeg = seg;
                }
            }
        }
        switch (KIND(t)) {
        case 0xd: case 0xe: case 0xf: case 0x10: case 0x11:
        case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: {
            int len;
            if (Wvm_flag == 0)
                len = decode(1, t, buf, off, 0);
            else
                len = WvmDecode(t, buf, off, 1);
            obj_mbyteTarget(buf, len);
            off += len;
            SEG_OFFSET(curSeg) += len;
            break;
        }
        case 0x17:
            if (OPC(t) == 0x301) {
                TUPLE* next = TupFindNextLabelOrInstr(t);
                curSeg = t->u.ins.x20.operand;
                startLabel = (TUPLE*)next->u.ins.x24.label;
                obj_setcurrent(curSeg);
                off = SEG_OFFSET(startLabel);
            }
            break;
        case 0x18: {
            SSR* sym = *(SSR**)t->u.ins.x20.entryInfo;
            curSeg = sym->seg;
            off = SEG_OFFSET(sym);
            obj_setcurrent(curSeg);
            if (off != SEG_OFFSET(curSeg)) {
                int pad = off - SEG_OFFSET(curSeg);
                memset(buf, Wvm_flag == 0 ? 0xcc : 0, pad);
                obj_mbyteTarget(buf, pad);
                SEG_OFFSET(curSeg) += pad;
            }
            if (Wvm_flag != 0) {
                long hdr = WvmEmitFunctionHeader(f, off);
                off += hdr;
                SEG_OFFSET(curSeg) += hdr;
            }
            if ((SSR_FUNC*)sym == entry)
                obj_entry(entry);
            break;
        }
        case 0x19:
        case 0x1a:
            break;
        case 0x1b: {
            SSR* lbl = (SSR*)t->u.ins.x24.label;
            char cls = AT(lbl, 0x31, char);
            if ((cls == 'T' || cls == 'U') && ehLabel == 0 && Wvm_flag == 0) {
                ehLabel = lbl;
                curSeg = EncEhTextSeg(entry);
                if ((entry->flags & 0x20) != 0)
                    curSeg = get_assocseg(entry, curSeg);
                obj_setcurrent(curSeg);
                FPARAMREG(f) = AT(f, 0x68, SYM*);
                FLOCALREG(f) = AT(f, 0x6c, SYM*);
            }
            off = SEG_OFFSET(lbl);
            break;
        }
        default:
            break;
        }
    }
    FPARAMREG(f) = savedParam;
    FLOCALREG(f) = savedLocal;
    if (Wvm_flag != 0 && ((entry->flags & 0x1000) != 0 || (f->flags & 0x340000) != 0)) {
        unsigned pad = (4 - (off & 3)) & 3;
        if ((int)pad > 0)
            memset(buf, 0, pad);
        obj_mbyteTarget(buf, pad);
        SEG_OFFSET(curSeg) += pad;
        if (WVM_eh_head != 0) {
            if ((entry->flags & 0x1000) == 0)
                WvmEmitEITForEH(f, off);
            else
                WvmEmitEITForSEH(f, off);
        }
        SEG_OFFSET(curSeg) += WvmEHClauseCount * 0x18 + 4;
    }
    obj_setcurrent(curSeg);
    obj_entryend(entry);
}

// 0x10b243f0 AlignmentWins: would aligning the label at `pos` to 16 pay off? (regs: pos eax, t stack)
// Counts how many of the next instructions up to the next branch/call/return fit in the 16-byte window.
int __fastcall AlignmentWins(TUPLE* t, int pos)
{
    int fit = 0;
    int count = 0;
    int total = 0;

    if (pos > 8)
        return 1;
    t = NEXT(t);
    do {
        if (t == 0)
            break;
        if ((t->u.h.iflags & 1) != 0 && AT(t, 0x1c, u8) > 0) {
            total += AT(t, 0x1c, u8);
            pos += AT(t, 0x1c, u8);
            if (total > 0x10)
                break;
            count++;
            if (pos <= 0x10)
                fit++;
        }
        {
            u8 k = KIND(t);
            if (((1u << k) & 0x140000) != 0 || k == 0xf || k == 0x10)
                break;
        }
        t = NEXT(t);
    } while (total < 0x10);
    return (fit < 3 && count > fit) ? 1 : 0;
}

// 0x10b24480 EncSetOffsets (regs: all on the stack): assign every instruction, label and function its offset in its
// segment; emitPad inserts the alignment nops, dbg builds the FPO/frame data
void __fastcall EncSetOffsets(FUNC* f, unsigned char emitPad, unsigned char dbg)
{
    SSR_FUNC* entry = f->entry;
    SYM* savedParam = FPARAMREG(f);
    SYM* savedLocal = FLOCALREG(f);
    unsigned off = 0xffffffff;          // current offset in the segment (uVar11)
    unsigned funcStart = 0xffffffff;    // local_c: where the function starts (for DbgWriteFrameDataForFunc)
    unsigned saveOff = 0xffffffff;      // local_3c: offset saved when the EH-text segment starts
    int ehTextSeg = 0;                  // local_1c
    int nregs = 0;                      // local_28
    int nleft = 0;                      // registers whose push has not been seen yet
    int shrink = 0;                     // local_34
    unsigned useEbx = 0, useEbp = 0;    // local_18, local_14
    void* frame = 0;                    // local_24
    int inProlog = 0;                   // local_2c
    int inSeg = 0;                      // local_38: a segment pragma is open
    int pushed = 0;                     // local_30
    SSR* curSeg = 0;                    // local_48
    unsigned regmask = 0;               // local_40
    TUPLE* t;
    TUPLE* next;

    AT(f, 0xb4, int) = 0;
    if (dbg == 0 || ForceVC6Debug != 0) {
        dbg = 0;
    } else {
        dbg = 1;
        if ((entry->flags & 0x400) == 0) {
            regmask = AT(f, 0x80, unsigned);
            useEbx = (regmask & 0x10) != 0;
            useEbp = (regmask & 0x40) != 0;
            if (EbxModified != 0)
                regmask |= 0x10;
            if (CalleeUsedEbp != 0)
                regmask |= 0x40;
            if (regmask != 0) {
                nregs = BvBitCount(regmask) - AT(f, 0x84, int);
                nleft = nregs;
                frame = getmem(5, nregs * 0x10);
            }
        }
    }
    for (t = FIRSTTUP(f); t != 0; t = next) {
        unsigned saved = saveOff;
        unsigned line = t->u.ins.line;

        next = NEXT(t);
        if (line != 0)
            LineNumber = line + f->baseLine;
        switch (KIND(t)) {
        default:
            if ((unsigned)(KIND(t) - 0xd) < 0xf) {
                if (line != 0) {
                    LineOffset = line;
                    LineNumber = f->baseLine + LineOffset;
                }
                off += AT(t, 0x1c, u8);
                if ((TYP(t) & 0xf000) == 0xe000)
                    pushed += 4;
                if (dbg && inSeg == 0)
                    FpoShrinkWrapRegisterOffsetHelper(f, t, nregs, &nleft, (long*)&regmask, frame, off, &shrink);
            }
            break;
        case 0x17:                                                      // pragma: opcodes 0x2f7..0x301
            switch (OPC(t)) {
            case 0x2f7:                                                 // OPPROLOGEND
                if (inProlog != 0) {
                    inProlog = 0;
                    AT(entry, 0x70, int) = off - SEG_OFFSET(entry);
                    if (dbg) {
                        if (useEbx == 0)
                            regmask &= ~0x10u;
                        if (useEbp == 0)
                            regmask &= ~0x40u;
                    }
                }
                break;
            case 0x2f9:                                                 // OPEPILOGSTART
                if (off == 0xffffffff)
                    AT(entry, 0x74, int) = 0;
                else
                    AT(entry, 0x74, int) = off - SEG_OFFSET(entry);
                break;
            case 0x2fa:                                                 // OPBLKSTART
                if ((Globopt_flag == 0 || FWvmSafe != 0) && (Module->flags44c & 0x2000) != 0
                    && t->u.ins.x24.formals != 0)
                    AT(t->u.ins.x24.formals, 4, unsigned) = off;
                break;
            case 0x2fb:                                                 // OPBLKEND
                if ((Globopt_flag == 0 || FWvmSafe != 0) && (Module->flags44c & 0x2000) != 0
                    && t->u.ins.x24.formals != 0)
                    AT(t->u.ins.x24.formals, 8, unsigned) = off;
                break;
            case 0x2fe: {                                               // OPALIGNCODE: pad to the alignment
                unsigned al = t->u.ins.x20.operand ? (unsigned)(size_t)t->u.ins.x20.operand : 0;
                unsigned pad = (al - off) & (al - 1);
                if (pad != 0 && emitPad != 0) {
                    TUPLE* nop = TupMakeInstr(0xa9, 0x8000, TupInsertBefore, t);
                    nop->u.h.iflags |= 2;
                    nop->u.ins.line = 0;
                    AT(nop, 0x1c, u8) = (u8)pad;
                }
                off += pad;
                break;
            }
            case 0x301:                                                 // OPSEGMENT: switch segment
                curSeg = t->u.ins.x20.operand;
                inSeg = 1;
                saveOff = off;
                off = SEG_OFFSET(curSeg);
                AT(f, 0xb4, int) = (int)TupFindNextLabelOrInstr(t)->u.ins.x24.bb;
                AT(f, 0xb8, unsigned) = off;
                break;
            }
            break;
        case 0x18: {                                                    // function entry
            SSR* sym = *(SSR**)t->u.ins.x20.entryInfo;
            curSeg = sym->seg;
            inSeg = 0;
            if (off == 0xffffffff) {
                off = MdmAlignFuncStartForHotPatch((SSR_FUNC*)f, curSeg, SEG_OFFSET(curSeg));
                funcStart = off;
                inProlog = 1;
            }
            SEG_OFFSET(sym) = off;
            if (Wvm_flag != 0)
                off += 0xc;
            break;
        }
        case 0x19:                                                      // function exit
            if (inSeg != 0)
                AT(f, 0xbc, unsigned) = off - AT(f, 0xb8, unsigned);
            if (saveOff != 0xffffffff) {
                saveOff = 0xffffffff;
                off = saved;
            }
            AT(entry, 0x64, int) = off - SEG_OFFSET(entry);
            if (Wvm_flag != 0)
                AT(entry, 0x64, int) -= 0xc;
            AT(entry, 0x68, int) = AT(entry, 0x64, int) - pushed;
            break;
        case 0x1a:
            break;
        case 0x1b: {                                                    // label
            SSR* lbl = (SSR*)t->u.ins.x24.label;
            char cls = AT(lbl, 0x31, char);
            if ((AT(lbl, 0x43, u8) & 4) == 0 || Wvm_flag != 0 || Speed == 0 || Globopt_flag == 0 || FWvmSafe != 0
                || (int)(off & 0x8000000f) < 1) {
L_6de:
                if (cls == 2) {
                    if (OPC(next) == 0xbb && (TYP(next) & 0xfff) == 4) {
                        unsigned pad = -off & 3;
                        if (pad != 0 && emitPad != 0) {
                            TUPLE* nop = TupMakeInstr(0xa9, 0x8000, TupInsertBefore, t);
                            nop->u.ins.line = 0;
                            AT(nop, 0x1c, u8) = (u8)pad;
                        }
                        off += pad;
                    }
                } else if ((cls == 'T' || cls == 'U') && ehTextSeg == 0 && Wvm_flag == 0) {
                    FPARAMREG(f) = AT(f, 0x68, SYM*);
                    FLOCALREG(f) = AT(f, 0x6c, SYM*);
                    if (saveOff == 0xffffffff)
                        saveOff = off;
                    ehTextSeg = 1;
                    curSeg = EncEhTextSeg(entry);
                    if ((entry->flags & 0x20) != 0)
                        curSeg = get_assocseg(entry, curSeg);
                    off = SEG_OFFSET(curSeg);
                }
            } else {
                unsigned pad;
                if (AlignmentWins(t, off) == 0 || curSeg != entry->seg)
                    goto L_6de;
                pad = -off & 0xf;
                if (pad != 0) {
                    if (emitPad != 0) {
                        TUPLE* nop = TupMakeInstr(0xa9, 0x8000, TupInsertBefore, t);
                        nop->u.ins.line = 0;
                        AT(nop, 0x1c, u8) = (u8)pad;
                    }
                    off += pad;
                }
            }
            SEG_OFFSET(lbl) = off;
            lbl->seg = curSeg;
            {
                TUPLE* a;
                for (a = t->u.label.aliases; a != 0; a = NEXT(a)) {
                    SEG_OFFSET(a->u.ins.x24.label) = off;
                    a->u.ins.x24.label->seg = curSeg;
                }
            }
            if (dbg && Globopt_flag != 0 && FWvmSafe == 0) {
                if ((AT(lbl, 0x43, u8) & 1) == 0 || AT(lbl, 0x37, int) != 0 || AT(lbl, 0x3b, int) != 0)
                    shrink = -AT(lbl, 0x37, int);
                else
                    shrink = -1;
            }
            break;
        }
        }
    }
    if (Wvm_flag == 0 && dbg) {
        DbgWriteFrameDataForFunc(f, frame, nregs, funcStart);
        freelst(&Pools[5]);                                             // pool 5 (0x10d0ed1c): freed and its heads reset
        Pools[5].head = 0;
        Pools[5].f08 = 0;
        Pools[5].f04 = 0;
        Pools[5].f10 = 0;
        Pools[5].f0c = 0;
        EncShrinkState[0] = EncShrinkState[1] = EncShrinkState[2] = 0;  // 0x10d0d4c4, 0x10d0d534, 0x10d0d5a4
    }
    FPARAMREG(f) = savedParam;
    FLOCALREG(f) = savedLocal;
}

// 0x10b24b40 EncMainstreamAsm (regs: f stack): splice each inline-asm OPASM tuple list into the main stream, giving
// its memory operands their frame register
// The original inlines TupAlloc(TK_REG) (size 0x20) here, LTCG knowing TupKindSize[TK_REG] == 0x20.
__forceinline static TUPLE* EncAllocFrameReg(void)
{
    TUPLE* r = TupSizeFreeList[0x20];
    if (r != 0) {
        TupSizeFreeList[0x20] = AT(r, 0, TUPLE*);
        goto L_zero;
    }
    r = TupSizeFreeList[0x24];
    if (r == 0)
        return (TUPLE*)getmem(0, 0x20);
    TupSizeFreeList[0x24] = AT(r, 0, TUPLE*);
L_zero:
    AT(r, 0x00, unsigned) = 0; AT(r, 0x04, unsigned) = 0;
    AT(r, 0x08, unsigned) = 0; AT(r, 0x0c, unsigned) = 0;
    AT(r, 0x10, unsigned) = 0; AT(r, 0x14, unsigned) = 0;
    AT(r, 0x18, unsigned) = 0; AT(r, 0x1c, unsigned) = 0;
    return r;
}
void __fastcall EncMainstreamAsm(FUNC* f)
{
    unsigned eflags = f->entry->flags & 0x400;
    TUPLE* end = LASTTUP(f);
    TUPLE* t = FIRSTTUP(f);
    TUPLE* cur;
    TUPLE* p;
    TUPLE* op;

    for (;;) {
        do {
            cur = t;
            if (cur == end)
                return;
            t = NEXT(cur);
        } while (KIND(cur) != 0x16 || OPC(cur) != 0x2ce);
        for (p = cur->u.tl.list; p != 0; p = NEXT(p)) {
            int second;
            if ((p->u.h.iflags & 1) == 0)
                continue;
            if (eflags != 0) {
                for (op = SRC(p); op != 0; op = NEXT(op)) {
                    if (OPC(op) == 0x287) {                             // OPFRAMESIZE becomes a constant
                        OPC(op) = 0x275;
                        AT(op, 0x18, unsigned) = AT(f->entry, 0x60, unsigned);
                        AT(op, 0x1c, unsigned) = 0;
                    }
                }
            }
            op = SRC(p);
            second = 0;
            for (;;) {
                if (op == 0) {
                    if (second)
                        break;
                    op = DST(p);
                    second = 1;
                    if (op == 0)
                        break;
                }
                if ((OPC(op) == 0x27d || OPC(op) == 0x27c) && op->u.mem.sym != 0) {
                    char k = op->u.mem.sym->kind;
                    SYM* fr;
                    if (k == 3 || k == 4 || k == 6)
                        fr = FLOCALREG(f);
                    else if (k == 5)
                        fr = FPARAMREG(f);
                    else
                        goto L_next;
                    {
                        TUPLE* r = EncAllocFrameReg();
                        AT(r, 0x18, SYM*) = &RegSym[fr->key];
                        AT(r, 0x1c, SYM*) = &RegSym[fr->key];
                        AT(r, 8, u8) = TK_REG;
                        AT(r, 4, unsigned) = 0x279;
                        AT(r, 0xa, u16) = 0x1004;
                        op->u.mem.disp -= op->u.leaf.stack_bias;
                        op->u.mem.base = r;
                    }
                }
L_next:
                op = NEXT(op);
            }
        }
        {   // splice cur's list in place of cur
            TUPLE* after = NEXT(cur);
            TUPLE* first = cur->u.tl.list;
            TUPLE* last;
            NEXT(cur) = first;
            PREV(first) = cur;
            if (after != 0) {
                for (last = first; NEXT(last) != 0; last = NEXT(last))
                    ;
                NEXT(last) = after;
                PREV(after) = last;
            }
            cur->u.tl.list = 0;
            NEXT(PREV(cur)) = NEXT(cur);
            PREV(NEXT(cur)) = PREV(cur);
            TupFree(cur);
        }
    }
}

// 0x10b24d70 EncCondCodes (regs: f eax): encode branch condition codes for the machine, remove OPEXITGOTO markers
void __fastcall EncCondCodes(FUNC* f)
{
    TUPLE* end = LASTTUP(f);
    TUPLE* t = FIRSTTUP(f);
    TUPLE* labelTup = 0;

    if (t == end)
        return;
    do {
        unsigned op = OPC(t);
        TUPLE* next = NEXT(t);

        if (op == 0x2c7) {                                              // OPEXITGOTO
            TUPLE* p;
            labelTup = AT(SRC(t)->u.sym.u.ssr, 0x33, TUPLE*);
            NEXT(PREV(t)) = next;
            PREV(NEXT(t)) = PREV(t);
            TupFree(t);
            if ((Module->flags44c & 0x2000) != 0) {
                for (p = PREV(next); p != 0; p = PREV(p)) {
                    if ((p->u.h.iflags & 1) != 0) {
                        if (TupHasFallThrough(p) != 0) {
                            SSR_LABEL* lbl = newlabel();
                            TUPLE* n = TupAlloc(0x1b);
                            n->u.ins.x24.label = lbl;
                            OPC(n) = 0x2f2;
                            lbl->tuple = n;
                            n->u.ins.line = 0;
                            PREV(n) = PREV(next);
                            PREV(next) = n;
                            NEXT(n) = next;
                            NEXT(PREV(n)) = n;
                            AT(n->u.ins.x24.label, 0x43, unsigned) |= 2;
                            AT(n->u.ins.x24.label, 0x43, unsigned) |= 1;
                        }
                        break;
                    }
                }
            }
        } else if (op != 0x2c6 && KIND(t) == 0x12
                   && (t->u.br.ccsetters != 0
                       || (op > 0x315 && op < 0x477 && op != 0x381 && op != 0x399 && op != 0x408 && op != 0x409))
                   && Wvm_flag == 0) {
            u8 b = *(u8*)&TYP(t);
            *((u8*)&TYP(t)) = ((TupCCEncode[b & 0xf] ^ b) & 0xf) ^ b;
        }
        t = next;
    } while (t != end);
    if (labelTup != 0) {
        AT(AT(labelTup, 0x24, void*), 0x43, unsigned) |= 2;
        AT(AT(labelTup, 0x24, void*), 0x43, unsigned) |= 1;
    }
}

// 0x10b24ee0 EncLengthenBranches (regs: f stack): iterate offsets, growing short branches that no longer reach
void __fastcall EncLengthenBranches(FUNC* f)
{
    SSR* seg0 = f->entry->seg;
    unsigned off = 0;
    SSR* curSeg = 0;
    unsigned char pass = 0;

    do {
        int changed = 0;
        long adj = 0;
        TUPLE* t;
        TUPLE* next;

        pass++;
        t = FIRSTTUP(f);
        if (t == 0)
            return;
        do {
            next = NEXT(t);
            if (KIND(t) == 0x18) {
                SSR* sym = *(SSR**)t->u.ins.x20.entryInfo;
                off = SEG_OFFSET(sym);
                curSeg = sym->seg;
            } else if (KIND(t) == 0x17) {
                if (OPC(t) == 0x2fe) {
                    unsigned al = (unsigned)(size_t)t->u.ins.x20.operand;
                    off = (off + al - 1) & ~(al - 1);
                } else if (OPC(t) == 0x301) {
                    curSeg = t->u.ins.x20.operand;
                    off = SEG_OFFSET(curSeg);
                }
            } else {
                if ((t->u.h.iflags & 1) == 0) {
                    if (KIND(t) == 0x1b) {
                        SSR* lbl = (SSR*)t->u.ins.x24.label;
                        char cls = AT(lbl, 0x31, char);
                        if ((cls == 'T' || cls == 'U') && Wvm_flag == 0)
                            curSeg = EncEhTextSeg(f->entry);
                        if ((AT(lbl, 0x43, u8) & 4) == 0 || Wvm_flag != 0 || Speed == 0 || Globopt_flag == 0
                            || FWvmSafe != 0 || (int)(off & 0x8000000f) < 1
                            || AlignmentWins(t, off) == 0 || curSeg != seg0) {
                            if (cls == 2 && OPC(NEXT(t)) == 0xbb && (TYP(NEXT(t)) & 0xfff) == 4) {
                                off = (off + 3) & ~3u;
                                goto L_8c;
                            }
                        } else {
                            off = (off + 0xf) & ~0xfu;
L_8c:
                            if (off != SEG_OFFSET(lbl))
                                changed = 1;
                        }
                        SEG_OFFSET(lbl) = off;
                        AT(AT(lbl, 0x33, TUPLE*), 0x1c, u8) = pass;
                    }
                } else {
                    off += AT(t, 0x1c, u8);
                }
                if (KIND(t) == 0x12) {
                    long d;
                    if (Wvm_flag != 0)
                        d = WvmMdAdjustBranchLength(t, off, pass, adj);
                    else
                        d = MdAdjustBranchLength(t, off, pass, adj, curSeg);
                    adj += d;
                    off += d;
                    if (d != 0 && !changed)
                        changed = 1;
                }
            }
            t = next;
        } while (next != 0);
        if (!changed)
            return;
    } while (1);
}

// 0x10b25140 EncExpandLateIntrins (regs: f ebx): expand the intrinsics that were kept as OPHARDINTRIN until now
void __fastcall EncExpandLateIntrins(FUNC* f)
{
    TUPLE* t = FIRSTTUP(f);

    while (t != 0) {
        TUPLE* next = NEXT(t);
        if (OPC(t) == 0x298) {
            if (t->u.ins.line != 0) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            CgiExpandHardIntrin(f, t);
            NEXT(PREV(t)) = NEXT(t);
            PREV(NEXT(t)) = PREV(t);
            TupFree(t);
        }
        t = next;
    }
}
