// c2.dll list.obj (F:\SP\vctools\compiler\utc\src\P2\list.c): the assembly listing (-FA) printer. LiListFunction
// walks one function's tuple stream and prints labels, instructions (through MdPrintInstr, native, or
// WvmMdPrintInstr), optional source lines (-FAs), code bytes (-FAc) and flow-graph block headers (-FAf); the
// module-level entry points print the PUBLIC/EXTRN/COMM lines, the initialised data and the SEGMENT headers
// through the LiFuncTable (LiMdNativeFuncTable / LiMdWvmFuncTable in mdlist.obj / mdlistw.obj).
// First draft (see list.md): functions in original address order, each with its VA. Prototypes follow c2sigs;
// the register conventions c2 gave the helpers are noted where read.
#include "c2.h"
#include <stdio.h>
#include <stdarg.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4005 4146 4057 4100)
#define ICE_FILE C2_SRCDIR L"list.c"

// ---- c2.h: SSR field overlays used here (SSR_COMMON covers +0..+0x32; the rest by raw offset) ----
#define SSR_KINDB(s)    (*(u8*)((char*)(s) + 0x30))         // cls: 1 data, 4 function
#define SSR_ATTR(s)     (*(u32*)((char*)(s) + 0x37))        // bits 5-8 segclass, 10 dllimport, 14-16 sclass
#define SSR_SEGPOS(s)   (*(int*)((char*)(s) + 0x3f))        // segment symbols: the current offset the listing has reached
#define SSR_SEGALIGN(s) (*(int*)((char*)(s) + 0x43))        // segment symbols: alignment
#define SSR_SEGCLASS(s) (*(char**)((char*)(s) + 0x3b))      // segment symbols: class name ('CODE', 'DATA', ...)
#define SSR_SEGKIND(s)  (*(s8*)((char*)(s) + 0x4c))         // segment symbols: 0 plain, 2 PUBLIC, 6 COMMON, 7 COMDAT
#define SSR_SEGPARENT(s) (*(SSR**)((char*)(s) + 0x57))      // COMDAT segment: the section it belongs to (when +0x5b != 5)
#define SSR_SEGPK(s)    (*(u8*)((char*)(s) + 0x5b))
#define SSR_SIZE2(s)    (*(int*)((char*)(s) + 0x63))        // data: the element size when attr bit 18 is set
#define SSR_TOKEN(s)    (*(u32*)((char*)(s) + 0x47))        // data: metadata token
#define SSR_FTOKEN(s)   (*(u32*)(*(char**)((char*)(s) + 0x4c) + 0x10))   // function: metadata token
#define SSR_LISTED      0x02                                // fl32: printed already
#define SSR_PUBLICFLAG  0x04                                // fl32: visible outside the module
#define SSR_SEGCLS_MASK 0x1e0                               // attr: segclass field
// ---- il.h: TUPLE overlays used here (kinds TK_ENTRY 0x18, TK_BLOCK 0x1a, TK_LABEL 0x1b; the stream is chained by next) ----
#define TUP_NEXT(t)     ((t)->u.h.next)
#define TUP_KIND(t)     ((t)->u.h.kind)
#define TUP_ISINSTR(t)  ((t)->u.h.iflags & 1)
#define TUP_LINE(t)     (*(u16*)((char*)(t) + 0x14))        // INSTRHDR.line / TK_LABEL line, relative to FUNC.baseLine
#define TUP_P(t, off)   (*(void**)((char*)(t) + (off)))
#define TUP_U(t, off)   (*(u32*)((char*)(t) + (off)))
#define TK_PRAGMA_      0x17
#define TK_ENTRY_       0x18
#define TK_EXIT_        0x19
#define TK_BLOCK_       0x1a
#define TK_LABEL_       0x1b
#define OP_SCENARIO_DEAD 0x301                              // TK_PRAGMA opcode: the code below is dead in the PGO scenario
// ---- il.h: FUNC overlays used here ----
#define FUNC_ALTPARAM(f) (*(SYM**)((char*)(f) + 0x68))      // the EH funclet's frame registers (LiPrintLabel copies them over 0x60/0x64)
#define FUNC_ALTLOCAL(f) (*(SYM**)((char*)(f) + 0x6c))
#define FUNC_NOPROBES(f) ((*(u8*)((char*)(f) + 0xae)) & 1)  // flags2 byte +0xae bit 0: no PGO probes in this function
#define FUNC_PGOFLAGS(f) ((*(u8*)((char*)(f) + 0xac)) & 0x10)   // FUNC.flags bit 4 (__asm): the PGO counts are unusable
#define SSR_B0(s)       (*(u32*)((char*)(s) + 0xb0))        // function SSR: 0x400 external PGO thunk, bit 11 probes already inserted
#define SSR_CG(s)       (*(char**)((char*)(s) + 0x88))      // function SSR: call-graph node; +0xa6 = the PGO probe flavour

// ---- list.h: the source-record and line-number types of the -FAs listing ----

#define II_SIZE(i)      (*(u16*)((char*)(i) + 0xc))         // data: bytes per element
#define II_DATA(i)      ((char*)(i) + 0xe)                  // data: the element (1/2/4/8 bytes, float, double, long double)
#define II_COUNT(i)     (*(int*)((char*)(i) + 0x1a))        // data: repeat count
#define II_SYMSIZE(i)   (*(char*)((char*)(i) + 0x10))       // symbol address: size byte (MdGetSymStorageSz argument)
#define II_ALIGN(i)     (*(char*)((char*)(i) + 8))

// ---- forward prototypes (address order) ----

// LTCG inlines callees that c2 calls (our probe has far fewer call sites): bracket such callers.
#define NOINL           __pragma(inline_depth(0))
#define INL             __pragma(inline_depth())

// LiPrint's return is the byte count; the listing keeps the running column in colCur
#define LI(...)         (colCur += LiPrint(__VA_ARGS__))
#define LI_NL()         (colCur = 0, LiPrint(szNewline))

// 10b885d0: (re)open the listing file when the module changed (the module's name 0x2b8; stdout when it is empty)
void __fastcall LiSetFile(void)
{
    FILE* f;

    if (LiFileModule == Module)
        return;
    LiFileModule = Module;
    if (LiAsmFile != 0 && (FILE*)LiAsmFile != &__iob_func()[1])
        fclose((FILE*)LiAsmFile);
    if (Module->listingName != 0) {
        LiAsmFile = 0;
        if (_wfopen_s((FILE**)&LiAsmFile, Module->listingName, L"at") != 0)
            io_fatal(0x53, Module->listingName, GetMsgW(0xd2));
    } else {
        LiAsmFile = (int)&__iob_func()[1];
    }
}

