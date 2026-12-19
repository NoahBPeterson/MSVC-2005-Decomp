// cl.exe (VC++ 2005 SP1 driver): the types, globals and cross-module prototypes shared by
// clmain / compile / mpcl / util / loadui / util_watson / dos.
//
// Layouts come from the offsets the matched code uses. Where two modules named the same field differently, one
// name is used here and the other meaning is kept in the comment ("was ..."). Include this after the module's own
// system headers (it only needs <windows.h>, <stdio.h> and <stdarg.h>, and defines WIN32_LEAN_AND_MEAN if the module has not already included windows.h).
#pragma once
#include <stdio.h>
#include <stdarg.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN     // winioctl.h has an enumerator named Unknown (collides with the Unknown flag list)
#endif
#include <windows.h>

typedef int (__stdcall* InvokeCompilerPass_t)(int argc, wchar_t** argv, int flag, HINSTANCE* phUI);
typedef void (__stdcall* AbortCompilerPass_t)(int how);
typedef void (__stdcall* CloseTypeServerPDB_t)();

// ---------------------------------------------------------------------------------------------------------
// Enumerations
// ---------------------------------------------------------------------------------------------------------

enum source_type { SRC_OBJ = 4 };       // index into Sourceinfo[] (c, cpp, cxx, cc, obj, lib, def, res, ...); 4 = .obj
enum pass_type { PASS_END = 10 };       // an index into Passinfo[]; 10 ends a list (was PASS_NONE in clmain)
enum driver_phases { PHASE_0, PHASE_1, PHASE_2, PHASE_3 };
enum ErrorReportingMode { };            // util_watson.obj

// ---------------------------------------------------------------------------------------------------------
// Structures
// ---------------------------------------------------------------------------------------------------------

struct flag_s {                 // 0x18 bytes
    unsigned short flags;       // 0x00: 0x04 no space before arg, 0x08 no switch char, 0x20 arg needs replaca
    short nkids;                // 0x02: flags expanded from this one
    flag_s* next;               // 0x04
    wchar_t* passes;            // 0x08: pass ids this flag goes to
    wchar_t* name;              // 0x0c
    wchar_t* arg;               // 0x10
    flag_s* origin;             // 0x14: the flag this one was expanded from (for a command-line flag: its form_s);
                                //       compile.cpp called it f14
};
typedef char check_flag_s[sizeof(flag_s) == 0x18 ? 1 : -1];

struct source_s {               // 0x1c bytes
    source_s* next;             // 0x00
    wchar_t* name;              // 0x04
    wchar_t* fullname;          // 0x08 (mpcl.cpp: f8)
    wchar_t* name3;             // 0x0c: %b/%B/%f in replaca (mpcl.cpp: fc)
    wchar_t* ilfile;            // 0x10: cached get_ilfile() (clmain.cpp: int f10; mpcl.cpp: void* f10)
    source_type type;           // 0x14: index into Sourceinfo (mpcl.cpp: int kind)
    short f18;                  // 0x18
    short batch;                // 0x1a: index in the current batch (clmain.cpp: f1a; mpcl.cpp: id)
};
typedef char check_source_s[sizeof(source_s) == 0x1c ? 1 : -1];

struct sourceinfo_s {           // 0x0c bytes; Sourceinfo[] at 0x4148c0 (.rdata)
    const wchar_t* ext;         // 0x00
    int kind;                   // 0x04: 0 compiled, 1 passed to the linker, 2 ends the table (post-link)
    pass_type* passes;          // 0x08: the passes that handle it, ended by PASS_END
};
typedef char check_sourceinfo_s[sizeof(sourceinfo_s) == 0xc ? 1 : -1];

