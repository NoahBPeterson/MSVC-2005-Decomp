// error.obj of c1.dll (0x10a50370 to 0x10a52e46, 10,696 bytes): the front end's diagnostics. error/warning/fatal
// format a message (get_message loads the UTF-16 text from clui.dll, GenerateMessage expands %-sequences), queue it in
// the DiagnosticState_t and print it through ReallyOutputDiagnosticString (console, IDE pipe or redirected file).
// The DiagnosticState_t/MessageBuffer_t/MessageItem_t classes live in this obj's anonymous namespace.
//
// First draft: see error.md. Numbers: errors keep their own number (C2220 = 0x8ac), fatal errors are n + 1000,
// warnings n + 4000 (the MessageItem_t category word: 1000 fatal, 2000 error, 4000 warning, 6000 note).
#define C1_FILE "error.c"
#include "c1.h"
#include <stdarg.h>
#include <conio.h>

/* local declarations: to merge into the shared headers */

enum MessageNumber { MSGNUM_MAX = 0x7fffffff };
enum WarningNumber { WARNING_MAX = 0x7fffffff };
enum warn_t { WARN_LEVEL_MAX = 0x7fffffff };

class Filename {
public:
    unsigned char* OriginalName() const;                                                    // 0x10a092b0 (this in ecx)
    struct Name { unsigned char m_x0[4]; unsigned char* m_edited; };
    Name* m_name;                                    // +0x00 (read when fEncCompile: m_name->m_edited)
};
// Position's getLineNumber/getFileNameSym (0x10a09600, 0x10a09630; this in eax). c1.h's Position cannot be extended
// from here, so they are declared on a same-layout stand-in (merge into class Position).
struct PositionExt {
    void* m_p;
    long getLineNumber() const;
    Filename* getFileNameSym() const;
};
#define POSKEY(p) (*(unsigned long const*)&(p))      // Position is one pointer-sized word

struct Id_t {                                        // identifier record of a symbol
    unsigned char m_x0[4];
    char* m_name;                                    // +0x04
};
struct SymExt {                                      // what Symbol_t::m_ext points to
    unsigned char m_x0[8];
    class Type_t const* m_type;                      // +0x08
};
class Symbol_t {                                     // only the fields error.obj reads
public:
    union {
        unsigned short m_kind16;                     // +0x00 0xf9: a template-ish tag (%$A)
        struct { unsigned char m_k; unsigned char m_flags; };   // +0x01 bit 6: deprecated
    };
    unsigned char m_x2[6];
    Id_t* m_id;                                      // +0x08
    Symbol_t* m_next;                                // +0x0c
    SymExt* m_ext;                                   // +0x10
    unsigned long m_pos;                             // +0x14 position of the declaration
};
class Type_t {
public:
    unsigned short m_bt;                             // +0x00 basic type; 0x4000 unsigned, 0x2000 signed
    Type_t const* getMostBasicType() const;                                                 // 0x10a05e80 (eax)
    bool isHRESULT() const;                                                                 // 0x10a1c6e0
};
extern Symbol_t* Current_function;                                                         // 0x10ab5f40
extern bool g_fHResultNames;                                                               // 0x10a8b2ec: print HRESULT by name

// Zg*: type/declarator pretty printer (zg.obj) and its scratch buffers
extern unsigned int ZgFlags;                                                               // 0x10a8a3b0
extern int zgDepth;                                                                        // 0x10a8a3c8
extern int numZGBuffs;                                                                     // 0x10a8a3c0
struct ZGbuff {                                      // 0x18 bytes
    int m_inUse;                                     // +0x00
    int m_x04[4];
    int m_depth;                                     // +0x14 zgDepth of the message using it
};
extern ZGbuff* bufflist;                                                                   // 0x10a8a3bc
unsigned int __fastcall AllocateZGbuffer();                                                // 0x10a46700
unsigned int __fastcall ZgDeclarator(Symbol_t*, Type_t const*);                            // 0x10a457f0
unsigned int __fastcall ZgIndir1(unsigned int, Type_t const*, bool);                       // 0x10a45a80
char* __fastcall RedeemAndFreeZG(unsigned int);                                            // 0x10a46970
char const* __fastcall ZgBTName(unsigned short);                                           // 0x10a45470
char* __fastcall _IMltoa(__int64 const&, char*, int, int);                                 // 0x10a1d8c0
// strings, text buffers
char* __fastcall WToUTF8(unsigned short const*, lifetime_e);                               // 0x10a09200
unsigned short* __fastcall UTF8ToW(char const*, lifetime_e);                               // 0x10a09380
char* __fastcall pstrdup(char*, lifetime_e);                                               // 0x10a50320
extern "C" int __fastcall UnicodeToUTF8Cch(unsigned short const* src, int cchSrc, char* dst, int cchDst);   // 0x10a19e00
extern "C" int __fastcall UnicodeLengthOfUTF8Cb(unsigned char const* pb, int cb);          // 0x10a1a1b0
struct Buffer {                                      // 0x0c bytes: owns a heap string
    char* m_p;                                       // +0x00
    unsigned int m_cb;                               // +0x04
    unsigned int m_cap;                              // +0x08
    ~Buffer();                                                                              // 0x10a0e6d0
};
class TextBuffer : public Buffer {
public:
    TextBuffer(lifetime_e, long);                                                           // 0x10a0e700
    void Append(char const*);                                                               // 0x10a0e6a0
    void Format(char const*, ...);                                                          // 0x10a0e3e0
};
class CScratchBuffer {
public:
    static bool __fastcall CheckException(struct _EXCEPTION_POINTERS*);                    // 0x10a0e890
};
// position map (p0macros.obj, 0x10a8b2b8): the item a key falls into
struct PositionMapItem_t { unsigned long m_first; unsigned long m_second; unsigned long m_third; };
class PositionMap_t {
public:
    unsigned long m_x00[3];
    PositionMapItem_t m_cache;                       // +0x0c last hit (0x10a8b2c4)
    PositionMapItem_t* findPosition(unsigned long key) const;                               // 0x10a0e9d0 (eax)
};
extern PositionMap_t gPositionMap;                                                         // 0x10a8b2b8
// main.obj, cleanup
__declspec(noreturn) void __fastcall ExitPass(int);                                        // 0x10a4a560
void __fastcall CleanupMemory();                                                           // 0x10a4a410
void __fastcall ErrorCleanup();                                                            // 0x10a4a4a0
HINSTANCE__* __fastcall LoadCLUI(unsigned short*, unsigned int);                           // 0x10a53460
void __fastcall setUserWarningLevel(WarningNumber, warn_t);                                // 0x10a10310
extern HINSTANCE__* UIHandle;                                                              // 0x10a8a39c
extern bool Prep;                                                                          // 0x10a8bcdd
extern bool BdFlg;                                                                         // 0x10ab5deb
extern bool DontTrapExceptions;                                                            // 0x10a8bcdc
extern int WarnIsError;                                                                    // 0x10ab5dec
extern int Nerrors;                                                                        // 0x10ab5ec0
extern int Nsilent_errors;                                                                 // 0x10a8bce0
extern int Fdepth;                                                                         // 0x10a8be00
extern char* StdoutFile;                                                                   // 0x10ab5eec
extern bool Cmd_OneLineDiagnostics;                                                        // 0x10a89841
extern bool Cmd_ShortDiagnostics;                                                          // 0x10a89842
extern char const** Tokstrings_text;                                                       // 0x10a8c320
extern unsigned char* pszCurrentInjectedText;                                              // 0x10aa4ab8
extern unsigned int g_diagFlags;                                                           // 0x10a8af90 bit 0x800: silent
extern unsigned char g_fMsgBit;                                                            // 0x10a8bcac
extern unsigned char g_bFormatCaret;                                                       // 0x10a8b325 (%$^ argument)
extern s_dict_t* g_deprecatedText;                                                         // 0x10a8ad40 symbol -> text
// the warning table: [0] = highest level shown, from +8 two 4-bit entries per warning number
struct WarnTab { int m_maxLevel; unsigned char m_x04[4]; unsigned char m_levels[1]; };
extern WarnTab** g_ppWarnTab;                                                              // 0x10a8ad48
// Incremental parse manager (vtable slots 16 and 17 are called here)
struct IncrParseMgr {
    virtual void s00() = 0; virtual void s01() = 0; virtual void s02() = 0; virtual void s03() = 0;
    virtual void s04() = 0; virtual void s05() = 0; virtual void s06() = 0; virtual void s07() = 0;
    virtual void s08() = 0; virtual void s09() = 0; virtual void s10() = 0; virtual void s11() = 0;
    virtual void s12() = 0; virtual void s13() = 0; virtual void s14() = 0; virtual void s15() = 0;
    virtual int NoteWarning() = 0;                   // slot 16 (+0x40)
    virtual int NoteError() = 0;                     // slot 17 (+0x44)
};
extern IncrParseMgr* pIPM;                                                                 // 0x10aa4ac4
class SqmLogger_t {                                  // the first nine message numbers raised
public:
    int m_code[9];                                   // +0x00
    int m_n;                                         // +0x24
};
extern SqmLogger_t SqmLogger;                                                              // 0x10ab5e78
static inline void SqmNote(int code)
{
    if (SqmLogger.m_n < 9)
        SqmLogger.m_code[SqmLogger.m_n++] = code;
}
// exception record of a delay-load failure seen while formatting (0x10ab6640..)
extern int g_dloadKind;                                                                    // 0x10ab6640
extern char* g_dloadModule;                                                                // 0x10ab6644
extern char* g_dloadProc;                                                                  // 0x10ab6648
extern unsigned long g_dloadOrdinal;                                                       // 0x10ab664c