// 10b88680: printf a wide string to the listing, converted to the module's code page (UTF-8 under -FAu)
int __cdecl LiPrintW(unsigned short const* fmt, ...)
{
    wchar_t wbuf[0x100];
    wchar_t* w = wbuf;
    int n, cp, mb;
    char* out;
    va_list ap;

    if (LiFileModule != Module)
        LiSetFile();
    va_start(ap, fmt);
    n = _vsnwprintf_s(wbuf, 0x100, -1, fmt, ap);
    if (n == -1) {
        w = (wchar_t*)_alloca(0x2040);
        _vsnwprintf_s(w, 0x101e, -1, fmt, ap);
    }
    if (Module->flags44c & 0x40) {
        mb = UncMaxStrLenInCodepage(0xfde9, w);
        out = (char*)_alloca(mb);
        WideCharToMultiByte(0xfde9, 0, w, -1, out, mb, 0, 0);
    } else {
        mb = UncMaxStrLenInCodepage(0, w);
        out = (char*)_alloca(mb);
        WideCharToMultiByte(0, 0, w, -1, out, mb, 0, 0);
    }
    return fprintf((FILE*)LiAsmFile, out);
}

// 10b88780: printf to the listing
int __cdecl LiPrint(char const* fmt, ...)
{
    va_list ap;

    if (LiFileModule != Module)
        LiSetFile();
    va_start(ap, fmt);
    return vfprintf((FILE*)LiAsmFile, fmt, ap);
}

// 10b887b0: reset the listing output and pick the target table (Wvm modules rename the standard segments)
void __fastcall LiInit(void)
{
    if (LiAsmFile != 0 && (FILE*)LiAsmFile != &__iob_func()[1])
        fclose((FILE*)LiAsmFile);
    LiAsmFile = (int)&__iob_func()[1];
    if (Module != 0 && (Module->flags454 & 0x80)) {
        LiFuncTable = &LiMdWvmFuncTable;
        TextName = ".text";
        DataName = ".data";
        ConstName = ".rdata";
        BssName = ".bss";
        return;
    }
    LiFuncTable = &LiMdNativeFuncTable;
}

// 10b88840: the listing's header comment
void __fastcall LiModuleBegin(unsigned short* name)
{
    char bom[4];

    bom[0] = (char)0xef; bom[1] = (char)0xbb; bom[2] = (char)0xbf; bom[3] = 0;
    if (!(Module->flags44c & 1))
        return;
    Listing = 1;
    LiInit();
    CommentChar = ';';
    if (Module != 0 && (Module->flags44c & 0x40))
        LiPrint(bom);
    LI("%c", CommentChar);
    LiPrint(" Listing generated by %s ", "Microsoft (R) Optimizing Compiler Version 14.00.50727.762");
    LI_NL();
    LI_NL();
    LiFuncTable->ModuleBegin(name);
}

// 10b88910: finish every module's listing and close the source files it opened
void __fastcall LiModuleEnd(void)
{
    int i;

    for (Module = ModListHead; Module != 0; Module = Module->next) {
        Modulename = Module->name;
        if (Module->flags44c & 1) {
            LiFuncTable->ModuleEnd();
            if (Module->flags44c & 0x10) {
                for (i = 0; i < LiOpenSrcCount; i++)
                    if (LiOpenSrc[i]->isOpen)
                        fclose(LiOpenSrc[i]->file);
            }
            Module->flags44c &= ~0x80u;
            if ((FILE*)LiAsmFile != &__iob_func()[1])
                fclose((FILE*)LiAsmFile);
        }
    }
}

// 10b889e0: list one function: its labels, every instruction (with -FAs source lines, -FAc code bytes, -FAf block headers)
void __fastcall LiListFunction(FUNC* f)
{
    __int64 entered;
    long codePos;               // the running code offset the -FAc column prints (Ghidra's local_20)
    unsigned long fileLine;     // the source line last printed
    int segFlag;                // set once the EH funclet's segment was started
    TUPLE* t;
    TUPLE* next;
    TUPLE* p;
    TUPLE* a;
    BLOCK* b;
    BLOCK* prev;
    GREDGE* e;
    FUNC* ef;
    SYM* savedParam;
    SYM* savedLocal;
    int pogoThunk;
    long r;

    savedParam = f->paramFrameReg;      // LiPrintLabel repoints these for EH funclets; restored at the end
    savedLocal = f->localFrameReg;
    segFlag = 0;
    if (!(Module->flags44c & 1))
        return;
    LiDumpFuncOpts();
    LiFuncTable = (Wvm_flag != 0) ? &LiMdWvmFuncTable : &LiMdNativeFuncTable;
    if (Module->flags44c & 0x10)
        LiInitLineNumberList(f);
    if (Module->flags44c & 0x20) {                  // -FAf: a minimal flow graph for the Block(n) headers
        if (PogoFlag == 2 && FUNC_PGOFLAGS(f))
            PogoHaveCounts = 0;
        FgBuildFlowGraphMinimal(f);
        for (b = (BLOCK*)f->fg->g.last; b != 0 && (prev = (BLOCK*)b->n.prev) != 0; b = (BLOCK*)b->n.prev) {
            e = b->n.succs;
            if (e == 0 || e->next_succ != 0 || b->n.next != e->dst) {
                // not a single fall-through successor: an empty block with no predecessors that only holds the exit goes
                if (b->n.preds == 0 && TUP_KIND(TUP_NEXT(b->first)) == TK_EXIT_ &&
                    TupFindNextLabelOrInstrBB(b->first) == 0) {
                    FgMergeBlock(f, prev, b);
                    b = prev;
                }
            } else {
                if (TupFindNextLabelOrInstrBB(b->first) != 0) {
                    p = TUP_NEXT(b->end);
                    while (!TUP_ISINSTR(p) && TUP_KIND(p) != TK_LABEL_ && TUP_KIND(p) != TK_BLOCK_ &&
                           TUP_KIND(p) != TK_EXIT_)
                        p = TUP_NEXT(p);
                    if (TUP_KIND(p) != TK_BLOCK_ && TUP_KIND(p) != TK_EXIT_)
                        continue;
                }
                FgMergeBlock(f, b, (BLOCK*)b->n.next);
            }
        }
        FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
        if (PogoFlag != 2 || PogoHaveCounts == 0)
            FgWeightFlowGraph(f);
    }
    codePos = -1;
    IsVirtualLineNumber = 0;
    fileLine = 0;
    LineNumber = 0;
    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = next) {
        if ((Module->flags44c & 0x20) && TUP_KIND(t) == TK_BLOCK_ && TUP_P(t, 0x20) != 0 &&
            ((BLOCK*)TUP_P(t, 0x20))->number > 0)
            LiPrintBlock((BLOCK*)TUP_P(t, 0x20), 0);
        if (TUP_ISINSTR(t)) {
            if (TUP_LINE(t) != 0) {
                { struct tagSOURCEHASH* hash; LineNumber = LinVirtualToPhysicalExtended(TUP_LINE(t) + f->baseLine, (unsigned short**)&Filename, &hash); }
                if (LiFSetNewFile())
                    fileLine = 0;
            }
            if (fileLine != (unsigned long)LineNumber) {
                fileLine = LineNumber;
                if (!(Module->flags44c & 0x10)) {
                    LiPrint("; Line %ld", LineNumber);
                    LI_NL();
                } else if (LiLineCursor != 0 && LiLineList != 0) {
                    LiPrintRangeSrcLines(LiGetPrevLine(fileLine) + 1, fileLine);
                }
            }
            next = TUP_NEXT(LiPrintInstr(t, &codePos));      // (a prefix pair is printed together: the call returns the last tuple)
            continue;
        }
        next = TUP_NEXT(t);
        switch (TUP_KIND(t)) {
        case TK_PRAGMA_:
            if (t->u.h.opcode == OP_SCENARIO_DEAD) {
                LI_NL();
                LI("%c", CommentChar);
                LiPrint(" Scenario dead code below");
                LI_NL();
            }
            break;
        case TK_ENTRY_:
            ef = (FUNC*)TUP_P(t, 0x20);
            pogoThunk = (((SSR*)ef->entry)->attr >> 14) & 1;
            if (Wvm_flag == 0) {
                codePos = ((SSR*)f->entry)->offset;
                LiMdFuncBegin(ef);
            } else
                WvmMdFuncBegin(ef);
            if (PogoMasterFlag == 1 && !FUNC_NOPROBES(ef) && pogoThunk) {
                if (SSR_B0(ef->entry) & 0x400) {
                    LiStartComment();
                    LI(" External Pogo thunk for ");
                    LiPrintFeSym((SSR*)ef->entry);
                    LI_NL();
                } else if (PogoFlag == 1 && !((SSR_B0(ef->entry) >> 11) & 1)) {
                    LiStartComment();
                    LiPrint(" %s probes", PogoProbeFlavorNames[*(u16*)(SSR_CG(ef->entry) + 0xa6)]);
                    LI_NL();
                }
            }
            if (PogoFlag == 2 && pogoThunk && !FUNC_NOPROBES(ef)) {
                PogoCurCallSite = &PogoCallSite;
                PogoGetProfileCount(0, &entered);
                LiStartComment();
                LiPrint(" %I64u dynamic instrs", PogoFuncDynamicInstr);
                LI_NL();
                LiStartComment();
                LiPrint(" entered %I64u times", entered);
                LI_NL();
            }
            for (a = (TUPLE*)TUP_P(t, 0x24); a != 0; a = TUP_NEXT(a)) {      // the register-passed parameters
                if (TUP_KIND(a) == TK_REG && !(*(u8*)((char*)a + 0x14) & 0x20) &&
                    *(u8*)((char*)TUP_P(a, 0x18) + 4) != 1) {
                    LI("%c", CommentChar);
                    LI(" ");
                    LiPrintBeSym((SYM*)TUP_P(a, 0x18));
                    LiPrint(" = %s", RegName[*(int*)((char*)TUP_P(a, 0x1c) + 0x1c)]);
                    LI_NL();
                }
            }
            if (Wvm_flag != 0)
                codePos += 0xc;
            if (TUP_LINE(t) != 0) {
                { struct tagSOURCEHASH* hash; LineNumber = LinVirtualToPhysicalExtended(TUP_LINE(t) + f->baseLine, (unsigned short**)&Filename, &hash); }
                if (LiFSetNewFile())
                    fileLine = 0;
            }
            break;
        case TK_EXIT_:
            if (segFlag != 0 && (symSegCur == 0 || symSegCur->module == Module))
                symSegCur = LiFuncTable->SegEnd(symSegCur);
            LiFuncTable->FuncEnd();
            break;
        case TK_LABEL_:
            codePos = LiPrintLabel(f, t, &segFlag, &fileLine);
            for (p = (TUPLE*)TUP_P(t, 0x2c); p != 0; p = TUP_NEXT(p))       // labels merged into this one
                LiPrintLabel(f, p, &segFlag, &fileLine);
            break;
        }
    }
    f->paramFrameReg = savedParam;
    f->localFrameReg = savedLocal;
    IsVirtualLineNumber = 1;
    freememInl(7);                                  // the per-function listing pool (freelist + zero the caches)
    if (Module->flags44c & 0x20)
        FgFreeExistingGraph(f);
}

