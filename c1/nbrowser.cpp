// nbrowser.obj: the source browser (.sbr) writer. SBR is the front end's event sink (one virtual per kind of event:
// module, block, symbol definition / reference, macro definition / reference...); SBREnabled queues each event as a
// LazyQueueEntry and writes the .sbr stream, SBRDisabled does nothing but mark symbols. Also the 0x10a22390 / 0x10a223a0
// empty-function aliases of the front end's other stub classes. Status: src/c1/nbrowser.md.
#include "c1.h"
#include <new>
#include <sys/stat.h>

/* local declarations: to merge into the shared headers */

#define C1_FILE "nbrowser.c"
#define ERRN(n) ((ErrorNumber)(n))
#define FATALN(n) ((FatalNumber)(n))
void __cdecl error(ErrorNumber, ...);                                               // 0x10a50590
__declspec(noreturn) void __cdecl fatal(FatalNumber);                               // 0x10a508b0
__declspec(noreturn) void __cdecl fatal_varargs(FatalNumber, ...);                  // 0x10a50900
int __fastcall fatal_io_CRT(FatalNumber, int, unsigned char*);                      // 0x10a50830
void __fastcall UTF8ToUnicodeCch(unsigned char const* utf8, void* wide, int cch, unsigned int cchAlloc);   // (name ours)
wchar_t* __fastcall UTF8ToW(char const* utf8, int);                                 // (name ours)

class Symbol_t;
class Type_t;
struct Id_t;
struct s_defn;

// ---------------------------------------------------------------------------------------------------- data
extern struct _iobuf* Wstream;                                                      // 0x10a89bcc
extern struct _iobuf* I_sbrfp;                                                      // 0x10ab5eb4
extern bool PchXFlag;                                                               // 0x10a8bcb8
extern bool fPersistentPch;                                                         // 0x10a8bcce
extern bool PCHMarkEmitted;                                                         // 0x10a9af83
extern long last_line;                                                              // 0x10a8bda0
extern int Fdepth;                                                                  // 0x10a8be00
extern unsigned char BlockScope;                                                    // 0x10aa54e2
extern Symbol_t* SBR_SymRefBuffer;                                                  // 0x10aa4930
extern char* SourceBrowserNam;                                                      // 0x10ab5eb0
extern char* SourceBrowserNamFlg;                                                   // 0x10ab5ea8
extern char* Input_file;                                                            // 0x10ab5ef0
extern int WarnIsError;                                                             // 0x10ab5dec
extern int Nerrors;                                                                 // 0x10ab5ec0
extern CompilerExecutionState_t ExecutionState;                                     // 0x10a8bd70
extern unsigned long tokenPos;                                                      // 0x10abb560 (tokenInputStack's position)
extern unsigned char gSbrGen;                                                       // 0x10a8b2b0 (the key generation being written; name ours)
extern bool fSbrLineDeltas;                                                         // 0x10a8bc87 (name ours)
extern bool fSbrLineAbs;                                                            // 0x10a8ca1e (name ours)
extern int gBlockDepth;                                                             // 0x10a8bdb8 (name ours)
extern unsigned long gNextSbrKey;                                                   // 0x10a8af64 (name ours)
extern unsigned long g_miscFlags2;                                                  // 0x10a8af90 (bit 15: from a system header; name ours)
extern unsigned char const g_symSkip[];                                             // 0x10a7a86c: kinds that never get an entry
extern unsigned char const g_symEntryKind[];                                        // 0x10a7a850: entry subtype by symbol kind
extern unsigned char const g_entryDispatch[];                                       // 0x10a22300: how BuildEntry fills an entry, by op
extern struct IncrParseMgr* pIPM;                                                   // 0x10aa4ac4
extern class SBR* pSbr;                                                             // 0x10a8bdac

enum SbrEmission { SBR_OFF = 0, SBR_FULL = 1, SBR_ICC = 2, SBR_COLLECT = 3 };
struct SbrKey { unsigned long m_key; };               // low 24 bits: id; high byte: generation

struct PositionMapItem_t { long m_pos; long m_line; };
PositionMapItem_t* __fastcall findPosition(unsigned long pos);                      // PositionGenerator_t::PositionMap_t::findPosition
extern PositionMapItem_t gPosCache;                                                 // 0x10a8b2c4
// The current line: the cached map item when it covers the position, else the map lookup.
static __forceinline long CurrentLine()
{
    long pos = (long)tokenPos;
    PositionMapItem_t* it = (gPosCache.m_pos == pos) ? &gPosCache : findPosition(pos);
    return (it->m_line - it->m_pos) + pos;
}

// ---- the raw vtable slots of IncrParseMgr the writer calls
static inline int IpmCall(int off) { return ((int (__thiscall*)(void*))(*(void***)pIPM)[off / 4])(pIPM); }
static inline int IpmCall(int off, long a) { return ((int (__thiscall*)(void*, long))(*(void***)pIPM)[off / 4])(pIPM, a); }
static inline int IpmCall(int off, long a, long b) { return ((int (__thiscall*)(void*, long, long))(*(void***)pIPM)[off / 4])(pIPM, a, b); }
static inline int IpmCall(int off, long a, long b, long c) { return ((int (__thiscall*)(void*, long, long, long))(*(void***)pIPM)[off / 4])(pIPM, a, b, c); }

