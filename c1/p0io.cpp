// p0io.obj: the C front end's source-file stack and I/O: opening and closing source and include files (OpenFile,
// PushNewOpenFile, fpop, CloseIncludeFile, CloseAllSources), the block reader (io_eob, FtopRead, the UTF-8 / UTF-16
// conversion of the first block), the #line output (emit_line, esc_sequence), preprocessor-only output
// (PPWriteTextMode, WriteMessage*), p0_init (predefined macros, -D definitions, the main source), and the small
// Position / TokenStreamStack / PositionGenerator_t / BrowserStatus methods the linker placed in this obj.
// c1.dll 0x10a072a0-0x10a09700, 43 rows. Status: src/c1/p0io.md.
//
// First draft: written from Ghidra's C and the disassembly; field names are ours.
//
// c1.h's Position / TokenStreamStack / s_filelist are too small for this module: rename them for the include,
// then declare the real ones below.
#define Position Position_c1h
#define TokenStreamStack TokenStreamStack_c1h
#define tokenInputStack tokenInputStack_c1h
#define s_filelist s_filelist_c1h
#define Ftop Ftop_c1h
#include "c1.h"
#undef Position
#undef TokenStreamStack
#undef tokenInputStack
#undef s_filelist
#undef Ftop
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <new>
#include <mbctype.h>

#define C1_FILE "p0io.c"

/* local declarations: to merge into the shared headers */

enum WarningNumber { WARNING_NONE = 0 };
enum warn_t { WARN_NONE = 0 };
enum PchDirKind_t { PCHDIR_NONE = 0 };
enum CharacterEncoding_t {                           // s_filelist::m_enc
    ENC_ANSI = 0, ENC_UTF8 = 1, ENC_UTF8_BOM = 2, ENC_GUESS = 3, ENC_UTF16LE_NOBOM = 4, ENC_UTF16BE_NOBOM = 5,
    ENC_UTF16LE = 6, ENC_UTF16BE = 7
};

bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
void __fastcall setUserWarningLevel(WarningNumber, warn_t);                                // 0x10a10310
void __fastcall ReallyOutputDiagnosticString(char*, unsigned int, FILE*);                  // 0x10a50ce0
char* __fastcall __NMSG_TEXT(unsigned int);                                                // 0x10a50550
char* __fastcall pstrdup(char*, lifetime_e);                                               // 0x10a50320
extern "C" char* __fastcall AscFtime(__int64 t);                                           // @AscFtime@8 0x10a1cef0
extern "C" int __fastcall UnicodeToUTF8Cch(unsigned short const* src, int cchSrc, char* dst, int cchDst);   // 0x10a19e00

template<class T> struct s_list {
    unsigned short m_count;                          // +0x00
    unsigned short m_unk02[3];
    T* m_items;                                      // +0x08
};
template<class T> struct s_listIter {
    s_list<T>* m_list;                               // +0x00
    unsigned short m_idx;                            // +0x04 one past the current item
    T m_cur;                                         // +0x08
};
struct Id_t {                                        // an identifier
    unsigned char m_unk00[8];
    unsigned long m_flags;                           // +0x08 bit 0x20000000: reserved; 0x400000: type-name id
};
Id_t* __fastcall GetIdForString(char const* s);                                            // 0x10a06de0
void __fastcall InstallDefine(unsigned char* pbBody, int cb, int nFormalsDef, bool fVariadic);   // 0x10a0b7e0
void __fastcall PchWriteDirString(PchDirKind_t kind, long t, unsigned char* s);            // 0x10a4b000
int __fastcall CheckFileAtPath(unsigned char* dir, unsigned char* name, bool a, bool b, int c, int d, bool e);
int __fastcall OpenFileName(unsigned char* name);                                          // 0x10a4a370
void __fastcall printHeaderName(int, unsigned char*);                                      // 0x10a15020
size_t __fastcall mfread(void* buf, void* mf, unsigned int cb);                            // memfile read
extern "C" int __fastcall UTF8ToUnicodeCch(unsigned char const* src, int cchSrc, wchar_t* dst, int cchDst);
void __fastcall stoil_SSR_FILENAME(class Filename*);                                       // 0x10a3?
char* __fastcall WToUTF8(unsigned short const*, lifetime_e);                               // 0x10a09200
unsigned short* __fastcall UTF8ToW(char const*, lifetime_e);                               // 0x10a09380

// the file record (Filename; its first word points at a record whose text is at +4)
class Filename {
public:
    struct NameRec { unsigned long m_unk; unsigned char* m_text; };
    NameRec* m_name;                                 // +0x00
    unsigned char m_unk04;
    unsigned char m_fl;                              // +0x05 bit 2: hashed; bit 3: needs stoil_SSR_FILENAME; bit 4: entered
    unsigned char m_unk06[9];
    bool m_fOnce;                                    // +0x0f #pragma once seen
    unsigned char m_unk10[4];
    NameRec* m_canon;                                // +0x14
    unsigned char m_unk18[4];
    unsigned char m_hash[0x10];                      // +0x1c the file's hash
    void GetHash();                                  // HashAPIWrapper::GetHash on the +0x1c member (0x10a?)
    unsigned char* OriginalName() const;             // 0x10a092b0
    static Id_t* __fastcall GetNormalizedIdForFileName(unsigned char*);                    // 0x10a59240
};

class HashAPIWrapper {
public:
    HashAPIWrapper();                                // 0x10a?
    void GetHash(unsigned char* out);
    HCRYPTHASH m_hHash;
};

class SymbolTableManager_t {
public:
    Filename* GetFileNameSymbol(unsigned char* name);                                      // 0x10a56f00 (this on the stack)
    Filename* GetFileNameSymbolByNormalizedId(Id_t* id);                                   // 0x10a56ee0
    Filename* PutNewFileNameSymbolWithNormalizedId(unsigned char* name, Id_t* id);         // 0x10a56e50
};
extern SymbolTableManager_t* CurSymTab;              // 0x10a8a5e0 PchS+0xf0

// positions
struct PositionMapItem_t {
    unsigned long m_first;                           // +0x00 first key of the range
    unsigned long m_second;                          // +0x04 line the range starts at
    Filename* m_file;                                // +0x08
};
template<class T, int N> class stack_T {
public:
    T* m_top;
};
class PositionGenerator_t {
public:
    class PositionMap_t {
    public:
        unsigned long m_unk00[3];
        PositionMapItem_t m_cache;                   // +0x0c the item the last lookup found (0x10a8b2c4)
        PositionMapItem_t* findPosition(unsigned long key) const;                          // 0x10a0e9d0
        PositionMapItem_t* AllocItem();                                                     // 0x10a0e960
    };
    unsigned long m_cur;                             // +0x00 last key handed out (0x10a8b2b4)
    PositionMap_t m_map;                             // +0x04 (0x10a8b2b8)
    void setAbsolutePosition(class Position const& p);                                      // 0x10a092d0
    static stack_T<bool, 0> m_state;                                                        // 0x10a9c8e0
};
extern PositionGenerator_t g_PosGen;                                                       // 0x10a8b2b4

class Position {
public:
    unsigned long m_key;
    unsigned char* getFileName() const;              // 0x10a093d0
    long getLineNumber() const;                      // 0x10a09600
    Filename* getFileNameSym() const;                // 0x10a09630
};
class TokenStreamStack {
public:
    Position m_pos;                                  // +0x00
    Filename* getCurrentFileNameSym() const;         // 0x10a09280
    long getCurrentLineNumber() const;               // 0x10a09340
    void setCurrentLineNumber(long line);            // 0x10a09660
};
extern TokenStreamStack tokenInputStack;                                                   // 0x10abb560

// the item a key falls into: the cache when it is the cache's key (inlined at every use)
static __forceinline PositionMapItem_t* LookupPos(unsigned long key)
{
    PositionGenerator_t::PositionMap_t& m = g_PosGen.m_map;
    if (m.m_cache.m_first == key)
        return &m.m_cache;
    return m.findPosition(key);
}
// line number of a key
static __forceinline long LineOf(unsigned long key)
{
    PositionMapItem_t* it = LookupPos(key);
    return (it->m_second - it->m_first) + key;
}

