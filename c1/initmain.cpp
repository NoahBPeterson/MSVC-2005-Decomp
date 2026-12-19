// initmain.obj: front-end start-up: the warning table with its special (default-off/error) warnings, the command line
// warning list, /clr version, and init_main1, which reads @response files and MSC_CMD_FLAGS, cracks the command line and
// derives the options the rest of the compiler consults (PchC).
// Status: src/c1/initmain.md.
#include "c1.h"
#include <locale.h>

/* local declarations: to merge into the shared headers */

class Symbol_t;
struct Id_t;
enum WarningNumber { };
enum warn_t { };
struct cmdtab { char const* m_name; };               // an entry of the option table (0x10a7a158); the name's third
                                                     // character picks the warning level for /w<c> options
struct sWarn {                                       // one warning's default state
    unsigned int m_number;                           // +0x00 (0 ends a table)
    unsigned int m_level;                            // +0x04 warn_t: 1-4 level, 5 once, 0xd off, 0xe error
};
template<class T, int N> class stack_T {             // a LIFO list headed by one pointer
public:
    struct Node { T m_val; Node* m_next; };
    Node* m_head;
};

// ---- compiler options (PchC, 0x10a8b2e8); fields by offset, names ours
struct PchC_s { unsigned char m_raw[0x9c8]; };
#define PC_B(o) (((unsigned char*)&PchC)[o])
#define PC_L(o) (*(unsigned long*)((unsigned char*)&PchC + (o)))
#define PC_warnSpecial   PC_B(0x04)                  // 0x10a8b2ec: clear when the special-error table applies
#define PC_fDebug        PC_B(0x14)                  // 0x10a8b2fc
#define PC_fDebugZ7      PC_B(0x15)                  // 0x10a8b2fd
#define PC_fClr          PC_B(0x3b)                  // 0x10a8b323 /clr
#define PC_fClrPure      PC_B(0x3c)                  // 0x10a8b324
#define PC_fClrSafe      PC_B(0x3d)                  // 0x10a8b325
#define PC_b3e           PC_B(0x3e)                  // 0x10a8b326
#define PC_fWarnClr      PC_B(0x3f)                  // 0x10a8b327
#define PC_b42           PC_B(0x42)                  // 0x10a8b32a
#define PC_fMr           PC_B(0x44)                  // 0x10a8b32c
#define PC_b47           PC_B(0x47)                  // 0x10a8b32f
#define PC_b48           PC_B(0x48)                  // 0x10a8b330
#define PC_b49           PC_B(0x49)                  // 0x10a8b331
#define PC_b4a           PC_B(0x4a)                  // 0x10a8b332
#define PC_b4b           PC_B(0x4b)                  // 0x10a8b333
#define PC_b4c           PC_B(0x4c)                  // 0x10a8b334
#define PC_b4e           PC_B(0x4e)                  // 0x10a8b336
#define PC_fPdb          PC_B(0x53)                  // 0x10a8b33b /Zi PDB in use
#define PC_szPdb         ((char*)&PchC + 0x54)       // 0x10a8b33c
#define PC_szYl          ((char*)&PchC + 0x35e)      // 0x10a8b646 /Yl string
#define PC_szPchC        ((char*)&PchC + 0x668)      // 0x10a8b950 /Yc name
#define PC_fGm           PC_B(0x99c)                 // 0x10a8bc84
#define PC_b99f          PC_B(0x99f)                 // 0x10a8bc87
#define PC_warnLevel     PC_L(0x9a4)                 // 0x10a8bc8c /W level
#define PC_fWarnOnce     PC_B(0x9a8)                 // 0x10a8bc90 set: warnings at level 0xd stay as they are
#define PC_b9b0          PC_B(0x9b0)                 // 0x10a8bc98
#define PC_scaleMem      PC_L(0x9c0)                 // 0x10a8bca8 copy of /Zm
extern PchC_s PchC;                                  // 0x10a8b2e8

template<class T> struct s_list {                    // 0xc bytes; items from the lifetime's heap
    unsigned short m_count;                          // +0x00
    unsigned short m_cap;                            // +0x02
    lifetime_e m_life;                               // +0x04
    T* m_items;                                      // +0x08
};

