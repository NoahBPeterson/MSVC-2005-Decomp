// c2.dll (cl 14.00.50727.762) per-compilation and per-function driver structures.
// Companion to docs/c2/il_pipeline.md.  Layouts are partial: only fields read or written by the functions named
// in the comments.  [C] = CONFIRMED (read in code or shown by a compile), [I] = INFERRED.
// Cross-references: SSR (front-end symbol record, the function's "entry") -> il_sym.h; TUPLE -> il_tuple.h;
// FG / BB (flow graph, FUNC+0x08) -> il_flowgraph.
#ifndef IL_PIPELINE_H
#define IL_PIPELINE_H

/* ------------------------------------------------------------------------------------------------------------
 * ILMAP: one IL stream of one module (file "<_Basename><suffix>" mapped by ilmap_open 0x10b03950, or a .cil$<c>
 * section under LTCG, or a PDB stream when MODULE.flags444 bit0).  [C] ilmap_open, IlOpen 0x10c07f80,
 * IlClose 0x10c08010, ModGetILMap 0x10ba5510, ModRepointILPtrs 0x10ba5470.
 * ---------------------------------------------------------------------------------------------------------- */
typedef struct ILMAP {
    unsigned char* cur;     // 0x00 read cursor; _PIlPtr points at an ILMAP and readers do *(*_PIlPtr)++ [C]
    unsigned char* base;    // 0x04 start of the mapped stream; RdrReadProc sets cur = base + SSR+0x58/0x5c [C]
    unsigned int   aux;     // 0x08 FMapFile out-param (mapping; IlClose unmaps when != 0) or byte count
                            //      (GetMoreIL / LTCG section size) [C]
} ILMAP;
typedef char chk_ILMAP[sizeof(ILMAP) == 12 ? 1 : -1];

/* Stream kinds = index into MODULE.il[] and the ModGetILMap kind (ecx).  Suffix letters from IlOpen callers
 * (wide strings at 0x10cf905c "gl", 0x10cf9074 "in", 0x10cf9080 "ex", 0x10cf908c "sy") and the LTCG
 * section classifier FUN_10b60960 (".cil$" + letter). [C] */
enum ILKIND {
    IL_GL = 0,  // 'g' global symbols/types + header (read_gloil_header 0x10bbbd60, read_globsym 0x10c05e70) [C]
    IL_SY = 1,  // 's' per-function local symbols; cursor = base + SSR+0x5c (RdrReadProc -> getsym) [C]
    IL_EX = 2,  // 'e' per-function expression IL; cursor = base + SSR+0x58 (RdrReadProc -> RdrGetTuples) [C]
    IL_IN = 3,  // 'i' initializers (opened in MainContReal, read by read_initil) [C]
    IL_DB = 4,  // 'd' [I] debug info
    IL_MD = 5,  // 'm' [I] metadata
    IL_F  = 6,  // 'f' [I]
    IL_P  = 7   // 'p' only exists as an LTCG section kind; MODULE has 7 ILMAPs (0..6) [C]
};

/* ------------------------------------------------------------------------------------------------------------
 * MODULE: one input object/IL set.  getmem(4, 0x458) in ModNew 0x10ba55f0; the command line fills the static
 * template _MainMod (0x10d123b8; memset 0x458 in MscProcessSwitches 0x10b97df0) and ModSetModuleFlags
 * 0x10ba5730 / ModNew copy it.  List: _ModListHead 0x10d195c8, current: _Module 0x10d195cc. [C]
 * ---------------------------------------------------------------------------------------------------------- */