// 10b89080: print a code label (with its source line); the first label of an EH funclet also opens its segment.
// Returns the label's code offset (SSR+0x18). Regs: f eax, label ebx, segFlag ecx, lastLine stack.
long __fastcall LiPrintLabel(FUNC* f, TUPLE* label, int* segFlag, unsigned long* lastLine)
{
    SSR* seg;
    SSR* sym;
    int c;
    long off;

    sym = (SSR*)TUP_P(label, 0x24);                 // the label's SSR
    c = (signed char)sym->subcls;                   // 'T' 'U': C++ EH funclet labels
    if ((c == 'T' || c == 'U') && *segFlag == 0 && Wvm_flag == 0) {
        f->paramFrameReg = FUNC_ALTPARAM(f);        // the funclet addresses its frame through the saved registers
        f->localFrameReg = FUNC_ALTLOCAL(f);
        *segFlag = 1;
        if (!(f->entry->flags & 0x20)) {
            SSR* base = ((SSR*)f->entry->seg);
            if (SSR_SEGPK(base) == 7)
                base = SSR_SEGPARENT(base);
            seg = build_ehtext_segm(base);
        } else {
            SSR* base = ((SSR*)f->entry->seg);
            if (SSR_SEGPK(base) == 7 + 0)               // (cmp [+0x4c], 7 / [+0x5b], 5 in the original: the COMDAT parent)
                base = SSR_SEGPARENT(base);
            seg = get_assocseg((SSR*)f->entry, build_ehtext_segm(base));
        }
        if (seg == 0)
            seg = symSegCur;
        else if (seg->module == Module)
            seg = LiFuncTable->SegDef(seg, 0);
        symSegCur = seg;
    }
    off = sym->offset;
    if (TUP_LINE(label) != 0) {
        { struct tagSOURCEHASH* hash; LineNumber = LinVirtualToPhysicalExtended(TUP_LINE(label) + f->baseLine, (unsigned short**)&Filename, &hash); }
        if (LiFSetNewFile())
            *lastLine = 0;
    }
    if (*lastLine != (unsigned long)LineNumber) {
        *lastLine = LineNumber;
        if ((Module->flags44c & 0x10) != 0) {
            if (LiLineCursor != 0 && LiLineList != 0)
                LiPrintRangeSrcLines(LiGetPrevLine(*lastLine) + 1, *lastLine);
        } else {
            LiPrint("; Line %ld", LineNumber);
            LI_NL();
        }
    }
    if (TUP_P(label, 0x24) != 0)
        LI("%s", list_namestring((SSR*)TUP_P(label, 0x24)));
    LiPrint(":");
    LI_NL();
    return off;
}

// 10b89220: "; Function compile flags: /Ot /Oy ..." (the options in force for this function)
void __fastcall LiDumpFuncOpts(void)
{
    char opts[0x32];

    LI("%c", CommentChar);
    LiPrint(" Function compile flags: ");
    strcpy_s(opts, 0x32, "/O");
    strcat_s(opts, 0x32, (Globopt_flag != 0 && FWvmSafe == 0) ? "g" : "d");
    strcat_s(opts, 0x32, (Speed != 0) ? "t" : "s");
    if (Precision_flag != 0)
        strcat_s(opts, 0x32, "p");
    if (Fpo_flag != 0)
        strcat_s(opts, 0x32, "y");
    if (Runtime_checks != 0) {
        strcat_s(opts, 0x32, " /RTC");
        if (RTC_ShorteningConvert != 0)
            strcat_s(opts, 0x32, "c");
        if (RTC_StackVerify != 0)
            strcat_s(opts, 0x32, "s");
        if (RTC_Uninit != 0)
            strcat_s(opts, 0x32, "u");
    }
    if (RTC_GZFlag != 0)
        strcat_s(opts, 0x32, " /GZ");
    if (EnC_build != 0)
        strcat_s(opts, 0x32, " /ZI");
    if (EnC_rebuild != 0)
        strcat_s(opts, 0x32, " /ZX");
    LiPrint("%s\n", opts);
}