// the source browser
class SBR {
public:
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3(); virtual void v4();
    virtual void v5(); virtual void v6(); virtual void v7(); virtual void v8(); virtual void v9();
    virtual void v10(); virtual void v11(); virtual void v12(); virtual void v13(); virtual void v14();
    virtual void v15(); virtual void v16(); virtual void v17(); virtual void v18();
private:
    static class SBRDisabled* pSbrDisabled;                                                 // 0x10a8bdb4
    friend class BrowserStatus;
};
class SBRDisabled : public SBR {                     // vtable 0x10a7e59c (every slot a no-op)
public:
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3(); virtual void v4();
    virtual void v5(); virtual void v6(); virtual void v7(); virtual void v8(); virtual void v9();
    virtual void v10(); virtual void v11(); virtual void v12(); virtual void v13(); virtual void v14();
    virtual void v15(); virtual void v16(); virtual void v17(); virtual void v18();
};
extern SBR* pSbr;                                                                          // 0x10a8bdac
class BrowserStatus {
public:
    bool m_fEnabled;                                 // +0x00
    int m_nDisabled;                                 // +0x04 nesting count of CompilerDisable
    SBR* m_saved;                                    // +0x08 pSbr while disabled
    void CompilerEnable();                           // 0x10a09320
    void CompilerDisable();                          // 0x10a095b0
};
extern BrowserStatus* pTheBrowserStatus;                                                   // 0x10a9c8e4

// the incremental parse manager (slots used here)
struct MREFile;
struct IncrParseMgr {
    virtual void v0(); virtual void v1(); virtual void v2(); virtual void v3();
    virtual bool FileDone();                         // slot 4 (+0x10) the outermost file ended
    virtual void v5(); virtual void v6(); virtual void v7(); virtual void v8(); virtual void v9();
    virtual void v10(); virtual void v11();
    virtual bool FileOpened(unsigned char* name, bool fMain, int zero);                     // slot 12 (+0x30)
    virtual bool IncludeDone(long line);             // slot 13 (+0x34)
    virtual void v14(); virtual void v15(); virtual void v16(); virtual void v17(); virtual void v18();
    virtual void v19(); virtual void v20(); virtual void v21(); virtual void v22(); virtual void v23();
    virtual void v24(); virtual void v25(); virtual void v26(); virtual void v27(); virtual void v28();
    virtual bool MREFileOpened(MREFile* f);          // slot 29 (+0x74)
};
extern IncrParseMgr* pIPM;                                                                 // 0x10aa4ac4

// the make-dependency (/Gm) file manager
struct MRStack { int m_a; int m_b; int m_depth; };
class MRMgr_t {
public:
    MRStack* m_stack;                                // +0x00
    bool EnterFile(unsigned char* name, int line, bool fInclude);                           // 0x10a59660
    void LeaveFile();                                // 0x10a59??
    bool GetCurrentMREFile(MREFile** pf) const;      // 0x10a59860
};
extern MRMgr_t* pMRMgr;                                                                    // 0x10a8bd68

// extern buffer of an edit-and-continue compile (-5 files)
class ExtBuf {
public:
    unsigned char m_unk[0x24];
    unsigned long m_off;                             // +0x24
    unsigned char m_b28, m_b29;                      // +0x28, +0x29
};

// a page-reserving scratch buffer (p0macros.obj's class; Create at 0x10a0e800 or so)
class CScratchBuffer {
public:
    unsigned long m_cbReserve;                       // +0x00
    unsigned long m_cbCommit;                        // +0x04
    unsigned char* m_base;                           // +0x08
    unsigned char m_fOk;                             // +0x0c
    unsigned char m_fLive;                           // +0x0d
    void Create(unsigned long cbReserve, unsigned long cbCommit);                           // 0x10a0e800
    static bool __fastcall CheckException(struct _EXCEPTION_POINTERS*);                    // 0x10a0e890
    ~CScratchBuffer()
    {
        if (m_fLive) {
            m_fLive = false;
            int i = 0;
            while (m_buffers[i] != this)
                i++;
            m_buffers[i] = 0;
            VirtualFree(m_base, 0, MEM_RELEASE);
        }
    }
private:
    static CScratchBuffer** m_buffers;                                                      // 0x10a9c7b0
};

// the in-memory inline function file (-2 files)
struct memfile_t {
    long m_len;                                      // +0x00
    unsigned char* m_unk04;                          // +0x04
    unsigned char* m_cur;                            // +0x08
    unsigned char* m_base;                           // +0x0c
};
extern memfile_t* MF_inlinefunc;                                                           // 0x10aa54e4

// the stack of open source files (0x3c bytes)
struct s_filelist {
    int m_fd;                                        // +0x00 CRT handle; -2: MF_inlinefunc; -5: m_mem; -1: closed
    union {
        MemFile_t* m_mem;                            // +0x04 for -5
        ExtBuf* m_ext;
    };
    unsigned long m_pos;                             // +0x08 tokenInputStack when the file was pushed
    Filename* m_file;                                // +0x0c
    unsigned char* m_savedChar;                      // +0x10 Current_char of the includer
    unsigned char* m_buf;                            // +0x14 start of the text
    long m_cb;                                       // +0x18 bytes in the buffer
    long m_cbRead;                                   // +0x1c bytes consumed by earlier blocks
    int m_pchId;                                     // +0x20
    int m_ifstack;                                   // +0x24 Prep_ifstack at open
    s_filelist* m_next;                              // +0x28
    unsigned char m_fEof : 1;                        // +0x2c bit 0: last block read
    unsigned char m_fFinal : 1;                      // bit 1
    unsigned char m_fBrowser : 1;                    // bit 2: the source browser was left enabled
    unsigned char m_fNotified : 1;                   // bit 3
    unsigned char m_fX : 1;                          // bit 4
    int m_enc;                                       // +0x30 CharacterEncoding_t
    unsigned char* m_bufBase;                        // +0x34 the 0xe00c-byte block (+10)
    HashAPIWrapper* m_hash;                          // +0x38
};
C1_SIZE(s_filelist, 0x3c);
extern s_filelist* Ftop;                                                                   // 0x10a8bdf4
extern s_filelist* Fbottom;                                                                // 0x10a8bdf8
extern s_filelist* Ffreelist;                                                              // 0x10a8bdfc
extern int Fdepth;                                                                         // 0x10a8be00

// precompiled-header state touched here
struct PchObj { int m0; int m4; int m_id; };
struct PchS_s {
    unsigned char m_unk00[0x18];
    int m_f18;                                       // +0x18
    unsigned char m_unk1c[0x10];
    PchObj** m_cur;                                  // +0x2c
    unsigned char m_unk30[0xc0];
    SymbolTableManager_t* m_symtab;                  // +0xf0
};
struct PchC_s {
    unsigned char m_unk00[4];
    bool m_f04;                                      // +0x04 (C mode: no __STDC__ define, no \n at EOF)
    unsigned char m_unk05[0xf];
    bool m_fHash;                                    // +0x14 hash the sources
    unsigned char m_unk15[5];
    bool m_f1a;                                      // +0x1a no #line output
    bool m_f1b;                                      // +0x1b fixed date/time
    unsigned char m_unk1c[0x28];
    bool m_f44;                                      // +0x44
    bool m_f45;                                      // +0x45
};
extern PchS_s PchS;                                                                        // 0x10a8a4f0
extern PchC_s PchC;                                                                        // 0x10a8b2e8