typedef struct MODULE {
    struct MODULE* next;    // 0x000 [C] ModNew, dop2
    unsigned short* name;   // 0x004 source name (-f), copied to _Modulename 0x10d0d704 [C]
    unsigned short* objName;// 0x008 -Fo [C]
    void* symtab;           // 0x00c getmem(4,0x1000) for LTCG-created modules (ModNew param_4) [C]
    char f010[0x24 - 0x10];
    void* initList;         // 0x024 non-zero -> SsrOrderInitializer sorts initializers [C] 0x10bc0f50
    char f028[0x240 - 0x28];
    void* ltcgILBase;       // 0x240 base the ILMAP pointers are relative to (ModRepointILPtrs) [C]
    int   ltcgFileId;       // 0x244 -1 after ModNew; 24-bit id compared in ModGetILMap [C]
    void* ltcgFile;         // 0x248 LTCG file descriptor (+0xc mapped, +0x14 id) [C]
    void* ltcgObj;          // 0x24c LTCG obj record: +0x0c+k*4 base, +0x4c+k*4 size, +0xac+k*4 (-1 = unmapped) [C]
    ILMAP il[7];            // 0x250 gl, sy, ex, in, db, md, f  (0x250..0x2a3) [C]
    void* pch;              // 0x2a4 non-zero -> ModCheckPchTimestamp (MainContReal) [C]
    char f2a8[0x2b8 - 0x2a8];
    unsigned short* listingName; // 0x2b8 -Fa / derived .cod/.asm name; _wremove'd at start [C] MainContReal
    char f2bc[0x2dc - 0x2bc];
    void* metaView;         // 0x2dc mapped image for metadata modules (MainEnd UnmapViewOfFile) [C]
    char f2e0[0x318 - 0x2e0];
    unsigned int diag[3];   // 0x318 [C] copied from 0x10d126d0..d8
    char f324[0x414 - 0x324];
    int   glByte;           // 0x414 one byte read from the gl header after P2_Start_Key [C] read_gloil_header
    int   inlineLevel;      // 0x418 -Ob# (default -1; forced 2 under PGO); indexes the getsym jump table
                            //       0x10bbad20 that clears SSR+0x50 bit 0x40 for /Ob0 and /Ob1 [C]
    int   optGlobal;        // 0x41c -Og given on the c2 command line [C] (cl passes -Og for /O1 /O2 /Ox /Og)
    unsigned short cpuLevel;// 0x420 -G3..-G8 level (default 7; raised to >= 6, or to >= 7 under arch SSE2) [C] value, [I] meaning
    char f422[0x444 - 0x422];
    unsigned int flags444;  // 0x444 bit0 IL from PDB (IlOpen -> GetMoreIL); bit1 main module; bit2 metadata/CIL
                            //       module (no ex/sy; MSILReadProc); bit3 = !-clrsafe; bit4 LTCG-created [C]
    int   extNameLen;       // 0x448 -H# (max 0x101e) [C]
    unsigned int flags44c;  // 0x44c see MODFLAG_* [C]
    int   arch;             // 0x450 /arch: 2 = SSE, 3 = SSE2 (SseFloatToXmm, SsePeep when 2 or 3) [C]
    unsigned int flags454;  // 0x454 see MODFLAG2_* [C]
} MODULE;
typedef char chk_MODULE[sizeof(MODULE) == 0x458 ? 1 : -1];

/* MODULE.flags44c, packed in MscProcessSwitches 0x10b97df0 from the switch globals. [C] = bit position read in
 * the packing code; meaning from the switch that sets the global. */