struct PragmaItem;
struct s_StackOfPragmaItem_t {
    PragmaItem* m_head;
    void PragmaPush(Id_t* id);                       // 0x10a13410
};

struct WarnBlock {                                   // 0x1fc bytes: one nibble per warning number
    int m_level;                                     // +0x00 current /W level
    int m_shared;                                    // +0x04
    unsigned char m_nibbles[0x1f4];                  // +0x08
};
class WarningTable_t {                               // pWarningTable (0x10a8ad48)
public:
    WarningTable_t();                                                                       // 0x10a2bab0
    void SetWarnLevel(WarningNumber n, warn_t level);                                       // 0x10a14b80
    WarnBlock* m_cur;                                // +0x00
    void* m_undo;                                    // +0x04
    int m_unk08, m_unk0c;
    int m_suppress;                                  // +0x10
};
extern WarningTable_t* pWarningTable;                                                      // 0x10a8ad48
extern s_StackOfPragmaItem_t *g_PackStack, *g_ConformStack, *g_CLRKeywordStack, *g_ManagedStack, *g_DataSegStack,
    *g_CodeSegStack, *g_BssSegStack, *g_ConstSegStack, *g_FPMControlStack, *g_StrictGSCheckStack;
// 0x10a8a51c 0x10a8a520 0x10a8a524 0x10a8a528 0x10a8a52c 0x10a8a530 0x10a8a534 0x10a8a538 0x10a8a53c 0x10a8a540

void __fastcall InitPackSize();                                                            // 0x10a13460
void __fastcall InitConformStack();                                                        // 0x10a13520
void __fastcall InitCLRKeywordStack();                                                     // 0x10a135d0
void __fastcall InitManagedStack();                                                        // 0x10a13680
void __fastcall InitFPMControlStack();                                                     // 0x10a13740
void __fastcall InitStrictGSCheckStack();                                                  // 0x10a13840
void __fastcall InitCrc();                                                                 // 0x10a1cf70
void __fastcall unconcat(unsigned char* line);                                             // 0x10a1cd10
int __fastcall crack_cmd(cmdtab const* tab, char* arg, char* (__fastcall* next)(), int fl);   // 0x10a1c7b0
extern cmdtab const g_cmdtab[];                                                            // 0x10a7a158
char* __fastcall WToUTF8(unsigned short const* s, lifetime_e life);                        // 0x10a09200
unsigned short* __fastcall UTF8ToW(char const* s, lifetime_e life);                        // 0x10a09380
char* __fastcall pstrdup(char* s, lifetime_e life);                                        // 0x10a50320
char* __fastcall FullPath(char* dst, char const* src, unsigned int cb);                    // 0x10a09070
bool __fastcall fStrCleanCmp(unsigned char*, unsigned char*);                              // 0x10a16e60
__declspec(noreturn) void __fastcall ExitPass(int);                                        // 0x10a4a560