struct TokStreamTop {                                // what tokenInputStack's top entry points at
    unsigned char m_x00[0x38];
    unsigned char* m_injectedText;                   // +0x38
    unsigned long m_posKey;                          // +0x3c
};
#define TOKSTREAM_TOP() (**(TokStreamTop***)((char*)&tokenInputStack + 4))
#define TOKSTREAM_TOPPP() (*(TokStreamTop***)((char*)&tokenInputStack + 4))

// ---------------------------------------------------------------------------------------------------- the classes
void __fastcall errorVA(Position, ErrorNumber, char*);                                     // 0x10a50790
__declspec(noreturn) void __fastcall fatalVA(Position, FatalNumber, char*);                                     // 0x10a509c0
bool __fastcall warningVA(Position, int, WarningNumber, char*);                            // 0x10a50af0
void __cdecl error_with_forced_pos(Position, ErrorNumber, ...);                           // 0x10a505c0
void __cdecl message_continuation(MessageNumber, ...);                                     // 0x10a50e40
void __cdecl fatal_varargs_noexit(FatalNumber, ...);                                       // 0x10a50920
bool __cdecl warning(int, WarningNumber, ...);                                             // 0x10a50aa0
bool __cdecl warning_with_forced_pos(Position, int, WarningNumber, ...);                   // 0x10a50ad0
void __fastcall ReallyOutputDiagnosticString(char*, unsigned int, FILE*);                  // 0x10a50ce0
int __fastcall do_format(char*, char const*, int, char*);                                  // 0x10a50eb0
void __fastcall ReportDeprecated(Symbol_t*, Position);                                     // 0x10a52c90
unsigned short const* __fastcall get_message(unsigned int);                                // 0x10a52d30
void __fastcall GaspAndDie(bool);                                                          // 0x10a508c0
void __fastcall fatal_io_Win32_(FatalNumber, int, unsigned char*);
template<int N> int __cdecl sprintf(char (&buf)[N], char const* fmt, ...);                 // 0x10a52e30 for N = 6

class OutputTarget_t {                               // where diagnostics go: console / IDE pipe / stream
public:
    OutputTarget_t(FILE*);                                                                  // 0x10a503f0
    int m_kind;                                      // +0x00 0 console (_cputws), 1 handle (WriteFile), 2 stream
    void* m_handle;                                  // +0x04 the IDE's output handle (VS_UNICODE_OUTPUT)
};
int __fastcall IsRunningUnderIDE(void**);                                                  // 0x10a50370
OutputTarget_t const& __fastcall GetOutputTarget(FILE*);                                   // 0x10a50460
void __fastcall preloadMessages();                                                         // 0x10a504c0
char* __fastcall __NMSG_TEXT(unsigned int);                                                // 0x10a50550

// dequeue_T<T, LIFE>: singly linked queue with nodes from lifetime LIFE; insertion_point inserts behind a cursor
template<class T, int LIFE> class dequeue_T {
public:
    struct Node { T m_item; Node* m_next; };
    class insertion_point {
    public:
        void insert(T item);                                                                // 0x10a52dd0
        dequeue_T* m_queue;                          // +0x00
        Node* m_cur;                                 // +0x04
    };
    Node* m_head;                                    // +0x00
    Node* m_tail;                                    // +0x04
};

namespace {

class MessageItem_t;

class MessageBuffer_t {                              // output cursor over a heap block or the fail-safe buffer
    LTCG_ROOTS;
    friend int __fastcall ::do_format(char*, char const*, int, char*);
public:
    MessageBuffer_t();                                                                      // 0x10a51580
    char* GetResult();                                                                      // 0x10a51600
    void AppendChar(char c);                                                                // 0x10a51650
    void AppendNChar(char c, unsigned int n);                                               // 0x10a51680
    void AppendStr(char const* s);                                                          // 0x10a516c0
    void AppendStrN(char const* s, unsigned int n);                                         // 0x10a516e0
    char* m_cur;                                     // +0x00 next byte to write
    unsigned int m_left;                             // +0x04 bytes left (not counted down with m_fNoLimit)
    char* m_start;                                   // +0x08
    unsigned char m_fHeap : 1;                       // +0x0c bit 0: may grow (heap block)
    unsigned char m_fTrunc : 1;                      //       bit 1: output was cut: ends in "..."
    unsigned char m_fNoLimit : 1;                    //       bit 2: m_left is not maintained (do_format with -1)
private:
    bool GrowBuffer();                                                                      // 0x10a51780
    static char sm_FailSafeBuffer[0x800];                                                   // 0x10ab70d0
};
C1_SIZE(MessageBuffer_t, 0x10);

class DiagnosticState_t;
class MessageItem_t {                                // one diagnostic: number, text, up to eight arguments
    LTCG_ROOTS;
    friend class DiagnosticState_t;
    friend int __fastcall ::do_format(char*, char const*, int, char*);
public:
    void Initialize(char const* text, ...);                                                 // 0x10a517d0
    void Initialize(int category, int number, ...);                                         // 0x10a51800
    void GenerateMessage(MessageBuffer_t* buf);                                             // 0x10a51c40
    unsigned short m_cat;                            // +0x00 1000 fatal, 2000 error, 4000 warning, 6000 note
    unsigned short m_num;                            // +0x02 message number
    char const* m_text;                              // +0x04 UTF-8 format text
    union Arg {                                      // +0x08 + 8 * i
        char c; int i; void* p; __int64 ll; double d;
    } m_args[8];
    char m_star[8];                                  // +0x48 format char behind "%$*" for argument i
    bool m_fPos;                                     // +0x50 saw "%$q": prefix with the symbol's position
    Symbol_t* m_pSym;                                // +0x54 last symbol argument
private:
    enum MessageArgumentKind {
        MAK_NONE = 0, MAK_CHAR = 1, MAK_STR = 2, MAK_INT = 3, MAK_SYSERR = 4, MAK_I64 = 5, MAK_TOKEN = 6,
        MAK_SYMBOL = 7, MAK_TYPE = 8, MAK_ID = 9, MAK_POS = 10, MAK_TARGS = 11, MAK_DOUBLE = 12, MAK_CARET = 13,
        MAK_NEWLINE = 14, MAK_STAR = 15
    };
    MessageArgumentKind GetExtendedArgumentKind(char const*& p);                            // 0x10a51850
    void ScanMessage(char** ap);                                                            // 0x10a51990
};
C1_SIZE(MessageItem_t, 0x58);

struct __declspec(novtable) IContextProvider {       // pushed by the parser: prints "while compiling ..." notes
    virtual void Generate() = 0;
};

class DiagnosticState_t {
    LTCG_ROOTS;
public:
    void BeginDiagnostic(Position pos);                                                     // 0x10a50fd0
    void EndDiagnostic();                                                                   // 0x10a51030
    void ImmediateMessage(int cat, int num, char** ap);                                    // 0x10a510e0 (num in eax)
    void GenerateInjectedContext(int);                                                      // 0x10a506c0