extern bool Prep;                                                                          // 0x10a8bcdd
extern bool PrepPreserve;                                                                  // 0x10a8bcde
extern bool fParsingDefine;                                                                // 0x10a8bcdf
extern bool fPrependDefine;                                                                // 0x10a8bce4
extern bool ShowIncludes;                                                                  // 0x10ab1de2
extern bool ForceCanonNames;                                                               // 0x10aa54e3
extern bool fGenPersistPch;                                                                // 0x10ab5f6d
extern bool BdFlg;                                                                         // 0x10ab5deb
extern bool DontTrapExceptions;                                                            // 0x10a8bcdc
extern unsigned char* szPrevLine;                                                          // 0x10a8bce8
extern int nPrevLineLen;                                                                   // 0x10a8bcec
extern unsigned char* LineStart;                                                           // 0x10a8bcf0
extern int Prep_ifstack;                                                                   // 0x10a8bcf4
extern unsigned char* pStringBuffer;                                                       // 0x10a8bd1c
extern unsigned char StringBuffer[];                                                       // 0x10ab1de8
extern char* Basename;                                                                     // 0x10a8bd28
extern char* Input_file;                                                                   // 0x10ab5ef0
extern unsigned char Charmap[];                                                            // 0x10a8be10
extern ExtBuf* pExtBufInfo;                                                                // 0x10a8cef0
extern unsigned char* pMacroExpBase;                                                       // 0x10a9c7a8
extern unsigned char* pMacroActBase;                                                       // 0x10a9c7ac
extern unsigned char* Act_ptr;                                                             // 0x10a9af94
extern unsigned char* Exp_ptr;                                                             // 0x10a9af9c
extern unsigned char* Save_Exp_ptr;                                                        // 0x10a9af90
extern char* CurrentDate;                                                                  // 0x10aa9d1c
extern char* CurrentTime;                                                                  // 0x10aa9d18
extern char CurrentDateTime[];                                                             // 0x10aa9d20
extern char* SourceBrowserNam;                                                             // 0x10ab5eb0
extern FILE* I_Eoutput;                                                                    // 0x10ab5f60
extern s_list<void*>* listDefs;                                                            // 0x10ab5f14
extern unsigned int g_diagFlags;                                                           // 0x10a8af90 bit 0x800: silent
extern unsigned int g_ioFlags;                                                             // 0x10a8af8c bit 0x80: inline file in use, 0x2000: preserve comments
extern int g_cur0;                                                                         // 0x10a8a508
extern int g_ppFlags;                                                                      // 0x10a8bfa0 bit 0
extern unsigned char g_lexMode;                                                            // 0x10a8be34
extern unsigned char g_umaskDefault;                                                       // placeholder
extern Id_t* Id_Line;                                                                      // 0x10a8aec8 __FUNCTION__
extern Id_t* Id_Funcdname;                                                                 // 0x10a8aecc __FUNCDNAME__
extern Id_t* Id_Funcsig;                                                                   // 0x10a8aed0
extern Id_t* Id_Fstrexp;                                                                   // 0x10a8aed4
extern Id_t* Id_Lprefix;                                                                   // 0x10a8aed8
extern Id_t* Id_Aprefix;                                                                   // 0x10a8aedc
extern char* ExtraDirList;                                                                 // unused
extern Id_t* g_stdIds[];                                                                   // 0x10a8ae6c
extern Id_t* g_typeIdA; extern Id_t* g_typeIdB; extern Id_t* g_typeIdC;                    // 0x10a8ae84, 88, 8c
extern char g_ioBuf[0x2000];                                                               // 0x10abcbd0 WriteMessageWorker's buffer
extern unsigned short szUTF16Buff[];                                                       // 0x10a8cf80

struct StdIdEntry { Id_t** slot; char const* name; };
extern StdIdEntry g_stdIdTable[];                                                          // 0x10a7cfd8 (null-terminated)
extern Id_t** g_reservedIds[];                                                             // 0x10a7d388 (null-terminated)
extern unsigned char g_utf16Probe[4][4];                                                   // 0x10a71ab0

template<class T> bool __fastcall FListIterNext(s_listIter<T>*);                           // 0x10a091d0

// this obj's own functions, used before their definitions
void __fastcall emit_line();                                                               // 0x10a081d0
void __fastcall CommandDef(char const*);                                                   // 0x10a08a00
int __fastcall Ftop_ConvertBlockToUTF8(int);                                               // 0x10a08d40
bool __fastcall GuessUnicodeEncoding(CharacterEncoding_t*);                                // 0x10a07570
void __fastcall FinalizeFileRead(bool);                                                    // 0x10a077a0
void __fastcall ReadAndConvertFirstBlock(bool);                                            // 0x10a07850
void __fastcall CheckLineEnding();                                                         // 0x10a078f0
// the tail of this obj's neighbours that we call
void __fastcall WriteMessage(char const*, FILE*);                                          // 0x10a08bd0 (this obj)
int __fastcall fpop(void);                                                                 // 0x10a07f00
int __fastcall io_eob(void);                                                               // 0x10a08310

// utf-8 block converters (one per encoding, dispatched by Ftop_ConvertBlockToUTF8's table at 0x10a09058)

#define FT ((s_filelist*)Ftop)

// Is the current source being hashed (for the PCH's dependency check)?
static __forceinline bool Hashing(s_filelist* f)
{
    return PchC.m_fHash && (f->m_fd > -1 || (f->m_fd == -5 && pEncMemBufHeader == 0)) && !Prep;
}
// Feed a block to the file's hash (fatal if the CryptoAPI fails).
static __forceinline void HashBlock(s_filelist* f, unsigned char* p, unsigned int cb)
{
    if (Hashing(f) && (f->m_file->m_fl & 4) == 0 && !CryptHashData(f->m_hash->m_hHash, p, cb, 0))
        fatal((FatalNumber)0x79);
}

// @ 0x10a072a0
__int64 __fastcall GetTimeStamp()
{
    if (curFileNo == -5)
        return _time64(0);
    struct _stat64i32 st;
    if (_fstat64i32(curFileNo, &st) == 0)
        return st.st_mtime;
    return 0;
}

// @ 0x10a072f0
// The deepest include still open (the main source and its first include stay open).
int __fastcall CloseIncludeFile()
{
    s_filelist* f = FT;
    int depth = Fdepth;
    if (Fdepth < 3)
        return 0;
    while (depth > 2 && f->m_next->m_fd != -1) {
        depth--;
        f = f->m_next;
    }
    int r = _close(f->m_fd);
    if (r == 0)
        f->m_fd = -1;
    return r == 0;
}

// @ 0x10a07350
void __fastcall RewindSourceFile()
{
    if (curFileNo == -5) {
        MemFile_t* m = FT->m_mem;
        m->m_cur = m->m_base;
        m->m_left = m->m_cb;
    } else {
        _lseek(curFileNo, 0, SEEK_SET);
    }
    tokenInputStack.setCurrentLineNumber(0);
    s_filelist* f = FT;
    Prep_ifstack = f->m_ifstack;
    *((unsigned char*)f + 0x2c) &= 0xf4;
    f->m_pos = *(unsigned long*)&tokenInputStack;
    Current_char = f->m_buf;
    f->m_cb = 0;
    f->m_cbRead = 0;
    pSigMgr->noteCloseFile(pIPMSigMgr);
    pSigMgr->noteOpenFile(pIPMSigMgr);
    io_eob();
    Current_char = Current_char - 1;
    *Current_char = '\n';
}

// @ 0x10a07400
// Preprocess-only output: flush the pending #define line, then write the text without trailing newlines.
void __fastcall PPWriteTextMode(unsigned char* text, int cb)
{
    int prev = nPrevLineLen;
    if (nPrevLineLen > 0) {
        nPrevLineLen = 0;
        PPWriteTextMode(szPrevLine, prev);
        if (szPrevLine != 0)
            free(szPrevLine);
        szPrevLine = 0;
    }
    if (cb > 0) {
        for (; (text - 1)[cb] == '\r' || (text - 1)[cb] == '\n'; cb--)
            ;
        if (cb > 0) {
            if (fPrependDefine) {
                WriteMessageWorker("#define", 7, I_Eoutput);
                fPrependDefine = false;
            }
            WriteMessageWorker((char*)text, cb, I_Eoutput);
        }
    }
}

// @ 0x10a074a0
// regs: offset in esi. Reposition the current source at a byte offset (edit and continue).
void __fastcall ResetCurrentSourceFile(Position pos, unsigned long offset)
{
    PositionMapItem_t* it = LookupPos(pos.m_key);
    tokenInputStack.setCurrentLineNumber((it->m_second - it->m_first) + pos.m_key);
    s_filelist* f = FT;
    ExtBuf* e = pExtBufInfo;
    if (e != 0) {
        f->m_file->m_fl &= 0xf7;
        f->m_file->m_fl &= 0xfb;
        f->m_file->m_fl |= 0x10;
        unsigned char b0 = e->m_b28;
        unsigned char b1 = e->m_b29;
        Filename* fn = f->m_file;
        *(unsigned char**)((char*)fn + 0x2c) = (unsigned char*)e + e->m_off;
        *((unsigned char*)fn + 0x30) = b0;
        *((unsigned char*)fn + 0x31) = b1;
    }
    if (curFileNo == -5) {
        MemFile_t* m = f->m_mem;
        m->m_cur = m->m_base + offset;
        m->m_left = m->m_cb - offset;
    } else {
        _lseek(curFileNo, offset, SEEK_SET);
        f = FT;
    }
    *((unsigned char*)f + 0x2c) &= 0xf4;
    f->m_cb = 0;
    f->m_cbRead = offset;
    Current_char = f->m_buf;
    pSigMgr->resetCurrentSource();
    io_eob();
}

