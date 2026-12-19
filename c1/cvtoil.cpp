// cvtoil.obj: collects the functions defined in this translation unit (DefdFuncs_t, 20 to a block) and runs their
// symbols through stoil once the file is parsed; also the pragma opcodes written into the expression IL stream.
// Status: src/c1/cvtoil.md.
#include "c1.h"

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
class ILSink;
class Filename;
struct IL_INFO;
enum PRAGMA_TYPE { };
enum OPTYPE { };
enum WarningNumber { };
enum MessageNumber { };
enum sk_t { };
enum SSR_TYPE { };

#define POSKEY(p) (*(unsigned long const*)&(p))      // Position is one pointer-sized word

struct Id_t {
    unsigned int m_unk0;
    char* m_name;                                    // +0x04
    unsigned int m_flags;                            // +0x08 bit 29 (0x20000000): [I] declared in a system header
};

class Filename {                                     // a source file's record
public:
    unsigned char m_unk0[5];
    unsigned char m_flags5;                          // +0x05 bit 2: 0x04, bit 3: 0x08 written, bit 4: 0x10 pending
    unsigned char m_unk6[6];
    unsigned long m_id;                              // +0x0c low 24 bits: the file number written to the IL
};

class Symbol_t {                                     // only what cvtoil reads
public:
    unsigned char m_b0;                              // +0x00 bit 5 (0x20): needs stoil
    unsigned char m_b1;                              // +0x01 bit 1 (0x02): already stoil'd; bit 6 (0x40)
    unsigned char m_b2;
    unsigned char m_b3;                              // +0x03 low 2 bits
    unsigned char m_b4;                              // +0x04 bit 6 (0x40)
    unsigned char m_pad5[3];
    Id_t* m_id;                                      // +0x08
    unsigned char m_pad0c[8];
    Position m_pos;                                  // +0x14
    unsigned char m_pad18[8];
    unsigned int m_sflags;                           // +0x20 low 3 bits storage class; 0x40, 0x100 inline,
                                                     //       0x200, 0x400, 0x2000, 0x10000, 0x20000
    unsigned char m_pad24[4];
    struct DefdFuncs_t* m_defd;                      // +0x28 this function's record
    void pushRefdSym(class WorkListItem* item, sk_t kind);                                  // 0x10a29520 (eax)
};

class WorkListItem {                                 // a pending piece of work for the worklist
public:
    virtual void DoTheWork() = 0;                    // 0x10a57550 (WorkListFilename: stoil_SSR_FILENAME)
    virtual void AddToWorkList() = 0;                // 0x10a57560
};

class WorkListFilename : public WorkListItem {       // vftable 0x10a80ffc; 8 bytes
public:
    WorkListFilename(Filename* f) : m_file(f) {}
    virtual void DoTheWork();
    virtual void AddToWorkList();
    Filename* m_file;                                // +0x04
};

struct WorkListNode {                                // a stack_T<WorkListItem*> node, 8 bytes from LIFE_1
    WorkListItem* m_item;
    WorkListNode* m_next;
};

// One function defined in this file: the sizes of the IL emitted before it, kept until stoil.
struct DefdFuncs_t {                                 // 0x20 bytes
    Symbol_t* m_sym;                                 // +0x00
    long m_exOff;                                    // +0x04 expression IL offset
    long m_syOff;                                    // +0x08 symbol IL offset
    unsigned long m_numExNodes;                      // +0x0c
    WorkListNode* m_work;                            // +0x10 symbols/files referenced by it
    unsigned int m_numFormals;                       // +0x14
    Position m_startPos;                             // +0x18
    unsigned char m_fAutoInline : 1;                 // +0x1c
    unsigned char m_fExplicitComdat : 1;
    unsigned char m_fNoExpansion : 1;
    unsigned char m_fPchCreated : 1;                 // function written while creating a PCH
};
C1_SIZE(DefdFuncs_t, 0x20);

// 20 records to a block, chained (0x284 bytes from SAClass<GeneralAllocator_t,1>'s pool)
class GeneralAllocator_t : public SAClass<GeneralAllocator_t, 1> {
public:
    GeneralAllocator_t* m_next;                      // +0x00
    DefdFuncs_t m_items[20];                         // +0x04
};
C1_SIZE(GeneralAllocator_t, 0x284);

struct PositionMapItem_t {
    unsigned long m_first;                           // +0x00
    unsigned long m_second;                          // +0x04
    unsigned long m_third;                           // +0x08 file the range belongs to
};
class PositionMap_t {                                // PositionGenerator_t::PositionMap_t
public:
    PositionMapItem_t* findPosition(unsigned long key) const;                               // 0x10a0e9d0 (eax)
};