    dequeue_T<MessageItem_t*, 6> m_immediate;        // +0x00 messages to print now
    dequeue_T<MessageItem_t*, 6>::insertion_point m_ip;   // +0x08 where ImmediateMessage inserts while busy
    bool m_fBusy;                                    // +0x10 ProcessImmediateQueue is running
    dequeue_T<MessageItem_t*, 6> m_endOfDiag;        // +0x14 messages held until EndDiagnostic
    struct ContextNode { IContextProvider* m_provider; ContextNode* m_next; };
    ContextNode* m_contexts;                         // +0x1c
    int m_depth;                                     // +0x20 nested BeginDiagnostic calls
    int m_state;                                     // +0x24 0 idle, 1 begun, 2 first line printed, 3, 4 ended
    unsigned long m_posKey;                          // +0x28 position of the diagnostic
    int m_indent;                                    // +0x2c column of continuation lines (width of "file(n) : ")
    bool m_fSuppress;                                // +0x30 notes of a suppressed warning are dropped
    void* m_hMutex;                                  // +0x34
private:
    unsigned char* MakeInjectedContextString(unsigned char* text);                          // 0x10a505f0 (this in eax)
    void ProcessMessage(MessageBuffer_t* buf, MessageItem_t* item);                         // 0x10a51180
    void ProcessImmediateQueue();                                                           // 0x10a51350
    void ProcessEndOfDiagnosticQueue();                                                     // 0x10a514e0
    void ProcessContextStack();                                                             // 0x10a51540
};
C1_SIZE(DiagnosticState_t, 0x38);

DiagnosticState_t theDiagnosticState;                                                       // 0x10abc614
void __fastcall PositionMessageContinuation(Symbol_t* sym, unsigned short number);          // 0x10a50f90

}  // namespace

typedef dequeue_T<MessageItem_t*, 6> MsgQueue;

// the strings print_severity picks from (rdata at 0x10a7a81c, in this order)
extern const char MSG_note_str[];                                                          // 0x10a7a81c
extern const char MSG_warning_str[];                                                       // 0x10a7a824
extern const char MSG_error_str[];                                                         // 0x10a7a82c
extern const char MSG_fatalerror_str[];                                                    // 0x10a7a834
const char MSG_note_str[] = "note";
const char MSG_warning_str[] = "warning";
const char MSG_error_str[] = "error";
const char MSG_fatalerror_str[] = "fatal error";

#define HEAP6 (HeapManager::ActiveHeaps[LIFE_6])

// @ 0x10a50370
int __fastcall IsRunningUnderIDE(void** ph)
{
    WCHAR buf[64];
    if (GetEnvironmentVariableW(L"VS_UNICODE_OUTPUT", 0, 0) == 0)
        return 0;
    GetEnvironmentVariableW(L"VS_UNICODE_OUTPUT", buf, 64);
    *ph = (void*)_wtoi(buf);
    return 1;
}

// @ 0x10a503f0
OutputTarget_t::OutputTarget_t(FILE* f)
{
    HANDLE h = (HANDLE)_get_osfhandle(_fileno(f));
    DWORD mode;
    if ((GetFileType(h) & 0xffff7fff) == FILE_TYPE_CHAR && GetConsoleMode(h, &mode)) {
        m_kind = 0;                                  // a console: write wide characters
        return;
    }
    if (Prep) {
        m_kind = 2;
        return;
    }
    m_kind = IsRunningUnderIDE(&m_handle) ? 1 : 2;
}

// @ 0x10a50460
OutputTarget_t const& __fastcall GetOutputTarget(FILE* f)
{
    if (f == &__iob_func()[1]) {                     // stdout
        static OutputTarget_t out(f);
        return out;
    }
    static OutputTarget_t other(f);
    return other;
}

// @ 0x10a504c0
void __fastcall preloadMessages()
{
    char buf[0x400];
    for (_message* m = __MSGTAB; m->number != 0; m++) {
        unsigned short const* w = get_message(m->number);
        int cch = (int)wcslen((wchar_t const*)w) + 1;
        UnicodeToUTF8Cch(w, cch, buf, 0x400);
        m->text = _strdup(buf);
    }
}

// @ 0x10a50550
char* __fastcall __NMSG_TEXT(unsigned int n)
{
    static bool fLoaded;                             // 0x10a89843
    if (!fLoaded) {
        preloadMessages();
        fLoaded = true;
    }
    _message* m = __MSGTAB;
    while (m->number != 0 && (unsigned int)m->number != n)
        m++;
    return (char*)m->text;
}

// @ 0x10a50590
void __cdecl error(ErrorNumber n, ...)
{
    if (g_diagFlags & 0x800) {
        Nsilent_errors++;
        return;
    }
    va_list ap;
    va_start(ap, n);
    errorVA(tokenInputStack.m_pos, n, ap);
}

// @ 0x10a505c0
void __cdecl error_with_forced_pos(Position pos, ErrorNumber n, ...)
{
    if (g_diagFlags & 0x800) {
        Nsilent_errors++;
        return;
    }
    va_list ap;
    va_start(ap, n);
    errorVA(pos, n, ap);
}

// @ 0x10a505f0
// The three source lines around the injected line, as a heap copy ("" position: the text itself).
unsigned char* DiagnosticState_t::MakeInjectedContextString(unsigned char* text)
{
    unsigned long key = m_posKey;
    PositionMapItem_t* item = (gPositionMap.m_cache.m_first == key) ? &gPositionMap.m_cache
                                                                    : gPositionMap.findPosition(key);
    int line = (int)(item->m_second - item->m_first) + (int)key - 1;
    if (line < 0)
        return text;
    if (line == 0)
        line = 1;
    unsigned char* p = text;
    for (int n = 1; n < line; n++) {                 // skip to the start of line `line`
        while (*p != '\n') {
            if (*p == 0)
                return text;
            p++;
        }
        p++;
    }
    unsigned char* q = p;
    for (int n = line; n < line + 3; n++) {          // and take up to three lines
        while (*q != '\n') {
            if (*q == 0)
                goto done;
            q++;
        }
        q++;
    }
done:
    size_t cb = q - p;
    unsigned char* r = (unsigned char*)HEAP6.AllocEven((cb + 4) & ~3u);
    memcpy(r, p, cb);
    r[cb] = 0;
    return r;
}

// @ 0x10a506c0
void DiagnosticState_t::GenerateInjectedContext(int)
{
    unsigned char* text = pszCurrentInjectedText;
    if (text == 0) {
        if (*(void**)((char*)&tokenInputStack + 4) == 0)
            return;
        TokStreamTop* top = TOKSTREAM_TOP();
        unsigned long key = top->m_posKey;
        PositionMapItem_t* a = (gPositionMap.m_cache.m_first == key) ? &gPositionMap.m_cache
                                                                     : gPositionMap.findPosition(key);
        unsigned long file = a->m_third;
        unsigned long key2 = m_posKey;
        PositionMapItem_t* b = (gPositionMap.m_cache.m_first == key2) ? &gPositionMap.m_cache
                                                                      : gPositionMap.findPosition(key2);
        if (file != b->m_third)
            return;
        text = top->m_injectedText;
        if (text == 0)
            return;
    }
    MessageItem_t* item = (MessageItem_t*)HEAP6.AllocEven(sizeof(MessageItem_t));
    item->Initialize(6000, 0x196b, MakeInjectedContextString(text));
    MsgQueue::Node* n = (MsgQueue::Node*)HEAP6.AllocEven(8);
    n->m_item = item;
    n->m_next = 0;
    if (m_endOfDiag.m_tail)
        m_endOfDiag.m_tail->m_next = n;
    if (m_endOfDiag.m_head == 0)
        m_endOfDiag.m_head = n;
    m_endOfDiag.m_tail = n;
}

// @ 0x10a50790
void __fastcall errorVA(Position pos, ErrorNumber n, char* ap)
{
    theDiagnosticState.BeginDiagnostic(pos);
    theDiagnosticState.GenerateInjectedContext(0);
    theDiagnosticState.ImmediateMessage(2000, (int)n, &ap);
    theDiagnosticState.EndDiagnostic();
    Nerrors++;
    SqmNote((int)n);
    if (Nerrors > 100) {
        if (theDiagnosticState.m_state != 0 && theDiagnosticState.m_state != 4)
            theDiagnosticState.m_state = 3;
        fatal_varargs((FatalNumber)3, 100);
    }
    if (pIPM && !pIPM->NoteError())
        C1_ICE(0x377);
}

// @ 0x10a50830
int __fastcall fatal_io_CRT(FatalNumber n, int msg, unsigned char* file)
{
    if (ExecutionState != 7 && ExecutionState != 6)
        fatal_varargs(n, msg, file ? file : (unsigned char*)"", 'e', *_errno());
    return 0;
}