// ---- a queued event (0x18 bytes)
struct LazyQueueEntry {
    unsigned char m_op;                              // +0x00 event kind (0x40: key needs 3 bytes)
    unsigned char m_sub;                             // +0x01 symbol class
    unsigned char m_pad2[2];
    long m_line;                                     // +0x04
    unsigned long m_key;                             // +0x08 low 24 bits: key; high byte: generation
    char* m_name;                                    // +0x0c
    Id_t* m_id;                                      // +0x10
    unsigned short m_flags;                          // +0x14 1: block scope; 0x20; 0x40
    unsigned short m_pad16;
    void WriteSbrkey();                                                                     // 0x10a21a80
};
C1_SIZE(LazyQueueEntry, 0x18);

// ---- classes
class SBREnabled;
class SBRDisabled;
class SBR {
public:
    virtual void Finish() = 0;                       // 0
    virtual void Flush() = 0;                        // 1
    virtual void Blkend() = 0;                       // 2
    virtual void Blkbeg() = 0;                       // 3
    virtual void Modend() = 0;                       // 4
    virtual void EndOfFile(int) = 0;                 // 5
    virtual void Module() = 0;                       // 6
    virtual void Symref(Symbol_t*) = 0;              // 7
    virtual void Symdef(Symbol_t*) = 0;              // 8
    virtual void Macroref(s_defn*) = 0;              // 9
    virtual void Macrodef(s_defn*) = 0;              // 10
    virtual void Macroend() = 0;                     // 11
    virtual void Owner(Symbol_t*) = 0;               // 12
    virtual void Error() = 0;                        // 13
    virtual void Abort() = 0;                        // 14
    virtual void PCHName(char*) = 0;                 // 15
    virtual void PCHMark() = 0;                      // 16
    virtual void OpenFull() = 0;                     // 17
    virtual bool OpenIcc() = 0;                      // 18
    virtual void EndRgn() = 0;                       // 19
    virtual unsigned long keyRef(Symbol_t*) = 0;     // 20
    virtual SbrKey keyAssign(SbrKey) = 0;            // 21
    static SBR* __fastcall Disable();                                                       // 0x10a223d0
    static SBR* __fastcall Open(char* nameFlg);                                             // 0x10a22400
    static void __fastcall Interrupt();                                                     // 0x10a22530
    void StartRgn(bool fForce);                                                             // 0x10a22960
    void adjustPchLine();                                                                   // 0x10a23020
protected:
    static SbrEmission emission;                                                            // 0x10a8bda4
    static long offPastModule;                                                              // 0x10a8bda8
    static unsigned short lineStart;                                                        // 0x10aa4928
private:
    virtual void interrupt() = 0;                    // 22
    virtual void startRgn() = 0;                     // 23
    static SBREnabled* pSbrEnabled;                                                         // 0x10a8bdb0
    static SBRDisabled* pSbrDisabled;                                                       // 0x10a8bdb4
    friend class SBREnabled;
    friend class SBRDisabled;
};
class SBREnabled : public SBR {
public:
    virtual void Finish();                                                                  // 0x10a22470
    virtual void Flush();                                                                   // 0x10a22390
    virtual void Blkend();                                                                  // 0x10a22b40
    virtual void Blkbeg();                                                                  // 0x10a22b70
    virtual void Modend();                                                                  // 0x10a22bd0
    virtual void EndOfFile(int);                                                            // 0x10a22be0
    virtual void Module();                                                                  // 0x10a22c00
    virtual void Symref(Symbol_t*);                                                         // 0x10a22c10
    virtual void Symdef(Symbol_t*);                                                         // 0x10a22c40
    virtual void Macroref(s_defn*);                                                         // 0x10a22c70
    virtual void Macrodef(s_defn*);                                                         // 0x10a22ca0
    virtual void Macroend();                                                                // 0x10a22ce0
    virtual void Owner(Symbol_t*);                                                          // 0x10a22cf0
    virtual void Error();                                                                   // 0x10a22bb0
    virtual void Abort();                                                                   // 0x10a22b90
    virtual void PCHName(char*);                                                            // 0x10a22d00
    virtual void PCHMark();                                                                 // 0x10a22da0
    virtual void OpenFull();                                                                // 0x10a22630
    virtual bool OpenIcc();                                                                 // 0x10a22750
    virtual void EndRgn();                                                                  // 0x10a22a60
    virtual unsigned long keyRef(Symbol_t*);                                                // 0x10a22f70
    virtual SbrKey keyAssign(SbrKey);                                                       // 0x10a22fa0
private:
    virtual void interrupt();                                                               // 0x10a22590
    virtual void startRgn();                                                                // 0x10a22a00
    void writeSbrPatchTable();                                                              // 0x10a22e00
    char* m_name;                                    // +0x04 the .sbr file name
    long m_offRgn;                                   // +0x08 file offset where the current region starts
    friend class SBR;
};
C1_SIZE(SBREnabled, 0x0c);
class SBRDisabled : public SBR {
public:
    virtual void Finish();                                                                  // 0x10a22390
    virtual void Flush();                                                                   // 0x10a22390
    virtual void Blkend();                                                                  // 0x10a22390
    virtual void Blkbeg();                                                                  // 0x10a22390
    virtual void Modend();                                                                  // 0x10a22390
    virtual void EndOfFile(int);                                                            // 0x10a223a0
    virtual void Module();                                                                  // 0x10a22390
    virtual void Symref(Symbol_t*);                                                         // 0x10a223a0
    virtual void Symdef(Symbol_t*);                                                         // 0x10a22c50
    virtual void Macroref(s_defn*);                                                         // 0x10a223a0
    virtual void Macrodef(s_defn*);                                                         // 0x10a22cc0
    virtual void Macroend();                                                                // 0x10a22390
    virtual void Owner(Symbol_t*);                                                          // 0x10a223a0
    virtual void Error();                                                                   // 0x10a22390
    virtual void Abort();                                                                   // 0x10a22390
    virtual void PCHName(char*);                                                            // 0x10a223a0
    virtual void PCHMark();                                                                 // 0x10a22390
    virtual void OpenFull();                                                                // 0x10a223b0
    virtual bool OpenIcc();                                                                 // 0x10a223c0
    virtual void EndRgn();                                                                  // 0x10a22ad0
    virtual unsigned long keyRef(Symbol_t*);                                                // 0x10a23000
    virtual SbrKey keyAssign(SbrKey);                                                       // 0x10a23010
private:
    virtual void interrupt();                                                               // 0x10a22390
    virtual void startRgn();                                                                // 0x10a22390
};