// @ 0x10a07570
// A file with no byte-order mark: guess UTF-16 from its zero bytes (stack arg: where to store the guess).
bool __fastcall GuessUnicodeEncoding(CharacterEncoding_t* penc)
{
    if (*Current_char == 0 || Current_char[1] == 0) {
        int cb = FT->m_cb;
        int n = cb;
        if (cb > 15)
            n = 16;
        n = ((n / 2) * 2) / 2;
        bool oddZero = true;                         // every high byte is zero
        bool evenZero = true;                        // every low byte is zero
        if (n > 0) {
            unsigned char* p = Current_char;
            int i = 0;
            do {
                unsigned char* q = p + 1;
                if (*p != 0)
                    evenZero = false;
                p += 2;
                if (*q != 0)
                    oddZero = false;
            } while ((evenZero || oddZero) && ++i < n);
        }
        if (oddZero) {
            if (!evenZero) {
                *penc = ENC_UTF16LE_NOBOM;
                return true;
            }
        } else {
            if (evenZero) {
                *penc = ENC_UTF16BE_NOBOM;
                return true;
            }
            if (cb > 7) {
                static int cPairs = n - 2;
                int i = 0;
                unsigned char* p = Current_char;
                if (cPairs > 0) {
                    do {
                        if ((!isalnum(p[0]) || (signed char)p[0] < 0) && (!isalnum(p[1]) || (signed char)p[1] < 0))
                            break;
                        i++;
                        p += 2;
                    } while (i < cPairs);
                }
                unsigned int k;
                for (k = 0; k < 4; k++) {
                    if (memcmp(p, g_utf16Probe[k], 4) == 0) {
                        if (k != 0xffffffff) {
                            *penc = (int)k > 1 ? ENC_UTF16BE_NOBOM : ENC_UTF16LE_NOBOM;
                            return true;
                        }
                        break;
                    }
                }
                warning(1, (WarningNumber)0x335);
            }
        }
    }
    return false;
}

// @ 0x10a077a0
// regs: fHash in ebx. The last block of the file has been read: record that and finish the file's hash.
void __fastcall FinalizeFileRead(bool fMore)
{
    s_filelist* f = FT;
    if (fMore && Hashing(f)) {
        *((unsigned char*)f + 0x2c) |= 2;
        int r;
        do {
            r = io_eob();
        } while (r == 0);
        return;
    }
    *((unsigned char*)f + 0x2c) |= 1;
    f->m_file->m_fl |= 4;
    if (Hashing(f)) {
        f->m_file->GetHash();
        f = FT;
    }
    if (f->m_file->m_fl & 8) {
        stoil_SSR_FILENAME(f->m_file);
        FT->m_file->m_fl &= 0xf7;
    }
}

// @ 0x10a07850
// regs: fBom in al. Convert the first block of a UTF-16 (or guessed) file to UTF-8.
void __fastcall ReadAndConvertFirstBlock(bool fBom)
{
    s_filelist* f = FT;
    if (f->m_enc != ENC_GUESS) {
        f->m_buf = (unsigned char*)HeapManager::ActiveHeaps[1].AllocEven(0xe00c) + 10;
        f = FT;
    }
    unsigned int cb = f->m_cb;
    unsigned int skip = fBom ? 2 : 0;
    f->m_bufBase = (unsigned char*)((char*)f->m_bufBase + skip);
    int n = Ftop_ConvertBlockToUTF8(cb);
    f = FT;
    f->m_cb = n;
    if (cb < 0x7000 && (f->m_fd != -5 || f->m_mem->m_left == 0) && f->m_enc != ENC_GUESS) {
        FinalizeFileRead(false);
        f = FT;
        f->m_buf[f->m_cb] = '\n';
        f->m_cb++;
        f->m_buf[f->m_cb] = 0;
        f->m_bufBase = (unsigned char*)((char*)f->m_bufBase - skip);
        return;
    }
    f->m_bufBase = (unsigned char*)((char*)f->m_bufBase - skip);
}

// @ 0x10a078f0
// Warn once about a lone CR in the first block.
void __fastcall CheckLineEnding()
{
    char* p = (char*)FT->m_buf;
    char c = *p;
    for (;;) {
        if (c == 0)
            return;
        p++;
        if (c == '\n')
            break;
        if (c == '\r') {
            if (*p == '\n')
                return;
            warning(1, (WarningNumber)0x14f);
            setUserWarningLevel((WarningNumber)0x14f, WARN_NONE);
        }
        c = *p;
    }
}

// @ 0x10a07940
// regs: fX in al. Push a source file: take a record (free list or the lifetime-1 heap), link it, read the first
// block, detect the encoding and tell the signature manager, the incremental parse manager and the browser.
void __fastcall PushNewOpenFile(Filename* file, int mode, int fd, bool fBrowser, bool fX)
{
    s_filelist* f;
    if (Ffreelist == 0) {
        f = (s_filelist*)HeapManager::ActiveHeaps[1].AllocEven(0x3c);
        f->m_bufBase = (unsigned char*)HeapManager::ActiveHeaps[1].AllocEven(0xe00c) + 10;
    } else {
        f = Ffreelist;
        Ffreelist = f->m_next;
    }
    f->m_next = FT;
    f->m_fX = fX;
    f->m_buf = f->m_bufBase;
    f->m_fd = fd;
    Ftop = f;
    if (Fdepth + 1 > 0x400)
        fatal_varargs((FatalNumber)0xe, Fdepth);
    Fdepth++;
    if (mode == 3) {
        f->m_ext = pExtBufInfo;
        pExtBufInfo = 0;
    }
    f->m_ifstack = Prep_ifstack;
    f->m_pchId = (*PchS.m_cur)->m_id;
    curFileNo = fd;
    if (Fdepth == 0)
        Fbottom = f;
    f->m_savedChar = Current_char;
    f->m_pos = *(unsigned long*)&tokenInputStack;
    f->m_cb = 0;
    f->m_cbRead = 0;
    *((unsigned char*)f + 0x2c) &= 0xfc;
    if (PchC.m_fHash) {
        void* p = HeapManager::ActiveHeaps[1].AllocEven(4);
        f->m_hash = p ? new (p) HashAPIWrapper : 0;
    }
    FT->m_fNotified = false;
    f->m_fBrowser = fBrowser;
    if (!fBrowser)
        pTheBrowserStatus->CompilerDisable();
    Current_char = f->m_buf;
    pSigMgr->noteOpenFile(pIPMSigMgr);
    f->m_file = file;
    file->m_fl &= 0xf7;
    f->m_file->m_fl &= 0xfb;
    f->m_file->m_fl |= 0x10;
    if (PositionGenerator_t::m_state.m_top != 0 && *(bool*)PositionGenerator_t::m_state.m_top) {
        g_PosGen.m_cur++;
        unsigned long key = g_PosGen.m_cur;
        PositionMapItem_t* it = g_PosGen.m_map.AllocItem();
        it->m_first = key;
        it->m_second = 0;
        it->m_file = file;
    }
    *(unsigned long*)&tokenInputStack = g_PosGen.m_cur;
    FT->m_enc = ENC_ANSI;
    io_eob();
    if (pIPM != 0) {
        pIPMSigMgr->reset();
        if (!pIPM->FileOpened(file->m_name->m_text, !fBrowser, 0))
            fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, 0x361);
        if (PchC.m_f45 || PchC.m_f44) {
            Position pos = tokenInputStack.m_pos;
            pMRMgr->EnterFile(pos.getFileName(), fd, mode != 2);
            if (PchC.m_f45) {
                MREFile* mre = 0;
                if (pMRMgr->GetCurrentMREFile(&mre)) {
                    if (!pIPM->MREFileOpened(mre))
                        fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, 0x399);
                }
            }
        }
    }
    if (!PchC.m_f1a && I_Eoutput != 0)
        emit_line();
    f = FT;
    Current_char = f->m_bufBase;
    unsigned char c = *Current_char;
    if (c == 0xef) {
        if (Current_char[1] == 0xbb && Current_char[2] == 0xbf) {
            FT->m_enc = ENC_UTF8_BOM;
            f->m_buf = f->m_bufBase;
            Current_char = f->m_bufBase + 3;
        }
    } else if (c == 0xfe) {
        if (Current_char[1] == 0xff) {
            FT->m_enc = ENC_UTF16BE;
            ReadAndConvertFirstBlock(true);
        }
    } else if (c == 0xff) {
        if (Current_char[1] == 0xfe) {
            FT->m_enc = ENC_UTF16LE;
            ReadAndConvertFirstBlock(true);
        }
    } else {
        FT->m_enc = ENC_GUESS;
        GuessUnicodeEncoding((CharacterEncoding_t*)&FT->m_enc);
        ReadAndConvertFirstBlock(false);
    }
    CheckLineEnding();
    Current_char = Current_char - 1;
    *Current_char = '\n';
    pSigMgr->adjustForCurrentChar();
}