struct passinfo_s {             // 0x24 bytes; Passinfo[10] at 0x417950
    wchar_t* exe;               // 0x00: set by /B etc. (alternate_pass), resolved by acquire_pass to the full path
                                //       (clmain.cpp: path)
    wchar_t* path;              // 0x04: (clmain.cpp: f4)
    wchar_t id;                 // 0x08: the pass letter flags are routed by; 'U'/'V' are the cleanup passes
    wchar_t prefix;             // 0x0a: switch character
    union {
        unsigned flags;         // 0x0c
        struct {
            unsigned active : 1;    // bit 0: the pass runs (compile.cpp: enabled; mpcl.cpp: flags & 1)
            unsigned acquired : 1;  // bit 1: acquire_pass done
            unsigned isdll : 1;     // bit 2: the pass is an in-process DLL (else an .exe) (compile.cpp: noquote)
            unsigned last : 1;      // bit 3: last file of a batch / flag passed to the DLL (flags & 8)
        };
    };
    HMODULE hmod;               // 0x10
    InvokeCompilerPass_t invoke;    // 0x14 (clmain.cpp, compile.cpp, util.cpp: f14)
    AbortCompilerPass_t abort;      // 0x18
    CloseTypeServerPDB_t cleanup;   // 0x1c
    wchar_t* host;              // 0x20: wrapper exe (prefast); set by profile_pass (clmain.cpp: profile)
};
typedef char check_passinfo_s[sizeof(passinfo_s) == 0x24 ? 1 : -1];

// mspdb80 minimal-rebuild engine (mrengine.h)
struct SRCTARG {                // 0x1c bytes
    SRCTARG* psrctargNext;      // 0x00
    BOOL fCpp;                  // 0x04
    const wchar_t* szSrc;       // 0x08
    const wchar_t* szTarg;      // 0x0c
    const wchar_t* szOptions;   // 0x10
    BOOL f14;                   // 0x14
    const wchar_t* szSbr;       // 0x18
};
typedef char check_SRCTARG[sizeof(SRCTARG) == 0x1c ? 1 : -1];

struct CAList {                 // the lists MREDrv::FFilesOutOfDate sorts (0x14 bytes)
    SRCTARG* pOutOfDate;        // 0x00
    SRCTARG* pCheck;            // 0x04
    SRCTARG* pTargets;          // 0x08
    SRCTARG* pSucceeded;        // 0x0c
    SRCTARG* pFailed;           // 0x10
};

struct MREDrv {
    virtual BOOL FRelease() = 0;
    virtual BOOL FRefreshFileSysInfo() = 0;
    virtual BOOL FSuccessfulCompile(BOOL fOk, const wchar_t* szSrc, const wchar_t* szTarg) = 0;
    virtual int YnmFileOutOfDate(SRCTARG& st) = 0;
    virtual BOOL FFilesOutOfDate(CAList* plist) = 0;
    virtual BOOL FUpdateTargetFile(const wchar_t* szTarg, int type) = 0;
    virtual void OneTimeInit() = 0;
};

struct MREngine {
    static __declspec(dllimport) int __stdcall FOpenW(MREngine** ppmre, const wchar_t* szPdb, long& ec,
                                                      wchar_t* szErr, unsigned cchErr, int fReproSig, int fWrite);
    virtual BOOL FDelete() = 0;
    virtual BOOL FClose(BOOL fCommit) = 0;
    virtual void QueryPdbApi(void*& ppdb, void*& pnamemap) = 0;
    virtual void _Reserved() = 0;
    virtual void QueryMreDrv(MREDrv*& pdrv) = 0;
};

struct worklist_s {             // 0x34 bytes
    worklist_s* next;           // 0x00
    source_s* source;           // 0x04 (mpcl.cpp: src)
    int failed;                 // 0x08
    SRCTARG st;                 // 0x0c (mpcl.cpp: int f8[8], i.e. 0x08..0x28)
    int done;                   // 0x28 (compile.cpp: f28)
    int nerrors;                // 0x2c (compile.cpp: f2c)
    wchar_t* object;            // 0x30 (compile.cpp: f30)
};
typedef char check_worklist_s[sizeof(worklist_s) == 0x34 ? 1 : -1];

struct ilnode_s {               // list of IL file name stems (Context->ilfiles); {next, name} like source_s
    ilnode_s* next;
    wchar_t* name;
};

struct context_s {              // 0x28 bytes (CX at 0x418900; build_context clears it)
    flag_s* flags;              // 0x00: flags for the passes
    flag_s* cmdflags;           // 0x04: the command-line flags as matched (before expansion); ENC command-line
                                //       flags (clmain.cpp: f4; compile.cpp: flags2)
    passinfo_s* pass;           // 0x08
    source_s* sources;          // 0x0c (util.cpp: int fc)
    union {
        worklist_s* batch;      // 0x10: the current batch (mpcl.cpp: wlist)
        ilnode_s* ilfiles;      // 0x10: util.cpp's do_rm_il reads this as a list of IL stems; the original
                                //       disassembly confirms the {next, name} walk at +0x10 and a store to +0x1c
    };
    SRCTARG* uptodate;          // 0x14: up-to-date targets (minimal rebuild)
    SRCTARG* uptodate_tail;     // 0x18: starts as (SRCTARG*)&uptodate
    union {
        source_s* source;       // 0x1c: current source (mpcl.cpp: src; clmain.cpp: f1c)
        wchar_t* ilname;        // 0x1c: util.cpp's do_rm_il stores a stem name here ("%t")
    };
    wchar_t* tmpname;           // 0x20: temp/IL base name (clmain.cpp: f20 = get_ilfile(); util.cpp: ilbase)
    wchar_t* dir;               // 0x24: the driver's directory (build_context) (compile.cpp: int f24)
};
typedef char check_context_s[sizeof(context_s) == 0x28 ? 1 : -1];