#define MODFLAG_LIST_ANY    0x00000001u // set if listing bit 1 or 2 [C]
#define MODFLAG_LIST        0x00000002u // -FA# / -Fa# given [C]
#define MODFLAG_LIST_CODE   0x00000004u // -FA 'c' [C]
#define MODFLAG_LIST_B      0x00000008u // -FA 'b' [C]
#define MODFLAG_LIST_SRC    0x00000010u // -FA 's' [C]
#define MODFLAG_FAF         0x00000020u // -FAf/-FAF [C]
#define MODFLAG_LIST_U      0x00000040u // -FA 'u' [C]
#define MODFLAG_LIST_ON     0x00000080u // [C]
#define MODFLAG_WLEVEL      0x00000700u // -W0..-W4 [C]
#define MODFLAG_WALL        0x00000800u // -Wall [C]
#define MODFLAG_WX          0x00001000u // -WX [C]
#define MODFLAG_ZI          0x00002000u // -Zi (RdrReadProc allocates FUNC+0x24) [C]
#define MODFLAG_Z7          0x00004000u // -Z7 [C]
#define MODFLAG_EHS         0x00008000u // -EHs; RdrReadProc copies it to FUNC.flags bit 3 [C]
#define MODFLAG_GY          0x00010000u // -Gy (_CodeInComdat) [C]
#define MODFLAG_GS          0x00020000u // -GS (Gtab 'S'); MscGSShadowPtrParams [C]
#define MODFLAG_DEFLIB      0x00040000u // !-Zl [C]
#define MODFLAG_PROBES      0x00380000u // -Gh | -GH | -callcap -> MdmInsertProfileCode [C]
#define MODFLAG_CBSTRING    0x00400000u // -cbstring [C]
#define MODFLAG_NEWDEBUG    0x00800000u // !_ForceVC6Debug [C]
#define MODFLAG_QIFIST      0x02000000u // -QIfist [C]
#define MODFLAG_QIFTOL      0x04000000u // -QIftol [C]
#define MODFLAG_MAPX87      0x08000000u // -QImapX87 -> X87MapGFxToSTx [C]
#define MODFLAG_PSC         0x10000000u // -QiPSC / -archPSC [C]

/* MODULE.flags454 */
#define MODFLAG2_WMTEMU     0x001u // -QIWMTemu [C]
#define MODFLAG2_QIF        0x002u // -QIf [C]
#define MODFLAG2_HOTPATCH   0x004u // -hotpatch [C]
#define MODFLAG2_NOLUR      0x008u // -NoLUR [C]
#define MODFLAG2_B4         0x010u // 0x10d0d158, default 1, no switch found [C]
#define MODFLAG2_DIVREM64   0x020u // -QIdivrem64 (default 1) / -QInodivrem64 [C]
#define MODFLAG2_CLRPURE    0x040u // -clrpure (or -clrsafe) [C]
#define MODFLAG2_GIL        0x080u // -Gil: module generates managed code (dop2: ooBuildInheritanceGraph) [C]
#define MODFLAG2_YC         0x100u // -Yc (cleared by -Y-) [C]
#define MODFLAG2_NOLOCK     0x200u // -nolock [C]

/* ------------------------------------------------------------------------------------------------------------
 * FUNC: the function being compiled.  getmem(0, 0xc4) in RdrReadProc 0x10bcb360; returned by
 * dop2_GetInitialTuples 0x10c06670 and stored in _Function 0x10d0d700 and _CurFunc 0x10d123ac.  Every dop2_*
 * phase takes it in eax/esi/edi (LTCG register args). [C]
 * ---------------------------------------------------------------------------------------------------------- */
struct SSR;   // il_sym.h
typedef struct FUNC {
    struct SSR* entry;      // 0x00 the function's SSR (_Entry 0x10d1239c) [C]
    void* retSym;           // 0x04 hidden struct-return parameter (RdrEntry when MscHasStructParam) [C]
    void* fg;               // 0x08 flow graph: FgBuildNullFlowGraph(func); *fg = first block; block+0x1c = tuple
                            //      list (il_flowgraph) [C]
    void* loops;            // 0x0c loop list walked by GlobalOptimize -> GoptOptimizeLoop [C]
    int   f10;
    void* symtab;           // 0x14 0x400-bucket local symbol table, getmem(0,0x1000); -> _Symtab 0x10d0dcf8 [C]
    int   f18;
    unsigned int pragstat;  // 0x1c per-function option word from IL pragma 0x1f (RdrPragma 0x10bd1150), decoded
                            //      by MscProcessPragstat 0x10ba26b0, see PRAGSTAT_* [C]
    unsigned int warnState; // 0x20 IL pragma 0x23 -> MscProcessWarnings [C]
    void* lineInfo;         // 0x24 getmem(0,0x18) when MODFLAG_ZI [C]
    void* regionTree;       // 0x28 EH region tree (RgnCreateRegionTree; RgnRemoveOpleave when != 0) [C]
    int   f2c, f30;
    unsigned int pragma28;  // 0x34 IL pragma 0x28 value [C]
    int   f38, f3c, f40;
    int   baseLine;         // 0x44 base line number; tuple+0x14 holds a ushort offset, line = baseLine + offset
                            //      (Opeq 0x10c715f0, Half 0x10c3aa80) [C]
    char  f48[0x74 - 0x48];
    unsigned int frameExtra;// 0x74 added to align4(_Alloc_local) to give SSR+0x60 frame size (dop2_CodegenUpdate) [C]
    char  f78[0xac - 0x78];
    unsigned int flags;     // 0xac FUNCF_* [C]
    unsigned int flags2;    // 0xb0 FUNCF2_* [C]
    char  fb4[0xc0 - 0xb4];
    unsigned int pogoChecksum; // 0xc0 PogoFgComputeChecksumHelper (RdrReadProc) [C]
} FUNC;
typedef char chk_FUNC[sizeof(FUNC) == 0xc4 ? 1 : -1];