// Stub classes of other modules whose empty methods fold into the two functions above (ICF)
struct IPM { virtual void unused(); };                                                      // 0x10a22390
struct StubIPM : IPM {
    virtual void unused();                                                                  // 0x10a22390
    virtual void forceParseAll();                                                           // 0x10a22390
    virtual void noteSbrFileSize(long);                                                     // 0x10a223a0
};
struct MDWorkListItem { virtual void UpdateForPchUse(); };                                  // 0x10a22390
struct CCustomAttributeInfo { virtual void ApplyToSymbol(Symbol_t*); };                     // 0x10a223a0
struct FeBufferAllocator { virtual void DeAlloc(unsigned char*); };                         // 0x10a223a0
class WorkListItem {
public:
    virtual void AddToWorkList() = 0;
    virtual void DoTheWork() = 0;
    virtual Symbol_t* GetSymbol() = 0;
};
class WorkListUnknownFunction : public WorkListItem {
public:
    virtual void AddToWorkList();                                                           // 0x10a22390
    virtual void DoTheWork();                                                               // 0x10a22390
    virtual Symbol_t* GetSymbol();                                                          // 0x10a29440 (function.obj)
};

// the symbol / macro fields the writer reads
struct IdFlags { unsigned long m_f0; char* m_name; unsigned long m_flags; };   // Id_t: +4 name, +8 flags (0x200000: reported)
struct s_defn {
    IdFlags* m_id;                                   // +0x00
    struct DefnInfo { unsigned long m_key; unsigned long m_f4; }* m_info;   // +0x04 (the key's byte +3 is its generation)
};
class Symbol_t {
public:
    unsigned char m_kind : 5;                        // +0x00
    unsigned char m_bits0 : 3;
    unsigned char m_b1;                              // +0x01 bit 0; bit 6: skipped
    unsigned char m_b2;
    unsigned char m_b3;                              // +0x03 bit 3
    unsigned long m_f4;
    IdFlags* m_id;                                   // +0x08
    unsigned long m_f0c, m_f10, m_f14;
    Type_t const* m_type;                            // +0x18
    unsigned long m_key;                             // +0x1c low 24 bits key; high byte (+0x1f) generation
    unsigned long m_flags20;                         // +0x20 low 3 bits: storage class (sign-extended)
};
class Type_t {
public:
    unsigned short m_code;
    Type_t const* getMostBasicType() const;                                                 // 0x10a05e80
};
char* __fastcall GetCurrentPath();                                                          // (p0io.obj)
void __fastcall fzswrite(char const* s, FILE* f);                                           // (p0io.obj)
void __fastcall zeroTermDname(char* end, char* start, unsigned int* pcb);                   // (p0io.obj)
void __fastcall werr(FILE* f);                                                              // (p0io.obj)

#define SBR_LINE_ERR(n) fatal_varargs(FATAL_ICE, C1_SRCDIR C1_FILE, n)

SbrEmission SBR::emission;                                                                  // 0x10a8bda4
long SBR::offPastModule;                                                                    // 0x10a8bda8
unsigned short SBR::lineStart;                                                              // 0x10aa4928
SBREnabled* SBR::pSbrEnabled;                                                               // 0x10a8bdb0
SBRDisabled* SBR::pSbrDisabled;                                                             // 0x10a8bdb4

void __fastcall LazyEnqueue(unsigned char op, Symbol_t* sym);
void __fastcall BuildEntry(LazyQueueEntry* e, Symbol_t* sym);
static void __fastcall EmitEntry(LazyQueueEntry* e);

// @ 0x10a21a50
void __fastcall cwrite(char c)
{
    putc(c, Wstream);
}

// @ 0x10a21a80
// regs: this edi
void LazyQueueEntry::WriteSbrkey()
{
    unsigned int k = m_key & 0xffffff;
    putc((char)k, Wstream);
    putc((char)(k >> 8), Wstream);
    if (m_op & 0x40)
        putc((char)(k >> 16), Wstream);
}