struct form_s {                 // 0x20 bytes; Forms[] at 0x412800, ended by a null pattern
    const wchar_t* pattern;     // 0x00: '^' = defaults phase only, 3 = case-insensitive, 1/2 end the literal
                                //       (1: argument optional, 2: required), then '?', '>', one of "#$*+"
                                //       (or anything else: call handler), then validate_arg's spec
    wchar_t* expansion;         // 0x04: what the switch expands to (expand())
    const wchar_t* incompat;    // 0x08: e.g. L"=ZX"
    const wchar_t* overrides;   // 0x0c: e.g. L"=EHs-,=EHa"
    union {
        const wchar_t* requires;                                // 0x10: ';'-separated alternatives
        flag_s* (*handler)(wchar_t** argv, int argc, int* pi);  // 0x10: for a '@' pattern
    };
    const wchar_t* replacement; // 0x14: e.g. L"FAsc"
    int warnid;                 // 0x18: e.g. 0x234b
    int id;                     // 0x1c
};
typedef char check_form_s[sizeof(form_s) == 0x20 ? 1 : -1];

struct SqmSwitches_t {          // 4 bytes; SqmSwitches[0x11e] at 0x4191c0 (indexed by form_s::id & 0x1fffffff)
    unsigned count : 30;        // times the switch was seen
    unsigned perfile : 1;       // log the count as the number of sources
    unsigned raw : 1;           // log the count itself (else the number of C/C++ sources)
};
typedef char check_SqmSwitches_t[sizeof(SqmSwitches_t) == 4 ? 1 : -1];

struct combo_s {                // 0x0c bytes; Combos[] at 0x415200, ended by a null list
    const wchar_t* prefix;      // 0x00: e.g. L"O"
    int commas;                 // 0x04: the letters are ','-separated words (/Zc:, /clr:, /arch:)
    const wchar_t* list;        // 0x08: L"|1|2|a-|b#|..." ('#' digits follow, '*' the rest)
};
typedef char check_combo_s[sizeof(combo_s) == 0xc ? 1 : -1];

// ---------------------------------------------------------------------------------------------------------
// Globals (addresses are the original's; "defined in" names the module that holds the definition here, the others
// have no definition in src/cl yet)
// ---------------------------------------------------------------------------------------------------------

// .data/.bss, defined in mpcl.cpp
extern int MPCount;                     // 0x417bf4
extern int MPSyncErrors;                // 0x417bf8
extern int MPSeen;                      // 0x41aad8
extern wchar_t* MPParams;               // 0x41aadc
extern int MPLowPriority;               // 0x41aae0
extern int MPCancel;                    // 0x41aae4
extern int MPDebug;                     // 0x41aae8
extern int MPAllowBatching;             // 0x41aaec
extern HANDLE g_hMutex;                 // 0x41aaf0

// Serialises console output between /MP processes (the constructor is in clmain.obj, the destructor is inline)
class CConsoleLock {
public:
    CConsoleLock();             // 0x4014d5 (clmain.obj)
    ~CConsoleLock() { if (m_locked) ReleaseMutex(g_hMutex); }
    bool m_locked;
};

// defined in util.cpp
extern HINSTANCE hUIModule;             // 0x419ff8  clui.dll, the message resources
extern wchar_t CluiPath[0x400];         // 0x419650

extern const sourceinfo_s Sourceinfo[]; // 0x4148c0
extern const form_s Forms[];            // 0x412800
extern const combo_s Combos[];          // 0x415200
extern int EncDefaults[];               // 0x4178b8
extern wchar_t* Defaults[];             // 0x417840
extern wchar_t* DllDefaults[];          // 0x41791c
extern wchar_t* MultiThreadLibDefaults[];       // 0x417924
extern wchar_t* DllDefaultsDebug[];             // 0x41792c
extern wchar_t* MultiThreadLibDefaultsDebug[];  // 0x417934
extern pass_type MP_Cleanup_passes[];   // 0x417ac0