#define FUNCF_EHS           0x00000008u // synchronous EH (from MODFLAG_EHS); cleared if 0x8000000 [C]
#define FUNCF_ASM           0x00000010u // contains __asm (IL pragma 0x19); MscCheckAsm [C]
#define FUNCF_SSEPEEP       0x00000020u // SsePeep allowed (dop2_PreEncode) [C]
#define FUNCF_NOOPT         0x00002000u // forces _Globopt_flag = _BottomOpt = 0; skips FgDoLateFlowOpts [C] use, [I] source
#define FUNCF_CXXEH         0x00040000u // SSR+0x50 bit 8 (RdrReadProc) -> EhSyncWalk / EhStateNumbering [C]
#define FUNCF_EHB19         0x00080000u // copy of bit 18 made after Inline() [C]
#define FUNCF_EH20          0x00100000u // SSR+0x50 bit 9; EhRemoveExceptNodes [C]
#define FUNCF_EH21          0x00200000u // SSR+0x50 bit 10 [C]
#define FUNCF_B22           0x00400000u // SSR+0x50 bit 19 [C]
#define FUNCF_B27           0x08000000u // SSR+0x50 bit 15 [C]
#define FUNCF_DELETED       0x01000000u // dop2_PreLowerGlobalOpts returned 1 (MscGlobalCtorOpt folded it) [C]
#define FUNCF_DIRECTCG      0x02000000u // dop2_Codegen returned 1 (WvmCodegen) [C]
#define FUNCF_MUSTALIGN     0x20000000u // _MaxMustAlignSize > 4 [C]
#define FUNCF_MMXWARN       0x40000000u // MdmWrnMMXFloatMixing [C]

#define FUNCF2_XMMALIGN     0x00000008u // MdmFixupXMMAlignment (EmitFunction) [C]
#define FUNCF2_WVMSAFE      0x00001000u // _FWvmSafe [C]
#define FUNCF2_CTOR         0x00008000u // candidate for MscGlobalCtorOpt [C]
#define FUNCF2_OMPDONE      0x00200000u // [C]
#define FUNCF2_OMP          0x00400000u // OmpTransform [C]

/* FUNC.pragstat bits (MscProcessPragstat 0x10ba26b0). [C] decoding; which /O letter sets which bit is shown by
 * the "; Function compile flags: /Og t p y" listing line (LiDumpFuncOpts 0x10b89220). */