// @ 0x10a07ca0
// regs: name in eax. mode: 1 open, 2 the inline-function memfile, 3 the edit-and-continue buffer. Returns the CRT
// handle, -2 / -5 for the two in-memory sources, -3 for a file already seen with #pragma once, -1 on failure.
int __fastcall OpenFile(unsigned char* name, int mode, bool fBrowser, bool fShow, bool fX)
{
    if (mode == 2) {
        memfile_t* m = MF_inlinefunc;
        m->m_cur = m->m_base;
        m->m_len = 0;
        m->m_unk04 = m->m_base;
        Filename* fn = CurSymTab->GetFileNameSymbol(name);
        PushNewOpenFile(fn, mode, -2, fBrowser, fX);
        return mode - 4;
    }
    if (mode == 3) {
        Filename* fn = CurSymTab->GetFileNameSymbol(name);
        PushNewOpenFile(fn, mode, -5, fBrowser, fX);
        return mode - 8;
    }
    if (_waccess_s((wchar_t const*)UTF8ToW((char*)name, LIFE_3), 0) == 0) {
        Id_t* nid = Filename::GetNormalizedIdForFileName(name);
        Filename* fn = CurSymTab->GetFileNameSymbolByNormalizedId(nid);
        if (fn != 0 && fn->m_fOnce)
            return -3;
        int fd = OpenFileName(name);
        if (fd != -1) {
            if (fn == 0)
                fn = CurSymTab->PutNewFileNameSymbolWithNormalizedId(name, nid);
            else
                fn->m_canon = (Filename::NameRec*)GetIdForString((char*)name);
            PushNewOpenFile(fn, mode, fd, fBrowser, fX);
            if (name != 0 && fShow && ShowIncludes)
                printHeaderName((int)name, 0);
            return fd;
        }
    }
    if (mode == 1)
        fatal_io_CRT(FATAL_OPEN, 0x155, name);
    return -1;
}

// @ 0x10a07df0
// Push the inline-function memfile as "<basename>internal_file".
void __fastcall UseInlineFile(bool fBrowser)
{
    char buf[0x314];
    g_ioFlags |= 0x80;
    *(long*)(MF_inlinefunc->m_cur + 0x7fc) = MF_inlinefunc->m_len;
    strcpy(buf, Basename);
    strcat(buf, "internal_file");
    memfile_t* m = MF_inlinefunc;
    m->m_cur = m->m_base;
    m->m_len = 0;
    m->m_unk04 = m->m_base;
    Filename* fn = CurSymTab->GetFileNameSymbol((unsigned char*)buf);
    PushNewOpenFile(fn, 2, -2, false, fBrowser);
    pStringBuffer = StringBuffer;
}

// @ 0x10a07ec0
void __fastcall CloseAllSources()
{
    if (Ftop != 0) {
        do {
            s_filelist* f = FT;
            if (f->m_fd >= 0 && _close(f->m_fd) == 0)
                f->m_fd = -1;
            Ftop = FT->m_next;
        } while (Ftop != 0);
        Ftop = 0;
    }
}

// @ 0x10a07f00
// Pop the current source file. Returns 0 when the stack is empty, 1000 for a browser-disabled include, else the
// (signed) include depth: negative when the file's PCH identity differs from the includer's.
int __fastcall fpop()
{
    unsigned long key = *(unsigned long*)&tokenInputStack;
    int flag = 0;
    if (Fdepth != -1) {
        if (Fdepth < 1) {
            if (!pIPM->FileDone())
                fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, 0x575);
        } else {
            if (!pIPM->IncludeDone(LineOf(key)))
                fatal_varargs((FatalNumber)0x49, C1_SRCDIR C1_FILE, 0x571);
        }
        pSigMgr->noteCloseFile(pIPMSigMgr);
        s_filelist* f = FT;
        if (!f->m_fBrowser) {
            BrowserStatus* bs = pTheBrowserStatus;
            flag = 1000;
            if (--bs->m_nDisabled == 0) {
                bs->m_fEnabled = SourceBrowserNam != 0;
                pSbr = bs->m_saved;
            }
        }
        int fd = f->m_fd;
        s_filelist* top = f;
        if (fd == -2) {
            if (g_diagFlags & 0x800)
                g_diagFlags &= ~0x800u;
        } else if (fd >= 0) {
            top = FT;
            if (_close(fd) == 0)
                f->m_fd = -1;
        }
        if (top->m_ifstack != Prep_ifstack)
            fatal_varargs((FatalNumber)0x46, tokenInputStack.m_pos.getFileName());
        if (flag != 1000 && Fdepth > 0 && top->m_pchId != (*PchS.m_cur)->m_id)
            flag = 1;
        if ((PchC.m_f45 || PchC.m_f44) && pMRMgr->m_stack->m_depth != 0) {
            pMRMgr->LeaveFile();
            top = FT;
        }
        Current_char = top->m_savedChar;
        g_PosGen.setAbsolutePosition(tokenInputStack.m_pos);
        Fdepth--;
        bool more = Fdepth >= 0;
        *(unsigned long*)&tokenInputStack = g_PosGen.m_cur;
        s_filelist* next = FT->m_next;
        Ftop = next;
        top->m_next = Ffreelist;
        Ffreelist = top;
        if (more) {
            curFileNo = next->m_fd;
            if (!PchC.m_f1a)
                emit_line();
            if (flag == 1000)
                return 1000;
            return ((flag == 0) * 2 - 1) * (Fdepth + 1);
        }
        g_PosGen.setAbsolutePosition(tokenInputStack.m_pos);
        *(unsigned long*)&tokenInputStack = g_PosGen.m_cur;
    }
    return 0;
}

// @ 0x10a08130
// regs: dir list start. Try each open file's directory in turn.
int __fastcall NestedInclude(unsigned char* name, bool fSys, unsigned char* dir, unsigned int cb, bool fOnce)
{
    s_filelist* f = FT;
    unsigned char* n = name;
    int r;
    do {
        r = CheckFileAtPath(0, n, fSys, (bool)*(int*)(*(int*)f->m_file->m_name + 4), 1, 1, false);
        if (r != -1)
            return r;
        f = f->m_next;
    } while (f != 0);
    return -1;
}

// @ 0x10a08170
// Write src as a quoted string into dst (backslashes kept as-is except doubled ones); returns the end of dst.
unsigned char* __fastcall esc_sequence(unsigned char* src, unsigned char* dst)
{
    *dst = '"';
    unsigned char c = *src;
    unsigned char* d = dst + 1;
    *d = c;
    while (c != 0) {
        if (Charmap[*src] == 0 && *src == '\\') {
            if (src[1] == '\\') {
                src++;
                d++;
                *d = *src;
            } else {
                d++;
                *d = '\\';
            }
        }
        c = src[1];
        src++;
        d++;
        *d = c;
    }
    *d = '"';
    return d + 1;
}