extern char const C1Str[];                                                                 // 0x10a76e9c "c1"
extern bool C7CompatCVInfo, PchUFlag, PchCFlag, PchXFlag, PchOffFlag, fPersistentPch;     // 0x10a8a4e1 e2 e3 bcb8 bcb9 bcce
extern bool SupportManagedCRT_dont_use, Prep, fEmitCallTrees, Out_funcdef;                 // 0x10a8bcd0 bcdd bce5 / 0x10ab1de3
extern bool Cmd_ESRuntime, Cmd_ESChecks, Cmd_ignorePragmaWarningError;                     // 0x10aa9d3b 0x10aa9d56 0x10ab5f6f
extern char* g_szUnknown;                                                                  // 0x10a8a4e4 ?Unknown@@3PADA, first unknown option (the name clashes with winioctl.h)
extern unsigned char *PchUFile, *PchCFile, *PchXFile;                                      // 0x10a8bcb0 bcb4 bcbc
extern char* szCmd_Ylstring;                                                               // 0x10a8bcc0
extern char *OutFil, *szFoName, *szPDBName;                                                // 0x10a8bcfc bd00 bd04
extern char** NewArgv;                                                                     // 0x10a8bdc0
extern class PDBManager_t* pIDBMgr;                                                        // 0x10a8cef8
extern class PDBManager_t IDBMgr;                                                          // 0x10a8cf24
extern int WarnIsError;                                                                    // 0x10ab5dec
extern char* szEncCompileEvent;                                                            // 0x10ab5ed4
extern int fEncCompile;                                                                    // 0x10ab5ed8
extern char* Input_file;                                                                   // 0x10ab5ef0
extern s_list<void*> *listForcedAssemblies, *listAssemblyIncludes, *listForcedIncludes, *listDefs, *listIncludes;
// 0x10ab5f08 0x10ab5f0c 0x10ab5f10 0x10ab5f14 0x10ab5f18
extern char** Argv;                                                                        // 0x10ab5f74
extern int Argc;                                                                           // 0x10ab5f78
extern stack_T<sWarn, 1> CmdLineWarningList;                                               // 0x10ab5f84
extern char* szDiagnosticMutexHandle;                                                      // 0x10ab78d0
extern void* g_hDiagMutex;                                                                 // 0x10abc648 theDiagnosticState.m_hMutex
template<class T> s_list<T>* __fastcall ListNewSize(int cap, lifetime_e life);               // 0x10a2ba60
extern int CLRVersion[4];                                                                  // 0x10ab99e8 (major.minor.build.rev)
extern void* g_p54c;                                                                       // 0x10a8a54c
extern unsigned char g_fb2, g_fb3;                                                         // 0x10a8af9c, 0x10a8af9d

// ---------------------------------------------------------------------------------------------------- code

// @ 0x10a2aee0
// regs: table edi
void __fastcall InitSpecialWarnings(sWarn const* const table)
{
    for (int i = 0; table[i].m_number != 0; i++) {
        if (!PC_fWarnOnce || table[i].m_level != 0xd)
            pWarningTable->SetWarnLevel((WarningNumber)table[i].m_number, (warn_t)table[i].m_level);
    }
}

// @ 0x10a2af20
void __fastcall InitSpecialWarnings()
{
    // warnings that are off by default (5), errors (14) or on-demand (13) unless /W... says otherwise
    static sWarn const specWarnings[] = {
        {1, 5}, {61, 13}, {62, 13}, {69, 5}, {168, 5}, {191, 13}, {226, 14}, {233, 14}, {234, 14}, {235, 14},
        {242, 13}, {254, 13}, {255, 13}, {263, 13}, {264, 13}, {265, 13}, {266, 13}, {287, 13}, {289, 13},
        {296, 13}, {302, 13}, {335, 14}, {339, 13}, {342, 13}, {347, 13}, {365, 13}, {368, 14}, {370, 13},
        {371, 13}, {373, 13}, {412, 13}, {428, 5}, {430, 14}, {439, 14}, {444, 13}, {483, 14}, {484, 14},
        {485, 14}, {514, 13}, {519, 14}, {530, 5}, {535, 5}, {536, 13}, {545, 13}, {546, 13}, {547, 13},
        {548, 13}, {549, 13}, {555, 13}, {557, 13}, {571, 13}, {611, 5}, {619, 13}, {623, 13}, {625, 13},
        {626, 13}, {628, 13}, {640, 13}, {668, 13}, {682, 13}, {686, 13}, {687, 14}, {692, 13}, {693, 14},
        {694, 14}, {710, 13}, {738, 13}, {772, 14}, {786, 13}, {801, 14}, {820, 13}, {826, 13}, {836, 13},
        {867, 14}, {905, 13}, {906, 13}, {917, 13}, {928, 13}, {931, 13}, {936, 14}, {946, 13}, {350, 13},
        {950, 14}, {962, 13}, {972, 14}, {980, 14}, {0, 0}
    };
    pWarningTable = new (LIFE_0) WarningTable_t;
    InitSpecialWarnings(specWarnings);
    if (PC_fWarnClr)
        pWarningTable->SetWarnLevel((WarningNumber)0x319, (warn_t)1);
    if (!PC_warnSpecial) {
        static sWarn const zaErrors[] = { {480, 14}, {481, 14}, {0, 0} };
        InitSpecialWarnings(zaErrors);
    }
}