// @ 0x10a50870
__declspec(noreturn) void __fastcall fatal_io_Win32(FatalNumber n, int msg, unsigned char* file)
{
    DWORD err = GetLastError();
    if (ExecutionState != 7 && ExecutionState != 6)
        fatal_varargs(n, 0x158, file ? file : (unsigned char*)"", 'E', err);   // msg folded to 0x158 in the original
}

// @ 0x10a508b0
__declspec(noreturn) void __cdecl fatal(FatalNumber n)
{
    fatal_varargs(n);
}

// @ 0x10a508c0
void __fastcall GaspAndDie(bool)
{
    static bool fDone;                               // 0x10a8cae1
    if (!fDone) {
        fDone = true;
        WriteMessageWorker("c1 : fatal error C1063: INTERNAL COMPILER ERROR\r\n"
                           "         Please choose the Technical Support command on the Visual C++ \r\n"
                           "         Help menu, or open the Technical Support help file for more information\r\n",
                           0xcd, &__iob_func()[2]);
        CleanupMemory();
    }
    ExitPass(3);
}

// @ 0x10a50900
__declspec(noreturn) void __cdecl fatal_varargs(FatalNumber n, ...)
{
    va_list ap;
    va_start(ap, n);
    fatalVA(tokenInputStack.m_pos, n, ap);
}

// @ 0x10a50920
void __cdecl fatal_varargs_noexit(FatalNumber n, ...)
{
    va_list ap;
    va_start(ap, n);
    if ((n == 0x3b || n == 0x3c || n == 0x3f || n == 0x4c) && Fdepth > 0x32)
        warning(1, (WarningNumber)0xb6, Fdepth);
    theDiagnosticState.BeginDiagnostic(tokenInputStack.m_pos);
    theDiagnosticState.GenerateInjectedContext(0);
    theDiagnosticState.ImmediateMessage(1000, n + 1000, &ap);
    theDiagnosticState.EndDiagnostic();
    SqmNote(n + 1000);
}

// @ 0x10a509c0
__declspec(noreturn) void __fastcall fatalVA(Position pos, FatalNumber n, char* ap)
{
    static int nFatal;                               // 0x10abec2c: fatal errors raised so far
    int prev = nFatal++;
    if (prev <= 0) {
        ExecutionState = (CompilerExecutionState_t)7;
        if ((n == 0x3b || n == 0x3c || n == 0x3f || n == 0x4c) && Fdepth > 0x32)
            warning(1, (WarningNumber)0xb6, Fdepth);
        theDiagnosticState.BeginDiagnostic(pos);
        theDiagnosticState.GenerateInjectedContext(0);
        theDiagnosticState.ImmediateMessage(1000, n + 1000, &ap);
        theDiagnosticState.EndDiagnostic();
        SqmNote(n + 1000);
        ErrorCleanup();
        if (n == 1)
            ExitPass(0xf102);
    } else {
        if (ExecutionState == 8)
            abort();
        GaspAndDie((bool)prev);
    }
    if (n == 0x5c)
        ExitPass(0xf101);
    ExitPass(++Nerrors);
}

// @ 0x10a50aa0
bool __cdecl warning(int level, WarningNumber n, ...)
{
    va_list ap;
    va_start(ap, n);
    return warningVA(tokenInputStack.m_pos, level, n, ap);
}

// @ 0x10a50ad0
bool __cdecl warning_with_forced_pos(Position pos, int level, WarningNumber n, ...)
{
    va_list ap;
    va_start(ap, n);
    return warningVA(pos, level, n, ap);
}

// @ 0x10a50af0
// Per-warning state is a nibble of the warning table: 0 and 5 use the call's level, 1..4 the table's level, 13 =
// off, 14 = error. Returns true when something was printed.
bool __fastcall warningVA(Position pos, int level, WarningNumber n, char* ap)
{
    if (g_diagFlags & 0x800)
        return false;
    WarnTab* tab = *g_ppWarnTab;
    unsigned int nib = (n & 1) ? (tab->m_levels[(unsigned)n >> 1] >> 4) : (tab->m_levels[(unsigned)n >> 1] & 0xf);
    // m_levels sits at +8 in the original; the struct above keeps it 8 bytes in
    int mode;
    switch (nib) {
    case 0: case 5: mode = 0; break;
    case 1: case 2: case 3: case 4: mode = 1; break;
    case 13: mode = 2; break;
    default: mode = 3; break;
    }
    if (mode == 2) {
        theDiagnosticState.m_fSuppress = true;
        return false;
    }
    if (mode != 3) {
        int use = (mode == 1) ? (int)nib : level;
        if (tab->m_maxLevel < use) {
            theDiagnosticState.m_fSuppress = true;
            return false;
        }
        if (WarnIsError != 0 && Nerrors == 0 && WarnIsError == 1) {
            WarnIsError = 2;
            error((ErrorNumber)0x8ac, "object");
            Nerrors--;
        }
        theDiagnosticState.BeginDiagnostic(pos);
        if (theDiagnosticState.m_state != 0 && theDiagnosticState.m_state != 4)
            theDiagnosticState.m_state = 3;
        theDiagnosticState.ImmediateMessage(4000, n + 4000, &ap);
        SqmNote(n + 4000);
        if (pIPM && !pIPM->NoteWarning())
            C1_ICE(0x706);
        if (nib == 5)
            setUserWarningLevel(n, (warn_t)13);
        theDiagnosticState.EndDiagnostic();
        return true;
    }
    theDiagnosticState.BeginDiagnostic(pos);
    theDiagnosticState.GenerateInjectedContext(0);
    theDiagnosticState.ImmediateMessage(2000, n + 4000, &ap);
    SqmNote(n + 4000);
    if (pIPM && !pIPM->NoteError())
        C1_ICE(0x72b);
    if (Nerrors == 0)
        Nerrors = 1;
    theDiagnosticState.EndDiagnostic();
    return true;
}

// @ 0x10a50ce0
// Writes s (UTF-8, cb bytes of buffer) to f: wide on a console, to the IDE's handle, else converted to the console
// or ANSI code page when it has non-ASCII bytes.
void __fastcall ReallyOutputDiagnosticString(char* s, unsigned int cb, FILE* f)
{
    bool fAscii = true;
    for (unsigned int i = 0; i < cb; i++) {
        if (s[i] & 0x80) {
            fAscii = false;
            break;
        }
    }
    OutputTarget_t const& t = GetOutputTarget(f);
    if (t.m_kind == 0) {
        _cputws((wchar_t*)UTF8ToW(s, LIFE_6));
        return;
    }
    if (t.m_kind == 1) {
        unsigned short* w = UTF8ToW(s, LIFE_6);
        DWORD written;
        WriteFile(t.m_handle, w, (DWORD)wcslen((wchar_t*)w) * 2, &written, 0);
        return;
    }
    UINT cp = Prep ? GetACP() : GetConsoleOutputCP();
    if (!fAscii) {
        LPCWSTR w = (LPCWSTR)UTF8ToW(s, LIFE_6);
        if (WideCharToMultiByte(cp, 0, w, -1, s, (int)cb, 0, 0) == 0) {
            int n = WideCharToMultiByte(cp, 0, w, -1, 0, 0, 0, 0);
            s = (char*)HEAP6.AllocEven((n + 3) & ~3u);
            WideCharToMultiByte(cp, 0, w, -1, s, n, 0, 0);
        }
    }
    fwrite(s, strlen(s), 1, f);
    if (!Prep || StdoutFile)
        fflush(f);
}

// @ 0x10a50e40
void __cdecl message_continuation(MessageNumber n, ...)
{
    if ((g_diagFlags & 0x800) == 0 && !theDiagnosticState.m_fSuppress) {
        va_list ap;
        va_start(ap, n);
        theDiagnosticState.BeginDiagnostic(tokenInputStack.m_pos);
        theDiagnosticState.ImmediateMessage(6000, (int)n, &ap);
        theDiagnosticState.EndDiagnostic();
    }
}

// @ 0x10a50e90
int __cdecl format(char* buf, char const* fmt, int cb, ...)
{
    va_list ap;
    va_start(ap, cb);
    return do_format(buf, fmt, cb, ap);
}