#define PRAGSTAT_RTC_S      0x00000008u // _RTC_StackVerify (/RTCs) [C]
#define PRAGSTAT_RTC_U      0x00000020u // _RTC_Uninit (/RTCu) [C]
#define PRAGSTAT_RTC_C      0x00000040u // _RTC_ShorteningConvert (/RTCc) [C]
#define PRAGSTAT_DEFINT     0x00000100u // _DefaultInt [C]
#define PRAGSTAT_FPO        0x00000800u // _Fpo_flag (/Oy) [C]
#define PRAGSTAT_B18        0x00040000u // sets pragstat |= 0x1000 [C]
#define PRAGSTAT_GLOBOPT    0x00200000u // _Globopt_flag (/Og); also _BottomOpt when _CGnodes != 0 [C]
#define PRAGSTAT_SPEED      0x00800000u // _Speed: /Ot (1) vs /Os (0) [C]
#define PRAGSTAT_STACKCHK   0x80000000u // _StackCheck [C]

/* ------------------------------------------------------------------------------------------------------------
 * CGNODE: call-graph node, one per function SSR whose SSR+0x50 has 0x1000 (c1 wrote a callee list; c1 does so
 * when it gets -Og).  getmem(4, 0xb7) / free list 0x10d0ef24 in CgAddNode 0x10b05260; list _CGnodes 0x10d0ef2c;
 * SSR+0x88 points back. Packed (dword at 0xb3). [C]
 * ---------------------------------------------------------------------------------------------------------- */
#pragma pack(push, 1)
typedef struct CGNODE {
    struct CGNODE* next;    // 0x00 _CGnodes chain [C]
    struct SSR* entry;      // 0x04 [C]
    int   f08;
    void* callees;          // 0x0c CGEDGE list (CgBottomUpOrder, CgMoveCallees) [C]
    void* callers;          // 0x10 CGEDGE list [C]
    void* rawCalls;         // 0x14 CGCALL list read by readsym 0x10bbaea0 [C]
    void* orderNext;        // 0x18 _EntryOrderList links (CgAddToOrderList / CgReverseOrderList) [C]
    void* orderPrev;        // 0x1c [C]
    int   inlInfo20;        // 0x20 InlCollectInfo [C]
    char  f24[0x50 - 0x24];
    int   wpa[8];           // 0x50..0x6f cleared per LTCG function in dop2; 0x60 = used-register set written by
                            //           MscRecordInterProcRegInfo 0x10ba2290 [C]
    unsigned short wpa70;   // 0x70 [C]
    unsigned int pragstat;  // 0x72 copy of FUNC.pragstat when _NoCodeGenPass [C]
    int   index;            // 0x76 [C] CgMoveCallees
    int   inlSize;          // 0x7a InlCollectInfo: function size (>= 1) [C]
    char  f7e[0xa8 - 0x7e];
    unsigned short inlA8, inlAA, inlAC; // 0xa8.. InlCollectInfo [C]
    unsigned char  fae, inlLoop;        // 0xaf max-loop-size ratio [C]
    unsigned char  wvmB0, wvmB1, fb2;
    unsigned int flags;     // 0xb3 0x10 placed by CgBottomUpOrder, 0x20 transient, 0x40 has loops, 0x80,
                            //      0x100 calls something unknown, bit10 (0x400) bottom-up-eligible [C]
} CGNODE;
#pragma pack(pop)
typedef char chk_CGNODE[sizeof(CGNODE) == 0xb7 ? 1 : -1];

typedef struct CGCALL {     // raw callee record from the IL: getmem(4) in readsym
    struct CGCALL* next;    // 0x00 [C]
    void* keyOrSym;         // 0x04 front-end key; replaced by the SSR* once resolved (flags bit0) [C]
    unsigned short count;   // 0x08 call count (CgAddCallee repeated count times) [C]
    unsigned char  flags;   // 0x0a bit0 = keyOrSym already resolved [C]
    unsigned char  pad;
} CGCALL;
/* allocation size of a CGCALL (getmem(4) in readsym) not read: no size assert */

/* ------------------------------------------------------------------------------------------------------------
 * Switch table (getflags.obj).  _p2tab 0x10ceda08: P2SWITCH[], scanned by crack_cmd 0x10b02ab0; the entry after
 * the last one has kind 0.  cl turns /d2<x> into "-<x>" for c2; anything unmatched hits the final "*" entry
 * (ret 6) and MscProcessSwitches reports C1007 "unrecognized flag '-x' in 'p2'". [C]
 * ---------------------------------------------------------------------------------------------------------- */