// 10b893d0: read source line `line` of the current file into buf (0x800 bytes); returns 1 when the line is longer
// than the buffer (the caller calls again for the rest). Regs: buf esi, line edi.
int __fastcall LiGetSrcLine(char* buf, unsigned long line)
{
    char* p;
    int n;

    if (LiCurSrc->injected) {
        _snprintf_s(buf, 0x800, -1, "Injected code %S", LiCurSrc->name);
        return 0;
    }
    if (line <= LiSrcPosLine) {                     // going backwards: forget the one-line cache
        LiSrcPosLine = 0;
        LiSrcPos = 0;
    }
    if (LiSrcLine >= line) {                        // rewind to the cached position (or the start)
        fseek(LiSrcFile, LiSrcPos, 0);
        LiSrcLine = LiSrcPosLine;
    }
    for (;;) {
        if (LiSrcLine == line) {                    // positioned: the next fgets reads this line
            if (LiSrcPosLine == 0) {
                LiSrcPos = ftell(LiSrcFile);
                LiSrcPosLine = line;
            }
            p = strchr(buf, '\r');
            if (p != 0) {
                *p = '\n';
                p[1] = 0;
            }
            return 0;
        }
        if (fgets(buf, 0x800, LiSrcFile) == 0)
            break;
        if (strchr(buf, '\n') == 0) {               // no newline: a partial read or the last line
            n = (int)strlen(buf);
            if (n == 0x7ff) {
                if (LiSrcLine == line - 1)
                    return 1;
                LiSrcLine--;
            } else {
                buf[n] = '\n';
                buf[n + 1] = 0;
                return 0;
            }
        }
        LiSrcLine++;
    }
    buf[0] = 0;
    return 0;
}

// 10b89510: the largest listed line number below `line` (the line after which the range printing resumes)
unsigned long __fastcall LiGetPrevLine(unsigned long line)
{
    LILINE* p;
    LILINE* n;

    if (LiLineList->line == line)
        return LiLineList->line - 1;
    if (LiLineCursor->line >= line)
        LiLineCursor = LiLineList;
    n = LiLineCursor;
    p = n->next;
    while (p->line < line) {
        n = p;
        p = n->next;
        LiLineCursor = n;
    }
    return LiLineCursor->line;
}

// 10b89560: "; Block(n) Count(..) In(..) Out(..) Instrs(n) Bytes(n)" header (-FAf). Regs: b edi.
void __fastcall LiPrintBlock(BLOCK* b, long unused)
{
    TUPLE* t;
    int instrs, bytes;
    GRNODE* n;
    GREDGE* e;

    instrs = 0;
    bytes = 0;
    for (t = (TUPLE*)TUP_NEXT(b->first); t != b->end; t = TUP_NEXT(t)) {
        if (TUP_ISINSTR(t) && t->u.h.opcode != 0 && t->u.h.opcode < 0x273) {
            instrs++;
            bytes += csize(t);
        }
    }
    LI_NL();
    LI("%c", CommentChar);
    LI(" Block(%d)", b->number);
    if (PogoFlag == 2 && b->has_count)
        LI(" Count(%I64d)", b->count);
    if (b->n.preds != 0) {
        LI(" In(");
        for (e = b->n.preds; e != 0; e = e->next_pred) {
            LI("%d", ((BLOCK*)e->src)->number);
            if (e->next_pred != 0)
                LI(",");
        }
        LI(")");
    }
    if (b->n.succs != 0) {
        LI(" Out(");
        for (e = b->n.succs; e != 0; e = e->next_succ) {
            LI("%d", ((BLOCK*)e->dst)->number);
            if (e->next_succ != 0)
                LI(",");
        }
        LI(")");
    }
    LiPrint(" Instrs(%d) Bytes(%d)", instrs, bytes);
    LI_NL();
    LI_NL();
}

// 10b89750: print source lines from..to as "; %-5lu: text" comments (-FAs)
void __fastcall LiPrintRangeSrcLines(unsigned long from, unsigned long to)
{
    char buf[0x808];
    char more;

    LI_NL();
    for (; from <= to; from++) {
        more = LiGetSrcLine(buf, from) == 0;
        if (buf[0] == 0)
            return;
        LI("%c", CommentChar);
        LI(" %-5lu: %s", from, buf);
        while (!more && buf[0] != 0) {              // a line longer than the buffer: print the remainder
            more = LiGetSrcLine(buf, from) == 0;
            LI("%s", buf);
        }
    }
    LI_NL();
}

// 10b89850: make the record of Filename the current source (open its file, evict the least recently used of 10)
void __fastcall LiSetCurSource(unsigned short* name)
{
    LISRC* r;
    u16* fn;
    int i;

    fn = Filename;                                  // (the 14.00 body reads the global; the stack argument is not used)
    if (LiCurSrc != 0) {                            // save the position of the source we are leaving
        LiCurSrc->lines = LiLineList;
        LiCurSrc->curLine = LiSrcLine;
    }
    for (r = LiSrcList; ; r = r->next) {
        LiCurSrc = r;
        if (r == 0)
            break;
        if (r->name == fn || wcscmp(r->name, fn) == 0) {
            if (r->isOpen) {                        // already open: move it to the newest slot
                for (i = 0; LiOpenSrc[i] != r; i++)
                    ;
                for (; i < LiOpenSrcCount - 1; i++)
                    LiOpenSrc[i] = LiOpenSrc[i + 1];
                LiOpenSrc[i] = r;
                goto set;
            }
            break;
        }
    }
    r = LiCurSrc;
    if (LiOpenSrcCount > 9) {                       // all 10 slots used: close the oldest
        if (LiOpenSrc[0]->isOpen)
            fclose(LiOpenSrc[0]->file);
        LiOpenSrc[0]->isOpen = 0;
        LiOpenSrcCount--;
        for (i = 0; i < 9; i++)
            LiOpenSrc[i] = LiOpenSrc[i + 1];
    }
    if (r == 0) {                                   // first time we see this file
        r = (LISRC*)getmem(4, 0x18);
        LiCurSrc = r;
        r->next = LiSrcList;
        r->name = fn;
        r->lines = 0;
        LiSrcList = r;
    }
    if (*fn == '*') {                               // compiler-injected code: no file
        r->isOpen = 0;
        r->injected = 1;
    } else {
        r->file = _wfsopen(fn, L"rb", 0x40);
        if (r->file == 0) {
            int* m;
            u16* msg;
            preload_msgs();
            for (m = MSGTAB; *m != 0 && *m != 0xd4; m += 2)
                ;
            msg = (u16*)m[1];
            if (msg == 0)
                msg = L"";
            io_fatal(0x53, r->name, msg);
        }
        r->isOpen = 1;
        r->injected = 0;
    }
    r->curLine = 0;
    LiOpenSrc[LiOpenSrcCount++] = r;
    LiSrcPos = 0;
    LiSrcPosLine = 0;
set:
    LiSrcFile = r->file;
    LiLineCursor = r->lines;
    LiLineList = r->lines;
    LiSrcLine = r->curLine;
}