// @ 0x10a50eb0
// vsnprintf for the message formats; cb == -1: no limit. Returns the length written (without the NUL).
int __fastcall do_format(char* buf, char const* fmt, int cb, char* ap)
{
    MessageItem_t item;
    item.m_text = fmt;
    item.m_cat = 0;
    item.m_num = 0;
    item.ScanMessage(&ap);
    MessageBuffer_t out;                             // no constructor call in the original: fields set below
    out.m_cur = buf;
    out.m_start = buf;
    out.m_left = (cb == -1) ? (unsigned)-1 : (unsigned)(cb - 1);
    out.m_fHeap = 0;
    out.m_fTrunc = 0;
    out.m_fNoLimit = (out.m_left == (unsigned)-1);
    item.GenerateMessage(&out);
    if (out.m_left != 0 || out.GrowBuffer()) {       // GetResult's NUL write, inlined
        *out.m_cur++ = 0;
        if (!out.m_fNoLimit)
            out.m_left--;
    }
    if (out.m_fTrunc)
        strcpy_s(out.m_cur - 4, 4, "...");
    return (int)(out.m_cur - 1 - out.m_start);
}

// @ 0x10a50f90
namespace {
void __fastcall PositionMessageContinuation(Symbol_t* sym, unsigned short number)
{
    unsigned long pos = sym->m_pos;
    if (pos == 0)
        return;
    if (number == 0x824 || number == 0xace)
        message_continuation((MessageNumber)0x18a7, pos, sym->m_id);
    else
        message_continuation((MessageNumber)0x18a6, pos, sym);
}
}  // namespace

// @ 0x10a50fd0
void DiagnosticState_t::BeginDiagnostic(Position pos)
{
    if (++m_depth == 1) {
        if (m_hMutex)
            WaitForSingleObject(m_hMutex, INFINITE);
        m_state = 1;
        m_posKey = POSKEY(pos) ? POSKEY(pos) : POSKEY(tokenInputStack.m_pos);
        m_indent = 0;
        m_fSuppress = false;
    }
}

// @ 0x10a51030
void DiagnosticState_t::EndDiagnostic()
{
    if (m_depth == 1) {
        if (m_state == 2) {
            m_state = 4;
            if (Current_function && (Current_function->m_flags & 0x40))
                message_continuation((MessageNumber)0x196d, Current_function);
            ProcessEndOfDiagnosticQueue();
            ProcessContextStack();
            if (Cmd_OneLineDiagnostics) {
                char nl[2] = { '\n', 0 };
                ReallyOutputDiagnosticString(nl, 2, &__iob_func()[2]);
            }
        }
        if (m_hMutex)
            ReleaseMutex(m_hMutex);
        HEAP6.Reset();
        m_state = 0;
    }
    m_depth--;
}

// @ 0x10a510e0
// Builds the message item and prints it now, or (while ProcessImmediateQueue runs) queues it behind the one being
// printed so continuation notes come out in order.
void DiagnosticState_t::ImmediateMessage(int cat, int num, char** ap)
{
    MessageItem_t* item = (MessageItem_t*)HEAP6.AllocEven(sizeof(MessageItem_t));
    item->m_cat = (unsigned short)cat;
    item->m_num = (unsigned short)num;
    item->m_text = WToUTF8(get_message((unsigned short)num), LIFE_6);
    item->ScanMessage(ap);
    if (!m_fBusy) {
        MsgQueue::Node* n = (MsgQueue::Node*)HEAP6.AllocEven(8);
        n->m_item = item;
        n->m_next = 0;
        if (m_immediate.m_tail)
            m_immediate.m_tail->m_next = n;
        if (m_immediate.m_head == 0)
            m_immediate.m_head = n;
        m_immediate.m_tail = n;
        ProcessImmediateQueue();
    } else {
        m_ip.insert(item);
    }
}

// @ 0x10a51180
void DiagnosticState_t::ProcessMessage(MessageBuffer_t* buf, MessageItem_t* item)
{
    MessageItem_t tmp;
    if (m_state != 1 && m_state != 3 && !g_fMsgBit) {
        if (Cmd_OneLineDiagnostics)
            buf->AppendStrN("; ", 2);
        else
            buf->AppendNChar(' ', m_indent);
    } else {
        if (m_posKey == 0)
            tmp.Initialize("c1 : ");
        else
            tmp.Initialize("%$P : ", m_posKey);
        tmp.GenerateMessage(buf);
        char const* sev;
        if (item->m_cat > 4000)
            sev = MSG_note_str;
        else if (item->m_cat == 4000)
            sev = MSG_warning_str;
        else if (item->m_cat == 1000)
            sev = MSG_fatalerror_str;
        else
            sev = MSG_error_str;
        tmp.Initialize("%s %c%d: ", sev, 'C', (int)item->m_num);
        tmp.GenerateMessage(buf);
        char const* r = buf->GetResult();            // terminate, then measure the prefix for the continuation indent
        int cch = UnicodeLengthOfUTF8Cb((unsigned char const*)r, (int)strlen(r) + 1);
        m_indent = cch < 8 ? cch : 8;
        m_state = 2;
    }
    if (Cmd_ShortDiagnostics)
        ZgFlags = (ZgFlags & ~0x40u) | 0x20;
    item->GenerateMessage(buf);
    if (Cmd_ShortDiagnostics)
        ZgFlags &= ~0x20u;
}

// @ 0x10a51350
void DiagnosticState_t::ProcessImmediateQueue()
{
    MessageBuffer_t buf;
    m_fBusy = true;
    while (m_immediate.m_head) {
        MsgQueue::Node* n = m_immediate.m_head;
        MessageItem_t* item = 0;
        if (n) {
            m_immediate.m_head = n->m_next;
            item = n->m_item;
        }
        if (m_immediate.m_head == 0)
            m_immediate.m_tail = 0;
        m_ip.m_cur = 0;
        m_ip.m_queue = &m_immediate;
        ProcessMessage(&buf, item);
        unsigned int cap = buf.m_fNoLimit ? (unsigned)-1 : (unsigned)(buf.m_cur - buf.m_start) + buf.m_left;
        bool fOk = true;
        if (buf.m_left == 0) {
            if (buf.m_fHeap) {
                unsigned int cb = (unsigned)(buf.m_cur - buf.m_start);
                unsigned int nb = buf.m_left + cb;
                char* p = (char*)HEAP6.AllocEven((nb * 2 + 3) & ~3u);
                memcpy(p, buf.m_start, cb);
                buf.m_left += nb;
                buf.m_cur = p + cb;
                buf.m_start = p;
            } else {
                buf.m_fTrunc = 1;
                fOk = false;
            }
        }
        if (fOk) {
            *buf.m_cur++ = 0;
            if (!buf.m_fNoLimit)
                buf.m_left--;
        }
        if (buf.m_fTrunc)
            strcpy_s(buf.m_cur - 4, 4, "...");
        buf.m_cur--;
        ReallyOutputDiagnosticString(buf.m_start, cap, &__iob_func()[2]);
        if (!Cmd_OneLineDiagnostics) {
            char nl[2] = { '\n', 0 };
            ReallyOutputDiagnosticString(nl, 2, &__iob_func()[2]);
        }
        if (!buf.m_fNoLimit)
            buf.m_left += (unsigned)(buf.m_cur - buf.m_start);
        buf.m_fTrunc = 0;
        buf.m_cur = buf.m_start;
    }
    m_fBusy = false;
}

// @ 0x10a514e0
void DiagnosticState_t::ProcessEndOfDiagnosticQueue()
{
    while (m_endOfDiag.m_head) {
        MsgQueue::Node* n = m_endOfDiag.m_head;
        MessageItem_t* item = 0;
        if (n) {
            m_endOfDiag.m_head = n->m_next;
            item = n->m_item;
        }
        if (m_endOfDiag.m_head == 0)
            m_endOfDiag.m_tail = 0;
        MsgQueue::Node* nn = (MsgQueue::Node*)HEAP6.AllocEven(8);
        nn->m_item = item;
        nn->m_next = 0;
        if (m_immediate.m_tail)
            m_immediate.m_tail->m_next = nn;
        m_immediate.m_tail = nn;
        if (m_immediate.m_head == 0)
            m_immediate.m_head = nn;
        ProcessImmediateQueue();
    }
}

// @ 0x10a51540
void DiagnosticState_t::ProcessContextStack()
{
    for (ContextNode* c = m_contexts; c; c = c->m_next) {
        c->m_provider->Generate();
        ProcessEndOfDiagnosticQueue();
    }
}