class TokenStreamStackExt {                          // the p0io.obj readers of tokenInputStack
public:
    long getCurrentLineNumber() const;                                                      // 0x10a09340
    Filename* getCurrentFileNameSym() const;                                                // 0x10a09280
};

class ILSink {                                       // 0x330 bytes each
public:
    void flushFile();                                                                       // 0x10a53870
    void chwrite(unsigned char c);                                                          // 0x10a1c4b0 (eax)
    void lowrite(long v);                                                                   // 0x10a1c570
    void loshwrite(long v);                                                                 // 0x10a1c440
    void shwrite(short v);                                                                  // 0x10a3c9c0
    void lswrite(unsigned short n, unsigned char* p);                                       // 0x10a1c4f0
    unsigned char m_pad[0x330];
};

struct IL_INFO {                                     // pragma opcode table entry, 8 bytes
    char const* m_attrs;                             // the argument codes written after the opcode
    unsigned int m_unk4;
};

namespace {
class DiagnosticState_t {                            // anonymous in the original (?A0x125bd505)
public:
    static void BeginDiagnostic(Position pos);                                              // 0x10a50fd0
    static void EndDiagnostic();                                                            // 0x10a51030
};
}
bool __cdecl warning(int level, WarningNumber n, ...);                                      // 0x10a50aa0
bool __cdecl warning_with_forced_pos(Position pos, int level, WarningNumber n, ...);        // 0x10a50ad0
void __cdecl message_continuation(MessageNumber n, ...);                                    // 0x10a50e40
void __fastcall OutputExpOp(OPTYPE op);                                                     // 0x10a3b040
void __fastcall CVAssignTypeForSym(Symbol_t* sym);                                          // 0x10a3cae0
void __fastcall stoil_1(SSR_TYPE type, Symbol_t* sym);                                      // 0x10a38aa0
void __fastcall stoil_SSR_FILENAME(Filename* f);                                            // 0x10a38410
unsigned long __fastcall PstatGetStatus();                                                  // 0x10a53600
struct WorkListStack { WorkListNode* m_head; };                                             // stack_T<WorkListItem*,0>
void __fastcall addSymsToWorkList(WorkListStack& st);                                // 0x10a57640

class WorkList_t {
    LTCG_ROOTS;
public:
    static void __fastcall AddToWorkList(Filename* f);                                      // 0x10a3d7c0
    static bool m_createWorklistEnabled_PCH;         // 0x10a9c8ee
    static bool m_usingWorkList;                     // 0x10a9c8ef
};

extern IL_INFO const* const Pragma_attrs;                                                  // 0x10a75568 (8-byte entries)
extern PositionMap_t gPositionMap;                                                         // 0x10a8b2b8
extern PositionMapItem_t gPositionCache;                                                   // 0x10a8b2c4 last hit
extern Position gFirstPos;                                                                 // 0x10a8b2b4
extern ILSink ilsLSym, ilsExp;                                                             // 0x10abb8d0, 0x10abbf30
extern Position CurFuncStartPos;                                                           // 0x10abc5c0
#define TSS ((TokenStreamStackExt*)&tokenInputStack)     // tokenInputStack: c1.h declares it without these methods
void __fastcall EmitWarningPragma(PRAGMA_TYPE type);                                       // 0x10a3d520
extern Symbol_t* Current_function;                                                         // 0x10ab5f40

// DefdFuncs_t blocks: head, tail, and the index of the last record in the tail
extern GeneralAllocator_t* DefdFuncs_head;                                                 // 0x10a8a4f8
extern GeneralAllocator_t* DefdFuncs_tail;                                                 // 0x10a8a4fc
extern unsigned int DefdFuncs_n;                                                           // 0x10a8af60 (starts at -1)