// @ 0x10a21b10
// (no symbol; entry in esi) write one entry to Wstream
static void WriteEntry(LazyQueueEntry* e)
{
    if ((e->m_key & 0xffffff) + 0x8000 > 0xffff)
        e->m_op |= 0x40;
    putc((char)e->m_op, Wstream);
    unsigned char op = e->m_op & 0xbf;
    if (op >= 0x17)
        return;
    switch (op) {
    case 0:
    case 0x16:
        putc(3, Wstream);
        putc(0, Wstream);
        putc(2, Wstream);
        putc(0, Wstream);
        fzswrite(GetCurrentPath(), Wstream);
        return;
    case 2:
    case 0x15: {
        unsigned short line = (unsigned short)e->m_line;
        fwrite(&line, 2, 1, Wstream);
        return;
    }
    case 3: {
        cwrite((char)e->m_sub);
        fwrite(&e->m_flags, 2, 1, Wstream);
        e->WriteSbrkey();
        char* name = e->m_name;
        if (name == 0) {
            fzswrite("", Wstream);
            return;
        }
        unsigned int cb = (unsigned int)strlen(name) + 1;
        if (cb > 0xfff) {
            zeroTermDname(name + cb, name + 1, &cb);
            e->m_name[cb] = 0;
        }
        fzswrite(e->m_name, Wstream);
        return;
    }
    case 1:
    case 0xf:
        fzswrite(e->m_name, Wstream);
        return;
    case 4:
    case 5:
    case 0xb:
        e->WriteSbrkey();
        return;
    }
}

// @ 0x10a21d30
// regs: entry ecx; keeps the line numbers as deltas when it can, then writes the entry
static void __fastcall EmitEntry(LazyQueueEntry* e)
{
    if (e == 0)
        return;
    unsigned char op = e->m_op & 0xbf;
    if (op == 0x12 || op == 0x13 || op == 0x14)
        return;
    switch (op) {
    case 0:
    case 2:
    case 8:
    case 9:
    case 0xe:
    case 0xf:
    case 0x10:
    case 0x16:
        break;
    case 1:
        last_line = 0;
        fSbrLineAbs = false;
        break;
    default:
        if (last_line != e->m_line) {
            LazyQueueEntry t;
            memset(&t, 0, sizeof(t));
            SBR_SymRefBuffer = 0;
            if (!fSbrLineDeltas || fSbrLineAbs) {
                t.m_op = 2;
                fSbrLineAbs = false;
                t.m_line = e->m_line;
            } else {
                t.m_op = 0x15;
                t.m_line = e->m_line - last_line;
            }
            last_line = e->m_line;
            EmitEntry(&t);
        }
        break;
    case 10:
        fSbrLineAbs = true;
        break;
    case 0x15:
        if ((unsigned long)e->m_line < 0x11) {
            e->m_op = (unsigned char)e->m_line + 0x1f;
            Wstream = I_sbrfp;
            WriteEntry(e);
            return;
        }
        break;
    }
    Wstream = I_sbrfp;
    WriteEntry(e);
}

// @ 0x10a21e90
// regs: entry edi, defn esi
void __fastcall build_macrodef(LazyQueueEntry* e, s_defn* d)
{
    e->m_name = d->m_id->m_name;
    e->m_flags = 0;
    e->m_id = (Id_t*)d->m_id;
    e->m_op = 3;
    e->m_sub = (d->m_info->m_f4 != 0) + 5;
    SbrKey k;
    k.m_key = d->m_info->m_key;
    d->m_info->m_key = pSbr->keyAssign(k).m_key;
    e->m_key = d->m_info->m_key;
}

// @ 0x10a21ee0
// regs: the entry on the stack (ret 4); the position in ecx
void __fastcall SaveFileName(LazyQueueEntry* e)
{
    unsigned char const* src = Position().getFileName();
    size_t cb = strlen((char const*)src) + 1;
    char* dst = (char*)malloc(cb);
    if (dst == 0)
        fatal(FATALN(0x3c));
    strcpy_s(dst, cb, (char const*)src);
    e->m_name = dst;
    e->m_id = 0;
}

// @ 0x10a21f40
// (no symbol; entry in edi, symbol in esi)
static void FillSymKey(LazyQueueEntry* e, Symbol_t* s)
{
    if (!g_symSkip[s->m_kind] && SBR_SymRefBuffer != s && !(s->m_b1 & 0x40)) {
        s->m_key = pSbr->keyRef(s);
        e->m_key = s->m_key;
        if (e->m_name == 0) {
            e->m_name = s->m_id->m_name;
            e->m_id = (Id_t*)s->m_id;
        }
        return;
    }
    e->m_op = 0x14;
}