extern wchar_t VersionNumber[16];       // 0x417000
extern int DefInclude;                  // 0x417020
extern int DefPhase;                    // 0x417024
extern int MinRebuildOK;                // 0x417028
extern int BatchPassOK;                 // 0x41702c
extern context_s* Context;              // 0x417030
extern int RedirStderr;                 // 0x417034
extern wchar_t MspftPath[0x400];        // 0x417038
extern int MaxBatchId;                  // 0x417838
extern const wchar_t* ErrorReportingDlls;   // 0x41783c
extern passinfo_s Passinfo[10];         // 0x417950

extern int ZXSeen;                      // 0x4188e8
extern void* pPCHAstExtraBaseAddress;   // 0x4188ec
extern int Reproducable;                // 0x4188f0
extern wchar_t* Object;                 // 0x4188f8
extern int AllowCwithCLR;               // 0x4188fc
extern context_s CX;                    // 0x418900
extern wchar_t wszVerCLR[0x400];        // 0x418928
extern wchar_t Bigbuf[0x400];           // 0x4180e8

extern int IncrementalCompile;          // 0x419128
extern wchar_t* ForceType;              // 0x41912c
extern int Cmd_ScaleMemory;             // 0x419130
extern int ComPlusIL;                   // 0x419134
extern int EnableSqmSwitchLog;          // 0x419138
extern int DllFlg;                      // 0x41913c
extern int Nerrors;                     // 0x419140
extern int saved_Cmd_ScaleMemory;       // 0x419144
extern wchar_t* CrtName;                // 0x419148
extern int DumpPassInfo;                // 0x419150
extern int RespEcho;                    // 0x419154
extern int EnableENC;                   // 0x419158
extern int MspftPathFlag;               // 0x419160
extern wchar_t* Exefilename;            // 0x419164
extern wchar_t* SbrFileName;            // 0x419168
extern int Cmd_Nopft;                   // 0x41916c
extern int Mapfile;                     // 0x419170
extern int Nospawn;                     // 0x419174
extern int Nologo;                      // 0x419178
extern wchar_t* EncEventName;           // 0x41917c
extern wchar_t* PdbName;                // 0x419180
extern int Keepfiles;                   // 0x419184
extern wchar_t* IdbFileName;            // 0x419188
extern int NoOverrideWarnings;          // 0x419190
extern int SourceCount;                 // 0x419194
extern int fLTCG;                       // 0x419198
extern wchar_t* ManualSQMLogFile;       // 0x41919c
extern int Cmd_Prefast;                 // 0x4191a0
extern flag_s* Unknown;                 // 0x4191a4
extern int CluiPathFlag;                // 0x4191a8
extern int Help;                        // 0x4191ac
extern wchar_t* Mapfilename;            // 0x4191b0
extern wchar_t* PdbNameLTCG;            // 0x4191b4
extern SqmSwitches_t SqmSwitches[0x11e];  // 0x4191c0
extern int Preprocess;                  // 0x41918c

extern int Time;                        // 0x419638
extern int C1astPathFlag;               // 0x41963c
extern void* pPCHBaseAddress;           // 0x419640
extern int C1xxastPathFlag;             // 0x419644
extern int NoAssembly;                  // 0x419648
extern wchar_t* XMLdocFileName;         // 0x41964c

extern int Action;                      // 0x419e50
extern int Verbose;                     // 0x419e54
extern int PrintReproInfo;              // 0x419e58
extern int Cmd_OldPrefast;              // 0x419e5c
extern int MinimalRebuild;              // 0x419e60
extern int NoMinRebuildAnalysis;        // 0x419e64
extern int BatchPasses;                 // 0x419e68
extern int DefaultsMarked;              // 0x419e6c
extern int ZgFlag;                      // 0x419e70
extern int LDdFlg;                      // 0x419e74
extern int DontTrapExceptions;          // 0x419e78
extern unsigned long g_hCryptProv;      // 0x419e80
extern void* pPCHDesiredBaseAddress;    // 0x419e84
extern int OpenMP;