extern bool Prep, Out_funcdef;                                                             // 0x10a8bcdd, 0x10ab1de3
extern bool PchMustCreate, PchFileCreated, PchUFlag, PchXFlag, CurFuncInPch;               // 0x10a8bccc 0x10a8bcbb 0x10a8a4e2 0x10a8bcb8 0x10a8bcd2
extern bool AutoInline, ExplicitComdat, NoExpansion, InstantiateFunc;                      // 0x10a8bcfa 0x10a8bcfb 0x10a8bd0a 0x10aa492a
extern bool Cmd_NoExportInlines, fReusePersistPch;                                         // 0x10a8bd0b 0x10ab5f6c
extern bool g_fDebugTypes;                                                                 // 0x10a8b2fc PchC debug info wanted
extern bool g_fHasExportInline;                                                            // 0x10a8afa4
extern long CurFuncExOff, CurFuncSyOff;                                                    // 0x10ab5f34, 0x10ab5f30
extern unsigned long CurFuncNumExNodes;                                                    // 0x10aa4ad0
extern unsigned int CurFuncNumFormals;                                                     // 0x10ab5f28
extern long g_exBase, g_syBase;                                                            // 0x10a8a338, 0x10a8a330
extern unsigned int g_diagFlags;                                                           // 0x10a8af90 0x80000000: reset life-3 heap, 0x10: no IL
extern short InlineDepth, InlineRecursion, Asm_align;                                      // 0x10a8bd08 0x10a8bd0c 0x10aa9d14
extern unsigned char AsmString[];                                                          // 0x10ab5df0 length byte, then the text
extern int Comment_type;                                                                   // 0x10a8bddc
extern unsigned char* Comment_string;                                                      // 0x10a8bde0
struct s_comment { s_comment* m_next; int m_type; unsigned char* m_text; };               // 0xc bytes, LIFE_1 list
extern s_comment* g_comments;                                                              // 0x10a8a638
extern long g_lastLine;                                                                    // 0x10a8a3cc line number of the last #line written

// ---------------------------------------------------------------------------------------------------- code

// @ 0x10a3cb90
// regs: sym esi
void __fastcall CollectDefdFuncs_setup(Symbol_t* sym)
{
    if (!Prep && !Out_funcdef && sym) {
        unsigned int n = DefdFuncs_n + 1;
        DefdFuncs_n = n % 20;
        GeneralAllocator_t* head = DefdFuncs_head;
        GeneralAllocator_t* tail = DefdFuncs_tail;
        if (DefdFuncs_n == 0) {
            tail = new (LIFE_0) GeneralAllocator_t;
            if (tail) {
                for (int i = 19; i >= 0; i--)
                    tail->m_items[19 - i].m_startPos = gFirstPos;
            }
            head = tail;
            if (DefdFuncs_head) {
                DefdFuncs_tail->m_next = tail;
                head = DefdFuncs_head;
            }
        }
        DefdFuncs_tail = tail;
        DefdFuncs_head = head;
        DefdFuncs_t* d = &DefdFuncs_tail->m_items[DefdFuncs_n];
        sym->m_defd = d;
        d->m_work = 0;
        d->m_startPos = CurFuncStartPos;
    }
}

// @ 0x10a3cc60
void __fastcall CollectDefdFuncs(Symbol_t*)
{
    Symbol_t* f = Current_function;
    if (!Prep && !Out_funcdef && f) {
        ilsLSym.flushFile();
        ilsExp.flushFile();
        DefdFuncs_t* d = &DefdFuncs_tail->m_items[DefdFuncs_n];
        d->m_sym = f;
        if (!PchMustCreate || PchFileCreated) {
            d->m_fPchCreated = false;
        } else {
            d->m_fPchCreated = true;
            if (PchUFlag) {
                CurFuncExOff += 0xa40 + g_exBase;
                CurFuncSyOff += g_syBase;
            }
            unsigned int fl = f->m_sflags;
            if ((fl & 0x10000) && (fl & 7) != 3 && (fl & 0x100) && !(fl & 0x400) && !PchXFlag
                && !Cmd_NoExportInlines)
                g_fHasExportInline = true;
        }
        d->m_exOff = CurFuncExOff;
        d->m_syOff = CurFuncSyOff;
        d->m_numExNodes = CurFuncNumExNodes;
        CurFuncNumExNodes = 0;
        d->m_fAutoInline = AutoInline;
        d->m_fExplicitComdat = ExplicitComdat;
        d->m_fNoExpansion = NoExpansion;
        d->m_numFormals = CurFuncNumFormals;
    }
}