// @ 0x10a081d0
// Write `#line <n> "<file>"` for the current position.
void __fastcall emit_line()
{
    char line[0x20];
    unsigned long key = *(unsigned long*)&tokenInputStack;
    PositionMapItem_t* it = LookupPos(key);
    format(line, "#line %d ", 0x20, (it->m_second - it->m_first) + 1 + key);
    WriteMessageWorker(line, strlen(line), I_Eoutput);
    CScratchBuffer sb;
    sb.Create(0x4000, 0x400);
    unsigned char* base = sb.m_base;
    sb.m_fOk = 1;
    it = LookupPos(key);
    Filename* fn = it->m_file;
    unsigned char* name;
    if (fn->m_canon == 0 || ForceCanonNames)
        name = fn->m_name->m_text;
    else
        name = fn->m_canon->m_text;
    unsigned char* end = esc_sequence(name, base);
    WriteMessageWorker((char*)base, end - base, I_Eoutput);
}

// @ 0x10a08310
// The scanner reached the end of its buffer: refill from the file. Returns nonzero when a block was produced.
int __fastcall io_eob()
{
    s_filelist* f = FT;
    unsigned char flags = *((unsigned char*)f + 0x2c);
    unsigned char* buf = f->m_buf;
    if ((flags & 2) == 0 && Current_char - buf < f->m_cb) {
        unsigned char* p = Current_char - 1;
        if (*p == 0x1a) {                            // ^Z ends the file
            Current_char = p;
            if (Hashing(f)) {
                *((unsigned char*)f + 0x2c) = flags | 2;
                int r;
                do {
                    r = io_eob();
                } while (r == 0);
                return 1;
            }
            *((unsigned char*)f + 0x2c) = flags | 1;
            f->m_file->m_fl |= 4;
            if (Hashing(f)) {
                f->m_file->GetHash();
                f = FT;
            }
            if (f->m_file->m_fl & 8) {
                stoil_SSR_FILENAME(f->m_file);
                FT->m_file->m_fl &= 0xf7;
            }
            return 1;
        }
        return 0;
    }
    pSigMgr->sigToCurChar();
    unsigned char* cur = Current_char - 1;
    unsigned char* dst = buf;
    Current_char = cur;
    for (int i = 10; i != 0; i--) {                  // keep the last 10 bytes in front of the new block
        dst--;
        *dst = dst[cur - buf];
    }
    unsigned char* ls = LineStart;
    unsigned char* newLs = LineStart;
    if (Prep && PrepPreserve && (g_ioFlags & 0x2000) && fParsingDefine) {
        newLs = buf;
        if (LineStart < cur) {
            if (szPrevLine != 0)
                free(szPrevLine);
            size_t n = cur - ls;
            nPrevLineLen = n;
            unsigned char* p = (unsigned char*)malloc(n + 1);
            if (p == 0)
                fatal(FATAL_NOMEM);
            szPrevLine = p;
            memcpy(p, ls, n);
            p[n] = 0;
        }
    }
    LineStart = newLs;
    Current_char = buf;
    pSigMgr->freshBuf();
    f = FT;
    if (*((unsigned char*)f + 0x2c) & 1) {
        *buf = 0;
        f->m_cb = 0;
        if ((*((unsigned char*)f + 0x2c) & 8) == 0) {
            pSigMgr->sigNonSource(buf, 1);
            *((unsigned char*)FT + 0x2c) |= 8;
        }
        return 1;
    }
    unsigned int got = FtopRead((void*)0x7000, 0);
    HashBlock(FT, FT->m_bufBase, got);
    f = FT;
    if (f->m_enc < ENC_GUESS) {
        int prev = f->m_cb;
        f->m_cbRead += prev;
        unsigned char* b = f->m_bufBase;
        f->m_cb = got;
        if ((int)got > 0) {
            if (got < 0x7000 && (f->m_fd != -5 || f->m_mem->m_left == 0)) {
                FinalizeFileRead((bool)prev);
                f = FT;
                if (PchC.m_f04 && f->m_fd != -2 && b[got - 1] != '\n') {
                    b[got] = '\n';
                    got++;
                    f->m_cb = got;
                }
            }
            b[got] = 0;
            return 0;
        }
        FinalizeFileRead((bool)prev);
        if (PchC.m_f04) {
            *b = '\n';
            b++;
        }
        *b = 0;
    } else {
        int n = Ftop_ConvertBlockToUTF8(got);
        f = FT;
        int prev = f->m_cb;
        f->m_cbRead += prev;
        f->m_cb = n;
        if (got < 0x7000 && (f->m_fd != -5 || f->m_mem->m_left == 0)) {
            FinalizeFileRead((bool)prev);
            f = FT;
            buf[n] = '\n';
            f->m_cb = n + 1;
            buf[n + 1] = 0;
            return 0;
        }
    }
    return 0;
}

// @ 0x10a08660
// Look up the predefined identifiers and mark the reserved and type-name ones.
void __fastcall InitializeStandardIdentifiers()
{
    for (StdIdEntry* e = g_stdIdTable; e->slot != 0; e++)
        *e->slot = GetIdForString(e->name);
    for (Id_t*** pp = (Id_t***)g_stdIds; *pp != 0; pp++)
        (**pp)->m_flags |= 0x20000000;
    g_typeIdA->m_flags |= 0x400000;
    g_typeIdB->m_flags |= 0x400000;
    g_typeIdC->m_flags |= 0x400000;
}

// @ 0x10a086c0
long __fastcall cbRemainingInBuffer()
{
    unsigned char* cur = Macro_depth ? Macro_expansion[0].m_cur : Current_char;
    return (FT->m_cb + (long)FT->m_buf) - (long)cur;
}

// @ 0x10a086f0
// Front-end startup for the source: character map, predefined macros, -D definitions, then open the main source.
void __fastcall p0_init(s_list<void*>* defs)
{
    s_list<void*>* l = listDefs;
    Charmap[1] = 0x26;
    Charmap[2] = 0x27;
    Charmap[3] = 0x28;
    Charmap[4] = 0x29;
    Charmap[5] = 0x2a;
    Charmap[6] = 0x2b;
    Charmap[7] = 0x2c;
    Charmap[8] = 0x2d;
    if (PchC.m_f04) {
        g_ppFlags |= 1;
        g_lexMode = 6;
    }
    if (!PchC.m_f1b) {
        __time64_t t;
        _time64(&t);
        strncpy_s(CurrentDateTime, 0x1a, AscFtime(t), (size_t)-1);
        CurrentDate = CurrentDateTime + 4;
        CurrentDateTime[0xf] = 0;
        CurrentTime = CurrentDateTime + 0x10;
        CurrentDateTime[0x18] = 0;
    } else {
        CurrentDateTime[0] = '1';
        CurrentDateTime[1] = 0;
        CurrentDate = CurrentDateTime;
        CurrentTime = CurrentDateTime;
    }
    Act_ptr = pMacroActBase;
    g_cur0 = 0;
    Exp_ptr = pMacroExpBase;
    Save_Exp_ptr = pMacroExpBase;
    GetIdForString("__LINE__");
    InstallDefine(0, 0, -4, false);
    GetIdForString("__FILE__");
    InstallDefine(0, 0, -5, false);
    GetIdForString("__DATE__");
    InstallDefine(0, 0, -6, false);
    GetIdForString("__TIME__");
    InstallDefine(0, 0, -7, false);
    GetIdForString("__TIMESTAMP__");
    InstallDefine(0, 0, -9, false);
    GetIdForString("__VA_ARGS__");
    InstallDefine(0, 0, -0x17, false);
    Id_Line = GetIdForString("__FUNCTION__");
    InstallDefine(0, 0, -0xe, false);
    Id_Funcdname = GetIdForString("__FUNCDNAME__");
    InstallDefine(0, 0, -0xf, false);
    Id_Funcsig = GetIdForString("__FUNCSIG__");
    InstallDefine(0, 0, -0x10, false);
    Id_Fstrexp = GetIdForString("__FSTREXP");
    InstallDefine(0, 0, -0x11, false);
    Id_Lprefix = GetIdForString("__LPREFIX");
    InstallDefine(0, 0, -0x12, false);
    Id_Aprefix = GetIdForString("__APREFIX");
    InstallDefine(0, 0, -0x13, false);
    if (!PchC.m_f04) {
        GetIdForString("__STDC__");
        InstallDefine(0, 0, -8, false);
    }
    GetIdForString("__COUNTER__");
    InstallDefine(0, 0, -0x15, false);
    for (unsigned short i = 0; l != 0 && i < l->m_count; i++)
        CommandDef((char const*)l->m_items[i]);
    int fd = OpenFile((unsigned char*)Input_file, (pExtBufInfo != 0) * 2 + 1, true, false, false);
    if (fd > -1 && fGenPersistPch) {
        struct _stat64i32 st;
        _fstat64i32(fd, &st);
        PchWriteDirString((PchDirKind_t)8, (long)st.st_mtime, (unsigned char*)Input_file);
    }
}