// 10b89ad0: insert a line number into the ascending list of lines the function uses. Regs: line esi.
void __fastcall LiAddLineNum(unsigned long line)
{
    LILINE* p;
    LILINE* n;

    if (LiLineList == 0 || LiLineList->line > line) {   // new head
        LiLineCursor = (LILINE*)getmem(7, 8);
        LiLineCursor->line = line;
        LiLineCursor->next = LiLineList;
        LiLineList = LiLineCursor;
        return;
    }
    if (LiLineCursor->line > line)
        LiLineCursor = LiLineList;
    for (n = LiLineCursor->next; n != 0 && n->line <= line; n = n->next)
        LiLineCursor = n;
    if (LiLineCursor->line != line) {
        p = (LILINE*)getmem(7, 8);
        p->line = line;
        p->next = LiLineCursor->next;
        LiLineCursor->next = p;
        LiLineCursor = p;
    }
}

// 10b89b60: collect every source line the function's instructions map to (-FAs)
void __fastcall LiInitLineNumberList(FUNC* f)
{
    LISRC* r;
    TUPLE* t;
    unsigned long last;
    struct tagSOURCEHASH* hash[2];

    LiLineCursor = 0;
    LiLineList = 0;
    LiSrcPos = 0;
    LiSrcPosLine = 0;
    for (r = LiSrcList; r != 0; r = r->next)
        r->lines = 0;
    last = 0;
    LineNumber = 0;
    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = TUP_NEXT(t)) {
        if (TUP_LINE(t) != 0 && TUP_KIND(t) != TK_PRAGMA_) {
            LineNumber = LinVirtualToPhysicalExtended(TUP_LINE(t) + f->baseLine, (unsigned short**)&Filename, &hash[0]);
            if (LiFSetNewFile()) {
                LiAddLineNum(LineNumber - 1);
                last = 0;
            }
            if (last != (unsigned long)LineNumber) {
                last = LineNumber;
                LiAddLineNum(LineNumber);
            }
        }
    }
}

// 10b89c20: print a front-end symbol's name. Regs: s eax.
void __fastcall LiPrintFeSym(SSR* s)
{
    if (s != 0)
        LI("%s", list_namestring(s));
}

// 10b89c50: print a back-end symbol: its front-end name, or tv<n> for a compiler temporary. Regs: s eax.
void __fastcall LiPrintBeSym(SYM* s)
{
    if (s == 0)
        return;
    if (s->base != 0)
        s = s->base;
    if (s->ssr == 0)                                // a compiler temporary
        LI("tv%d", s->key);
    else
        LI("%s", list_namestring(s->ssr));
}

// 10b89ca0: pad with tabs and spaces up to column col (a single space when already past it). Regs: col eax.
void __fastcall LiSetColumn(int col)
{
    int n, toTab;

    if (col <= colCur) {
        LI(" ");
        return;
    }
    n = col - colCur;
    toTab = 8 - (colCur % 8);
    if (toTab <= n && toTab != 0) {
        n -= toTab;
        LiPrint("\t");
        colCur += toTab;
    }
    for (; n >= 8; n -= 8) {
        LiPrint("\t");
        colCur += 8;
    }
    while (n-- > 0)
        LI(" ");
}

// 10b89d50: indent by n columns (tabs when they fit). Regs: n eax.
void __fastcall LiIndent(int n)
{
    int toTab;

    toTab = 8 - ((colCur > 8) ? (colCur % 8) : colCur);
    if (toTab <= n) {
        n -= toTab;
        LiPrint("\t");
        colCur += toTab;
        for (; n >= 8; n -= 8) {
            LiPrint("\t");
            colCur += 8;
        }
    }
    while (n-- > 0)
        LiPrint(" ");
}

// 10b89de0: ";" at the current column
void __fastcall LiStartComment(void)
{
    LI("%c", CommentChar);
}

// 10b89e00: move to column col and start a comment there. Regs: col eax.
int __fastcall LiNextComment(int col)
{
    LiSetColumn(0x38);
    LI("%c", CommentChar);
    LI(" ");
    return 0;
}

// 10b89e40: ", <undecorated name>" (or a new "; <name>" comment when first) for a decorated C++ symbol.
// Regs: first ecx, sym stack.
int __fastcall LiUndnameComment(int first, SSR* s)
{
    char narrow[0x1024];
    char* name;

    if (!(Module->flags44c & 0x40)) {               // not -FAu: undecorate to wide, back to the ANSI code page
        name = cxx_undname_aux(s->name, 0, 1);
        MultiByteToWideChar(0xfde9, 0, name, -1, Tmp_wbufname, 0x1020);
        if (Tmp_wbufname[0] == 0)
            return first;
        WideCharToMultiByte(0, 0, Tmp_wbufname, -1, narrow, 0x1020, 0, 0);
        if (first != 0)
            first = LiNextComment(first);
        else
            LI(", ");
        LI("%s", narrow);
        return first;
    } else {
        name = cxx_undname_aux(s->name, 0, 1);
        if (*name == 0)
            return first;
        if (first != 0)
            first = LiNextComment(first);
        else
            LI(", ");
        LI("%s", name);
        return first;
    }
}

// 10b89f70: print one instruction (and the prefixed one it carries); returns the last tuple printed, whose
// next is where the caller continues. Regs: t edi, pos ebx.
TUPLE* __fastcall LiPrintInstr(TUPLE* t, long* pos)
{
    char bytes[0x44];
    TUPLE* second;
    int n, n2;
    unsigned op;
    char* rec;
    unsigned __int64 taken, notTaken, total;

    op = t->u.h.opcode;
    if (op == 0x294 || op == 0x2bd || op == 0x2f1)  // never printed
        return t;
    second = t;
    if (Wvm_flag == 0 && (Opcode_dope[op] & 0x100))
        second = TUP_NEXT(t);                       // a prefix (rep, lock, ...): print it with the instruction it applies to
    n = 0;
    if (Module->flags44c & 1) {                     // list the code bytes: encode the instruction first
        if (Wvm_flag == 0)
            n = decode(0, t, bytes, *pos, 0);
        else
            n = WvmDecode(t, bytes, *pos, 0);
        if (second != t) {
            if (Wvm_flag == 0)
                n2 = decode(0, second, bytes + n, *pos + n, 0);
            else
                n2 = WvmDecode(second, bytes + n, *pos + n, 0);
            n += n2;
        }
        if (Module->flags44c & 4) {
            LiFuncTable->PrintCodeBytes(*pos, n, bytes);
            LiSetColumn(0x18);
        }
        *pos += n;
    } else
        LiSetColumn(8);
    if (Wvm_flag != 0)
        WvmMdPrintInstr(t, pos);
    else {
        if (MdPrintInstr(t, (char*)pos) == 0)
            return second;
        if (second != t)
            MdPrintInstr(second, (char*)pos);
    }
    LiFuncTable->AfterInstr(t, bytes, n);
    LI_NL();
    // PGO: the branch's taken / not-taken counts as a trailing comment
    if (PogoFlag == 2 && TUP_KIND(t) == TK_BRANCH &&
        (TUP_P(t, 0x30) != 0 || op == 0x2c6 ||
         (op > 0x315 && op < 0x477 && op != 0x381 && op != 0x399 && op != 0x408 && op != 0x409)) &&
        (rec = (char*)TUP_P(t, 0x20)) != 0 && (*(u8*)(rec + 0x16) & 0x10)) {
        taken = *(unsigned __int64*)(rec + 0x20);
        notTaken = *(unsigned __int64*)(rec + 0x28);
        total = taken + notTaken;
        LiStartComment();
        if (total == 0)
            LiPrint("\t\ttaken %I64u, not-taken %I64u", taken, notTaken);
        else
            LiPrint("\t\ttaken %I64u(%u%%), not-taken %I64u(%u%%)", taken, (unsigned)(taken * 100 / total),
                    notTaken, (unsigned)(notTaken * 100 / total));
        LI_NL();
    }
    return second;
}