// ---------------------------------------------------------------------------------------------------------
// Cross-module functions (decorated names from work/index/cl.exe.csv)
// ---------------------------------------------------------------------------------------------------------

// util.obj
__declspec(noreturn) void cmderr(unsigned id, ...);
void cmdwarn(int id, ...);
__declspec(noreturn) void done(int code);
wchar_t* concatmeta(wchar_t* dst, size_t n, const wchar_t* src);
wchar_t* gobblewhite(wchar_t* p);
wchar_t* strrchars(wchar_t* s, const wchar_t* set);
wchar_t* concat(wchar_t* dst, size_t n, const wchar_t* src);
wchar_t* append(wchar_t* dst, size_t n, const wchar_t* src);
wchar_t* catinate(wchar_t* a, wchar_t* b);
wchar_t* canonpath(wchar_t* dst, const wchar_t* src, unsigned n);
void* xnew(size_t n);
void xfree(void* p);
wchar_t* xstrdup(const wchar_t* s);
wchar_t* strqcpy(wchar_t* dst, const wchar_t* src);
int strqlen(const wchar_t* s);
wchar_t** sztoszv(wchar_t* s, int n);
wchar_t* realloc_buf(wchar_t* buf, unsigned len, unsigned newlen);
wchar_t* format(int* len, const wchar_t* fmt, va_list args);
void _write_helper(int fd, const wchar_t* s, int len);
void print(int fd, const wchar_t* fmt, ...);
void echofprintf(FILE* fp, const wchar_t* fmt, ...);
const wchar_t* get_message(unsigned id);
void starttiming();
void endtiming(const wchar_t* name);
void rm_il(int keep);
void do_rm_il(int all);
void help();
int l2a(unsigned long v, wchar_t* buf, int radix);
int IsOutputToConsole(HANDLE h);
int IsRunningUnderIDE(HANDLE* h);

// compile.obj
void compile(context_s* ctx);
int dopass(context_s* ctx);
int passes(pass_type* list, context_s* ctx, int, int (*fn)(context_s*));
void limit_batch_files(context_s* ctx);
worklist_s* build_full_worklist(context_s* ctx);
void post_compile(context_s* ctx);
wchar_t* filename(wchar_t* buf, unsigned n, const wchar_t* path);
wchar_t* replaca(wchar_t* dst, unsigned n, const wchar_t* src, context_s* ctx);
int replaca_strlen(const wchar_t* src, context_s* ctx);

// clmain.obj
flag_s* newflag(const wchar_t* name, const wchar_t* value, const wchar_t* kind, int);
flag_s* appendflag(flag_s** list, flag_s* f);
source_s* newsource(const wchar_t* name, source_type type);
void cc_switches(context_s* ctx);
void acquire_pass(context_s* ctx);
wchar_t flag_these_pass_ids(flag_s* f, const wchar_t* ids);
int flag_this_pass(flag_s* f, passinfo_s* pi);
wchar_t* get_ilfile();
wchar_t* fullccpath();
wchar_t* complete_filename(wchar_t* spec, wchar_t* name, unsigned n, wchar_t* defext);
int IsRunningUnderIDE();
bool isEdevSku();
wchar_t* get_version_string(const wchar_t* name);
void LOGO(int);
__declspec(noreturn) void usage();
void undef_one_stddef(flag_s* f, int);

// dos.obj
int execute(driver_phases phase, passinfo_s* pi, const wchar_t* exe, const wchar_t* path, wchar_t** argv);
void ShutDownDLL(passinfo_s* pi);
void OS_init();
void redirect();
int screen_length();

// mpcl.obj
int MP_is_server();
void MP_get_mutex();
void MP_main();
void MP_server_main();

// util_watson.obj
void ErrorReportingInitialize();
bool ErrorReportingSetDlls(const wchar_t* dlls);
bool ErrorReportingSetFormalAppName(const wchar_t* name);
bool ErrorReportingCheckOptIn();
bool ErrorReportingSetMode(ErrorReportingMode mode);
long ErrorReportingFilter(EXCEPTION_POINTERS* ep);
ErrorReportingMode ErrorReportingGetMode();
bool ErrorReportingDisabled();

// loadui.obj
HINSTANCE LoadCLUI(wchar_t* path, unsigned n);

// vssqm.obj
long __stdcall IsUserOptedIn(const wchar_t* key, bool* a, bool* optedin);
void __stdcall getSqmLogPath(const wchar_t* key, wchar_t* buf, int n);