typedef struct P2SWITCH {
    const unsigned short* pattern; // 0x00 wide; '#' = argument (rest of this argv, or the next argv) [C]
    void* target;                  // 0x04 variable, or sub-table for kinds 8 and 0x23 [C]
    unsigned char ret;             // 0x08 crack_cmd return value (1 normal, 6 unknown) [C]
    unsigned char kind;            // 0x09 SWK_* [C] substr 0x10b02c70
    unsigned char pad[2];
} P2SWITCH;
typedef char chk_P2SWITCH[sizeof(P2SWITCH) == 12 ? 1 : -1];

enum SWKIND {               // substr 0x10b02c70 [C]
    SWK_SET1   = 0x01,      // *target = 1
    SWK_SET0   = 0x05,      // *target = 0
    SWK_ENUM   = 0x08,      // target -> P2ENUM[]: tail string match, *e.var = e.value
    SWK_STR    = 0x22,      // *target = argument string
    SWK_CHARS  = 0x23,      // target -> P2CHAR[]: each following letter looked up (-G#, -W#)
    SWK_NUM    = 0x24,      // *target = getnumber(argument) (wcstol base 0)
    SWK_LIST   = 0x26,      // append argument to a counted list (max 200)
    SWK_STR1   = 0x27       // string that may be given only once
};
typedef struct P2ENUM { const unsigned short* str; int kind; int* var; int value; } P2ENUM;   // 16 bytes [C]
typedef struct P2CHAR { int ch; int kind; int* var; } P2CHAR;                                  // 12 bytes [C]
typedef char chk_P2ENUM[sizeof(P2ENUM) == 16 ? 1 : -1];
typedef char chk_P2CHAR[sizeof(P2CHAR) == 12 ? 1 : -1];

/* ------------------------------------------------------------------------------------------------------------
 * Key globals (addresses are .data VAs). [C] unless noted.
 *   _Ltcg 0x10d1882c, _CilToObjPass 0x10d1884c (-ltcg), _P2IsCOM 0x10d0d3a4, _ExecutionState 0x10d06760
 *   (1 init, 2 per function, 4 end), _Nerrors 0x10d188b4
 *   _ModListHead 0x10d195c8, _Module 0x10d195cc, _Modulename 0x10d0d704, _MainMod 0x10d123b8, _Basename 0x10d0d2d4
 *   _PIlPtr 0x10d1886c (ILMAP* being read), _Key 0x10d0d08c, _P2_Start_Key 0x10d0d308
 *   _Eentry_list 0x10d1885c (SSR list linked at SSR+0x80/+0x84), _Entry 0x10d1239c, _CGnodes 0x10d0ef2c
 *   _Function 0x10d0d700, _CurFunc 0x10d123ac, _Symtab 0x10d0dcf8, _Symtab0 0x10d3db78, _LineOffset 0x10d0d6fc
 *   per-function option block set by MscProcessPragstat: _Globopt_flag 0x10d0d708, _Fpo_flag 0x10d0d70c,
 *   _Loop_flag 0x10d0d710, _BottomOpt 0x10d0d714, _Precision_flag 0x10d0d718 (always 1), _Speed 0x10d0d71c,
 *   _DefaultInt 0x10d0d720, _StackCheck 0x10d0d724, _Alloc_local 0x10d0d728; _Runtime_checks 0x10d0d328,
 *   _RTC_Uninit 0x10d0d334
 *   _NoCodeGenPass 0x10d0d310, _FromInlining 0x10d12394, _OutlinedCount 0x10d0d2f0, _PogoFlag 0x10d0ffdc,
 *   _PogoMasterFlag 0x10d44b4c, _Wvm_flag 0x10d0ddac, _FWvmSafe 0x10d07a24, _LiFuncTable 0x10d190dc
 * ---------------------------------------------------------------------------------------------------------- */

#endif