// @ 0x10a2af90
// regs: tab ecx (the option; its third character picks the level), arg edx
void __fastcall InitCmdLineWarning(cmdtab* tab, char* arg)
{
    unsigned int level = 0;
    switch (tab->m_name[2]) {
    case '1': level = 1; break;
    case '2': level = 2; break;
    case '3': level = 3; break;
    case '4': level = 4; break;
    case 'd': level = 0xd; break;
    case 'e': level = 0xe; break;
    case 'o': level = 5; break;
    }
    int n = atoi(arg);
    if ((unsigned int)(n - 4000) < 2000) {
        stack_T<sWarn, 1>::Node* node = new (LIFE_1) stack_T<sWarn, 1>::Node;
        node->m_val.m_number = n - 4000;
        node->m_val.m_level = level;
        node->m_next = CmdLineWarningList.m_head;
        CmdLineWarningList.m_head = node;
    }
}

// @ 0x10a2b080
void __fastcall ApplyCmdLineWarningFlags()
{
    for (stack_T<sWarn, 1>::Node* n = CmdLineWarningList.m_head; n; n = n->m_next)
        pWarningTable->SetWarnLevel((WarningNumber)n->m_val.m_number, (warn_t)n->m_val.m_level);
}

// @ 0x10a2b0c0
void __fastcall SetCLRVersion(cmdtab*, char* arg)
{
    CLRVersion[0] = CLRVersion[1] = CLRVersion[2] = CLRVersion[3] = -1;
    sscanf_s(arg, "%d.%d.%d.%d", &CLRVersion[0], &CLRVersion[1], &CLRVersion[2], &CLRVersion[3]);
}

// @ 0x10a2b100
// regs: src eax, dst esi
char* __fastcall SzCanonFullPath(char* dst, char const* src, unsigned int cb)
{
    if (!FullPath(dst, src, cb))
        strcpy_s(dst, 0x30a, src);
    return dst;
}