// 10b8a220: "PUBLIC name" for a function/data symbol defined here and visible outside the module
NOINL
void __fastcall LiPrintPublic(SSR* s)
{
    if (s->module == Module && (s->fl32 & SSR_PUBLICFLAG) && !(s->fl32 & SSR_LISTED) && (Module->flags44c & 1) &&
        ((SSR_KINDB(s) == 4 && (SSR_ATTR(s) & SSR_SEGCLS_MASK) == 0xa0) ||
         (SSR_KINDB(s) == 1 && (SSR_ATTR(s) & SSR_SEGCLS_MASK) == 0x20))) {
        symSegCur = LiPrintSegEnd(s);
        LI("PUBLIC");
        LiSetColumn(8);
        LI("%s", list_namestring(s));
        if (s->name != 0 && s->name[0] == '?')
            LiUndnameComment(1, s);
        LI_NL();
    }
}
INL

// 10b8a2f0: "EXTRN name:type" for a symbol this module references
void __fastcall LiPrintExtern(SSR* s)
{
    char* ty;
    unsigned long sz;

    if (!(s->fl32 & SSR_PUBLICFLAG) || (s->fl32 & SSR_LISTED) || !(Module->flags44c & 1))
        return;
    if (!((SSR_KINDB(s) == 4 && (SSR_ATTR(s) & SSR_SEGCLS_MASK) == 0x80) ||
          (SSR_KINDB(s) == 1 && (SSR_ATTR(s) & SSR_SEGCLS_MASK) == 0x40)))
        return;
    symSegCur = LiPrintSegEnd(s);
    if (SSR_KINDB(s) == 4)
        ty = "PROC";
    else {
        sz = s->size - 1;
        if (sz > 0xf || (ty = LiSizeToMasmSz(SSR_ATTR(s) & 0x1f, sz)) == 0)
            ty = "BYTE";
    }
    LI("EXTRN");
    LiSetColumn(8);
    LI("%s:%s", list_namestring(s), ty);
    if (s->name[0] == '?')
        LiUndnameComment(1, s);
    LI_NL();
}

// 10b8a3f0: an uninitialised data symbol: "name DB 0xxH DUP (?)" or "COMM name:type[:count]"
void __fastcall LiPrintUninit(SSR* s)
{
    SSR* seg;
    int elem, count, align, cls2;
    char* tyname;

    if (s->module != Module || !(s->fl32 & SSR_PUBLICFLAG) || (s->fl32 & SSR_LISTED) || !(Module->flags44c & 1))
        return;
    if (SSR_KINDB(s) != 1)
        return;
    if ((SSR_ATTR(s) & SSR_SEGCLS_MASK) == 0x40)
        return;
    if (s->seg == 0)
        return;
    if (((SSR_ATTR(s) >> 14) & 7) != 2 && ((SSR_ATTR(s) >> 14) & 7) != 6 && ((SSR_ATTR(s) >> 14) & 7) != 5)
        return;
    if (s->flags & 0x480)
        return;
    seg = LiPrintSegDef(s->seg, 0);
    symSegCur = seg;
    elem = (SSR_ATTR(s) & 0x40000) ? SSR_SIZE2(s) : s->size;
    if (elem - 1U > 0xf || LiSizeToMasmSz(SSR_ATTR(s) & 0x1f, elem - 1) == 0)
        elem = 1;
    count = s->size / elem;
    align = SSR_SEGALIGN(seg);
    if (elem <= 4) {
        if (align > 4)
            align = 4;
    } else {
        if (align > 8)
            align = 8;
    }
    cls2 = (SSR_ATTR(s) >> 5) & 0xf;
    if ((((SSR_ATTR(s) >> 14) & 7) - 2) == 0) {
        switch (cls2) {
        case 3:                                     // a common (tentative) definition
            tyname = (elem - 1U < 0x10) ? LiSizeToMasmSz(SSR_ATTR(s) & 0x1f, elem - 1) : 0;
            LiPrint("COMM\t%s:%s", list_namestring(s), tyname);
            if (count > 1)
                LI(":0%lxH", count);
            if (s->name != 0 && s->name[0] == '?')
                LiUndnameComment(1, s);
            LI_NL();
            return;
        case 1:
        case 4:
            break;
        default:
            C2_ICE(ICE_FILE, 0x6d2);
        }
    }
    if ((unsigned)SSR_SEGPOS(symSegCur) % align != 0) {   // pad to the symbol's alignment
        LiPrint("\tALIGN\t%d\n", align);
        LI_NL();
        SSR_SEGPOS(symSegCur) = (SSR_SEGPOS(symSegCur) + align - 1) & ~(align - 1);
    }
    LI("%s", list_namestring(s));
    LiSetColumn(8);
    if (elem == 0x10) {
        elem = 1;
        count <<= 4;
    }
    LI("%s", MdGetSymStorageSz(elem));
    LiSetColumn(0x10);
    LI("0%lxH DUP (?)", count);
    if (s->name != 0 && s->name[0] == '?')
        LiUndnameComment(1, s);
    LI_NL();
    SSR_SEGPOS(symSegCur) += count * elem;
}

// 10b8a690: the label of an initialised symbol; pads (ORG) to its offset, and reserves `size` bytes when it has none
// of its own. Regs: s eax, size ebx, seg esi.
void __fastcall LiPrintInitSymName(SSR* s, long size, SSR* seg)
{
    SSR* cur;

    if (seg == 0)
        cur = symSegCur;
    else if (seg->module != Module)
        cur = seg;
    else
        cur = LiFuncTable->SegDef(seg, 0);
    symSegCur = cur;
    if (s->offset != SSR_SEGPOS(seg)) {
        LiPrint("\tORG $%+ld", s->offset - SSR_SEGPOS(seg));
        LI_NL();
        SSR_SEGPOS(seg) = s->offset;
    }
    LI("%s", list_namestring(s));
    if (size != 0) {
        LiSetColumn(8);
        LI("DB");
        LiSetColumn(0x10);
        LiPrint("0%xH DUP (?)", size);
        LI_NL();
        SSR_SEGPOS(seg) += size;
    }
}