// @ 0x10a3ce40
// regs: d eax
void __fastcall StoilDefdFunc(DefdFuncs_t* d)
{
    Symbol_t* s = d->m_sym;
    if (s->m_b1 & 2)
        return;
    bool inPch = d->m_fPchCreated;
    InstantiateFunc = false;
    CurFuncInPch = inPch;
    bool instantiate = true;                         // else: skip straight to the "nothing to emit" test
    if (!((s->m_id->m_flags >> 29) & 1)) {
        unsigned int f = s->m_sflags;
        bool skip = false;
        if ((f & 7) == 3) {
            if (!(f & 0x2000))
                skip = true;
        } else if ((f & 0x100) || (f & 0x40)) {
            s->m_sflags |= 0x40;
            f = s->m_sflags;
            if ((f >> 17) & 1)
                skip = true;
            else if (!(f & 0x400)
                     && (!((f >> 16) & 1) || Cmd_NoExportInlines
                         || (inPch && !PchXFlag && !PchMustCreate && !fReusePersistPch)))
                skip = true;
        }
        if (skip) {
            if ((s->m_b3 & 3) == 0) {
                if (!WorkList_t::m_usingWorkList)
                    s->m_b1 |= 2;
                else
                    s->m_b0 &= 0xdf;
                return;
            }
            instantiate = false;
        }
    } else {
        if ((s->m_sflags & 7) == 3) {
            warning(3, (WarningNumber)8, s, 0xaf);
            s->m_sflags = (s->m_sflags & 0xfffffff9) | 1;
        }
        if (!(s->m_sflags & 0x200)) {
            if (s->m_sflags & 0x100) {
                warning_with_forced_pos(s->m_pos, 3, (WarningNumber)8, s, 0x121);
                s->m_sflags &= 0xfffffeff;
            }
        } else {
            warning_with_forced_pos(s->m_pos, 3, (WarningNumber)8, s, 0x128);
            s->m_sflags &= 0xfffffcff;
        }
        s->m_b4 |= 0x40;
    }
    if (instantiate)
        InstantiateFunc = true;

    CurFuncExOff = d->m_exOff;
    CurFuncSyOff = d->m_syOff;
    CurFuncNumExNodes = d->m_numExNodes;
    CurFuncStartPos = d->m_sym->m_pos;
    AutoInline = d->m_fAutoInline;
    NoExpansion = d->m_fNoExpansion;
    ExplicitComdat = d->m_fExplicitComdat;
    CurFuncNumFormals = d->m_numFormals;
    if (WorkList_t::m_createWorklistEnabled_PCH) {
        unsigned long key = POSKEY(d->m_sym->m_pos);
        PositionMapItem_t* item = (gPositionCache.m_first == key) ? &gPositionCache : gPositionMap.findPosition(key);
        if (item->m_third) {
            WorkListFilename* w = new (LIFE_1) WorkListFilename((Filename*)item->m_third);
            WorkListNode* n = new (LIFE_1) WorkListNode;
            Symbol_t* ds = d->m_sym;
            n->m_item = w;
            n->m_next = ds->m_defd->m_work;
            ds->m_defd->m_work = n;
        }
    }
    if (g_fDebugTypes)
        CVAssignTypeForSym(s);
    stoil_1((SSR_TYPE)0, s);
    s->m_b1 |= 2;
    if (WorkList_t::m_usingWorkList)
        addSymsToWorkList(*(WorkListStack*)&d->m_work);
}

// @ 0x10a3d0c0
void __fastcall StoilDefdFuncs()
{
    for (GeneralAllocator_t* b = DefdFuncs_head; b; b = b->m_next) {
        unsigned int last = (b == DefdFuncs_tail) ? DefdFuncs_n : 19;
        for (unsigned int i = 0; i <= last; i++) {
            StoilDefdFunc(&b->m_items[i]);
            if (g_diagFlags & 0x80000000)
                HeapManager::ActiveHeaps[LIFE_3].Reset();   // inlined: Destroy the chain, clear, re-seed (nheapall.c)
        }
    }
}

// @ 0x10a3d190
void __fastcall WarnUnreferencedLocalOrInlineFuncs()
{
    for (GeneralAllocator_t* b = DefdFuncs_head; b; b = b->m_next) {
        int n = ((b == DefdFuncs_tail) ? (int)DefdFuncs_n : 19) + 1;
        DefdFuncs_t* d = b->m_items;
        do {
            Symbol_t* s = d->m_sym;
            if (!(s->m_b1 & 2))
                warning_with_forced_pos(s->m_pos, 4, (WarningNumber)((s->m_sflags & 0x100) ? 0x202 : 0x1f9), s);
            d++;
        } while (--n);
    }
}

// @ 0x10a3d210
int __fastcall fOutputLinenumber()
{
    static bool fWarnOnce;                           // 0x10a8ca3c (set to 1 by the first successful call)
    unsigned long key = POSKEY(tokenInputStack.m_pos);
    if ((!Current_function || !(Current_function->m_b1 & 0x40)) && !(g_diagFlags & 0x10)) {
        PositionMapItem_t* item = (gPositionCache.m_first == key) ? &gPositionCache : gPositionMap.findPosition(key);
        long line = (long)(item->m_second - item->m_first + key);
        if (line < 0x1000000) {
            fWarnOnce = true;
            return 1;
        }
        if (fWarnOnce) {
            DiagnosticState_t::BeginDiagnostic(tokenInputStack.m_pos);
            warning(1, (WarningNumber)0x31);
            message_continuation((MessageNumber)0x17b6, 0xffffff);
            DiagnosticState_t::EndDiagnostic();
            fWarnOnce = false;
        }
    }
    return 0;
}