// @ 0x10a21f90
// regs: entry esi, symbol edi
void __fastcall build_symdef(LazyQueueEntry* e, Symbol_t* s)
{
    if (g_symSkip[s->m_kind] || (s->m_b1 & 0x40)) {
        e->m_op = 0x14;
        return;
    }
    SbrKey k;
    k.m_key = s->m_key;
    s->m_key = pSbr->keyAssign(k).m_key;
    e->m_key = s->m_key;
    bool fTag = false;
    if (e->m_name == 0) {
        e->m_name = s->m_id->m_name;
        e->m_id = (Id_t*)s->m_id;
    }
    unsigned int kind = s->m_kind;
    unsigned int sc;
    if (kind == 0 || kind > 0xe || kind == 5)
        sc = 0;
    else
        sc = (int)(s->m_flags20 << 29) >> 29;
    if ((sc & 0xff) == 0xffffffffu) {
        e->m_flags = 0;
        e->m_sub = 7;
    } else {
        if (kind == 2 || kind == 3)
            fTag = true;
        unsigned char c = (unsigned char)sc;
        if (c == 0) {
            if (BlockScope > 1)
                e->m_flags |= 1;
        } else {
            if (c < 3)
                e->m_flags = 0x40;
            else if (c == 3)
                e->m_flags = 2;
            else
                goto scope;
            if (kind == 7 || kind == 8) {
                if (!(s->m_b1 & 1))
                    e->m_flags |= 0x20;
            } else if (c == 1 && !(s->m_b3 & 8)) {
                e->m_flags |= 0x20;
            }
            goto done;
        scope:
            if (BlockScope > 1)
                e->m_flags |= 1;
        }
    done:
        if (fTag)
            e->m_flags |= 0x40;
        if (kind == 4) {
            unsigned int c2 = s->m_type->getMostBasicType()->m_code & 0x40f;
            if (c2 == 0x401)
                e->m_sub = 0xf;
            else if (c2 == 0x402)
                e->m_sub = 8;
            else if (c2 == 0x403)
                e->m_sub = 0xb;
            else if (s->m_type->getMostBasicType()->m_code & 0x200)
                e->m_sub = 9;
        } else {
            e->m_sub = g_symEntryKind[kind];
        }
    }
    if (e->m_op == 0x19) {
        e->m_op = 3;
        e->m_flags |= 0x20;
    }
}

// @ 0x10a22100
// regs: defn eax, entry ecx
void __fastcall build_macroref(LazyQueueEntry* e, s_defn* d)
{
    if (((unsigned char*)d->m_info)[3] == gSbrGen) {
        e->m_op = 4;
        e->m_key = *(unsigned long*)d->m_id;
        return;
    }
    build_macrodef(e, d);
    e->m_flags |= 0x20;
}

// @ 0x10a22130
// regs: symbol eax, entry ecx
void __fastcall build_symref(LazyQueueEntry* e, Symbol_t* s)
{
    e->m_op = 0x14;
    if (!g_symSkip[s->m_kind] && SBR_SymRefBuffer != s && !(s->m_b1 & 0x40)) {
        if (((unsigned char*)&s->m_key)[3] != gSbrGen) {
            e->m_op = 0x19;
            build_symdef(e, s);
            return;
        }
        e->m_key = s->m_key;
        if (e->m_name == 0) {
            e->m_name = s->m_id->m_name;
            e->m_id = (Id_t*)s->m_id;
        }
        e->m_op = 4;
        return;
    }
    e->m_op = 0x14;
}

// @ 0x10a221a0
// regs: the symbol (or macro definition) in eax, the entry on the stack (ret 4)
void __fastcall BuildEntry(LazyQueueEntry* e, Symbol_t* sym)
{
    e->m_line = CurrentLine();
    if (e->m_line == 0) {
        unsigned int op = e->m_op & 0xbf;
        if (op < 0x1a) {
            switch (op) {
            case 0:
            case 1:
            case 10:
            case 0xe:
            case 0x11:
            case 0x16:
                goto dispatch;
            case 3:
            case 0x19:
                sym->m_id->m_flags |= 0x200000;
                e->m_op = 0x14;
                return;
            case 0x13:
                ((s_defn*)sym)->m_id->m_flags |= 0x200000;
                break;
            }
        }
        e->m_op = 0x14;
        return;
    }
dispatch:
    switch (g_entryDispatch[e->m_op & 0xbf]) {
    case 1:
        SaveFileName(e);
        return;
    case 2:
        build_symdef(e, sym);
        return;
    case 3:
        build_symref(e, sym);
        return;
    case 4:
        FillSymKey(e, sym);
        break;
    case 5:
        e->m_op = 3;
        e->m_sub = 0x12;
        e->m_flags = 0;
        if (((unsigned char*)e)[0xb] != gSbrGen) {
            e->m_key &= 0xff000000;
            return;
        }
        break;
    case 6:
        build_macroref(e, (s_defn*)sym);
        return;
    case 7:
        build_macrodef(e, (s_defn*)sym);
        return;
    }
}

// @ 0x10a22320
// regs: op ecx? (folded), symbol on the stack (ret 4)
void __fastcall LazyEnqueue(unsigned char op, Symbol_t* sym)
{
    LazyQueueEntry e;
    e.m_line = CurrentLine();
    e.m_op = op;
    e.m_sub = 0;
    e.m_key = 0;
    e.m_name = 0;
    e.m_id = 0;
    e.m_flags = 0;
    BuildEntry(&e, sym);
    EmitEntry(&e);
}