// @ 0x10a51580
MessageBuffer_t::MessageBuffer_t()
{
    if (ExecutionState == 3) {
        char* p = (char*)HEAP6.AllocEvenInl(0x800);
        m_start = p;
        m_cur = p;
        m_fHeap = 1;
        m_fNoLimit = 0;
        m_fTrunc = 0;
        m_left = 0x800;
        return;
    }
    m_fHeap = 0;
    m_fTrunc = 0;
    m_fNoLimit = 0;
    m_start = sm_FailSafeBuffer;
    m_cur = sm_FailSafeBuffer;
    m_left = 0x800;
}
char MessageBuffer_t::sm_FailSafeBuffer[0x800];

// @ 0x10a51600
char* MessageBuffer_t::GetResult()
{
    if (m_left != 0 || GrowBuffer()) {
        *m_cur++ = 0;
        if (!m_fNoLimit)
            m_left--;
    }
    if (m_fTrunc)
        strcpy_s(m_cur - 4, m_left + 4, "...");
    m_cur--;
    return m_start;
}

// @ 0x10a51650
void MessageBuffer_t::AppendChar(char c)
{
    if (m_left == 0 && !GrowBuffer())
        return;
    *m_cur++ = c;
    if (!m_fNoLimit)
        m_left--;
}

// @ 0x10a51680
void MessageBuffer_t::AppendNChar(char c, unsigned int n)
{
    while (m_left < n && !GrowBuffer())
        n = m_left;
    if (!m_fNoLimit)
        m_left -= n;
    for (; n != 0; n--)
        *m_cur++ = c;
}

// @ 0x10a516c0
void MessageBuffer_t::AppendStr(char const* s)
{
    AppendStrN(s, (unsigned int)strlen(s));
}

// @ 0x10a516e0
void MessageBuffer_t::AppendStrN(char const* s, unsigned int n)
{
    while (m_left <= n) {
        if (!m_fHeap) {
            m_fTrunc = 1;
            n = m_left - 1;
        } else {
            unsigned int cb = (unsigned int)(m_cur - m_start);
            unsigned int old = m_left;
            char* p = (char*)HEAP6.AllocEven(((old + cb) * 2 + 3) & ~3u);
            memcpy(p, m_start, cb);
            m_left += old + cb;
            m_cur = p + cb;
            m_start = p;
        }
    }
    strncpy_s(m_cur, m_left, s, n);
    m_cur += n;
    if (!m_fNoLimit)
        m_left -= n;
}

// @ 0x10a51780
bool MessageBuffer_t::GrowBuffer()
{
    if (m_fHeap) {
        unsigned int old = m_left;
        unsigned int cb = (unsigned int)(m_cur - m_start);
        char* p = (char*)HEAP6.AllocEven(((old + cb) * 2 + 3) & ~3u);
        memcpy(p, m_start, cb);
        m_left += old + cb;
        m_start = p;
        m_cur = p + cb;
        return true;
    }
    m_fTrunc = 1;
    return false;
}

// @ 0x10a517d0
void MessageItem_t::Initialize(char const* text, ...)
{
    va_list ap;
    va_start(ap, text);
    m_text = text;
    m_cat = 0;
    m_num = 0;
    ScanMessage((char**)&ap);
}

// @ 0x10a51800
void MessageItem_t::Initialize(int category, int number, ...)
{
    va_list ap;
    va_start(ap, number);
    m_num = (unsigned short)number;
    m_cat = (unsigned short)category;
    m_text = WToUTF8(get_message((unsigned short)number), LIFE_6);
    ScanMessage((char**)&ap);
}

// @ 0x10a51850
// The kind of argument behind "%$<c>": letters name what the caller passes. 'p'/'q' are prefixes ('q' also asks for
// the position prefix); a '*' takes its letter from an int argument.
MessageItem_t::MessageArgumentKind MessageItem_t::GetExtendedArgumentKind(char const*& p)
{
    for (;;) {
        char c = *p++;
        switch (c) {
        case '*': return MAK_STAR;
        case 'A': return MAK_TARGS;
        case 'B': case 'T': case 't': return MAK_TYPE;
        case 'C': case 'D': case 'S': return MAK_SYMBOL;
        case 'E': case 'O': return MAK_SYSERR;
        case 'F': case 's': return MAK_STR;
        case 'I': return MAK_ID;
        case 'L': return MAK_TOKEN;
        case 'M': case '[': case 'e': return MAK_INT;
        case 'N': return MAK_NEWLINE;
        case 'P': return MAK_POS;
        case '^': return MAK_CARET;
        case 'c': return MAK_CHAR;
        case 'd': case 'u': return MAK_I64;
        case 'q': m_fPos = true;                     // fall through: read the real letter
        case 'p': continue;
        default: return MAK_NONE;
        }
    }
}

// @ 0x10a51990
// Pass 1 of a message: find the argument kinds from the format text; pass 2 reads the arguments from the caller's
// va_list (*ap is the cursor; each read advances it) into m_args.
void MessageItem_t::ScanMessage(char** ap)
{
    m_fPos = false;
    m_pSym = 0;
    MessageArgumentKind kinds[8] = { MAK_NONE, MAK_NONE, MAK_NONE, MAK_NONE, MAK_NONE, MAK_NONE, MAK_NONE, MAK_NONE };
    int nArgs = 0;                                   // conversions seen (edx)
    int slot = 0;                                    // slot the next kind goes to (ebp)
    char const* p = m_text;
    char c = *p;
    while (c != 0) {
        char const* q = p + 1;
        if (c == '%') {
            char f = *q++;                           // the character after %
            while (f >= '1' && f <= '8') {           // "%2s": explicit argument number
                slot = f - '1';
                f = *q++;
            }
            if ((unsigned int)((int)(signed char)f - 0x24) <= 0x54) {
                switch (f) {
                case '$': {
                    char const* r = q;
                    MessageArgumentKind k = GetExtendedArgumentKind(r);
                    q = r;
                    if (k == MAK_NONE || k == MAK_NEWLINE)
                        nArgs--;                     // takes no argument
                    else
                        kinds[slot] = k;
                    break;
                }
                case '%': nArgs--; break;
                case 'D': case 'U': case 'X': kinds[slot] = MAK_I64; break;
                case 'c': kinds[slot] = MAK_CHAR; break;
                case 'd': case 'u': case 'x': kinds[slot] = MAK_INT; break;
                case 'l': q++; kinds[slot] = MAK_DOUBLE; break;   // "%lf"
                case 's': kinds[slot] = MAK_STR; break;
                default: break;
                }
            }
            nArgs++;
            slot = nArgs;
        }
        c = *q;
        p = q;
    }
    for (int i = 0; i < nArgs; i++) {
        Arg* a = &m_args[i];
        MessageArgumentKind k = kinds[i];
        for (;;) {
            switch (k) {
            case MAK_CHAR:
                *ap += 4;
                a->c = *(char*)(*ap - 4);
                break;
            case MAK_STR: case MAK_SYSERR: case MAK_INT: case MAK_TOKEN: case MAK_TYPE: case MAK_ID: case MAK_POS:
            case MAK_TARGS:
                *ap += 4;
                a->i = *(int*)(*ap - 4);
                break;
            case MAK_SYMBOL:
                *ap += 4;
                a->i = *(int*)(*ap - 4);
                m_pSym = (Symbol_t*)a->p;
                break;
            case MAK_I64:
                *ap += 8;
                a->ll = *(__int64*)(*ap - 8);
                break;
            case MAK_DOUBLE:
                *ap += 8;
                a->d = *(double*)(*ap - 8);
                break;
            case MAK_CARET:
                a->i = g_bFormatCaret;
                break;
            case MAK_STAR: {                         // the letter comes from the arguments: "%$*"
                *ap += 4;
                m_star[i] = *(char*)(*ap - 4);
                char const* sp = &m_star[i];
                k = GetExtendedArgumentKind(sp);
                kinds[i] = k;
                if (k != MAK_NONE)
                    continue;
                break;
            }
            default:
                break;
            }
            break;
        }
    }
}

