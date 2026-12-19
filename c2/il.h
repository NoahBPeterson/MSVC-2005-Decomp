// c2.dll (cl 14.00.50727.762, VS2005 SP1) intermediate language: one merged set of declarations.
// Spec: docs/c2/il.md (overview), with detail and evidence in docs/c2/il_{pipeline,sym,tuple,fg}.md.
// This header replaces il_pipeline.h, il_sym.h, il_tuple.h and il_fg.h for anything that needs more than one
// family; those files are kept unchanged as the per-family records. Modules include src/c2/c2.h, which
// includes this file plus the per-subsystem prototype headers (tuple.h, opt.h, regalloc.h).
//
// Conventions
//   * Offsets are byte offsets on x86 (4-byte pointers). Every struct whose allocation size was read in the
//     code has a size assert (chk_X); selected field offsets have offset asserts (IL_AT) at the end.
//   * [C] CONFIRMED (read in code at the cited VA, or shown by a test compile); [I] INFERRED.
//   * Fields named fNN / padNN / rest are present (accessed or inside the allocation) but not understood.
//   * VAs are c2.dll addresses (image base 0x10b00000; .rdata 0x10cd8000, .data 0x10d06000).
//
// Conflicts between the four per-family headers and how they were resolved (all re-read in this merge):
//   1. Label symbol type. il_tuple called the label's symbol "SYM"; it is a front-end SSR of class 3.
//      newlabel 0x10bbe280 allocates ssr_sizeof(3) = 0x48 bytes, sets +0x30 = 3 and +0x3f = label number, and
//      TupMakeLabel 0x10bf4bb0 stores it at label+0x24 and writes the tuple back to ssr+0x33. [C]
//      TupAddToBranchList 0x10bf2c80 bumps the dword ssr+0x3b (reference count). [C] So SYM +0x30/+0x33/+0x3b
//      are NOT label fields; SYM+0x30 stays the hash-var link of il_sym. -> SSR_LABEL below.
//   2. Branch-target leaf. TK_CODEADDR +0x18 is that same SSR: TupMakeBranch 0x10bf489b copies label+0x24 into
//      the leaf's +0x18 [C]; MdPrintOperand prints OFFSET when ->+0x30 == 4 (SSR class 4, function) [C].
//      TK_SYM +0x18 is a back-end SYM: the OPLOCAL printer reads sym+8 (base) and +0x24 (offset) at
//      0x10c50c6e [C].
//   3. Block range. il_tuple's summary said BLOCK+0x20 is the block's last tuple; il_fg said the next block's
//      BLOCK tuple. FgMoveBlock 0x10b282a3 sets blk->end = next->first [C], and TupSetInstrBlock 0x10bf7330
//      walks first .. end inclusive, but end is a TK_BLOCK (not an instruction) so it is unaffected [C].
//      Result: the block is [first, end), il_fg is right.
//   4. Function SSR size. ssr_sizeof 0x10bbd450 is indexed by the IL record kind, not by SSR.cls: a function
//      definition is record 0xe (0xc4 bytes) and is stored with cls 4; a declaration is record 4 (0x50 bytes).
//      Decoded table (this merge): 1/0xb/0x1a 0x63, 2/7 0x6f, 3 0x48, 4 0x50, 5 0x43, 8 0x6d, 9 0x60, 0xd 0,
//      0xe 0xc4, 0x10 0x54, 0x13 0, 0x21 0x37, others fatal. [C] The pipeline's SSR+0x50..0xc0 fields therefore
//      live in SSR_FUNC.
//   5. FUNC fields. il_pipeline left +0x10/+0x2c/+0x50..+0x64 unnamed; il_fg/il_sym/il_tuple use them:
//      +0x10 Lp loop tree (LpBuildLoopGraph), +0x2c region list (RgnMakeRegion), +0x50/+0x51 signed frame
//      biases (SymSetOffsets 0x10beff61/0x10beff66, called with esi = FUNC from EncEmitFunc 0x10b238d3 [C]),
//      +0x60/+0x64 frame-pointer register SYM for params / locals (MdPrintOperand 0x10c50c40..0x10c50c50 [C]).
//   6. Names. il_tuple's "struct BB" is il_fg's BLOCK; il_fg's "struct BV" is bitvect.h's FBV (same layout:
//      bits pointer + 8-bit kind + 24-bit nbits). The type word macros were defined twice (identical).
//   7. FUNC+0x0c: il_pipeline "loop list walked by GoptOptimizeLoop" and il_fg "Lg loop tree root
//      (LgFindLoops)" are the same field; typed LOOP*. [C] for LgFindLoops writing it, [I] that GlobalOptimize
//      walks the same tree (it walks FUNC+0x0c, per il_pipeline 5.4).
//
// Merged from the first three module decompilations (tuple.obj, color.obj, globlopt.obj; 2026-12):
//   8. Phase-dependent fields are anonymous unions: the same bytes mean different things in different passes
//      (SYM 0x34..0x5f, BLOCK 0x24..0x5c, LEAFHDR+0x10, LOOP+0x0c). Each member says which pass uses it.
//   9. LOOP+0x0c: il_fg's nrf_header (LgFindLoops, irreducible loops) and globlopt's prePad
//      (LgMakeLandingPad1 0x10b87c01 writes the block before the landing pad) are both written [C]: union.
//  10. INSTRHDR+0x24 on assignments/assertions is the hash var the value was entered as (HshEnterAssign;
//      globlopt reads it as a SYM*), not a BLOCK*: added x24.hashVar. [C]
//  11. _Nerrors is 0x10d0d2f0 (ICE sites `add dword ptr [0x10d0d2f0],1`, _CallMain returns it at 0x10c058ac) [C];
//      the 0x10d188b4 this header gave earlier was wrong. _LineOffset is a dword (EncEmit stores, color writes it
//      with mov dword) [C].
//  12. TupKindSize is const (.rdata; LTCG folds its entries into inlined TupAlloc calls). [C]
#ifndef C2_IL_H
#define C2_IL_H
#ifdef __cplusplus
extern "C" {
#endif

#include "bitvect.h"   // FBV (fixed bit vector), SBV (sparse bit vector), SBVNODE

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;
typedef signed char    s8;
typedef __int64        i64;

#define IL_CHK(name, cond) typedef char chk_##name[(cond) ? 1 : -1]

struct TUPLE; struct SYM; struct SSR; struct SSR_LABEL; struct SSR_FUNC; struct BLOCK; struct REGION;
struct FGRAPH; struct LOOP; struct LPLOOP; struct CGNODE; struct MODULE; struct FUNC; struct RGNLIST;
struct HSH; struct HSHKILL; struct GOPTLIST; struct PASNODE; struct COMPONENT; struct LOOPEXIT; struct GLOBLIST;

/* ============================================================================================================
 * PART 1. DRIVER: IL streams, MODULE, switches, call graph                         (detail: il_pipeline.md)
 * ========================================================================================================== */

/* ILMAP: one IL stream of one module ("<_Basename><suffix>" mapped by ilmap_open 0x10b03950, a .cil$<c>
 * section under LTCG, or a PDB stream when MODULE.flags444 bit0). [C] ilmap_open, IlOpen 0x10c07f80,
 * IlClose 0x10c08010, ModGetILMap 0x10ba5510, ModRepointILPtrs 0x10ba5470. */
typedef struct ILMAP {
    u8*  cur;               // 0x00 read cursor; _PIlPtr 0x10d1886c points at an ILMAP, readers do *(*_PIlPtr)++ [C]
    u8*  base;              // 0x04 stream start; RdrReadProc sets cur = base + SSR_FUNC.exOff / .syOff [C]
    u32  aux;               // 0x08 FMapFile mapping (IlClose unmaps when != 0), or byte count (GetMoreIL, LTCG) [C]
} ILMAP;
IL_CHK(ILMAP, sizeof(ILMAP) == 12);

enum ILKIND {               // index into MODULE.il[] and the ModGetILMap kind (ecx) [C]
    IL_GL = 0,              // 'g' globals/types + header (read_gloil_header 0x10bbbd60, read_globsym 0x10c05e70) [C]
    IL_SY = 1,              // 's' per-function local symbols; cursor = base + SSR_FUNC.syOff (getsym) [C]
    IL_EX = 2,              // 'e' per-function expression IL; cursor = base + SSR_FUNC.exOff (RdrGetTuples) [C]
    IL_IN = 3,              // 'i' initializers (MainContReal, read_initil) [C]
    IL_DB = 4, IL_MD = 5, IL_F = 6,   // 'd' debug [I], 'm' metadata [I], 'f' [I]
    IL_P  = 7               // 'p' exists only as an LTCG section kind; MODULE has 7 ILMAPs (0..6) [C]
};

/* MODULE: one input object/IL set. getmem(4, 0x458) in ModNew 0x10ba55f0; the command line fills the template
 * _MainMod 0x10d123b8 (memset in MscProcessSwitches 0x10b97df0). List _ModListHead 0x10d195c8, current
 * _Module 0x10d195cc. [C] */
typedef struct MODULE {
    struct MODULE* next;    // 0x000 [C]
    u16*  name;             // 0x004 source name (-f) -> _Modulename 0x10d0d704 [C]
    u16*  objName;          // 0x008 -Fo [C]
    void* symtab;           // 0x00c getmem(4,0x1000) for LTCG-created modules [C]
    char  f010[0x24 - 0x10];
    void* initList;         // 0x024 non-zero -> SsrOrderInitializer 0x10bc0f50 [C]
    char  f028[0x240 - 0x28];
    void* ltcgILBase;       // 0x240 base the ILMAP pointers are relative to (ModRepointILPtrs) [C]
    int   ltcgFileId;       // 0x244 -1 after ModNew; 24-bit id compared in ModGetILMap [C]
    void* ltcgFile;         // 0x248 LTCG file descriptor (+0xc mapped, +0x14 id) [C]
    void* ltcgObj;          // 0x24c LTCG obj record: +0x0c+k*4 base, +0x4c+k*4 size, +0xac+k*4 [C]
    ILMAP il[7];            // 0x250 indexed by ILKIND (0x250..0x2a3) [C]
    void* pch;              // 0x2a4 non-zero -> ModCheckPchTimestamp [C]
    char  f2a8[0x2b8 - 0x2a8];
    u16*  listingName;      // 0x2b8 -Fa / derived listing name; _wremove'd at start (MainContReal) [C]
    char  f2bc[0x2dc - 0x2bc];
    void* metaView;         // 0x2dc mapped image of a metadata module (MainEnd) [C]
    char  f2e0[0x318 - 0x2e0];
    u32   diag[3];          // 0x318 copied from 0x10d126d0..d8 [C]
    char  f324[0x414 - 0x324];
    int   glByte;           // 0x414 byte read from the gl header after P2_Start_Key [C]
    int   inlineLevel;      // 0x418 -Ob# (default -1; 2 under PGO); getsym jump table 0x10bbad20 [C]
    int   optGlobal;        // 0x41c -Og on the c2 command line (cl passes it for /O1 /O2 /Ox /Og) [C];
                            //       single reader at decompile 10be0000.c:7724 not analysed
    u16   cpuLevel;         // 0x420 -G3..-G8 (default 7) [C value, I meaning]
    char  f422[0x444 - 0x422];
    u32   flags444;         // 0x444 bit0 IL from PDB, bit1 main module, bit2 metadata/CIL module, bit3 !-clrsafe,
                            //       bit4 LTCG-created [C]
    int   extNameLen;       // 0x448 -H# [C]
    u32   flags44c;         // 0x44c MODFLAG_* [C]
    int   arch;             // 0x450 /arch: 2 SSE, 3 SSE2 [C]
    u32   flags454;         // 0x454 MODFLAG2_* [C]
} MODULE;
IL_CHK(MODULE, sizeof(MODULE) == 0x458);

/* MODULE.flags44c, packed in MscProcessSwitches 0x10b97df0 [C] */
#define MODFLAG_LIST_ANY    0x00000001u
#define MODFLAG_LIST        0x00000002u // -FA# / -Fa#
#define MODFLAG_LIST_CODE   0x00000004u // -FA 'c'
#define MODFLAG_LIST_B      0x00000008u // -FA 'b'
#define MODFLAG_LIST_SRC    0x00000010u // -FA 's'
#define MODFLAG_FAF         0x00000020u // -FAf/-FAF: Block(n) In() Out() lines in the listing (il_fg rule 3)
#define MODFLAG_LIST_U      0x00000040u
#define MODFLAG_LIST_ON     0x00000080u
#define MODFLAG_WLEVEL      0x00000700u // -W0..-W4
#define MODFLAG_WALL        0x00000800u
#define MODFLAG_WX          0x00001000u
#define MODFLAG_ZI          0x00002000u // -Zi (RdrReadProc allocates FUNC.lineInfo)
#define MODFLAG_Z7          0x00004000u
#define MODFLAG_EHS         0x00008000u // -EHs -> FUNCF_EHS
#define MODFLAG_GY          0x00010000u // -Gy (_CodeInComdat) -> SSR.flags bit 0x20
#define MODFLAG_GS          0x00020000u
#define MODFLAG_DEFLIB      0x00040000u // !-Zl
#define MODFLAG_PROBES      0x00380000u // -Gh | -GH | -callcap
#define MODFLAG_CBSTRING    0x00400000u
#define MODFLAG_NEWDEBUG    0x00800000u // !_ForceVC6Debug
#define MODFLAG_QIFIST      0x02000000u
#define MODFLAG_QIFTOL      0x04000000u
#define MODFLAG_MAPX87      0x08000000u
#define MODFLAG_PSC         0x10000000u
/* MODULE.flags454 [C] */
#define MODFLAG2_WMTEMU     0x001u
#define MODFLAG2_QIF        0x002u
#define MODFLAG2_HOTPATCH   0x004u
#define MODFLAG2_NOLUR      0x008u
#define MODFLAG2_B4         0x010u // from 0x10d0d158, default 1, no switch sets it
#define MODFLAG2_DIVREM64   0x020u
#define MODFLAG2_CLRPURE    0x040u
#define MODFLAG2_GIL        0x080u
#define MODFLAG2_YC         0x100u
#define MODFLAG2_NOLOCK     0x200u

/* Switch table _p2tab 0x10ceda08, scanned by crack_cmd 0x10b02ab0. cl turns /d2<x> into -<x>; an unmatched
 * option reaches the final "*" entry (ret 6) and gives C1007. [C] All 140 entries: il_pipeline.md 7.2. */
typedef struct P2SWITCH {
    const u16* pattern;     // 0x00 wide; '#' = argument [C]
    void* target;           // 0x04 variable, or sub-table for SWK_ENUM / SWK_CHARS [C]
    u8    ret;              // 0x08 crack_cmd return (1 normal, 6 unknown) [C]
    u8    kind;             // 0x09 SWK_* (substr 0x10b02c70) [C]
    u8    pad[2];
} P2SWITCH;
IL_CHK(P2SWITCH, sizeof(P2SWITCH) == 12);
enum SWKIND { SWK_SET1 = 0x01, SWK_SET0 = 0x05, SWK_ENUM = 0x08, SWK_STR = 0x22, SWK_CHARS = 0x23,
              SWK_NUM = 0x24, SWK_LIST = 0x26, SWK_STR1 = 0x27 };          // [C] substr 0x10b02c70
typedef struct P2ENUM { const u16* str; int kind; int* var; int value; } P2ENUM;   // 16 [C]
typedef struct P2CHAR { int ch; int kind; int* var; } P2CHAR;                      // 12 [C]
IL_CHK(P2ENUM, sizeof(P2ENUM) == 16);
IL_CHK(P2CHAR, sizeof(P2CHAR) == 12);

/* CGNODE: call-graph node for each function SSR with SSR_FUNC.flags50 & 0x1000 (c1 wrote a callee list, which
 * it does under -Og). getmem(4, 0xb7) / free list 0x10d0ef24 in CgAddNode 0x10b05260; list _CGnodes 0x10d0ef2c;
 * SSR_FUNC.cg points back. Packed. [C] */
#pragma pack(push, 1)
typedef struct CGNODE {
    struct CGNODE* next;    // 0x00 _CGnodes chain [C]
    struct SSR_FUNC* entry; // 0x04 [C]
    int   f08;
    void* callees;          // 0x0c CGEDGE list (CgBottomUpOrder, CgMoveCallees) [C]
    void* callers;          // 0x10 CGEDGE list [C]
    struct CGCALL* rawCalls;// 0x14 raw callee records read by readsym 0x10bbaea0 [C]
    void* orderNext;        // 0x18 _EntryOrderList links [C]
    void* orderPrev;        // 0x1c [C]
    int   inlInfo20;        // 0x20 InlCollectInfo [C]
    char  f24[0x50 - 0x24];
    int   wpa[8];           // 0x50 cleared per LTCG function; wpa[4] (0x60) = used-register set written by
                            //      MscRecordInterProcRegInfo 0x10ba2290 [C]
    u16   wpa70;            // 0x70 [C]
    u32   pragstat;         // 0x72 copy of FUNC.pragstat when _NoCodeGenPass [C]
    int   index;            // 0x76 [C]
    int   inlSize;          // 0x7a InlCollectInfo: function size [C]
    char  f7e[0xa8 - 0x7e];
    u16   inlA8, inlAA, inlAC;  // 0xa8 InlCollectInfo [C]
    u8    fae, inlLoop;     // 0xae, 0xaf max-loop-size ratio [C]
    u8    wvmB0, wvmB1, fb2;
    u32   flags;            // 0xb3 0x10 placed (CgBottomUpOrder), 0x20 transient, 0x40 has loops, 0x80, 0x100 calls
                            //      something unknown, 0x400 bottom-up-eligible [C]
} CGNODE;
#pragma pack(pop)
IL_CHK(CGNODE, sizeof(CGNODE) == 0xb7);

typedef struct CGCALL {     // raw callee record (getmem(4, ?) in readsym; size not read, no assert)
    struct CGCALL* next;    // 0x00 [C]
    void* keyOrSym;         // 0x04 front-end key, replaced by the SSR* once resolved [C]
    u16   count;            // 0x08 call count [C]
    u8    flags;            // 0x0a bit0 resolved [C]
    u8    pad;
} CGCALL;

/* ============================================================================================================
 * PART 2. TYPES AND SYMBOLS                                                             (detail: il_sym.md)
 * ========================================================================================================== */

/* TY: 16-bit type word (tuple +0x0a, SYM +0x10). High nibble = class, low 12 bits = size in bytes.
 * [C] p2type 0x10b33670, TyGetIndex 0x10bf7940, TyCompatible 0x10bf7b50, TyBase 0x10ceb298. */
typedef u16 TY;
#define TY_CLASS(t) ((u16)(t) >> 12)
#define TY_SIZE(t)  ((t) & 0xfff)
enum TyClass {
    TYC_NONE = 0x0,         // [C]
    TYC_INT = 0x1,          // 0x1001 char .. 0x1008 __int64 [C]
    TYC_UINT = 0x2,         // [C]
    TYC_PTR = 0x3,          // _TyPtrType = 0x3004 (RdrReadProc; TupMakeCodeAddr/DataAddr leaves) [C]
    TYC_UPTR = 0x4,         // _TyUPtrType = 0x4004 [C]
    TYC_FLOAT = 0x5,        // x87: 0x5004 float, 0x5008 double, 0x500a long double [C]
    TYC_BLOCK = 0x6,        // struct/memory block (0x6000 if >= 4096 bytes) [C]
    TYC_BLOCK7 = 0x7,       // p2type(FE 0xe); TyCompatible treats like 6 [C]
    TYC_VOID = 0x8,         // 0x8000; also the type of REGSET/SYMSET leaves [C]
    TYC_CC = 0x9,           // 0x9000 flags results / assertions [I]
    TYC_A = 0xa, TYC_B = 0xb,   // exist in TyGetIndex; meaning unknown
    TYC_M64 = 0xc, TYC_M128 = 0xd, TYC_M128A = 0xe, TYC_M128B = 0xf   // SIMD [C size, I names]
};

/* SSR: front-end symbol record read from the IL by readsym 0x10bbaea0 (built in a stack buffer, copied by
 * newsym). Packed; size by IL record kind (conflict 4 above). Lives in 0x400-bucket hash tables indexed by
 * key & 0x3ff: _Symtab0 0x10d3db78 (module) and _Symtab 0x10d0dcf8 = FUNC.symtab (function). [C] */
#define SSR_COMMON                                                                                            \
    struct SSR* hashNext;   /* 0x00 bucket chain (symadd 0x10bbd3a0 pushes at head) [C]                    */ \
    char* name;             /* 0x04 [C]                                                                    */ \
    struct MODULE* module;  /* 0x08 _Module at creation; ReadFunction sets _Module = SSR+8 [C]             */ \
    struct SSR* seg;        /* 0x0c segment SSR (class 9); FeSymIsReadOnly reads seg+0x4d/+0x53 [C]        */ \
    struct SYM* sym;        /* 0x10 back-end SYM in the current function (SymMakeUserVar, SymTerm) [C]     */ \
    void* f14;              /* 0x14 [C] list for class 0xe                                                 */ \
    int   offset;           /* 0x18 frame offset (locals/params; SymSetOffsets adds FUNC bias) [C]         */ \
    int   size;             /* 0x1c size in bytes (data) [C]                                               */ \
    u32   flags;            /* 0x20 data: 0x200 has seg key, 0x1000 TLS, 0x2000 c2-created, 0x4000 dyn    */ \
                            /*      init [C]; function: 0x20 -Gy, 0x400 MdmEnsureNotEndInCall, 0x1000      */ \
                            /*      __try (canon_SEH; also skips LpCanonicalizeLoops), 0x2000 not codegen'd*/ \
                            /*      under _NoCodeGenPass, 0x200000 has +0xa0, 0x400000 dynamic initializer */ \
                            /*      (CgBottomUpOrder puts it last) [C]                                     */ \
    u8    f24[4];                                                                                             \
    u32   key;              /* 0x28 front-end key (_Key 0x10d0d08c++ for c2-made ones) [C]                 */ \
    int   feType;           /* 0x2c FE type index [C]                                                      */ \
    u8    cls;              /* 0x30 1 data, 3 label, 4 function, 5 member, 9 segment, 0x21 alias [C]       */ \
    char  subcls;           /* 0x31 data: '&' c2-created; label: 'Z' annotation, 'S' SEH, 'V' C++ EH, 'G', */ \
                            /*      ' ' (newlabel), 'X' (fgopt merge labels, 0x10b20000.c:11569) [C]       */ \
    u8    fl32;             /* 0x32 0x10 c2-created (newsym param_3 == 0, newlabel) [C]                    */

#pragma pack(push, 1)
typedef struct SSR {        // data symbol (record 1/2/0x1a stored as cls 1): 99 bytes
    SSR_COMMON
    u32   aliasKey;         // 0x33 class 0x21: key of the real symbol [C]
    u32   attr;             // 0x37 bits 0-4 FE basetype, 5-8 segclass, 10 dllimport, 14-16 sclass (1 auto,
                            //      3 param), 25-28 alignment log2; bit 14 (0x4000) also = function has a body [C]
    u32   attr2;            // 0x3b bit 4 explicit alignment (data); class 5: parent SSR [C]
    u8    rest[99 - 0x3f];
} SSR;

typedef struct SSR_LABEL {  // code label, cls 3, record 3: 0x48 bytes (newlabel 0x10bbe280) [C]
    SSR_COMMON
    struct TUPLE* tuple;    // 0x33 the TK_LABEL tuple (TupMakeLabel 0x10bf4bc2); cleared by TupFree [C]
    u8    f37[4];
    int   refCount;         // 0x3b branches/cases referring to the label (TupAddToBranchList 0x10bf2ca4) [C]
    u32   number;           // 0x3f label number from _LabelCounter 0x10d0dd00 (1 at startproc) [C]
    u8    rest[0x48 - 0x43];
} SSR_LABEL;

typedef struct SSR_FUNC {   // defined function: record 0xe, stored as cls 4: 0xc4 bytes (readsym) [C]
    SSR_COMMON
    u32   f33;
    u32   attr;             // 0x37 as SSR.attr; |= 0x4000 when the body is read [C]
    u32   attr2;            // 0x3b
    u8    f3f[0x50 - 0x3f];
    u32   flags50;          // 0x50 SSRF_* (keyread() & ~4 in readsym) [C]
    u16   ltcgProgress;     // 0x54 added to the LTCG progress counter 0x10d0d220 in ReadFunction [C]
    u16   f56;              // 0x56 [C read]
    u32   exOff;            // 0x58 offset of the body in the ex stream; _Eentry_list is sorted by it [C]
    u32   syOff;            // 0x5c offset of the locals in the sy stream [C]
    u32   frameSize;        // 0x60 FUNC.frameExtra + align4(_Alloc_local) (dop2_CodegenUpdate) [C]
    u8    f64[0x80 - 0x64];
    struct SSR_FUNC* entryNext;   // 0x80 _Eentry_list 0x10d1885c link [C]
    struct SSR_FUNC** entryPprev; // 0x84 [C]
    struct CGNODE* cg;      // 0x88 call-graph node (CgAddNode) [C]
    u32   ordinal;          // 0x8c running ordinal 0x10d39ae8++ (readsym) [C]
    u8    f90[0xa0 - 0x90];
    u32   fa0;              // 0xa0 loread() when flags & 0x200000 [C]
    u8    fa4[0xc0 - 0xa4];
    void* outlined;         // 0xc0 OtlRetrieveOutlinedProc source when the function was outlined [C]
} SSR_FUNC;
#pragma pack(pop)
IL_CHK(SSR, sizeof(SSR) == 99);
IL_CHK(SSR_LABEL, sizeof(SSR_LABEL) == 0x48);
IL_CHK(SSR_FUNC, sizeof(SSR_FUNC) == 0xc4);
#define SSR_BUCKETS 0x400

/* SSR_FUNC.flags50 bits used by the driver (il_pipeline 2.3). */
#define SSRF_PCH        0x00001u // body from a PCH [C]
#define SSRF_TAKEN      0x00002u // already taken by the dop2 loop [C]
#define SSRF_MUSTCG     0x00020u // must be compiled (c1, ModMarkSymAsReferenced, EncProcessSymbols, ...) [C]
#define SSRF_INLINE     0x00040u // inline candidate; cleared by -Ob0, and by -Ob1 unless 0x2080 [C use, I name]
#define SSRF_INLKW      0x00080u // [I] 'inline'
#define SSRF_EH         0x00100u // has EH (-noehopt turns globopt off); bit 8 -> FUNCF_CXXEH [C]
#define SSRF_CALLEES    0x01000u // c1 wrote a callee list -> CGNODE [C]
#define SSRF_FORCEINL   0x02000u // [I] '__forceinline'
#define SSRF_MUSTALIGN  0x40000u // sets _FHasMustAlign [C]

/* SYM kinds (SYM.kind) [C] _SymExtractOpcode 0x10cec728, _SymAddressOpcode 0x10cec770, SymName 0x10bf0750. */
enum SymKind {
    SK_ILLEGAL = 0,
    SK_REG = 1,             // physical register: only the static _RegSym[] (0x10d09f70); key = register number
    SK_GR = 2,              // "gr<key>:<reg>"; no creator found
    SK_TMP = 3,             // temporary / pseudo-register: "t<key>" (single def) or "tv<key>"
    SK_AUTO = 4,            // user local (SSR sclass 1)
    SK_PARAM = 5,           // parameter (SSR sclass 3 or 5)
    SK_TA = 6,              // "ta<key>"; no creator found
    SK_GLOBAL = 7, SK_GLOBAL8 = 8,   // static/extern data (8: segclass 4)
    SK_SC = 9,              // "sc<offset>"
    SK_FUNC = 10,           // SSR cls 4
    SK_LABEL = 11,          // SSR cls 3
    SK_12 = 12,             // no pool in SymAlloc
    SK_COMPLEX = 13, SK_COMPLEX2 = 14,   // MSIL path
    SK_HASHVAR = 15,        // SymAlloc argument only; stored as SK_TMP
    SK_FREE = 16            // on a free list
};

/* SYM: back-end symbol, 0x60 bytes, 32 per SYMPOOL (SymAlloc 0x10bef1d0). SymNewEquiv copies bytes 0..0x2f. */
typedef struct SYM {
    struct SSR* ssr;        // 0x00 front-end symbol; NULL for temporaries [C]
    u8    kind;             // 0x04 SymKind [C]
    u8    fl5;              // 0x05 0x02 address taken (SymSetAddrTaken 0x10bf0090); 0x20 has a frame home [C]
    u8    fl6;              // 0x06 0x02 visited (SymMarkVisited, GC); 0x08 pointer-typed user var; 0x40 FE
                            //      basetype 0xc (SymCheckEquiv refuses) [C]
    u8    fl7;              // 0x07 0x10 explicit alignment; 0x20 pointer-typed; 0x40 "tb" name; 0x80 read-only [C]
    struct SYM* base;       // 0x08 equivalence-class root (self for a base) [C]
    struct SYM* equivNext;  // 0x0c next member of the base's chain [C]
    TY    ty;               // 0x10 [C]
    u16   f12;
    struct TUPLE* def;      // 0x14 single defining tuple (SymSetSyDef 0x10bf0060); 0 = multi-def ("tv") [C]
    struct HSH* hsh;        // 0x18 hash var: its HSH entry (HshInsertEntry 0x10b5f880) [C]
    u32   key;              // 0x1c id (pool-assigned, kept across free/reuse); SK_REG: register number [C]
    int   size;             // 0x20 bytes (bits for _RegSym) [C]
    int   offset;           // 0x24 offset in the base; frame offset after SymSetOffsets [C]
    union {                 // 0x28
        struct SYM* freeNext;   // SK_FREE [C]
        int   frameOff;         // homed SK_TMP (fl5 & 0x20) [C]
        int   hwReg;            // _RegSym: hardware encoding (eax 0 .. edi 7) [C]
        struct TUPLE* leaf;     // SK_COMPLEX [C]
        struct SYM* cpropNext;  // GoptSingleUseCopyProp: its candidate list (0 = end) [C]
    } u28;
    u8    alignCode;        // 0x2c log2(alignment)+1 [C]
    u8    pad2d[3];
    struct SYM* hshIndirNext;   // 0x30 hash vars of OPBASED: _HshIndirList link; globlopt's SYM work list
                                //      (LoptSymWorkListHead, empty = (SYM*)-1) [C]
    union {                     // 0x34
        u32*  vinfo;            //      register allocator: -> the variable's index (LOOP.varsRef bit; Spillcosts,
                                //      RewriteAsReal 0x10b1794b) [C]
        struct PASNODE* pasList;//      SK_12 in a points-at set: the nested PASNODE list [C]
        struct {
            u16 f34;
            u16 gflags;         // 0x36 global optimizer: bit0 loop-count temp (LoptMakeLoopCountTemp), 0x20
                                //      scalar-replacement candidate; LoptInitFunc clears bits 1,2,5 (and word
                                //      ptr [eax+0x36] at 0x10b39e15) [C]
        };
    };
    union {                     // 0x38
        struct SYM* canon;      //      register allocator: canonical sym of an equivalence made by SubsumeGlobregs [C]
        struct HSHKILL* kills;  //      value numbering: kill-list nodes whose killer is this SYM (HshInsertKill) [C]
        struct BLOCK* canonDefBlk;  //  GoptCanonicalize, SK_TMP: block of its first def (cleared at the end) [C]
        u32   itfNum;           //      interf.obj: the SYM's bit in the setjmp liveness sets and the PointsAtSetBvs
                                //      (0 = none; SetjmpGenAndKill maps itfNum -> SYM) [C 10b7d0ad, 10b7e4c0]
        FBV*  pasBv;            //      interf.obj, SK_12 PAS syms (UnknownGlobMemSym, KnownGlobMemSym): their
                                //      pasList as a bit vector by itfNum (AddSetjmpPointsAtSets) [C]
    };
    union {                     // 0x3c
        struct HSHKILL* killedBy;   //  value numbering: nodes where this SYM is killed [C]
        struct BLOCK* canonUseBlk;  //  GoptCanonicalize, SK_TMP: block of its first use; a def or use in another
                                    //  block sets fl7 bit 0x04 (the temp is not block-local) [C]
    };
    struct GOPTLIST* assignVars;// 0x40 value numbering: hash vars of assignments to this SYM (data = SYM*);
                            //      GoptFindCopyValue 0x10b52792 takes the copy value from one that is available [C]
    SBV*  killVector;       // 0x44 value numbering: hash vars whose value a write to this SYM kills (HshUpdateKillVectors
                            //      ORs into it); GoptKillExpr subtracts it from GoptAvail [C]
    SBV*  killAssigns;      // 0x48 assignments a write kills (GoptKillAssigns 0x10b54510) [C]
    union {                 // 0x4c
        int   killStamp;    //      GoptKillCnt when killVector was last subtracted (GoptKillExpr 0x10b544a0) [C]
        struct GOPTLIST* copyDsts;  // GoptCanonicalize: base syms of temps copied from this one (`d = s`, data =
                                    // d's base; pushed on s's base) [C]
        struct GOPTLIST* cprop;     // GoptSingleUseCpropUse: single-use copy-propagation candidates (data = this
                                    // SYM, +8 the def, +0xc the use; GoptSingleUseCopyProp pops them); in
                                    // GoptReverseCopyProp: the SYMs this one waits for (data = SYM*) [C]
    };
    u8    f50[0x58 - 0x50];
    union {                     // 0x58
        struct GOPTLIST* defs;  //      global optimizer: defining tuples (LoptInitFunc clears) [C]
        struct TUPLE* tmpUse;   //      register allocator, SK_TMP: the instruction reading it (InitialSplitPoints) [C]
    };
    union {                     // 0x5c
        struct GOPTLIST* uses;  //      global optimizer: using tuples [C]
        struct TUPLE* tmpUseLeaf;   //  register allocator: ... and the src leaf [C]
    };
} SYM;
IL_CHK(SYM, sizeof(SYM) == 0x60);

typedef struct SYMPOOL {    // getmem(0, 0xc0c) in SymAllocPool 0x10beef50 [C]
    struct SYMPOOL* next;   // 0x00 creation order [C]
    SYM*  bump;             // 0x04 next never-used slot [C]
    SYM*  end;              // 0x08 &slot[32] [C]
    SYM   slot[32];         // 0x0c keys counter .. counter+31 at creation [C]
} SYMPOOL;
IL_CHK(SYMPOOL, sizeof(SYMPOOL) == 0xc0c);

typedef struct BESYMTAB {   // _BESymTab 0x10d40e4c, getmem(0, 0x4c) per function (SymInit 0x10bef020) [C]
    u32   nextKey;          // 0x00 +32 per pool [C]
    SYMPOOL** keyMap;       // 0x04 SymKeyToSym 0x10bef650: keyMap[key>>5]->slot[key&31] [C]
    SYMPOOL** keyMapUsed;   // 0x08 [C]
    SYMPOOL** keyMapCap;    // 0x0c doubles when full [C]
    SYMPOOL* poolHead;      // 0x10 [C]
    SYMPOOL* poolTail;      // 0x14 [C]
    SYMPOOL* curFrame;      // 0x18 kinds 4,5,13 (initial keys 0..31; key 0 = dummy) [C]
    SYMPOOL* curGlobal;     // 0x1c kinds 7,8 (32..63) [C]
    SYMPOOL* curHash;       // 0x20 kind 15, created on the first hash var [C]
    SYMPOOL* curTmp;        // 0x24 kinds 0,1,2,3,6 (64..95) [C]
    SYMPOOL* curOther;      // 0x28 kinds 9,10,11 (96..127) [C]
    SYM*  freeTmp;          // 0x2c LIFO free lists per class (SymFree 0x10bef44c) [C]
    SYM*  freeFrame;        // 0x30 [C]
    SYM*  freeGlobal;       // 0x34 [C]
    SYM*  freeOther;        // 0x38 [C]
    SYM*  dummy;            // 0x3c reserves key 0 [C]
    SBV*  frameKeys;        // 0x40 keys of kinds 4,5 [C]
    SBV*  globalKeys;       // 0x44 keys of kinds 7,8 [C]
    SBV*  modGlobalKeys;    // 0x48 kinds 7,8 that are not read-only [C]
} BESYMTAB;
IL_CHK(BESYMTAB, sizeof(BESYMTAB) == 0x4c);

typedef struct HSH {        // value-number entry (hash.obj); _HshTable 101 buckets (HshGetKey 0x10b5f9b0) [C]
    struct HSH* next;       // 0x00 [C]
    int   opcode;           // 0x04 [C]
    TY    ty;               // 0x08 [C]
    u16   pad;
    struct TUPLE* srcs;     // 0x0c source list [C]
    SYM*  var;              // 0x10 hash var holding the value [C]
} HSH;
IL_CHK(HSH, sizeof(HSH) == 0x14);

/* ============================================================================================================
 * PART 3. TUPLES                                                                      (detail: il_tuple.md)
 * One allocator (TupAlloc 0x10bf0a00, kind in bl; size TupKindSize[kind] 0x10cec5b8; free lists by byte size
 * TupSizeFreeList 0x10d430c0; TupFree 0x10bf0a60) for instructions, stream markers, operands and list nodes.
 * ========================================================================================================== */
enum TK {                   // byte +0x08; sizes from TupKindSize [C]
    TK_0 = 0,               // 12; never allocated
    TK_REG = 1,             // 32 OPREG                 TupMakeReg 10bf1de0, TupMakeTmpReg 10bf4db0
    TK_SYM = 2,             // 32 OPLOCAL/OPGLOBAL      TupMakeSym 10bf1e70
    TK_DATAADDR = 3,        // 32 address of data sym   TupMakeDataAddr 10bf1e10
    TK_CODEADDR = 4,        // 32 OPEXTERNAL/OPINTERNAL TupMakeCodeAddr 10bf1e40 (branch targets)
    TK_EA = 5,              // 52 address expression    TupMakeEa 10bf1ed0
    TK_INDIR = 6,           // 52 memory reference      TupMakeIndir 10bf1f70
    TK_ICONST = 7,          // 32 OPICONST              TupMakeIntConst 10bf1d00
    TK_8 = 8,               // 28 no constructor found (OPSCONST? I)
    TK_FCONST = 9,          // 36 OPFCONST              TupMakeFloatConst 10bf1db0
    TK_TEXT = 10,           // 28 OPTEXT                RdrGetTuples 10bce2a0
    TK_REGSET = 11,         // 28 OPREGSET              TupMakeRegSet 10bf1d40
    TK_SYMSET = 12,         // 28 OPSYMSET (PAS)        TupMakeSymSet 10bf1d60
    TK_INSTR = 13,          // 48 TupMakeInstr 10bf3540, Unary 10bf3810, Binary 10bf39f0
    TK_MBINSTR = 14,        // 48 TupMakeMbUnary 10bf38c0
    TK_CALL = 15,           // 64 TupMakeCall 10bf43b0
    TK_RETURN = 16,         // 52 TupMakeReturn 10bf4610
    TK_QUESTION = 17,       // 52 TupMakeQuestion 10bf3d00
    TK_BRANCH = 18,         // 60 TupMakeBranch 10bf4850
    TK_INTRINSIC = 19,      // 64 TupMakeIntrinsic 10bf46e0
    TK_SWITCH = 20,         // 64 TupMakeSwitch 10bf4980
    TK_EHINSTR = 21,        // 52 OPSIDEEFFECT/OPEHTRY/OPPUSHSTATE/OPNEWSTATE/OPASSUME/OPPROBE
    TK_TUPLIST = 22,        // 56 TupMakeTupList 10bf4a30
    TK_PRAGMA = 23,         // 40 TupMakePragma 10bf4d20
    TK_ENTRY = 24,          // 44 OPENTRY
    TK_EXIT = 25,           // 36 TupMakeExit 10bf4cf0
    TK_BLOCK = 26,          // 44 TupMakeBlock 10bf4b90 (OPBLOCK); first tuple of every BLOCK
    TK_LABEL = 27,          // 56 TupMakeLabel 10bf4bb0
    TK_SPLITPOINT = 28,     // 44 ColMakeSplitPoint (register allocator)
    TK_BRLIST = 29,         // 24 label reference node   TupAddToBranchList 10bf2c80
    TK_CASE = 30,           // 32 switch case             TupMakeCaseListNext 10bf2350
    TK_CCLIST = 31,         // 16 condition-code setter   TupMakeCondSetterList 10bf2290
    TK_COUNT = 32
};
#define TK_LEAF_MASK   0x1ffe   // kinds 1..12 [C]
#define TK_MEMREF_MASK 0x0060   // kinds 5,6 [C]
#define TK_SYMREF_MASK 0x0006   // kinds 1,2: +0x18 is a SYM* [C]
#define TK_VOLMASK     0x007e   // kinds 1..6 [C]

enum {                      // opcode +0x04: one space; full list in il_tuple.md 7
    OP_MOV = 0x001, OP_POP = 0x00c, OP_PUSH = 0x00d, OP_LEA = 0x012, OP_ADD = 0x02d, OP_SUB = 0x032,
    OP_JCC = 0x1c6, OP_JMP = 0x1c8, OP_CALLX86 = 0x1c9, OP_MACH_LAST = 0x273,
    OPILLEGAL = 0x274, OPICONST = 0x275, OPSCONST, OPFCONST, OPTEXT, OPREG /*0x279*/, OPLOCAL, OPGLOBAL,
    OPBASED /*0x27c*/, OPINDEXED, OPLOCALSCALED, OPSCALED, OPSYMOFF /*0x280*/, OPSYMSEG, OPSEGOFF,
    OPEXTERNAL /*0x283*/, OPINTERNAL, OPLABOFF, OPPCREL, OPFRAMESIZE, OPREGSET /*0x288*/, OPSYMSET,
    OPASSIGN = 0x28d, OPLOAD = 0x28f, OPSTORE, OPCONVERT, OPADD = 0x2a5, OPSUB, OPMUL, OPCMP = 0x2b6,
    OPCALL = 0x2be, OPBRANCH, OPGOTO, OPSWITCH = 0x2c9, OPQUESTION = 0x2cb, OPINTRINSIC, OPTUPLIST,
    OPSIDEEFFECT = 0x2d9, OPPUSHSTATE = 0x2db, OPEHTRY = 0x2df, OPASSUME = 0x2ef, OPPROBE = 0x2f1,
    OPLABEL = 0x2f2, OPBLOCK, OPENTRY, OPEXIT, OPSPLITPOINT, OPUSERLABEL = 0x300, OP_LIMIT_ = 0x314,
    OP_FIRSTWVM = 0x315, OP_LASTWVM = 0x477
};
enum {                      // the other IL opcodes, il_tuple.md 7 (names from TupOpcodeName) [C]
    OPARG = 0x28a, OPOUTARG, OPMGDCONVERT, OPVOLATILEASSIGN = 0x28e, OPNOT = 0x292, OPNEG, OPPAREN /*0x294*/,
    OPENTERLOAD, OPEXITSAVE, OPHASH, OPHARDINTRIN, OPOVCHECK, OPOVCONVERT, OPLEA /*0x29b*/, OPLEA_LAB,
    OPMBARG, OPMBASSIGN /*0x29e*/, OPMBOUTARG, OPMBVOLATILEASSIGN, OPRET /*0x2a1*/, OPPHI, OPRHO, OPINLINEARGS,
    OPMULHI = 0x2a8, OPSHL, OPAND, OPOR, OPXOR, OPDIV, OPREM, OPDIVREM, OPSHR /*0x2b0*/, OPRNGCHECK, OPIVADD,
    OPIVSUB, OPIVMUL, OPIVCONVERT /*0x2b5*/, OPEQ = 0x2b7, OPNE, OPLT, OPGT, OPLE, OPGE /*0x2bc*/, OPSPADJUST,
    OPCATCHRET = 0x2c1, OPFINALLYCALL, OPFINALLYRET, OPSCOPEGOTO, OPSCOPEEXITGOTO, OPONERROR, OPEXITGOTO,
    OPLEAVE /*0x2c8*/, OPSCOPEEXIT = 0x2ca, OPASM = 0x2ce, OPTRY, OPTRYEND, OPFINALLY, OPFINALLYEND, OPEXCEPT,
    OPEXCEPTEND, OPFILTERSTART, OPFILTER, OPFILTEREND, OPKILLREGS /*0x2d8*/, OPSCOPEINDEX = 0x2da,
    OPPOPSTATE = 0x2dc, OPDTORACTION, OPDTOREND, OPCATCH = 0x2e0, OPEHENDTRY, OPEHRET, OPNEWSTATE, OPSETSTATE,
    OPARGPLACE, OPCORTHROW, OPCORRETHROW, OPEHFINALLY, OPEHFINALLYEND, OPCOMOBJECT, OPEHENDCATCH, OPFAULT,
    OPEHFAULT, OPEHFAULTEND /*0x2ee*/, OPASSUMEEXPR = 0x2f0, OPPROLOGEND = 0x2f7, OPEHPROLOGSTART,
    OPEPILOGSTART, OPBLKSTART, OPBLKEND, OPINLINE, OPINTERLOCK, OPALIGNCODE, OPEMPTYBLOCK /*0x2ff*/,
    OPSEGMENT = 0x301, OPSTATEMENT, OPUSERSTATEMENT, OPDEADCATCHRET, OPINLINESTART, OPINLINEEND,
    OPPOGOPROLOGEND, OPREGION /*0x308*/
};

/* IL condition codes (TK_BRANCH: low nibble of +0x0a; TK_QUESTION: +0x30). TupCCEncode 0x10cec6e0, TupCCInverse
 * 0x10cec638, TupCCReverse 0x10ceb0a4, TupCCUnsigned 0x10cead14 [C] */
enum CC { CC_NONE, CC_EQ, CC_NE, CC_LT, CC_GT, CC_LE, CC_GE, CC_ULT, CC_UGT, CC_ULE, CC_UGE,
          CC_S, CC_NS, CC_P, CC_NP, CC_O, CC_NO };

typedef struct TUPHDR {     // all kinds
    struct TUPLE* next;     // 0x00 stream / operand-list / node-list link; free-list link while free [C]
    u32   opcode;           // 0x04 [C]
    u8    kind;             // 0x08 TK_* [C]
    u8    iflags;           // 0x09 bit0 instruction (TupFindNextInstr 10bf5360); bit1 reference ignored by
                            //      FgAddAllArcs; bit3 non-local branch (TupMakeBranch) [C]; others unknown
    TY    type;             // 0x0a type word; TK_BRANCH: low nibble = CC, +0x0b bit0 toggled by
                            //      TupInvertCBranchCondCode 10bf7380 [C]
} TUPHDR;
IL_CHK(TUPHDR, sizeof(TUPHDR) == 0xc);

/* ---- leaves (kinds 1..12) ---- */
typedef struct LEAFHDR {
    TUPHDR h;               // 0x00
    int   f0c;              // 0x0c ?
    union {                 // 0x10
        int   stack_bias;   //      ESP pushes since the frame base (MdmSetOperandStackLevels 10c56170); subtracted
                            //      when printing [esp+N] (MdPrintOperand 10c50c7d) [C]
        u32   globId;       //      register allocator: id of the leaf's GLOBREG while colouring (CreateGenAndKill;
                            //      cleared by CorrectDeadBits) [C]
        struct TUPLE* pair; //      register allocator: a second register leaf (DoFoldDef) [C]
    };
    u8    lflags;           // 0x14 0x0f scale log2 (memrefs); 0x10 attached (attach copies: TupUseLeaf 10bf1cd0);
                            //      0x20 address component; 0x40 volatile / volatile PAS [C]; 0x80 ?
    u8    lflags2;          // 0x15 0x07 segment override; 0x20 memref registers detached [C]; rest ?
    u16   f16;              // 0x16 ?
} LEAFHDR;
IL_CHK(LEAFHDR, sizeof(LEAFHDR) == 0x18);

typedef struct TREG {       // TK_REG, OPREG
    LEAFHDR l;
    SYM*  sym;              // 0x18 pseudo-register / temp SYM [C]
    SYM*  reg;              // 0x1c physical register &_RegSym[n] after allocation; == sym before (TupMakeTmpReg) [C]
} TREG;
IL_CHK(TREG, sizeof(TREG) == 32);

typedef struct TSYM {       // TK_SYM / TK_DATAADDR / TK_CODEADDR (conflict 2 above)
    LEAFHDR l;
    union {
        SYM*  sym;          // 0x18 TK_SYM (and TK_DATAADDR [I]): back-end SYM [C for OPLOCAL]
        SSR*  ssr;          // 0x18 TK_CODEADDR: front-end SSR: a label (cls 3, as SSR_LABEL) for branch targets,
                            //      a function (cls 4) for calls [C]
    } u;
    int   f1c;              // 0x1c ?
} TSYM;
IL_CHK(TSYM, sizeof(TSYM) == 32);

typedef struct TICONST { LEAFHDR l; i64 value; } TICONST;   // 0x18 value (TupFixIval 10bf7210) [C]
IL_CHK(TICONST, sizeof(TICONST) == 32);
#pragma pack(push, 4)
typedef struct TFCONST { LEAFHDR l; u32 value[3]; } TFCONST; // 0x18 10-byte long double + pad [C]
#pragma pack(pop)
IL_CHK(TFCONST, sizeof(TFCONST) == 36);
typedef struct TSET { LEAFHDR l; u32 value; } TSET;         // 0x18 REGSET value / SYMSET PAS index / TEXT ptr [C]
IL_CHK(TSET, sizeof(TSET) == 28);

typedef struct TMEM {       // TK_EA / TK_INDIR: OPBASED..OPPCREL (18 forms printed by MdPrintOperand 10c50890)
    LEAFHDR l;
    union {                 // 0x18 not set by TupMakeEa/TupMakeIndir
        void* f18;
        SYM*  hshVar;       //      INDIR: the hash var naming the memory value (value numbering; globlopt) [C]
    };
    u32   pas;              // 0x1c INDIR: alias (PAS) index [C]
    u8    align;            // 0x20 INDIR: alignment log2 [C]
    u8    pad21[3];
    SYM*  sym;              // 0x24 base symbol (NULL = none) [C]
    int   disp;             // 0x28 displacement [C]
    struct TUPLE* base;     // 0x2c base register leaf, shared with the instruction's src list [C]
    struct TUPLE* index;    // 0x30 index register leaf; scale = 1 << (lflags & 0xf) [C]
} TMEM;
IL_CHK(TMEM, sizeof(TMEM) == 52);

/* ---- instructions (13..22) and stream markers (23..28) ---- */
typedef struct INSTRHDR {
    TUPHDR h;
    int   f0c;              // 0x0c ?
    struct TUPLE* prev;     // 0x10 stream back link [C]
    u16   line;             // 0x14 line offset; line = FUNC.baseLine + line (from _LineOffset 0x10d0d6fc) [C]
    u16   f16;              // 0x16 ?
    struct REGION* region;  // 0x18 region (TupGetRegion 10bf78b0) [C field, I type]
    u16   seqno;            // 0x1c TupNumberTuplesInRange 10bf72f0; low byte reused as encoded length by
                            //      EncSetOffsets 10b24480; on a jmp also the tail-merge "already saved"
                            //      credit (FgDoCommonTailMerge) [C uses, I phase split]. Register allocator: low
                            //      bits are flags; TK_SPLITPOINT: low byte = "set already turned into a list".
                            //      Global optimizer: byte +0x1d is a mark (4 = made by LoptCountedLoop;
                            //      LoptInit clears 7, 8, 10, 11) [C]
    u16   f1e;
    union {                 // 0x20 per kind [C]
        struct BLOCK* bb;   //      TK_BLOCK: the block it starts; TK_LABEL: block containing it (FgBuildBasicBlocks)
        void* operand;      //      TK_EXIT value; TK_PRAGMA operand (OPUSERLABEL: label SSR, I)
        void* probe;        //      OPPROBE: 0x50-byte probe record (TupMakeProbe 10bf4b40)
        void* pogo;         //      branch under PGO: counts (taken +0x20, not taken +0x28; LiPrintInstr 10b89f70)
        void* entryInfo;    //      TK_ENTRY: [0] = the function's symbol (TupGetCallSignature 10bf3ffc)
        SBV*  split;        //      TK_SPLITPOINT
    } x20;
    union {                 // 0x24 [C]
        struct BLOCK* bb;   //      instruction: owning block (TupSetInstrBlock 10bf7330)
        SSR_LABEL* label;   //      TK_LABEL: label symbol (TupMakeLabel); label->tuple points back
        void* formals;      //      TK_ENTRY: formal parameter list
        SYM*  hashVar;      //      OPASSIGN / assertion: hash var the value was entered as (HshEnterAssign,
                            //      HshEnterAssertion); read by globlopt (conflict 10) [C]
        struct GLOBLIST* globs; //  TK_SPLITPOINT after CreateGenAndKill: its globregs (register allocator) [C]
    } x24;
} INSTRHDR;
IL_CHK(INSTRHDR, sizeof(INSTRHDR) == 0x28);

typedef struct TINSTR {     // TK_INSTR / TK_MBINSTR (48)
    INSTRHDR i;
    struct TUPLE* src;      // 0x28 source operands (leaves linked by +0x00); includes memref base/index regs [C]
    struct TUPLE* dst;      // 0x2c destination operands [C]
} TINSTR;
IL_CHK(TINSTR, sizeof(TINSTR) == 48);

typedef struct TCALL {      // TK_CALL (64): src[0] = target, dst = result
    TINSTR x;
    int   f30;
    void* descr;            // 0x34 call descriptor (TupGetCallSignature 10bf3fb0) [C]
    int   f38;
    u16   f3c;
    u8    callflags;        // 0x3e constructor argument (TupMakeCall, TupChangeToCall) [C]; meaning ?
    u8    f3f;
} TCALL;
IL_CHK(TCALL, sizeof(TCALL) == 64);
typedef struct TRETURN { TINSTR x; int f30; } TRETURN;
IL_CHK(TRETURN, sizeof(TRETURN) == 52);
typedef struct TQUESTION { TINSTR x; u8 cc; u8 pad[3]; } TQUESTION;          // 0x30 condition [C]
IL_CHK(TQUESTION, sizeof(TQUESTION) == 52);
typedef struct TBRANCH {    // TK_BRANCH (60): src[0] = TK_CODEADDR target, src[1] = condition operand
    TINSTR x;
    struct TUPLE* ccsetters;// 0x30 TK_CCLIST [C]
    int   f34, f38;
} TBRANCH;
IL_CHK(TBRANCH, sizeof(TBRANCH) == 60);
typedef struct TINTRIN { TINSTR x; u16 intrin; u16 f32; int f34, f38, f3c; } TINTRIN;  // 0x30 number [C]
IL_CHK(TINTRIN, sizeof(TINTRIN) == 64);
typedef struct TSWITCH {    // TK_SWITCH (64): src[0] = selector
    TINSTR x;
    struct TUPLE* deflt;    // 0x30 default label tuple [C]
    struct TUPLE* cases;    // 0x34 TK_CASE list [C]
    int   f38, f3c;
} TSWITCH;
IL_CHK(TSWITCH, sizeof(TSWITCH) == 64);
typedef struct TEHINSTR { TINSTR x; void* aux; } TEHINSTR;                   // 0x30 EH info / OPASSUME list
IL_CHK(TEHINSTR, sizeof(TEHINSTR) == 52);
typedef struct TTUPLIST { TINSTR x; struct TUPLE* list; int f34; } TTUPLIST; // 0x30 detached sub-stream [C]
IL_CHK(TTUPLIST, sizeof(TTUPLIST) == 56);
typedef struct TPRAGMA { INSTRHDR i; } TPRAGMA;
IL_CHK(TPRAGMA, sizeof(TPRAGMA) == 40);
typedef struct TENTRY { INSTRHDR i; int f28; } TENTRY;
IL_CHK(TENTRY, sizeof(TENTRY) == 44);
typedef struct TEXIT { TUPHDR h; int f0c; struct TUPLE* prev; u16 line, f16; int f18, f1c; int value; } TEXIT;
IL_CHK(TEXIT, sizeof(TEXIT) == 36);
typedef struct TBLOCK { INSTRHDR i; int f28; } TBLOCK;                       // i.x20.bb = the block
IL_CHK(TBLOCK, sizeof(TBLOCK) == 44);
typedef struct TLABEL {     // TK_LABEL (56)
    INSTRHDR i;             // i.x20.bb = containing block; i.x24.label = SSR_LABEL
    struct TUPLE* refs;     // 0x28 TK_BRLIST of referencing branches/cases; head->tail at +0x14 [C]
    struct TUPLE* aliases;  // 0x2c labels merged into this one (TupRemoveLabel 10bf1070) [C]
    int   f30, f34;
} TLABEL;
IL_CHK(TLABEL, sizeof(TLABEL) == 56);
typedef struct TSPLIT { INSTRHDR i; int f28; } TSPLIT;                       // i.x20.split
IL_CHK(TSPLIT, sizeof(TSPLIT) == 44);

/* ---- list nodes (never in the stream) ---- */
typedef struct TBRLIST { TUPHDR h; struct TUPLE* tup; int f10; struct TUPLE* tail; } TBRLIST;
IL_CHK(TBRLIST, sizeof(TBRLIST) == 24);   // 0x0c branch/switch/case node, 0x10 scratch (fgopt), 0x14 tail (head only)
typedef struct TCASE {
    TUPHDR h;
    int   v0c;              // 0x0c case value (3rd arg of TupMakeCaseListNext) [C]
    int   v10;              // 0x10 case value (2nd arg); 64-bit value or low/high range: unknown
    struct TUPLE* label;    // 0x14 target label tuple [C]
    struct TUPLE* sw;       // 0x18 owning switch [C]
    int   f1c;
} TCASE;
IL_CHK(TCASE, sizeof(TCASE) == 32);
typedef struct TCCLIST { TUPHDR h; struct TUPLE* setter; } TCCLIST;
IL_CHK(TCCLIST, sizeof(TCCLIST) == 16);

typedef struct TUPLE {      // the handle every Tup* function takes
    union {
        TUPHDR h; LEAFHDR leaf; TREG reg; TSYM sym; TICONST icon; TFCONST fcon; TSET set; TMEM mem;
        INSTRHDR ins; TINSTR instr; TCALL call; TRETURN ret; TQUESTION q; TBRANCH br; TINTRIN intrin;
        TSWITCH sw; TEHINSTR eh; TTUPLIST tl; TPRAGMA prag; TENTRY entry; TEXIT exit; TBLOCK blk;
        TLABEL label; TSPLIT split; TBRLIST brl; TCASE cs; TCCLIST ccl;
    } u;
} TUPLE;
IL_CHK(TUPLE, sizeof(TUPLE) == 64);

extern const int TupKindSize[TK_COUNT];    // 0x10cec5b8 (.rdata; conflict 12)
extern TUPLE* TupSizeFreeList[];           // 0x10d430c0 (cleared by startproc, 0x104 bytes)
extern const char* TupOpcodeName[0x478];   // 0x10ceb3d8
extern const char* Opcode_name[0x274];     // 0x10cdf220
extern signed char Opcode_oprnum[];        // 0x10cdfbf0
extern u8 Opcode_byte2[];                  // 0x10cdfe70 ModRM /digit << 3
extern u8 Opcode_opbyte[][6];              // 0x10ce00f0
extern u8 Opcode_form[][6];                // 0x10ce0fa8
extern u32 Opcode_dope[];                  // 0x10ce1e60 0x800 dst printed first, 0x100 prefix, 0x1 x87 [C]
extern signed char Opcode_numdsts[];       // 0x10ce2830 (100 = variable)
extern SYM RegSym[];                       // 0x10d09f70 physical registers, index = register number

/* ============================================================================================================
 * PART 4. FLOW GRAPH                                                                     (detail: il_fg.md)
 * ========================================================================================================== */
struct GRNODE; struct GREDGE;
typedef struct GRAPH {      // graph.obj; the flow graph (FUNC.fg), the DAG and fgopt's merge DAGs [C]
    struct GRNODE* first;   // 0x00 first node in lexical (= layout) order
    struct GRNODE* last;    // 0x04 last node; flow graph: the exit block
    struct GRNODE* post_first;  // 0x08 GrInitDFOWalk: postorder head
    struct GRNODE* dfo_first;   // 0x0c DFO head (entry)
    u32   heap;             // 0x10 getmem heap id
    u32   node_size;        // 0x14 0x1a0 flow graph, 0x44 DAG
    u32   edge_size;        // 0x18 0x38 flow graph, 0x18 DAG
    struct GRNODE* node_free;   // 0x1c recycled nodes (memset 0 on reuse)
    struct GREDGE* edge_free;   // 0x20
} GRAPH;
IL_CHK(GRAPH, sizeof(GRAPH) == 0x24);
typedef struct FGRAPH { GRAPH g; u32 f24, f28, f2c, f30; } FGRAPH;   // getmem(heap,0x34) FgBuildNullFlowGraph 10b26a20
IL_CHK(FGRAPH, sizeof(FGRAPH) == 0x34);

typedef struct GRNODE {
    struct GRNODE* next;    // 0x00 lexical next [C]
    struct GRNODE* prev;    // 0x04 [C]
    struct GREDGE* preds;   // 0x08 in-edges via next_pred [C]
    struct GREDGE* succs;   // 0x0c out-edges via next_succ; FgAddArc PREPENDS [C]
    struct GRNODE* post_next;   // 0x10 DFS parent while walking, then postorder next [C]
    union { struct GREDGE* dfs_iter; struct GRNODE* dfo_next; } u14;   // 0x14 [C]
    u32   flags;            // 0x18 bit0 visited; BLOCK: 0x01000000 ends in opcode 0x2c1, 0x10000000 no merge [C]
} GRNODE;
IL_CHK(GRNODE, sizeof(GRNODE) == 0x1c);
typedef struct GREDGE {
    struct GREDGE* next_succ;   // 0x00 [C]
    struct GREDGE* next_pred;   // 0x04 [C]
    struct GRNODE* src;     // 0x08 [C]
    struct GRNODE* dst;     // 0x0c [C]
} GREDGE;
IL_CHK(GREDGE, sizeof(GREDGE) == 0x10);

typedef struct ARC {        // flow-graph edge (FgAddArc@12 10b28b40: eax=FUNC, edi=src, esi=dst)
    GREDGE e;
    u32   f10;              // 0x10 cleared on create; carried by FgChangeSource/Sink [C]; arc kind/flags [I]
    u32   f14;
    i64   count;            // 0x18 POGO / derived weight [C]
    u8    count_valid;      // 0x20 [C]
    u8    pad21[3];
    int   number;           // 0x24 -1 on create; FgNumberArcs 10b2a7e0 [C]
    u32   f28, f2c, f30, f34;
} ARC;
IL_CHK(ARC, sizeof(ARC) == 0x38);

typedef struct BLOCK {      // basic block (FGRAPH.g.node_size 0x1a0)
    GRNODE n;               // 0x00
    TUPLE* first;           // 0x1c this block's TK_BLOCK tuple [C]
    TUPLE* end;             // 0x20 next block's TK_BLOCK tuple; the block is [first, end) (conflict 3) [C]
    // 0x24..0x5c: per-pass dataflow sets (conflict 8). Register allocator (color.obj, regalloc.md 2.3):
    // 0x24..0x3c, 0x58, 0x5c hold one bit per globreg of the current split batch (CreateGenAndKill writes,
    // ComputeNewLiveness solves); 0x40..0x54 are SBV*s. Global optimizer: 0x2c, 0x30, 0x50, 0x54 are SBV*s.
    u32   spIn;             // 0x24 RA: live-in (saved after the first pass) [C]
    u32   spOut;            // 0x28 RA: live-out [C]
    union { u32 spGen;  SBV* gLiveIn; SBV* sjRef; };   // 0x2c RA: defs reaching the end; globlopt: set the scalar
                                            //      temps are added to (loop->bottom's); interf.obj setjmp pass:
                                            //      syms referenced (SetjmpGenAndKill) [C]
    union { u32 spUse;  SBV* gSet30; SBV* sjUse; };    // 0x30 RA: upward-exposed uses; globlopt: SBV*; interf.obj
                                            //      setjmp pass: upward-exposed uses and call numbers [C]
    // (interf.obj's setjmp pass also uses 0x3c, 0x48 liveIn and 0x4c liveOut as SBV*s; GetFuncSetjmpInterf frees them)
    union {                 // 0x34
        u32   spDef;        //      RA: defs incl. split points [C]
        SBV*  sjDef;        //      interf.obj setjmp pass: syms defined in the block (SetjmpGenAndKill) [C]
    };
    union {                 // 0x38
        u32   spX;          //      RA dataflow scratch: in-set of the current pass; InsertAdditionalSplits: region
        struct COMPONENT* compIn;   // NewLiveRanges: piece live at the block's entry
        SBV*  sjAvail;      //      interf.obj setjmp pass: syms set so far, walked forward (GetFuncSetjmpInterf) [C]
    };
    union {                 // 0x3c
        u32   spY;          //      RA dataflow scratch: out-set; InsertAdditionalSplits: list link / seen mark
        struct COMPONENT* compOut;  // NewLiveRanges: piece live at the block's exit
        SBV*  gDead3c;      //      global optimizer: dead set (GoptOptimizeLoopHelper reads the pad's as
                            //      GoptLoopDeadIn) [C]
        SBV*  sj3c;         //      interf.obj setjmp pass: freed by GetFuncSetjmpInterf; writer not seen [C free]
    };
    SBV*  regsIn;           // 0x40 RA: registers of coloured globregs live into the block (SbvCreate(1),
                            //      CreateBlockBvs) [C]
    SBV*  regsOut;          // 0x44 RA: ... live out of the block [C]
    SBV*  liveIn;           // 0x48 RA: globregs live in [C]
    SBV*  liveOut;          // 0x4c RA: globregs live out [C]
    union { SBV* present; SBV* availIn; };  // 0x50 RA: globregs referenced in the block; globlopt: available
                                            //      expressions at entry (LoptOptimizeLandingPadPhase1) [C]
    union { SBV* regsTaken; SBV* availOut; };// 0x54 RA: SbvCreate(8) in CreateBlockBvs (taken registers, I);
                                            //      globlopt: available at exit (LoptCleanUpLoop) [C]
    u32   spUse2;           // 0x58 RA: uses that need the value in a register (memory refs, split points) [C]
    union {                 // 0x5c
        u32   spDef2;       //      RA: defs / last uses that end the register need [C]
        SBV*  icmAvailIn;   //      global optimizer, invariant code motion: available at entry (GoptCodeMotionBlock) [C]
    };
    SBV*  icmAvailOut;      // 0x60 global optimizer, code motion: available at exit (GoptCodeMotionBlock) [C]
    u8    f64[0x15c - 0x64];// 0x64..0x158 unmapped
    FBV*  dom;              // 0x15c dominators, bit = BLOCK.number (FgFindDominatorsGraph 10b27770) [C]
    FBV*  pdom;             // 0x160 post-dominators [C]
    FBV*  dominated;        // 0x164 [C]
    FBV*  reach;            // 0x168 LgFindReachableGraph [C]
    struct LOOP* loop;      // 0x16c innermost Lg loop [C]
    struct LPLOOP* lploop;  // 0x170 innermost Lp loop [C]
    u32   f174;
    int   number;           // 0x178 DFO number or lexical index; -1 = new/unreachable [C]
    u8    has_count;        // 0x17c [C]
    u8    pad17d;
    short f17e;             // 0x17e FgSplitBlock copies, LgFixupTails sets [C]; meaning ?
    short eh_depth;         // 0x180 try depth while _SdsuIsValid [C use, I name]
    u8    f182[0x184 - 0x182];
    struct GOPTLIST* cpropRecs; // 0x184 GoptSingleUseCopyProp: per-SYM def/use lists handed to the successors
                            //       (data = SYM*, +8 defs, +0xc uses) [C]
    int   cpropPending;     // 0x188 GoptSingleUseCopyProp: forward successors that have not merged cpropRecs yet [C]
    u8    f18c[0x190 - 0x18c];
    i64   count;            // 0x190 sum of incoming ARC.count (FgWeightGraph) [C]
    u8    f198[0x1a0 - 0x198];
} BLOCK;
IL_CHK(BLOCK, sizeof(BLOCK) == 0x1a0);

typedef struct LOOPEXIT { BLOCK* block; struct LOOPEXIT* next; int f08; } LOOPEXIT;  // getmem(3, 0xc) [C]
IL_CHK(LOOPEXIT, sizeof(LOOPEXIT) == 0xc);
typedef struct LOOP {       // Lg loop: getmem(3, 0x50) in LgFindLoops 10b86210; FUNC.loops = first top loop [C]
    struct LOOP* next;      // 0x00 sibling [C]
    struct LOOP* child;     // 0x04 [C]
    struct LOOP* parent;    // 0x08 [C]
    union {                 // 0x0c (conflict 9)
        BLOCK* nrf_header;  //      LgFindLoops: irreducible loops only [C]
        BLOCK* prePad;      //      block lexically before the landing pad (LgMakeLandingPad1 0x10b87c01) [C]
    };
    BLOCK* pad;             // 0x10 landing pad (preheader); loop-invariant inits go here (LgMakeLandingPad1) [C]
    BLOCK* head;            // 0x14 header / first body block (lexical) [C]
    BLOCK* tail;            // 0x18 highest-numbered back-edge source; the body is head .. tail->n.next [C]
    BLOCK* bottom;          // 0x1c when set, the block LoptGetLastBlock starts from instead of tail [C]
    int    f20;
    LOOPEXIT* exits;        // 0x24 exit blocks (LgFindExitBlocks1 0x10b87b10) [C]
    struct TUPLE* count;    // 0x28 trip-count expression (LoptCalcLoopCount); 0 = unknown [C]
    struct TUPLE* countCmp; // 0x2c the loop-tail compare the count was read from [C]
    struct GOPTLIST* subsume;   // 0x30 saved subsume info: data = copied assignment (LoptGetSubsumeInfo) [C]
    int    f34;
    SBV*   varsRef;         // 0x38 variables referenced in the loop, by SYM.vinfo index (Spillcosts, RA) [C]
    struct GOPTLIST* initInfo;  // 0x3c saved IV init assignments (LoptSaveInitInfo, getmem(0xb, 8)) [C]
    int    f40, f44, f48;
    u32   flags;            // 0x4c bit0 irreducible or EH, bit2 contains EH [C]
} LOOP;
IL_CHK(LOOP, sizeof(LOOP) == 0x50);
typedef LOOP GLOOP;         // globlopt.c's name for the same record
typedef struct LPBLK { BLOCK* block; struct LPBLK* next; struct LPBLK* prev; } LPBLK;   // getmem(3,0xc) [C]
IL_CHK(LPBLK, sizeof(LPBLK) == 0xc);
typedef struct LPLOOP {     // Lp natural loop (warnings only): getmem(3,0x18) LpFindNaturalLoop 10b88370 [C]
    struct LPLOOP* outer;   // 0x00 [I]
    struct LPLOOP* child;   // 0x04 [C]
    struct LPLOOP* sibling; // 0x08 [C]
    LPBLK* blocks;          // 0x0c DFO-sorted members [C]
    u32   f10;
    BLOCK* latch;           // 0x14 [I]
} LPLOOP;
IL_CHK(LPLOOP, sizeof(LPLOOP) == 0x18);

typedef struct RGNLIST { struct REGION* rgn; struct RGNLIST* next; } RGNLIST;   // getmem(0,8) [C]
IL_CHK(RGNLIST, sizeof(RGNLIST) == 8);
typedef struct REGION {     // EH region: RgnMakeRegion 10bdcd90 getmem(0,0x60); FUNC.regionTree = root (kind 2)
    TUPLE* begin;           // 0x00 opening EH tuple [C]
    int   kind;             // 0x04 2 root, 3 try, ... [C partial]
    TUPLE* end;             // 0x08 [I]
    RGNLIST* children;      // 0x0c [C]
    struct REGION* parent;  // 0x10 [C]
    u32   flags;            // 0x14 [C]
    u32   f18, f1c;
    void* info;             // 0x20 try: opening tuple +0x30 [C]
    int   try_kind;         // 0x24 [C]
    u8    f28[0x60 - 0x28];
} REGION;
IL_CHK(REGION, sizeof(REGION) == 0x60);

typedef struct DAGNODE {    // dag.obj (scheduler, tail merging): DagCreateGraph 10b1bc70
    GRNODE n;
    TUPLE* tup;             // 0x1c instruction (0 = pseudo node) [C]
    u32   f20;
    short npred;            // 0x24 [C]
    short nsucc;            // 0x26 [C]
    short nctl;             // 0x28 in-edges with (kind & 0x1f) != 0 [C]
    u8    f2a[0x3a - 0x2a];
    short lex;              // 0x3a creation order [C]
    u8    latency;          // 0x3c [C]
    u8    pad3d;
    short func_unit;        // 0x3e [C]
    u8    flags;            // 0x40 bit2 a src is kind 2/6, bit3 a dst is [C]
    u8    pad41[3];
} DAGNODE;
IL_CHK(DAGNODE, sizeof(DAGNODE) == 0x44);
typedef struct DAGEDGE { GREDGE e; u32 kind; short f14; u8 f16; u8 pad17; } DAGEDGE;   // GrAddEdge2 APPENDS [C]
IL_CHK(DAGEDGE, sizeof(DAGEDGE) == 0x18);

/* ============================================================================================================
 * PART 5. FUNC: the function being compiled                    (detail: il_pipeline.md 5, plus conflict 5)
 * getmem(0, 0xc4) in RdrReadProc 0x10bcb360; _Function 0x10d0d700 and _CurFunc 0x10d123ac; passed to every
 * dop2_* phase in a register. [C]
 * ========================================================================================================== */
typedef struct FUNC {
    SSR_FUNC* entry;        // 0x00 the function's SSR (_Entry 0x10d1239c) [C]
    SYM*  retSym;           // 0x04 hidden struct-return parameter (RdrEntry) [C]
    FGRAPH* fg;             // 0x08 flow graph (FgBuildNullFlowGraph) [C]
    LOOP* loops;            // 0x0c Lg loop tree (LgFindLoops) [C]; GoptOptimizeLoop walks it [I same field]
    LPLOOP* lploops;        // 0x10 Lp loop tree (LpBuildLoopGraph) [C]
    SSR** symtab;           // 0x14 0x400-bucket local SSR table -> _Symtab [C]
    int   f18;
    u32   pragstat;         // 0x1c IL pragma 0x1f (RdrPragma 10bd1150) -> MscProcessPragstat 10ba26b0 [C]
    u32   warnState;        // 0x20 IL pragma 0x23 [C]
    void* lineInfo;         // 0x24 getmem(0,0x18) under -Zi [C]
    REGION* regionTree;     // 0x28 EH region root (RgnCreateRegionTree) [C]
    RGNLIST* regions;       // 0x2c all regions (RgnMakeRegion) [C]
    int   f30;
    u32   pragma28;         // 0x34 IL pragma 0x28 [C]
    int   f38, f3c, f40;
    int   baseLine;         // 0x44 line base for INSTRHDR.line [C]
    char  f48[0x50 - 0x48];
    s8    localBias;        // 0x50 added to local and homed-temp frame offsets (SymSetOffsets) [C]
    s8    paramBias;        // 0x51 added to parameter frame offsets [C]
    char  f52[0x60 - 0x52];
    SYM*  paramFrameReg;    // 0x60 &RegSym[ebp/esp] used to print SK_PARAM frame operands (MdPrintOperand) [C]
    SYM*  localFrameReg;    // 0x64 same for locals [C]
    char  f68[0x74 - 0x68];
    u32   frameExtra;       // 0x74 SSR_FUNC.frameSize = frameExtra + align4(_Alloc_local) [C]
    char  f78[0xac - 0x78];
    u32   flags;            // 0xac FUNCF_* [C]
    u32   flags2;           // 0xb0 FUNCF2_* [C]
    char  fb4[0xc0 - 0xb4];
    u32   pogoChecksum;     // 0xc0 [C]
} FUNC;
IL_CHK(FUNC, sizeof(FUNC) == 0xc4);

#define FUNCF_EHS       0x00000008u // from MODFLAG_EHS [C]
#define FUNCF_ASM       0x00000010u // __asm (IL pragma 0x19) [C]
#define FUNCF_SSEPEEP   0x00000020u // [C]
#define FUNCF_NOOPT     0x00002000u // _Globopt_flag = _BottomOpt = 0; skips FgDoLateFlowOpts in 5d [C use, I source]
#define FUNCF_CXXEH     0x00040000u // SSRF bit 8 [C]
#define FUNCF_EHB19     0x00080000u // [C]
#define FUNCF_EH20      0x00100000u // SSRF bit 9: EH present (EhRemoveExceptNodes; skips LpCanonicalizeLoops) [C]
#define FUNCF_EH21      0x00200000u // SSRF bit 10 [C]
#define FUNCF_B22       0x00400000u // SSRF bit 19 [C]
#define FUNCF_DELETED   0x01000000u // dop2_PreLowerGlobalOpts returned 1 [C]
#define FUNCF_DIRECTCG  0x02000000u // dop2_Codegen returned 1 [C]
#define FUNCF_B27       0x08000000u // SSRF bit 15 [C]
#define FUNCF_MUSTALIGN 0x20000000u // [C]
#define FUNCF_MMXWARN   0x40000000u // [C]
#define FUNCF2_XMMALIGN 0x00000008u // [C]
#define FUNCF2_WVMSAFE  0x00001000u // [C]
#define FUNCF2_CTOR     0x00008000u // [C]
#define FUNCF2_OMPDONE  0x00200000u // [C]
#define FUNCF2_OMP      0x00400000u // [C]

/* FUNC.pragstat (MscProcessPragstat 0x10ba26b0); /O letters per "; Function compile flags" (LiDumpFuncOpts). */
#define PRAGSTAT_RTC_S      0x00000008u
#define PRAGSTAT_RTC_U      0x00000020u
#define PRAGSTAT_RTC_C      0x00000040u
#define PRAGSTAT_DEFINT     0x00000100u
#define PRAGSTAT_FPO        0x00000800u // /Oy
#define PRAGSTAT_B18        0x00040000u // sets pragstat |= 0x1000
#define PRAGSTAT_GLOBOPT    0x00200000u // /Og
#define PRAGSTAT_SPEED      0x00800000u // /Ot (1) vs /Os (0): the ONLY /O1-vs-/O2 difference reaching c2
#define PRAGSTAT_STACKCHK   0x80000000u

/* Key globals (.data VAs) [C]:
 *   _Ltcg 0x10d1882c, _CilToObjPass 0x10d1884c, _P2IsCOM 0x10d0d3a4, _ExecutionState 0x10d06760, _Nerrors 0x10d0d2f0
 *   _ModListHead 0x10d195c8, _Module 0x10d195cc, _MainMod 0x10d123b8, _Basename 0x10d0d2d4, _PIlPtr 0x10d1886c
 *   _Key 0x10d0d08c, _P2_Start_Key 0x10d0d308, _LabelCounter 0x10d0dd00, _Eentry_list 0x10d1885c, _Entry 0x10d1239c
 *   _CGnodes 0x10d0ef2c, _Function 0x10d0d700, _CurFunc 0x10d123ac, _Symtab 0x10d0dcf8, _Symtab0 0x10d3db78
 *   _BESymTab 0x10d40e4c, _LineOffset 0x10d0d6fc, _TyPtrType 0x10d0d6e0 (read by TupMakeCodeAddr)
 *   per-function options: _Globopt_flag 0x10d0d708, _Fpo_flag 0x10d0d70c, _Loop_flag 0x10d0d710, _BottomOpt 0x10d0d714,
 *   _Precision_flag 0x10d0d718, _Speed 0x10d0d71c, _DefaultInt 0x10d0d720, _StackCheck 0x10d0d724,
 *   _Alloc_local 0x10d0d728; _PogoFlag 0x10d0ffdc, _FWvmSafe 0x10d07a24 */

/* ---- offset asserts for fields the specs lean on ---- */
#define IL_OFF(T, f) ((unsigned)(&((T*)0)->f))
#define IL_AT(T, f, o) IL_CHK(T##_##f, IL_OFF(T, f) == (o))
IL_AT(MODULE, il, 0x250);     IL_AT(MODULE, flags44c, 0x44c);  IL_AT(MODULE, flags454, 0x454);
IL_AT(CGNODE, flags, 0xb3);   IL_AT(CGNODE, inlSize, 0x7a);
IL_AT(SSR, key, 0x28);        IL_AT(SSR, cls, 0x30);           IL_AT(SSR, attr, 0x37);
IL_AT(SSR_LABEL, tuple, 0x33);IL_AT(SSR_LABEL, refCount, 0x3b);IL_AT(SSR_LABEL, number, 0x3f);
IL_AT(SSR_FUNC, flags50, 0x50); IL_AT(SSR_FUNC, exOff, 0x58);  IL_AT(SSR_FUNC, frameSize, 0x60);
IL_AT(SSR_FUNC, entryNext, 0x80); IL_AT(SSR_FUNC, cg, 0x88);   IL_AT(SSR_FUNC, outlined, 0xc0);
IL_AT(SYM, def, 0x14);        IL_AT(SYM, key, 0x1c);           IL_AT(SYM, alignCode, 0x2c);
IL_AT(SYM, hshIndirNext, 0x30);
IL_AT(BESYMTAB, curTmp, 0x24); IL_AT(BESYMTAB, frameKeys, 0x40);
IL_AT(LEAFHDR, stack_bias, 0x10); IL_AT(LEAFHDR, lflags, 0x14);
IL_AT(TREG, reg, 0x1c);       IL_AT(TSYM, u, 0x18);            IL_AT(TMEM, index, 0x30);
IL_AT(INSTRHDR, region, 0x18);IL_AT(INSTRHDR, x20, 0x20);      IL_AT(INSTRHDR, x24, 0x24);
IL_AT(TINSTR, src, 0x28);     IL_AT(TCALL, callflags, 0x3e);   IL_AT(TSWITCH, cases, 0x34);
IL_AT(TLABEL, aliases, 0x2c); IL_AT(TCASE, sw, 0x18);          IL_AT(TEXIT, value, 0x20);
IL_AT(ARC, count, 0x18);      IL_AT(ARC, number, 0x24);
IL_AT(BLOCK, first, 0x1c);    IL_AT(BLOCK, end, 0x20);         IL_AT(BLOCK, dom, 0x15c);
IL_AT(BLOCK, number, 0x178);  IL_AT(BLOCK, eh_depth, 0x180);   IL_AT(BLOCK, count, 0x190);
IL_AT(LOOP, flags, 0x4c);     IL_AT(LOOP, exits, 0x24);        IL_AT(LOOP, varsRef, 0x38);
IL_AT(BLOCK, regsIn, 0x40);   IL_AT(BLOCK, spDef2, 0x5c);      IL_AT(SYM, gflags, 0x36);
IL_AT(SYM, tmpUse, 0x58);     IL_AT(SYM, killStamp, 0x4c);     IL_AT(INSTRHDR, seqno, 0x1c);    IL_AT(TMEM, hshVar, 0x18);
     IL_AT(DAGNODE, func_unit, 0x3e);
IL_AT(FUNC, pragstat, 0x1c);  IL_AT(FUNC, regions, 0x2c);      IL_AT(FUNC, baseLine, 0x44);
IL_AT(FUNC, localBias, 0x50); IL_AT(FUNC, paramFrameReg, 0x60);IL_AT(FUNC, frameExtra, 0x74);
IL_AT(FUNC, flags, 0xac);     IL_AT(FUNC, pogoChecksum, 0xc0);

#ifdef __cplusplus
}
#endif
#endif