// @ 0x10a22390 (the empty function: Abort, AddToWorkList, Blkbeg, Blkend, DoTheWork, Error, Finish, Flush, Macroend,
//               Modend, Module, PCHMark, UpdateForPchUse, adjustForCurrentChar, forceParseAll, freshBuf, interrupt,
//               reset, resetCurrentSource, sigToCurChar, startRgn, unused)
void SBRDisabled::Abort() {}
// @ 0x10a22390
void WorkListUnknownFunction::AddToWorkList() {}
// @ 0x10a22390
void SBRDisabled::Blkbeg() {}
// @ 0x10a22390
void SBRDisabled::Blkend() {}
// @ 0x10a22390
void WorkListUnknownFunction::DoTheWork() {}
// @ 0x10a22390
void SBRDisabled::Error() {}
// @ 0x10a22390
void SBRDisabled::Finish() {}
// @ 0x10a22390
void SBRDisabled::Flush() {}
// @ 0x10a22390
void SBREnabled::Flush() {}
// @ 0x10a22390
void SBRDisabled::Macroend() {}
// @ 0x10a22390
void SBRDisabled::Modend() {}
// @ 0x10a22390
void SBRDisabled::Module() {}
// @ 0x10a22390
void SBRDisabled::PCHMark() {}
// @ 0x10a22390
void MDWorkListItem::UpdateForPchUse() {}
// @ 0x10a22390 (SigMgrStub::adjustForCurrentChar, freshBuf, reset, resetCurrentSource, sigToCurChar: inline in c1.h)
// @ 0x10a22390
void StubIPM::forceParseAll() {}
// @ 0x10a22390
void SBRDisabled::interrupt() {}
// @ 0x10a22390
void SBRDisabled::startRgn() {}
// @ 0x10a22390
void IPM::unused() {}
// @ 0x10a22390
void StubIPM::unused() {}

// @ 0x10a223a0 (ret 4 stub)
void CCustomAttributeInfo::ApplyToSymbol(Symbol_t*) {}
// @ 0x10a223a0
void FeBufferAllocator::DeAlloc(unsigned char*) {}
// @ 0x10a223a0
void SBRDisabled::EndOfFile(int) {}
// @ 0x10a223a0
void SBRDisabled::Macroref(s_defn*) {}
// @ 0x10a223a0
void SBRDisabled::Owner(Symbol_t*) {}
// @ 0x10a223a0
void SBRDisabled::PCHName(char*) {}
// @ 0x10a223a0
void SBRDisabled::Symref(Symbol_t*) {}
// @ 0x10a223a0
void StubIPM::noteSbrFileSize(long) {}

// @ 0x10a223b0
void SBRDisabled::OpenFull()
{
    SBR::emission = SBR_OFF;
}

// @ 0x10a223c0
bool SBRDisabled::OpenIcc()
{
    SBR::emission = SBR_OFF;
    return true;
}

// @ 0x10a223d0
SBR* __fastcall SBR::Disable()
{
    SBRDisabled* p = pSbrDisabled;
    if (p == 0) {
        p = (SBRDisabled*)malloc(4);
        if (p == 0)
            fatal(FATALN(0x3c));
        new (p) SBRDisabled;
    }
    pSbrDisabled = p;
    return p;
}

// @ 0x10a22400
SBR* __fastcall SBR::Open(char*)
{
    char* nameFlg = SourceBrowserNamFlg;
    if (nameFlg == 0) {
        SBRDisabled* d = (SBRDisabled*)malloc(4);
        if (d == 0)
            fatal(FATALN(0x3c));
        new (d) SBRDisabled;
        pSbrDisabled = d;
        return d;
    }
    emission = SBR_COLLECT;
    SBREnabled* e = (SBREnabled*)malloc(0xc);
    if (e == 0)
        fatal(FATALN(0x3c));
    new (e) SBREnabled;
    e->m_name = _strdup(nameFlg);
    pSbrEnabled = e;
    return e;
}

// @ 0x10a22470
void SBREnabled::Finish()
{
    if ((WarnIsError > 1) + Nerrors != 0)
        pSbr->Error();
    pSbr->Flush();
    if (emission == SBR_ICC) {
        writeSbrPatchTable();
    } else {
        IpmCall(0xc8, ftell(I_sbrfp));
    }
    werr(I_sbrfp);
    if (I_sbrfp && fclose(I_sbrfp) == 0)
        return;
    if (ExecutionState != (CompilerExecutionState_t)7 && ExecutionState != (CompilerExecutionState_t)6) {
        char const* name = SourceBrowserNamFlg ? SourceBrowserNamFlg : "";
        fatal_varargs(FATAL_CLOSE, 0x154, name, 0x65, *_errno());
    }
}

// @ 0x10a22530
void __fastcall SBR::Interrupt()
{
    if (pSbrEnabled) {
        pSbrEnabled->interrupt();
        SBREnabled* e = pSbrEnabled;
        if (e) {
            char* name = e->m_name;
            free(name);
            free(e);
        }
        pSbrEnabled = 0;
    }
    if (pSbrDisabled) {
        free(pSbrDisabled);
        pSbrDisabled = 0;
    }
}

// @ 0x10a22590
void SBREnabled::interrupt()
{
    if (I_sbrfp) {
        if (fclose(I_sbrfp) != 0)
            error(ERRN(0x972), m_name);
        size_t cch = strlen(m_name) + 1;
        wchar_t* wname = (wchar_t*)HeapManager::ActiveHeaps[LIFE_1].AllocEven((cch * 2 + 3) & ~3u);
        UTF8ToUnicodeCch((unsigned char const*)m_name, wname, (int)cch, (unsigned int)cch);
        if (_wunlink(wname) != 0 && *_errno() != 2)
            error(ERRN(0x972), m_name);
    }
}