// @ 0x10a08a00
// regs: arg in eax. A -D argument: NAME or NAME=VALUE (the value's trailing blanks are dropped).
void __fastcall CommandDef(char const* arg)
{
    unsigned char* out = pMacroExpBase;
    char const* p = arg;
    char c = *p;
    while (c != 0) {
        if (c == '=')
            break;
        c = *++p;
    }
    if (*p == '=') {
        unsigned char* v = (unsigned char*)p + 1;
        size_t n = (char const*)v - arg;
        char* name = (char*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((n + 3) & ~3u);
        memcpy(name, arg, n);
        name[n - 1] = 0;
        unsigned char* lastNonBlank = 0;
        c = *v;
        while (*v != 0) {
            *out++ = *v;
            if (!isspace(*v) || (signed char)*v < 0)
                lastNonBlank = 0;
            else if (lastNonBlank == 0)
                lastNonBlank = out;
            v++;
        }
        if (lastNonBlank != 0)
            out = lastNonBlank;
        GetIdForString(name);
    } else {
        *pMacroExpBase = '1';
        out++;
        GetIdForString(arg);
    }
    unsigned char* base = pMacroExpBase;
    if (out != base) {
        *out = 0;
        out[1] = 'D';
        InstallDefine(base, (int)(out + 1 - base) + 1, 0, false);
        return;
    }
    InstallDefine(0, 0, 0, false);
}

// @ 0x10a08ae0
// Output a message of cb bytes (including the terminator) to f through the diagnostic path; long messages go
// through a heap copy that is freed even if the output faults.
void __fastcall WriteMessageWorker(char const* msg, unsigned int cb, FILE* f)
{
    if (cb < 0x2000) {
        memcpy(g_ioBuf, msg, cb);
        g_ioBuf[cb] = 0;
        ReallyOutputDiagnosticString(g_ioBuf, cb + 1, f);
        return;
    }
    char* p = (char*)malloc(cb + 1);
    if (p == 0)
        fatal(FATAL_NOMEM);
    __try {
        memcpy(p, msg, cb);
        p[cb] = 0;
        ReallyOutputDiagnosticString(p, cb + 1, f);
    } __finally {
        if (p != 0)
            free(p);
    }
}

// @ 0x10a08bd0
void __fastcall WriteMessage(char const* msg, FILE* f)
{
    WriteMessageWorker(msg, strlen(msg) + 1, f);
}

// @ 0x10a08c00
void __fastcall fe_fputc(int ch, FILE* f)
{
    char b[2];
    b[0] = (char)ch;
    b[1] = 0;
    WriteMessageWorker(b, 2, f);
}

// @ 0x10a08c30
// After a position-map rebuild: point every open file's record at its (new) Filename.
void __fastcall FixFileNamePointers()
{
    s_filelist* f = FT;
    for (int d = Fdepth; d > -1; d--) {
        f->m_file = LookupPos(*(unsigned long*)&tokenInputStack)->m_file;
        f = f->m_next;
    }
}

// @ 0x10a08c90
// regs: buf in eax, cb in ecx. Read up to cb bytes of the current source; a read error is fatal.
int __fastcall FtopRead(void* buf, unsigned int cb)
{
    s_filelist* f = FT;
    int n;
    if (f->m_fd == -5) {
        MemFile_t* m = f->m_mem;
        n = m->m_left;
        if ((int)cb <= m->m_left)
            n = cb;
        memcpy(buf, m->m_cur, n);
        m->m_cur += n;
        m->m_left -= n;
    } else if (f->m_fd == -2) {
        n = mfread(buf, (void*)-2, cb);
    } else {
        n = _read(curFileNo, buf, cb);
        f = FT;
    }
    if (n == -1) {
        char* name = (char*)f->m_file->m_name->m_text;
        bool fInclude = Fdepth != 0;
        if (ExecutionState != 7 && ExecutionState != 6) {
            if (name == 0)
                name = "";
            fatal_varargs(FATAL_READ, fInclude * 2 + 0x155, name, 'e', *_errno());
        }
    }
    return n;
}

// @ 0x10a08d40
// cb bytes of the file's next block are in m_bufBase: convert them to UTF-8 in m_buf and return the UTF-8 size.
// Encodings: 3 the ANSI code page (guessed), 4/6 UTF-16 little endian, 5/7 big endian (byte-swapped first).
int __fastcall Ftop_ConvertBlockToUTF8(int cb)
{
    s_filelist* f = FT;
    switch (f->m_enc) {
    case ENC_GUESS: {
        if (cb <= 0) {
            f->m_buf[0] = 0;
            return 0;
        }
        unsigned char* end = f->m_bufBase + cb;
        unsigned char* hi = end;                     // first byte with the high bit set
        static CPINFO cpi;
        static BOOL cpOk;
        static bool cpInit;
        if (!cpInit) {
            cpInit = true;
            cpOk = GetCPInfo(GetACP(), &cpi);
            f = FT;
        }
        if (cpi.MaxCharSize == 1) {
            hi = f->m_bufBase;
            while (hi != end && !(*hi & 0x80))
                hi++;
        } else if (cpi.MaxCharSize == 2) {
            unsigned char* p = end - 1;
            while (p >= f->m_bufBase && _ismbblead(*p)) {
                p--;
                f = FT;
            }
            bool oddLead = ((end - p - 1) & 1) != 0;
            end--;
            if (p == end) {
                unsigned char* q = f->m_bufBase;
                unsigned char* e2 = q + cb;
                hi = e2;
                for (; q < e2; q++) {
                    if (*q & 0x80) {
                        hi = q;
                        break;
                    }
                }
            } else {
                hi = f->m_bufBase;
                if (oddLead) {                       // a double-byte character is split at the block's end
                    int n = FtopRead(hi + cb, 1);
                    f = FT;
                    f->m_cbRead += n;
                    f->m_cb += n;
                    cb += n;
                    HashBlock(f, f->m_bufBase + cb, 1);
                    f = FT;
                    hi = f->m_bufBase;
                }
            }
            end = f->m_bufBase + cb;
        }
        int prefix = (int)(hi - f->m_bufBase);
        if (hi == end) {
            f->m_buf[prefix] = 0;
            return prefix;
        }
        int nw = MultiByteToWideChar(0, MB_ERR_INVALID_CHARS, (char const*)hi, cb - prefix, (wchar_t*)szUTF16Buff, 0x7001);
        if (nw == 0) {
            GetLastError();
            warning(1, (WarningNumber)0x333, GetACP());
            nw = MultiByteToWideChar(0, 0, (char const*)hi, cb - prefix, (wchar_t*)szUTF16Buff, 0x7001);
        }
        f = FT;
        int n = UnicodeToUTF8Cch(szUTF16Buff, nw, (char*)f->m_buf + prefix, 0xe000);
        prefix += n;
        FT->m_buf[prefix] = 0;
        return prefix;
    }
    case ENC_UTF16BE_NOBOM:
    case ENC_UTF16BE:
        if (cb > 0) {
            unsigned char* p = f->m_bufBase;
            for (int i = cb; i != 0; i--) {          // byte-swap each word
                unsigned char t = p[0];
                p[0] = p[1];
                p[1] = t;
                p += 2;
            }
        }
        // fall through
    default: {
        unsigned short last = ((unsigned short*)f->m_bufBase)[cb / 2 - 1];
        if ((unsigned short)(last + 0x2800) <= 0x3ff) {   // a high surrogate ends the block: read its partner
            int n = FtopRead(f->m_bufBase + cb, 2);
            f = FT;
            if (f->m_enc == ENC_UTF16BE_NOBOM || f->m_enc == ENC_UTF16BE) {
                unsigned char* q = f->m_bufBase + cb;
                unsigned char t = q[0];
                q[0] = q[1];
                q[1] = t;
            }
            f->m_cbRead += n;
            f->m_cb += n;
            cb += n;
            HashBlock(f, f->m_bufBase + cb, 2);
            f = FT;
        }
        int n = UnicodeToUTF8Cch((unsigned short const*)f->m_bufBase, cb / 2, (char*)f->m_buf, 0xe000);
        FT->m_buf[n] = 0;
        Current_char = FT->m_buf;
        return n;
    }
    }
}

// @ 0x10a09070
// regs: out buffer in param_3 (stack), name in ebx. Full path of a UTF-8 name, upper-cased by the OS rules.
char* __fastcall FullPath(char* dst, char const* name, unsigned int cbDst)
{
    wchar_t full[0x106];
    size_t cb = strlen(name) + 1;
    wchar_t* w = (wchar_t*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((cb * 2 + 3) & ~3u);
    UTF8ToUnicodeCch((unsigned char const*)name, (int)cb, w, (int)cb);
    if (_wfullpath(full, w, 0x103) == 0) {
        if (wcslen(w) > 0x103)
            fatal_varargs((FatalNumber)0x51);
    } else {
        if (wcschr(full, L'~') != 0)
            GetLongPathNameW(full, full, 0x103);
        DWORD v = GetVersion();
        LCID loc;
        if ((v & 0xff) < 6 && ((v & 0xff) != 5 || (char)(v >> 8) == 0))
            loc = 0x409;
        else
            loc = 0x7f;
        LCMapStringW(loc, 0x100, full, -1, full, 0x104);
        if (strncpy_s(dst, 0x30a, WToUTF8((unsigned short*)full, LIFE_3), (size_t)-1) == 0x50)
            fatal_varargs((FatalNumber)0x51, WToUTF8((unsigned short*)full, LIFE_3));
    }
    return dst;
}

// @ 0x10a091d0
template<class T> bool __fastcall FListIterNext(s_listIter<T>* it)
{
    s_list<T>* l = it->m_list;
    if (l != 0 && it->m_idx < l->m_count) {
        T v = l->m_items[it->m_idx];
        it->m_idx++;
        it->m_cur = v;
        return true;
    }
    return false;
}
template bool __fastcall FListIterNext<void*>(s_listIter<void*>*);

// @ 0x10a09200
// regs: src in stack. UTF-16 to UTF-8 on the given lifetime's heap.
char* __fastcall WToUTF8(unsigned short const* src, lifetime_e life)
{
    int cch = (int)wcslen((wchar_t const*)src) + 1;
    unsigned int cb = cch * 4;
    char* dst = (char*)HeapManager::ActiveHeaps[life].AllocEven(cb);
    UnicodeToUTF8Cch(src, cch, dst, cb);
    return dst;
}

// @ 0x10a09260
void* __cdecl operator new[](unsigned int cb)
{
    void* p = malloc(cb);
    if (p == 0)
        fatal(FATAL_NOMEM);
    return p;
}

// @ 0x10a09280
Filename* TokenStreamStack::getCurrentFileNameSym() const
{
    PositionMapItem_t* it = LookupPos(m_pos.m_key);
    return it->m_file;
}

// @ 0x10a092b0
unsigned char* Filename::OriginalName() const
{
    NameRec* n = m_canon;
    if (n == 0 || ForceCanonNames)
        n = m_name;
    return n->m_text;
}

// @ 0x10a092d0
// Make `p` the current position: a new key mapping to the same line and file.
void PositionGenerator_t::setAbsolutePosition(Position const& p)
{
    unsigned long key = p.m_key;
    PositionMapItem_t* it = LookupPos(key);
    unsigned long second = it->m_second;
    unsigned long first = it->m_first;
    Filename* file = it->m_file;
    if (m_state.m_top != 0 && *(bool*)m_state.m_top) {
        m_cur++;
        unsigned long k = m_cur;
        PositionMapItem_t* n = m_map.AllocItem();
        n->m_first = k;
        n->m_second = (second - first) + key;
        n->m_file = file;
    }
}

// @ 0x10a09320
void BrowserStatus::CompilerEnable()
{
    if (--m_nDisabled == 0) {
        pSbr = m_saved;
        m_fEnabled = SourceBrowserNam != 0;
    }
}

// @ 0x10a09340
long TokenStreamStack::getCurrentLineNumber() const
{
    return LineOf(m_pos.m_key);
}

// @ 0x10a09380
// regs: src in ebx. UTF-8 to UTF-16 on the given lifetime's heap.
unsigned short* __fastcall UTF8ToW(char const* src, lifetime_e life)
{
    size_t cb = strlen(src) + 1;
    unsigned short* dst = (unsigned short*)HeapManager::ActiveHeaps[life].AllocEven((cb * 2 + 3) & ~3u);
    UTF8ToUnicodeCch((unsigned char const*)src, (int)cb, (wchar_t*)dst, (int)cb);
    return dst;
}

// Exception filter of Position::getFileName: delay-load failures are recorded for the diagnostic path.
static int __fastcall GetFileNameFilter(EXCEPTION_POINTERS* ep)
{
    extern int g_dliKind; extern int g_dliRet; extern char* g_dliName; extern char* g_dliName2;
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code == 0x80000003 || code == 0xc00000fd)
        return EXCEPTION_CONTINUE_SEARCH;
    if (CScratchBuffer::CheckException(ep))
        return EXCEPTION_CONTINUE_EXECUTION;
    if (code == 0xc06d007e || code == 0xc06d007f) {
        struct DelayInfo { int cb; int pidd; int ppfn; char const* szDll; char const* szProc; } *di =
            (DelayInfo*)ep->ExceptionRecord->ExceptionInformation[0];
        g_dliName = pstrdup((char*)di->szDll, LIFE_0);
        if (code == 0xc06d007e) {
            g_dliKind = 1;
            return EXCEPTION_EXECUTE_HANDLER;
        }
        if (di->ppfn != 0) {
            g_dliKind = 2;
            g_dliName2 = pstrdup((char*)di->szProc, LIFE_0);
        } else {
            g_dliKind = 3;
            g_dliRet = (int)di->szProc;
        }
        return EXCEPTION_EXECUTE_HANDLER;
    }
    if (code == 0xe0005031 || BdFlg || DontTrapExceptions)
        return EXCEPTION_CONTINUE_SEARCH;
    return EXCEPTION_EXECUTE_HANDLER;
}

// @ 0x10a093d0
// The name of the file a position is in, or "<Unknown>" (message 0x133) when it has none; guarded by an SEH filter.
unsigned char* Position::getFileName() const
{
    PositionMapItem_t* it = LookupPos(m_key);
    char* name;
    __try {
        name = __NMSG_TEXT(0x133);
        if (*name == 0)
            name = "<Unknown>";
        if (it != 0 && it->m_file != 0)
            name = (char*)it->m_file->m_name->m_text;
    } __except (GetFileNameFilter(GetExceptionInformation())) {
        name = "<Unknown>";
    }
    return (unsigned char*)name;
}

// @ 0x10a095b0
// regs: this in esi. Turn the source browser off (nesting).
void BrowserStatus::CompilerDisable()
{
    SBR* cur = pSbr;
    if (m_nDisabled == 0) {
        m_saved = pSbr;
        cur = SBR::pSbrDisabled;
        m_fEnabled = false;
        if (SBR::pSbrDisabled == 0) {
            cur = new SBRDisabled;
            SBR::pSbrDisabled = (SBRDisabled*)cur;
        }
    }
    pSbr = cur;
    m_nDisabled++;
}

// @ 0x10a09600
long Position::getLineNumber() const
{
    return LineOf(m_key);
}

// @ 0x10a09630
Filename* Position::getFileNameSym() const
{
    return LookupPos(m_key)->m_file;
}

// @ 0x10a09660
void TokenStreamStack::setCurrentLineNumber(long line)
{
    PositionMapItem_t* it = LookupPos(m_pos.m_key);
    Filename* file = it->m_file;
    if (PositionGenerator_t::m_state.m_top != 0) {
        if (*(bool*)PositionGenerator_t::m_state.m_top) {
            g_PosGen.m_cur++;
            unsigned long k = g_PosGen.m_cur;
            PositionMapItem_t* n = g_PosGen.m_map.AllocItem();
            n->m_first = k;
            n->m_second = line;
            n->m_file = file;
            m_pos.m_key = g_PosGen.m_cur;
            return;
        }
    }
    m_pos.m_key = g_PosGen.m_cur;
}