// 10b8a760: a run of bytes as DB lines: printable characters in '...' strings, the rest as 0xxH, wrapped at column 72
void __fastcall LiPrintInitData(char* data, int count)
{
    int first = 1;                                  // nothing printed on this DB line yet
    int inStr = 0;                                  // inside a '...' string
    unsigned c;

    LiSetColumn(8);
    LI("DB");
    LiSetColumn(0x10);
    if (colCur > 0x48)
        colCur = 0x47;
    while (count != 0) {
        count--;
        if (colCur > 0x48) {                        // line full: close the string, start the next DB line
            if (inStr) {
                LiPrint("%c", 0x27);
                inStr = 0;
            }
            LI_NL();
            LiSetColumn(8);
            LI("DB");
            LI("\t");
            first = 1;
        }
        c = (unsigned char)*data++;
        if ((c - 0x61 < 0x1a) || (c - 0x41 < 0x1a) || (c - 0x30 < 10) || (c - 0x21 < 0xf) || (c - 0x3a < 7) ||
            (c - 0x5b < 6) || (c - 0x7b < 4) || c == 0x20) {
            if (!inStr) {
                if (!first)
                    LI(", ");
                LI("%c", 0x27);
                inStr = 1;
            }
            if (c == 0x27)
                LI("%c", 0x27);                     // a quote inside a string is doubled
            LI("%c", c);
        } else {
            if (inStr) {
                LI("%c", 0x27);
                inStr = 0;
            }
            if (!first)
                LI(", ");
            LI("0%xH", c);
        }
        first = 0;
    }
    if (inStr)
        LI("%c", 0x27);
}

// 10b8a940: a float / double / long double data item as DD / DQ / DT with its hex image and the value as a comment.
// Regs: ty eax (0x1004 float, 0x1008 double, else 0x100a long double), data edi, count esi.
void __fastcall LiPrintFloatObject(int ty, char* data, long count)
{
    switch (ty) {
    case 0x1004:
        LiSetColumn(8);
        LI("DD");
        LiSetColumn(0x10);
        if (count != 1)
            LI("%ld DUP(", count);
        LI("0%.8lxr", *(u32*)data);
        if (count != 1)
            LI(")");
        LiSetColumn(0x30);
        LI("%c", CommentChar);
        LI(" %g", (double)*(float*)data);
        break;
    case 0x1008:
        LiSetColumn(8);
        LI("DQ");
        LiSetColumn(0x10);
        if (count != 1)
            LI("%ld DUP(", count);
        LI("0%.8lx%.8lxr", *(u32*)(data + 4), *(u32*)data);
        if (count != 1)
            LI(")");
        LiSetColumn(0x30);
        LI("%c", CommentChar);
        LI(" %g", *(double*)data);
        break;
    default:
        LiSetColumn(8);
        LI("DT");
        LiSetColumn(0x10);
        if (count != 1)
            LI("%ld DUP(", count);
        LI("0%.8lx%.8lx%.4xr", *(u32*)(data + 6), *(u32*)(data + 2), *(u16*)data);
        if (count != 1)
            LI(")");
        LiSetColumn(0x30);
        LI("%c", CommentChar);
        LI(" %Lg", *(double*)data);                 // (the long double is shown through a 64-bit view)
        break;
    }
}

// 10b8ab40: an integer data item: "DWORD 0xxH" (with "n DUP(...)" for a repeat count), or a float
NOINL
void __fastcall LiPrintInitObject(INITITEM* it)
{
    int count;

    count = II_COUNT(it);
    if (it->ty == 5) {                              // floating point
        switch (II_SIZE(it)) {
        case 4:  LiPrintFloatObject(0x1004, II_DATA(it), count); break;
        case 8:  LiPrintFloatObject(0x1008, II_DATA(it), count); break;
        case 10: LiPrintFloatObject(0x100a, II_DATA(it), count); break;
        default: ICE(0x7e8);
        }
        return;
    }
    LiSetColumn(8);
    LI("%s", MdGetSymStorageSz(II_SIZE(it)));
    LiSetColumn(0x10);
    if (count > 1)
        LI("%ld DUP(", count);
    switch (II_SIZE(it)) {
    case 1:  LI("0%01xH", *(u8*)II_DATA(it)); break;
    case 2:  LI("0%xH", *(u16*)II_DATA(it)); break;
    case 4:  LI("0%lxH", *(u32*)II_DATA(it)); break;
    case 8:  LI("%08lx%08lxH", *(u32*)(II_DATA(it) + 4), *(u32*)II_DATA(it)); break;
    default: C2_ICE(ICE_FILE, 0x803);
    }
    if (count > 1)
        LI(")");
}
INL

// 10b8acd0: one initializer item; returns the number of bytes it occupies (the segment offset advances by it)
long __fastcall LiPrintInit(INITITEM* it)
{
    long bytes;
    int n;
    SSR* sym;
    char* fmt;
    u32 arg;

    switch (it->kind) {
    case 1:                                         // data
        n = II_COUNT(it);
        bytes = II_SIZE(it) * n;
        if (it->ty != 6) {
            LiPrintInitObject(it);
            return bytes;
        }
        if (n < 1)
            C2_ICE(ICE_FILE, 0x823);
        while (n != 0) {                            // a block of bytes: one DB group per repeat
            n--;
            LiPrintInitData(II_DATA(it), II_SIZE(it));
            if (n != 0) {
                LI_NL();
                LiSetColumn(8);
            }
        }
        return bytes;
    case 2:
    case 0x14:                                      // the address of a symbol (+ addend)
        bytes = II_SYMSIZE(it);
        LiSetColumn(8);
        LI("%s", MdGetSymStorageSz(bytes));
        LiSetColumn(0x10);
        sym = symlook(it->ty, Module);
        if ((SSR_KINDB(sym) == 4 || SSR_KINDB(sym) == 1) && (SSR_ATTR(sym) & 0x400))
            sym = get_nonimport(sym);               // dllimport: the real symbol
        LI("%s%s", (Msdos != 0) ? "FLAT:" : "", list_namestring(sym));
        if (it->addend == 0)
            return bytes;
        fmt = "%+ld";
        arg = it->addend;
        break;
    case 4:                                         // alignment
        bytes = (II_ALIGN(it) - SSR_SEGPOS(symSegCur)) & (II_ALIGN(it) - 1);
        LiSetColumn(8);
        arg = (u32)LiAlignToSz(II_ALIGN(it));
        fmt = "ALIGN\t%s";
        break;
    case 6:
    case 0x16:                                      // a metadata token
        LiSetColumn(8);
        LI("TOKEN");
        LiSetColumn(0x10);
        sym = symlook(it->ty, Module);
        bytes = 4;
        arg = (SSR_KINDB(sym) == 4) ? SSR_FTOKEN(sym) : SSR_TOKEN(sym);
        fmt = "%08X";
        break;
    case 8:                                         // ORG
        bytes = it->ty;
        arg = it->ty;
        fmt = "\tORG $%+ld";
        break;
    default:
        C2_ICE(ICE_FILE, 0x868);
    }
    LI(fmt, arg);
    return bytes;
}