// the keywords %$[ picks from a space separated list (index n -> message number); the last one is the default
struct KeywordMsg { char const* m_kw; int m_len; int m_msg; };
static const KeywordMsg g_kw[] = {
    { "TEMPLATEPARAMS", 14, 0x1fe }, { "TEMPLATEID", 10, 0x206 }, { "TEMPLATEARGS", 12, 0x1ff },
    { "TEMPLATE", 8, 0x202 }, { "GENERICID", 9, 0x207 }, { "GENERICARGS", 11, 0x205 }, { "GENERIC", 7, 0x203 },
    { "REF_CLASS_OR_INTERFACE", 22, 0x2c3 }, { "REF_CLASS", 9, 0x2c7 }, { "GC_CLASS_OR_INTERFACE", 21, 0x2c2 },
    { "GC_CLASS", 8, 0x2c6 }, { "INTERFACE_CLASSES", 17, 0x2cc }, { "GC_INTERFACES", 13, 0x2cb },
    { "OLD_VALUE_CLASS", 15, 0x2cd }, { "VALUE_CLASS", 11, 0x2ce }, { "HANDLE_TYPE", 11, 0x2c1 },
    { "WHOLE_OBJECT_PTR", 16, 0x2c0 }, { "MANAGED_ARRAY", 13, 0x2c5 }, { "COMARRAY", 8, 0x2c4 },
    { "GC_NEW", 6, 0x2c8 }, { "GCNEW", 5, 0x2ca }, { "NEW", 3, 0x2c9 }, { "__FINALLY", 9, 0x395 },
    { "FINALLY", 7, 0x394 }, { "DTOR", 4, 0x175 }, { "FINALIZER", 9, 0x396 }, { "TILDE", 5, 0x397 },
    { "EXCLAIM", 7, 0x398 },
};

static char s_bufChar[6];                            // 0x10abebd8
static char s_bufU64[32];                            // 0x10abebe0
static char s_bufI64[32];                            // 0x10abec00

// the filter of GenerateMessage's __try: what to do with an exception raised while formatting an argument
static int __fastcall GenMsgFilter(EXCEPTION_POINTERS* ep)
{
    unsigned long code = ep->ExceptionRecord->ExceptionCode;
    if (code == 0x80000003 || code == 0xc00000fd)    // breakpoint, stack overflow: not ours
        return 0;
    if (CScratchBuffer::CheckException(ep))
        return -1;
    if (code == 0xc06d007e || code == 0xc06d007f) {  // delay-load: module / procedure not found
        struct DelayLoadInfo { unsigned long x00, x04, x08; char* szDll; int fByName; char* nameOrOrdinal; };
        DelayLoadInfo* info = (DelayLoadInfo*)ep->ExceptionRecord->ExceptionInformation[0];
        g_dloadModule = pstrdup(info->szDll, LIFE_0);
        if (code == 0xc06d007e) {
            g_dloadKind = 1;
            return 1;
        }
        if (code == 0xc06d007f) {
            if (info->fByName) {
                g_dloadKind = 2;
                g_dloadProc = pstrdup(info->nameOrOrdinal, LIFE_0);
            } else {
                g_dloadKind = 3;
                g_dloadOrdinal = (unsigned long)info->nameOrOrdinal;
            }
            return 1;
        }
    }
    if (code != 0xe0005031 && !BdFlg && !DontTrapExceptions)
        return 1;
    return 0;
}

// @ 0x10a51c40
// Expands the %-sequences of m_text into buf. "%%", %c %d %u %x %s %lf, %D %U %X (64-bit) and the %$<letter> forms
// of the front end (symbols, types, positions, tokens, system errors...). Each % sequence runs under an __except:
// a bad argument prints message 0x134 instead of killing the compiler. Arguments are read in order (slot idx), or
// by number with "%2$...".
void MessageItem_t::GenerateMessage(MessageBuffer_t* buf)
{
    char const* p = m_text;
    if (p == 0)
        return;
    zgDepth++;
    int idx = 0;                                     // argument slot (persists between sequences)
    char numbuf[0x40];                               // %D %d %u %x %lf
    char const* run = p;                             // start of the literal text not yet copied
    if (m_fPos && m_pSym && m_pSym->m_pos) {         // "file(line): " in front of the whole message
        unsigned long pos = m_pSym->m_pos;
        PositionExt const* pe = (PositionExt const*)&pos;
        long line = pe->getLineNumber();
        Filename* fn = pe->getFileNameSym();
        unsigned char* name = fEncCompile ? fn->m_name->m_edited : fn->OriginalName();
        MessageItem_t pre;
        if (line == 0)
            pre.Initialize("%$F: ", name);
        else
            pre.Initialize("%$F(%d): ", name, line);
        pre.GenerateMessage(buf);
        run = p;
    }
    for (;;) {
        char c = *p;
        if (c == 0)
            break;
        if (c != '%') {
            p++;
            continue;
        }
        if (p != run)
            buf->AppendStrN(run, (unsigned int)(p - run));
        char const* volatile cur = p + 1;            // the cursor the handler resumes from
        __try {
            char const* str = 0;                     // text to append after the sequence
            bool fPos = false;                       // "%$p": give symbols a position continuation first
            char f = *cur++;
            for (;;) {                               // leading argument number, then the conversion
                if (f >= '1' && f <= '8') {
                    idx = f - '1';
                    f = *cur++;
                    continue;
                }
                break;
            }
            switch (f) {
            case '%':
                buf->AppendChar('%');
                break;
            case 'D': case 'U': case 'X': {
                __int64 v = m_args[idx].ll;
                idx++;
                int radix = (f != 'X') ? 10 : 16;
                str = _IMltoa(v, numbuf, radix, f == 'U');
                break;
            }
            case 'c':
                buf->AppendChar(m_args[idx].c);
                idx++;
                break;
            case 'd': case 'u': case 'x': {
                int radix = (f != 'x') ? 10 : 16;
                int v = m_args[idx].i;
                idx++;
                int rc = (f == 'u') ? _ultoa_s(v, numbuf, 0x40, 10) : _ltoa_s(v, numbuf, 0x40, radix);
                str = (rc == 0) ? numbuf : 0;
                break;
            }
            case 'l': {
                char d = *cur++;
                if (d == 'f') {
                    sprintf<64>(numbuf, "%lf", m_args[idx].d);
                    idx++;
                    str = numbuf;
                }
                break;
            }
            case 's':
                str = (char const*)m_args[idx].p;
                idx++;
                break;
            case '$': {
                char e = *cur++;
                for (;;) {                           // letter: a '*' takes it from an argument, p ^ q are prefixes
                    if (e == '*') {
                        e = m_star[idx];
                        continue;
                    }
                    if (e == 'p') {
                        fPos = true;
                        e = *cur++;
                        continue;
                    }
                    if (e == '^' || e == 'q') {
                        e = *cur++;
                        continue;
                    }
                    break;
                }
                switch (e) {
                case 'A': {                          // template argument list "(T1, T2)"
                    Symbol_t* sym = (Symbol_t*)m_args[idx++].p;
                    if (sym && sym->m_kind16 == 0xf9) {
                        TextBuffer tb(LIFE_3, 0x40);
                        tb.Append("(");
                        bool first = true;
                        Symbol_t* s = sym;
                        for (int i = 1; i <= 0xff; i++) {
                            s = s->m_next;
                            if (s->m_ext == 0)
                                break;
                            Type_t const* t = s->m_ext->m_type;
                            char const* ts;
                            if (t == 0) {
                                ts = "<NULL>";
                            } else {
                                ts = RedeemAndFreeZG(ZgDeclarator(0, t));
                            }
                            tb.Format(first ? "%s" : ", %s", ts);
                            first = false;
                            if (s == sym)
                                break;
                        }
                        tb.Append(")");
                        str = tb.m_p;
                        tb.m_p = 0;
                        tb.m_cb = 0;
                        tb.m_cap = 0;
                    }
                    break;
                }
                case 'B': {                          // basic type name, with signed/unsigned
                    Type_t const* t = (Type_t const*)m_args[idx++].p;
                    if (t) {
                        Type_t const* mb = t->getMostBasicType();
                        if (g_fHResultNames && mb->isHRESULT()) {
                            str = "HRESULT";
                        } else {
                            unsigned short bt = mb->getMostBasicType()->m_bt;
                            if (bt & 0x4000)
                                buf->AppendStr("unsigned ");
                            if (bt & 0x2000)
                                buf->AppendStr("signed ");
                            unsigned int old = ZgFlags;
                            ZgFlags = old & ~0x21u;
                            str = ZgBTName(bt);
                            ZgFlags = old;
                        }
                    }
                    break;
                }
                case 'C': {                          // symbol's name
                    Symbol_t* sym = (Symbol_t*)m_args[idx++].p;
                    if (sym) {
                        if (fPos)
                            PositionMessageContinuation(sym, m_num);
                        str = sym->m_id->m_name;
                    }
                    break;
                }
                case 'D': {                          // symbol's full declarator
                    Symbol_t* sym = (Symbol_t*)m_args[idx++].p;
                    if (sym) {
                        if (fPos)
                            PositionMessageContinuation(sym, m_num);
                        str = RedeemAndFreeZG(ZgDeclarator(sym, 0));
                    }
                    break;
                }
                case 'E': case 'O': {                // system message for a Win32 error
                    unsigned short* wbuf = 0;
                    FormatMessageW(0x1100, 0, (DWORD)m_args[idx++].i, 0x400, (LPWSTR)&wbuf, 0, 0);
                    str = WToUTF8(wbuf, LIFE_3);
                    break;
                }
                case 'F': {                          // a file name, copied as is
                    char const* s = (char const*)m_args[idx].p;
                    buf->AppendStrN(s, (unsigned int)strlen(s));
                    idx++;
                    str = "";
                    break;
                }
                case 'I': {                          // identifier
                    Id_t* id = (Id_t*)m_args[idx++].p;
                    if (id)
                        str = id->m_name;
                    break;
                }
                case 'L':                            // token spelling
                    str = Tokstrings_text[m_args[idx++].i];
                    break;
                case 'M': {                          // message text by number
                    int n = m_args[idx++].i;
                    if (n)
                        str = __NMSG_TEXT(n);
                    break;
                }
                case 'N':                            // line break (a space with /FC-style one-line output)
                    if (Cmd_OneLineDiagnostics) {
                        str = " ";
                    } else {
                        buf->AppendChar('\n');
                        buf->AppendNChar(' ', theDiagnosticState.m_indent);
                        str = "";
                    }
                    break;
                case 'P': {                          // a position: file(line)
                    unsigned long pos = (unsigned long)m_args[idx++].i;
                    PositionExt const* pe = (PositionExt const*)&pos;
                    Filename* fn = pe->getFileNameSym();
                    unsigned char* name = fEncCompile ? fn->m_name->m_edited : fn->OriginalName();
                    long line = pe->getLineNumber();
                    MessageItem_t sub;
                    if (line == 0)
                        sub.Initialize("%$F", name);
                    else
                        sub.Initialize("%$F(%d)", name, line);
                    sub.GenerateMessage(buf);
                    str = "";
                    break;
                }
                case 'S': {                          // symbol's name; unnamed parameters have a placeholder
                    Symbol_t* sym = (Symbol_t*)m_args[idx++].p;
                    if (sym) {
                        if (fPos)
                            PositionMessageContinuation(sym, m_num);
                        str = sym->m_id->m_name;
                        if (memcmp(str, "__formal", 9) == 0)
                            str = "unnamed-parameter";
                    }
                    break;
                }
                case 'T': {                          // a type, spelled out
                    Type_t const* t = (Type_t const*)m_args[idx++].p;
                    if (t == 0) {
                        str = __NMSG_TEXT(0x159);
                    } else {
                        str = RedeemAndFreeZG(ZgDeclarator(0, t));
                    }
                    break;
                }
                case '[': {                          // the n'th keyword of a "KW KW KW" list
                    int want = m_args[idx++].i;
                    int msg = 0;
                    int n = 0;
                    do {
                        int k = 0;
                        for (; k < (int)(sizeof(g_kw) / sizeof(g_kw[0])) - 1; k++)
                            if (strncmp(g_kw[k].m_kw, cur, g_kw[k].m_len) == 0)
                                break;
                        cur += g_kw[k].m_len;        // (the last entry matches without a test)
                        if (n == want)
                            msg = g_kw[k].m_msg;
                        n++;
                    } while (*cur++ == ' ');
                    str = __NMSG_TEXT(msg);
                    break;
                }
                case 'c': {                          // a character, printable or its code
                    unsigned char b = (unsigned char)m_args[idx++].c;
                    char const* fmt = (b < 0x80 && !iscntrl(b)) ? "%c" : "%d";
                    sprintf<6>(s_bufChar, fmt, (unsigned int)b);
                    str = s_bufChar;
                    break;
                }
                case 'd':
                    sprintf<32>(s_bufI64, "%I64d", m_args[idx++].ll);
                    str = s_bufI64;
                    break;
                case 'u':
                    sprintf<32>(s_bufU64, "%I64u", m_args[idx++].ll);
                    str = s_bufU64;
                    break;
                case 'e': {                          // C runtime error text
                    wchar_t wbuf[256];
                    _wcserror_s(wbuf, 256, m_args[idx++].i);
                    str = WToUTF8((unsigned short*)wbuf, LIFE_3);
                    break;
                }
                case 's':
                    str = (char const*)m_args[idx++].p;
                    break;
                case 't': {                          // an indirection of a type (ZgIndir1)
                    Type_t const* t = (Type_t const*)m_args[idx++].p;
                    str = RedeemAndFreeZG(ZgIndir1(AllocateZGbuffer(), t, false));
                    break;
                }
                default:
                    str = __NMSG_TEXT(0x134);
                    break;
                }
                if (str == 0)
                    str = __NMSG_TEXT(0x134);        // nothing to show: "(null)"
                break;
            }
            default:
                str = "%";                           // unknown conversion: the % stands for itself
                cur++;
                break;
            }
            if (str)
                buf->AppendStr(str);
            p = cur;
            run = cur;
        } __except (GenMsgFilter(GetExceptionInformation())) {
            buf->AppendStr(__NMSG_TEXT(0x134));
            p = cur;
            run = cur;
        }
    }
    if (p > run)
        buf->AppendStrN(run, (unsigned int)(p - run));
    for (int i = 0; i < numZGBuffs; i++) {           // give back the Zg buffers this message used
        if (bufflist[i].m_depth == zgDepth) {
            bufflist[i].m_depth = 0x7fffffff;
            bufflist[i].m_inUse = 0;
        }
    }
    zgDepth--;
}