// @ 0x10a3d2a0
// regs: type edi (also on the stack)
void __fastcall op_pragma(PRAGMA_TYPE type)
{
    if (Out_funcdef)
        return;
    if (type == 1) {
        if (g_diagFlags & 0x10)
            return;
        if (TSS->getCurrentLineNumber() == g_lastLine)
            return;
        if (!fOutputLinenumber())
            return;
    } else if (type == 2) {
        if (g_diagFlags & 0x10)
            return;
    } else {
        if (type == 0xb) {
            // a #pragma comment: remember its text for the object file
            s_comment* c = new (LIFE_1) s_comment;
            unsigned char* text = Comment_string;
            c->m_next = g_comments;
            c->m_type = Comment_type;
            unsigned int len;
            if (Comment_type == 7)
                len = text[0];
            else
                len = strlen((char const*)text);
            unsigned int cb = len + 1;
            c->m_text = (unsigned char*)memcpy(new (LIFE_1) char[(cb + 3) & ~3], text, cb);
            g_comments = c;
            return;
        }
        if (type != 0x23) {
            OutputExpOp((OPTYPE)0x4f);
            ilsExp.chwrite((unsigned char)type);
        }
    }
    // the opcode's argument codes: each names a value to write after it
    char const* a = Pragma_attrs[type].m_attrs;
    if (!a)
        return;
    while (*a) {
        char c = *a++;
        switch (c) {
        case 1:
            g_lastLine = TSS->getCurrentLineNumber();
            ilsExp.lowrite(g_lastLine);
            break;
        case 3: {
            Filename* f = TSS->getCurrentFileNameSym();
            if (!WorkList_t::m_usingWorkList) {
                if (!(f->m_flags5 & 4) && (f->m_flags5 & 0x10))
                    f->m_flags5 |= 8;
                else
                    stoil_SSR_FILENAME(f);
                if (Current_function && WorkList_t::m_createWorklistEnabled_PCH)
                    Current_function->pushRefdSym(new (LIFE_0) WorkListFilename(f), (sk_t)0);
            } else {
                WorkList_t::AddToWorkList(f);
            }
            ilsExp.loshwrite(f->m_id & 0xffffff);
            break;
        }
        case 12:
            ilsExp.lswrite(AsmString[0], AsmString);
            break;
        case 14:
            ilsExp.shwrite(Asm_align);
            break;
        case 20:
            ilsExp.lowrite((long)PstatGetStatus());
            break;
        case 21:
            ilsExp.shwrite((short)((InlineRecursion << 8) | (unsigned char)InlineDepth));
            break;
        case 23:
            EmitWarningPragma(type);
            break;
        }
    }
}

// @ 0x10a3d520
// regs: type edi (also on the stack)
void __fastcall EmitWarningPragma(PRAGMA_TYPE type)
{
    extern int g_firstWarn, g_lastWarn;                                                    // 0x10a8af84, 0x10a8af88
    extern unsigned char** g_warnTab;                                                      // 0x10a8ad48 (entries at +8, 4 bits each)
    bool started = false;
    for (int i = g_firstWarn; i <= g_lastWarn; i++) {
        unsigned char b = (*g_warnTab)[8 + (i >> 1)];
        unsigned char state = (i & 1) ? (b >> 4) : (b & 0xf);
        if (!state)
            continue;
        if (!started) {
            ilsExp.chwrite(0x4f);
            ilsExp.chwrite((unsigned char)type);
            started = true;
        }
        int number = i - 700;
        // the inlined ILSink writer: one byte below 0x80, else 0x80 and a short
        if ((number & 0xff80) == 0)
            ilsExp.chwrite((unsigned char)number);
        else {
            ilsExp.chwrite(0x80);
            ilsExp.shwrite((short)number);
        }
        ilsExp.chwrite(state);
    }
    if (started) {
        ilsExp.chwrite(0x80);
        ilsExp.shwrite((short)0xffff);
    }
}

// @ 0x10a3d760 SAClass<GeneralAllocator_t,1>::operator new is the template in c1.h (instantiated above)

// @ 0x10a3d7c0
void __fastcall WorkList_t::AddToWorkList(Filename* f)
{
    WorkListFilename* w = new (LIFE_1) WorkListFilename(f);
    w->AddToWorkList();
}