// @ 0x10a2b130
// regs: argv ecx, argc [esp+4]
void __fastcall init_main1(int argc, char** argv)
{
    char line[0x800];
    wchar_t wline[0x800];
    char canon[0x30a];
    char canonOut[0x30a];
    char* pArg;

    if (!g_p54c)
        g_p54c = new (LIFE_0) char[4];
    InitCrc();
    setlocale(LC_ALL, "");
    if (argc > 1 && argv[1][0] == '@') {
        // a response file: one option per line, ';' starts a comment; a UTF-16 byte order mark switches to wide reading
        FILE* fp = 0;
        bool fFirst;
        if (_wfopen_s(&fp, (wchar_t*)UTF8ToW(argv[1] + 1, LIFE_3), L"rt") != 0) {
            fatal_io_CRT(FATAL_READ, 0x151, (unsigned char*)(argv[1] + 1));
            ExitPass(1);
        }
        fFirst = true;
        bool fWide = false;
        char* s = fgets(line, 0x800, fp);
        while (s) {
            if (fFirst && line[0] != 0 && (unsigned char)line[0] == 0xff && (unsigned char)line[1] == 0xfe) {
                fWide = true;
                break;
            }
            fFirst = false;
            if (line[0] != ';') {
                int len = (int)strlen(line);
                if (line[len - 1] == '\n')
                    line[len - 1] = 0;
                char* p = line;
                if (line[0] == 'P' && line[1] == '1' && line[2] == ':')
                    p = line + 3;
                unsigned int cb = (unsigned int)strlen(p) + 1;
                char* copy = new (LIFE_1) char[cb];
                memcpy(copy, p, cb);
                unconcat((unsigned char*)copy);
            }
            s = fgets(line, 0x800, fp);
        }
        if (fWide) {
            fclose(fp);
            fp = 0;
            if (_wfopen_s(&fp, (wchar_t*)UTF8ToW(argv[1] + 1, LIFE_3), L"rb") != 0) {
                fatal_io_CRT(FATAL_READ, 0x151, (unsigned char*)(argv[1] + 1));
                ExitPass(1);
            }
            fFirst = true;
            wchar_t* ws = fgetws(wline, 0x800, fp);
            while (ws) {
                wchar_t* p = wline;
                if (fFirst) {
                    p = wline + 1;               // skip the byte order mark
                    fFirst = false;
                }
                if (*p != L';') {
                    int len = (int)wcslen(p);
                    if (p[len - 1] == 0xd)
                        p[len - 1] = 0;
                    if (p[0] == L'P' && p[1] == L'1' && p[2] == L':')
                        p += 3;
                    unconcat((unsigned char*)pstrdup(WToUTF8((unsigned short const*)p, LIFE_3), LIFE_1));
                }
                ws = fgetws(wline, 0x800, fp);
            }
        }
        fclose(fp);
    }
    DWORD cch = GetEnvironmentVariableW(L"MSC_CMD_FLAGS", 0, 0);
    if (cch != 0) {
        LPWSTR buf = (LPWSTR) new (LIFE_3) char[cch * 2];
        GetEnvironmentVariableW(L"MSC_CMD_FLAGS", buf, cch);
        unconcat((unsigned char*)WToUTF8((unsigned short const*)buf, LIFE_1));
    }

    CmdLineWarningList.m_head = 0;
    listDefs = ListNewSize<void*>(0x28, LIFE_1);
    listIncludes = ListNewSize<void*>(0x14, LIFE_1);
    listForcedIncludes = ListNewSize<void*>(2, LIFE_1);
    listAssemblyIncludes = ListNewSize<void*>(10, LIFE_1);
    listForcedAssemblies = ListNewSize<void*>(10, LIFE_1);

    // the options, one crack_cmd call each; Argv/Argc walk the command line
    do {
        Argc--;
        if (Argc < 1)
            pArg = 0;
        else
            pArg = *++Argv;
    } while (crack_cmd(g_cmdtab, 0, (char* (__fastcall*)())pArg, 0));

    if (!PC_fClr) {
        if (PC_fClrPure || PC_fClrSafe)
            fatal((FatalNumber)0xbe);
    } else if (!PC_fClrPure) {
        PC_fClrSafe = 1;
    }
    if (PC_b3e)
        PC_fWarnClr = 1;
    InitSpecialWarnings();
    if (szDiagnosticMutexHandle) {
        char* end;
        g_hDiagMutex = (void*)(unsigned int)_strtoui64(szDiagnosticMutexHandle, &end, 16);
    }
    pWarningTable->m_cur->m_level = PC_warnLevel;
    if (!PC_b49) {
        if (PC_b4a) {
            PC_b4b = 1;
            PC_b4c = 0;
        }
        if (PC_b48)
            g_fb2 = 1;
    } else {
        g_fb3 = 0;
    }
    if (!PchCFile)
        PC_szPchC[0] = 0;
    else
        strncpy_s(PC_szPchC, 0x30a, (char*)PchCFile, (size_t)-1);
    PC_scaleMem = VirtualHeap::Cmd_ScaleMemory;
    if (PC_fClr) {
        PC_b47 = 1;
        unsigned char c = PC_fWarnClr ? PC_b3e : PC_b42;
        if (!c)
            SupportManagedCRT_dont_use = true;
        PchXFlag = false;
        PchXFile = 0;
    }
    SzCanonFullPath(canon, szPDBName, sizeof canon);
    if (strlen(canon) >= 0x30a)
        fatal((FatalNumber)5);
    strcpy_s(PC_szPdb, 0x30a, canon);
    if (OutFil) {
        SzCanonFullPath(canonOut, OutFil, sizeof canonOut);
        size_t cb = strlen(canonOut) + 1;
        szFoName = new (LIFE_1) char[cb];
        strcpy_s(szFoName, cb, canonOut);
    }
    if (C7CompatCVInfo) {
        PC_fDebug = 1;
        PC_fPdb = 0;
    }
    PC_b99f &= PC_fGm;
    PC_fPdb &= PC_fDebug;
    pIDBMgr = &IDBMgr;
    if (!g_PackStack)
        InitPackSize();
    if (!g_ConformStack)
        InitConformStack();
    if (!g_CLRKeywordStack)
        InitCLRKeywordStack();
    if (!g_ManagedStack)
        InitManagedStack();
    if (!g_FPMControlStack)
        InitFPMControlStack();
    if (!g_StrictGSCheckStack)
        InitStrictGSCheckStack();
    if (!g_BssSegStack) {
        // the four segment pragma stacks start with two (empty) entries each
        g_BssSegStack = new (LIFE_0) s_StackOfPragmaItem_t;
        g_BssSegStack->PragmaPush(0);
        g_BssSegStack->PragmaPush(0);
        g_ConstSegStack = new (LIFE_0) s_StackOfPragmaItem_t;
        g_ConstSegStack->PragmaPush(0);
        g_ConstSegStack->PragmaPush(0);
        g_CodeSegStack = new (LIFE_0) s_StackOfPragmaItem_t;
        g_CodeSegStack->PragmaPush(0);
        g_CodeSegStack->PragmaPush(0);
        g_DataSegStack = new (LIFE_0) s_StackOfPragmaItem_t;
        g_DataSegStack->PragmaPush(0);
        g_DataSegStack->PragmaPush(0);
    }
    if (szCmd_Ylstring) {
        if (strlen(szCmd_Ylstring) >= 0x30a)
            fatal((FatalNumber)5);
        strcpy_s(PC_szYl, 0x30a, szCmd_Ylstring);
    }
    if (g_szUnknown)
        fatal_varargs((FatalNumber)7, g_szUnknown, C1Str);
    if (!Input_file)
        fatal((FatalNumber)8);
    if (szEncCompileEvent)
        fEncCompile = 1;
    if (PC_b4e || PC_b9b0 || (fEmitCallTrees = false, PC_fClr))
        fEmitCallTrees = true;
    if (PchCFile) {
        PchCFlag = true;
        if (PchUFile && fStrCleanCmp(PchCFile, PchUFile)) {
            PchUFlag = false;
            PchUFile = 0;
        }
    }
    if (Cmd_ignorePragmaWarningError)
        WarnIsError = 0;
    if (PC_fClr || !PchCFlag)
        fPersistentPch = false;
    if (PchUFile)
        PchUFlag = true;
    if (PchXFile)
        PchXFlag = true;
    PC_fDebugZ7 |= (unsigned char)PchXFlag;
    if (Prep || Out_funcdef || PchOffFlag) {
        PchXFlag = false;
        PchXFile = 0;
        PchCFlag = false;
        PchCFile = 0;
        PchUFlag = false;
        PchUFile = 0;
        PC_fDebugZ7 = 0;
        fPersistentPch = false;
        if (Prep || Out_funcdef) {
            PC_fPdb = 0;
            PC_fMr = 0;
        }
    }
    if (NewArgv) {
        free(NewArgv);
        NewArgv = 0;
    }
    Cmd_ESRuntime = false;
    Cmd_ESChecks = false;
}

// @ 0x10a2ba60
// regs: life edi, cap [esp+4]
template<class T>
s_list<T>* __fastcall ListNewSize(int cap, lifetime_e life)
{
    s_list<T>* l = (s_list<T>*) new (life) char[sizeof(s_list<T>)];
    l->m_count = 0;
    l->m_cap = (unsigned short)cap;
    l->m_life = life;
    if ((unsigned short)cap != 0)
        l->m_items = new (life) T[(unsigned short)cap];
    return l;
}
template s_list<void*>* __fastcall ListNewSize<void*>(int, lifetime_e);

// @ 0x10a2bab0
// regs: this edi
WarningTable_t::WarningTable_t()
{
    m_undo = 0;
    m_unk08 = 0;
    m_suppress = 0;
    WarnBlock* b = (WarnBlock*) new (LIFE_0) char[0x1fc];
    if (b) {
        memset(b->m_nibbles, 0, 500);
        b->m_shared = 0;
        b->m_level = PC_warnLevel;
    }
    m_cur = b;
    m_cur->m_level = 1;
}