// 10b8af00: one initialised symbol: its label, then each item (ORG for the pad kind, LiPrintInit for the rest).
// Regs: il ecx.
void __fastcall LiPrintInitSym(initil* il)
{
    SSR* sym;
    SSR* seg;
    INITITEM* it;
    long n;
    unsigned long key;
    struct MODULE* m = Module;

    key = il->key;
    sym = symlookglobal(key, m);
    if (sym == 0) {
        if (Ltcg != 0) {
            if (key != 0 && (Entry == 0 || Entry->module == m))
                sym = symlooklocal(key, 0, m);
            else
                sym = 0;
        } else
            sym = symlooklocal(key, 0, m);
    }
    if ((SSR_KINDB(sym) == 4 || SSR_KINDB(sym) == 1) && (SSR_ATTR(sym) & 0x400))
        sym = get_nonimport(sym);                   // dllimport: print the real symbol
    seg = sym->seg;
    LiPrintInitSymName(sym, il->size32, seg);
    for (it = il->items; it != 0; it = it->next) {
        if (it->kind == 0) {                        // padding up to the next item's offset
            n = it->addend + sym->offset - SSR_SEGPOS(seg);
            if (n != 0) {
                LiPrint("\tORG $%+ld", n);
                LI_NL();
                SSR_SEGPOS(seg) += n;
            }
            continue;
        }
        n = LiPrintInit(it);
        if (it == il->items && sym->name != 0 && sym->name[0] == '?')
            LiUndnameComment(1, sym);
        LI_NL();
        SSR_SEGPOS(seg) += n;
    }
}

// 10b8b010: the module's PUBLIC lines, then EXTRNs, then uninitialised data, then mark the public symbols as listed
void __fastcall LiMdMasmListSymbols(void)
{
    SYMLIST* l;

    for (l = *(SYMLIST**)((char*)Module + 0x18); l != 0; l = l->next)
        if (l->sym != 0)
            LiPrintPublic((SSR*)l->sym);
    for (l = *(SYMLIST**)((char*)Module + 0x18); l != 0; l = l->next)
        if (l->sym != 0)
            LiPrintExtern((SSR*)l->sym);
    for (l = *(SYMLIST**)((char*)Module + 0x18); l != 0; l = l->next)
        if (l->sym != 0)
            LiPrintUninit((SSR*)l->sym);
    for (l = *(SYMLIST**)((char*)Module + 0x18); l != 0; l = l->next) {
        SSR* s = (SSR*)l->sym;
        if (s != 0 && s->module == Module && (s->fl32 & SSR_PUBLICFLAG))
            s->fl32 |= SSR_LISTED;
    }
}

// 10b8b0b0: open segment `seg` in the listing (closing the previous one): "name SEGMENT ..." or a COMDAT comment
NOINL
SSR* __fastcall LiMdMasmPrintSegDef(SSR* seg, int flag)
{
    char* attr;
    SSR* base;
    unsigned align;

    if (seg == 0)
        C2_ICE(ICE_FILE, 0x8da);
    if (seg == symSegCur)
        return seg;
    if (symSegCur == 0 || symSegCur->module == Module)
        symSegCur = LiFuncTable->SegEnd(symSegCur);
    switch (SSR_SEGKIND(seg)) {
    case 0:  attr = "";        break;
    case 2:  attr = " PUBLIC"; break;
    case 6:  attr = " COMMON"; SSR_SEGPOS(seg) = 0; break;
    case 7:                                         // a COMDAT section
        base = (SSR_SEGPK(seg) == 5) ? seg : SSR_SEGPARENT(seg);
        LiStartComment();
        if (*(int*)((char*)seg + 4) == 0)
            colCur += LiPrint("\tCOMDAT\n");
        else
            colCur += LiPrint("\tCOMDAT %s\n", MdGetSegName(seg));
        if (LineNumber != 0)
            LiFSetNewFile();
        LI("%s\tSEGMENT", MdGetSegName(base));
        if (flag != 0) {
            align = SSR_SEGALIGN(base);
            if (align < 4)
                align = 4;
            LI("\t%s%s '%s'", LiAlignToSz(align), " PUBLIC", SSR_SEGCLASS(base));
        }
        LI_NL();
        return seg;
    }
    LiFuncTable->SegHeader(seg, attr, flag);
    LI_NL();
    return seg;
}
INL

// 10b8b230: print the initialisers of every symbol in a list (the module's data), switching Module as it goes
void __fastcall LiPrintInitSyms(SYMLIST* l)
{
    MODULE* saved;

    saved = Module;
    if (Listing != 0) {
        for (; l != 0; l = l->next) {
            Module = ((SSR*)l->sym)->module;
            if (Ltcg == 0 || (Module->flags44c & 1))
                LiFuncTable->ListInits(find_initil(((SSR*)l->sym)->key, ((SSR*)l->sym)->module));
        }
    }
    Module = saved;
}

// 10b8b2a0: open a segment through the table (nothing when it belongs to another module)
SSR* __fastcall LiPrintSegDef(SSR* seg, int flag)
{
    static SSR* (* const selfEscape)(SSR*, int) = LiPrintSegDef;
    if (seg == 0)
        return symSegCur;
    if (seg->module != Module)
        return seg;
    return LiFuncTable->SegDef(seg, 0);
}

// 10b8b2d0: close the current segment
SSR* __fastcall LiPrintSegEnd(SSR* unused)
{
    SSR* seg = symSegCur;
    if (seg != 0 && seg->module != Module)
        return seg;
    return LiFuncTable->SegEnd(seg);
}

// 10b8b300: the MASM size keyword for a data size (size-1 indexes a table); ty distinguishes MMWORD / XMMWORD.
// Regs: ty eax, sizeMinus1 ecx. Returns 0 for sizes MASM has no keyword for.
char* __fastcall LiSizeToMasmSz(unsigned int ty, int sizeMinus1)
{
    switch (sizeMinus1) {
    case 0: return "BYTE";
    case 1: return "WORD";
    case 3: return "DWORD";
    case 5: return "FWORD";
    case 7: return (ty == 0xd) ? "MMWORD" : "QWORD";
    case 9: return "TBYTE";
    case 15:
        if (ty == 0xd || (ty > 0x10 && ty <= 0x12))
            return "XMMWORD";
        break;
    case 2: case 4: case 6: case 8: case 10: case 11: case 12: case 13: case 14:
        break;
    default: __assume(0);
    }
    return 0;
}

// 10b8b390: the MASM alignment keyword. Regs: a eax.
char* __fastcall LiAlignToSz(int a)
{
    switch (a) {
    case 1:  return "BYTE";
    case 2:  return "WORD";
    case 4:  return "DWORD";
    default: return "PARA";
    }
}

// 10b8b3c0: when the source file name changed since the last call: switch the -FAs source (LiSetCurSource) and
// print "; File <name>" (once per module when it differs from the module's last file). Returns 1 on a new file.
unsigned char __fastcall LiFSetNewFile(void)
{
    unsigned short* fn = Filename;

    if (Module->flags44c & 0x10) {
        if (LiLastFilename == 0 || (LiLastFilename != fn && wcscmp(LiLastFilename, fn) != 0)) {
            LiSetCurSource(Filename);
            LiLastFilename = Filename;
        }
    }
    if (*(u16**)((char*)Module + 700) == 0 ||
        (*(u16**)((char*)Module + 700) != fn && wcscmp(*(u16**)((char*)Module + 700), fn) != 0)) {
        *(u16**)((char*)Module + 700) = fn;   // MODULE+0x2bc: the file the listing last named
        LI("%c", CommentChar);
        LiPrintW(L" File %s", Filename);
        LI_NL();
        return 1;
    }
    return 0;
}