// @ 0x10a22630
void SBREnabled::OpenFull()
{
    size_t cch = strlen(m_name) + 1;
    wchar_t* wname = (wchar_t*)HeapManager::ActiveHeaps[LIFE_1].AllocEven((cch * 2 + 3) & ~3u);
    UTF8ToUnicodeCch((unsigned char const*)m_name, wname, (int)cch, (unsigned int)cch);
    if (_wfopen_s(&I_sbrfp, wname, L"w+b") != 0) {
        char* name = m_name;
        if (ExecutionState != (CompilerExecutionState_t)7 && ExecutionState != (CompilerExecutionState_t)6)
            fatal_varargs(FATAL_OPEN, 0x154, name ? name : "", 0x65, *_errno());
    }
    setvbuf(I_sbrfp, 0, 0, 0x1000);
    IpmCall(0xc4);
    IpmCall(0xc0);
    LazyEnqueue(0, 0);
    pSbr->Flush();
    if (PchXFlag || fPersistentPch) {
        pSbr->Flush();
        offPastModule = ftell(I_sbrfp);
    }
    gSbrGen = 1;
    emission = SBR_FULL;
}

// @ 0x10a22750
bool SBREnabled::OpenIcc()
{
    if (!fSbrLineDeltas)
        return false;
    size_t cch = strlen(m_name) + 1;
    wchar_t* wname = (wchar_t*)HeapManager::ActiveHeaps[LIFE_1].AllocEven((cch * 2 + 3) & ~3u);
    UTF8ToUnicodeCch((unsigned char const*)m_name, wname, (int)cch, (unsigned int)cch);
    struct _stat64i32 st;
    if (_wstat64i32(wname, &st) == -1) {
        if (*_errno() == 2)
            return false;
        fatal_io_CRT(FATAL_OPEN, 0, 0);
        return false;
    }
    if (st.st_size != 0) {
        int cbPrev = IpmCall(0xcc);
        if (st.st_size <= cbPrev * 2) {
            if (_wfopen_s(&I_sbrfp, UTF8ToW(m_name, 3), L"r+b") != 0)
                fatal_io_CRT(FATAL_OPEN, 0, 0);
            setvbuf(I_sbrfp, 0, 0, 0x1000);
            long off;
            long magic;
            int whence;
            if (fseek(I_sbrfp, -8, SEEK_END) == 0 && fread(&off, 4, 1, I_sbrfp) == 1 && fread(&magic, 4, 1, I_sbrfp) == 1
                && magic == 0x4a525301) {
                whence = SEEK_SET;
            } else {
                whence = SEEK_END;
                off = 0;
            }
            if (fseek(I_sbrfp, off, whence) != 0)
                fatal_io_CRT(FATAL_OPEN, 0, 0);
            emission = SBR_ICC;
            return true;
        }
        return false;
    }
    if (_wfopen_s(&I_sbrfp, UTF8ToW(m_name, 3), L"w+b") != 0)
        fatal_io_CRT(FATAL_OPEN, 0, 0);
    setvbuf(I_sbrfp, 0, 0, 0x1000);
    if (IpmCall(0xac) != 0) {
        emission = SBR_ICC;
        return true;
    }
    SBR_LINE_ERR(0x5f9);
}

// @ 0x10a22960
void SBR::StartRgn(bool fForce)
{
    lineStart = (unsigned short)CurrentLine();
    SBR* s;
    if (emission == SBR_FULL || fForce) {
        s = pSbrEnabled ? (SBR*)pSbrEnabled : (SBR*)pSbrDisabled;
    } else {
        s = pSbrDisabled;
        if (s == 0) {
            SBRDisabled* d = (SBRDisabled*)malloc(4);
            if (d == 0)
                fatal(FATALN(0x3c));
            new (d) SBRDisabled;
            pSbr = d;
            pSbrDisabled = d;
            ((SBR*)d)->startRgn();
            return;
        }
    }
    pSbr = s;
    s->startRgn();
}

// @ 0x10a22a00
void SBREnabled::startRgn()
{
    if (emission == SBR_ICC) {
        pSbr->Flush();
        m_offRgn = ftell(I_sbrfp);
        LazyEnqueue(0, 0);
        gSbrGen = gSbrGen + (gSbrGen == 0xff) + 1;
        last_line = lineStart;
        return;
    }
    m_offRgn = -1;
}

// @ 0x10a22a60
void SBREnabled::EndRgn()
{
    if (Fdepth == 0) {
        pSbr->Flush();
        if (!IpmCall(0xb0, lineStart, CurrentLine(), m_offRgn))
            SBR_LINE_ERR(0x652);
    }
}

// @ 0x10a22ad0
void SBRDisabled::EndRgn()
{
    if (Fdepth == 0 && emission != SBR_OFF) {
        if (!IpmCall(0xb4, lineStart, CurrentLine()))
            SBR_LINE_ERR(0x65d);
    }
}

// @ 0x10a22b40
void SBREnabled::Blkend()
{
    if (gBlockDepth < 1) {
        gBlockDepth = 0;
        return;
    }
    gBlockDepth--;
    LazyEnqueue(0, 0);
}

// @ 0x10a22b70
void SBREnabled::Blkbeg()
{
    gBlockDepth++;
    LazyEnqueue(0, 0);
}

// @ 0x10a22b90
void SBREnabled::Abort()
{
    _iobuf* save = Wstream;
    LazyEnqueue(0, 0);
    Wstream = save;
}

// @ 0x10a22bb0
void SBREnabled::Error()
{
    if (SourceBrowserNam)
        LazyEnqueue(0, 0);
}

// @ 0x10a22bd0
void SBREnabled::Modend()
{
    LazyEnqueue(0, 0);
}