// @ 0x10a52c90
void __fastcall ReportDeprecated(Symbol_t* sym, Position pos)
{
    Id_t* text = g_deprecatedText ? (Id_t*)DictValueAtKey(g_deprecatedText, sym) : 0;
    theDiagnosticState.BeginDiagnostic(tokenInputStack.m_pos);
    if (text == 0)
        warning_with_forced_pos(pos, 3, (WarningNumber)0x3e4, sym, 'M', 0x399);
    else
        warning_with_forced_pos(pos, 3, (WarningNumber)0x3e4, sym, 's', text->m_name);
    theDiagnosticState.EndDiagnostic();
}

// @ 0x10a52d30
unsigned short const* __fastcall get_message(unsigned int n)
{
    if (UIHandle == 0) {
        UIHandle = LoadCLUI(0, 0);
        if (UIHandle == 0) {
            fwprintf(&__iob_func()[2], L"fatal error C1510: Cannot load language resource clui.dll.\n");
            Nerrors++;
            ExitPass(Nerrors);
        }
    }
    HRSRC hr = FindResourceW(UIHandle, MAKEINTRESOURCEW(((n >> 4) + 1) & 0xffff), MAKEINTRESOURCEW(6));   // RT_STRING
    if (hr) {
        unsigned short* p = (unsigned short*)LoadResource(UIHandle, hr);
        if (p) {
            for (unsigned int k = n & 0xf; k != 0; k--)
                p += *p + 1;                         // length-prefixed strings, 16 to a block
            if (*p != 0)
                return p + 1;
        }
    }
    return (unsigned short const*)L"";
}

// @ 0x10a52dd0
template<class T, int LIFE>
void dequeue_T<T, LIFE>::insertion_point::insert(T item)
{
    if (m_cur == 0) {                                // nothing inserted yet: at the front
        dequeue_T* q = m_queue;
        Node* n = (Node*)HeapManager::ActiveHeaps[LIFE].AllocEven(8);
        n->m_item = item;
        n->m_next = q->m_head;
        q->m_head = n;
        if (n->m_next == 0)
            q->m_tail = n;
        m_cur = m_queue->m_head;
        return;
    }
    Node* n = (Node*)HeapManager::ActiveHeaps[LIFE].AllocEven(8);
    n->m_item = item;
    n->m_next = m_cur->m_next;
    m_cur->m_next = n;
    m_cur = n;
    if (n->m_next == 0)
        m_queue->m_tail = n;
}
template void dequeue_T<MessageItem_t*, 6>::insertion_point::insert(MessageItem_t*);

// @ 0x10a52e30
template<int N>
int __cdecl sprintf(char (&buf)[N], char const* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    return vsprintf_s(buf, N, fmt, ap);
}
template int __cdecl sprintf<6>(char (&)[6], char const*, ...);