// @ 0x10a22be0
void SBREnabled::EndOfFile(int fFinal)
{
    if (emission != SBR_ICC || fFinal != 0)
        pSbr->Blkend(), (void)0;
}

// @ 0x10a22c00
void SBREnabled::Module()
{
    LazyEnqueue(0, 0);
}

// @ 0x10a22c10
void SBREnabled::Symref(Symbol_t* s)
{
    if (!(g_miscFlags2 & 0x8000) && !(s->m_id->m_flags & 0x200000))
        LazyEnqueue(0, s);
}

// @ 0x10a22c40
void SBREnabled::Symdef(Symbol_t* s)
{
    LazyEnqueue(0, s);
}

// @ 0x10a22c50
void SBRDisabled::Symdef(Symbol_t* s)
{
    if (emission == SBR_COLLECT)
        s->m_id->m_flags |= 0x200000;
}

// @ 0x10a22c70
void SBREnabled::Macroref(s_defn* d)
{
    if (!(g_miscFlags2 & 0x8000) && !(d->m_id->m_flags & 0x200000))
        LazyEnqueue(0, (Symbol_t*)d);
}

// @ 0x10a22ca0
void SBREnabled::Macrodef(s_defn* d)
{
    if (((unsigned char*)d->m_info)[3] != gSbrGen)
        LazyEnqueue(0, (Symbol_t*)d);
}

// @ 0x10a22cc0
void SBRDisabled::Macrodef(s_defn* d)
{
    if (emission == SBR_COLLECT)
        d->m_id->m_flags |= 0x200000;
}

// @ 0x10a22ce0
void SBREnabled::Macroend()
{
    LazyEnqueue(0, 0);
}

// @ 0x10a22cf0
void SBREnabled::Owner(Symbol_t*)
{
    LazyEnqueue(0, 0);
}

// @ 0x10a22d00
void SBREnabled::PCHName(char* name)
{
    LazyQueueEntry e;
    memset(&e, 0, sizeof(e));
    e.m_op = 0xf;
    size_t cb = strlen(name) + 1;
    char* copy = (char*)malloc(cb);
    if (copy == 0)
        fatal(FATALN(0x3c));
    strcpy_s(copy, cb, name);
    e.m_name = copy;
    EmitEntry(&e);
}

// @ 0x10a22da0
void SBREnabled::PCHMark()
{
    LazyQueueEntry e;
    memset(&e, 0, sizeof(e));
    e.m_op = 0x10;
    EmitEntry(&e);
    PCHMarkEmitted = true;
}

// @ 0x10a22e00
void SBREnabled::writeSbrPatchTable()
{
    pSbr->Flush();
    long off = ftell(I_sbrfp);
    LazyEnqueue(0, 0);
    pSbr->Flush();
    int n = IpmCall(0xb8);
    for (int i = 0; i < n; i++) {
        void* item;
        if (!((int (__thiscall*)(void*, long, void**))(*(void***)pIPM)[0xbc / 4])(pIPM, i, &item))
            SBR_LINE_ERR(0x73d);
        if (((long*)item)[2] != -1) {
            putc(0x17, I_sbrfp);
            fwrite(item, 0xc, 1, I_sbrfp);
        }
    }
    putc(0x18, I_sbrfp);
    fwrite(Input_file, strlen(Input_file) + 1, 1, I_sbrfp);
    fwrite(&off, 4, 1, I_sbrfp);
    long magic = 0x4a525301;
    fwrite(&magic, 4, 1, I_sbrfp);
}

// @ 0x10a22f70
unsigned long SBREnabled::keyRef(Symbol_t* s)
{
    if (((unsigned char*)&s->m_key)[3] != gSbrGen)
        LazyEnqueue(0, s);
    return s->m_key & 0xffffff;
}

// @ 0x10a22fa0
SbrKey SBREnabled::keyAssign(SbrKey k)
{
    unsigned long v = k.m_key;
    if ((v >> 24) != gSbrGen) {
        if ((v & 0xffffff) == 0) {
            if (gNextSbrKey > 0x7ffffffe)
                fatal(FATALN(0x37));
            unsigned long x = gNextSbrKey ^ v;
            gNextSbrKey++;
            v = v ^ (x & 0xffffff);
        }
        v = (v & 0xffffff) | ((unsigned long)gSbrGen << 24);
    }
    SbrKey r;
    r.m_key = v;
    return r;
}

// @ 0x10a23000
unsigned long SBRDisabled::keyRef(Symbol_t* s)
{
    return s->m_key & 0xffffff;
}

// @ 0x10a23010
SbrKey SBRDisabled::keyAssign(SbrKey)
{
    SbrKey r;
    r.m_key = 0;
    __debugbreak();
    return r;
}

// @ 0x10a23020
void SBR::adjustPchLine()
{
    struct Item { long m_a; unsigned short m_line; unsigned short m_pad; long m_off; };
    Item* it;
    if (!((int (__thiscall*)(void*, long, void**))(*(void***)pIPM)[0xbc / 4])(pIPM, 0, (void**)&it))
        SBR_LINE_ERR(0x784);
    long line = CurrentLine();
    if ((long)it->m_line != line) {
        it->m_line = (unsigned short)CurrentLine();
        pSbrEnabled->Flush();
        it->m_off = ftell(I_sbrfp);
        LazyEnqueue(0, 0);
    }
}
