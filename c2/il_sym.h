// c2.dll (cl 14.00.50727.762) symbols: back-end SYM, per-function SYM table, front-end SSR, type word.
// Spec: docs/c2/il_sym.md.  Every offset below was read from the code named in the comment; fields with no
// comment about meaning are known to exist (accessed) but their meaning is not established.
// Tags: [C] = CONFIRMED (read in code or tested by a compile), [I] = INFERRED.
#ifndef C2_IL_SYM_H
#define C2_IL_SYM_H

/* ---------------------------------------------------------------------------------------------------------
 * TY: the back end's 16-bit type word (tuple+0x0a, SYM+0x10).  [C] p2type 0x10b33670, TyGetIndex 0x10bf7940,
 * TyCompatible 0x10bf7b50.  ty >> 12 = class, ty & 0xfff = size in bytes.
 * ------------------------------------------------------------------------------------------------------- */
typedef unsigned short TY;
#define TY_CLASS(t) ((t) >> 12)
#define TY_SIZE(t)  ((t) & 0xfff)
enum TyClass {
    TYC_NONE   = 0x0,   // 0x0000 [C] p2type(FE 0)
    TYC_INT    = 0x1,   // signed integer: 0x1001 char, 0x1002 short, 0x1004 int, 0x1008 __int64 [C]
    TYC_UINT   = 0x2,   // unsigned integer [C] p2type(FE 2)
    TYC_PTR    = 0x3,   // pointer: _TyPtrType = 0x3004 (set in RdrReadProc 0x10bcb360) [C]
    TYC_UPTR   = 0x4,   // second pointer class: _TyUPtrType = 0x4004 [C]
    TYC_FLOAT  = 0x5,   // 0x5004 float, 0x5008 double, 0x500a long double [C] (RegSym ST/GF entries)
    TYC_BLOCK  = 0x6,   // memory block / struct, size in low 12 bits (0x6000 if >= 4096) [C] p2type(FE 6/7)
    TYC_BLOCK7 = 0x7,   // 0x7000 from p2type(FE 0xe); treated like 6 by TyCompatible [C]
    TYC_VOID   = 0x8,   // 0x8000 = p2type(FE 7, size 0) [C]; TyGetIndex -> 0x27
    TYC_CC     = 0x9,   // 0x9000 used for flags results (CgiGenSBBs) [I: condition-code type]
    TYC_A      = 0xa, TYC_B = 0xb,   // exist in TyGetIndex (0x25, 0x26); meaning unknown
    TYC_M64    = 0xc,   // 0xc008 [C] p2type(FE 0xd) case 0; [I] __m64
    TYC_M128   = 0xd,   // 0xd010 [I] __m128
    TYC_M128A  = 0xe,   // 0xe010 [I] __m128i/d
    TYC_M128B  = 0xf,   // 0xf010 [I]
};

/* ---------------------------------------------------------------------------------------------------------
 * SYM kinds (SYM.kind).  Names from the opcode tables _SymExtractOpcode 0x10cec728 / _SymAddressOpcode
 * 0x10cec770 (indexed by kind), SymName 0x10bf0750, SymMakeUserVar 0x10bef7b0, SymAlloc 0x10bef1d0.
 * ------------------------------------------------------------------------------------------------------- */
enum SymKind {
    SK_ILLEGAL  = 0,    // OPILLEGAL/OPILLEGAL [C]
    SK_REG      = 1,    // physical register, only in the static _RegSym[] table; key = register number [C]
    SK_GR       = 2,    // OPLOCAL; SymName prints "gr<key>:<reg>" [C]; no creator found [I]
    SK_TMP      = 3,    // compiler temporary (pseudo-register); "t<key>" (single def, +0x14 set) / "tv<key>" [C]
    SK_AUTO     = 4,    // user local (SSR sclass 1) OPLOCAL [C]
    SK_PARAM    = 5,    // parameter (SSR sclass 3, or 5) OPLOCAL [C]
    SK_TA       = 6,    // OPLOCAL; SymName "ta<key>" [C]; creator unknown
    SK_GLOBAL   = 7,    // static/extern data OPGLOBAL [C]
    SK_GLOBAL8  = 8,    // static/extern data whose SSR segclass == 4, OPGLOBAL [C]
    SK_SC       = 9,    // extract OPREG, address OPGLOBAL; SymName "sc<+0x24>" [C]
    SK_FUNC     = 10,   // SSR class 4 (function): extract OPGLOBAL, address OPLABOFF [C]
    SK_LABEL    = 11,   // SSR class 3 (code label): address OPLABOFF [C]
    SK_12       = 12,   // SymAlloc has no pool for it (jump-table index 5) [C]
    SK_COMPLEX  = 13,   // OPREG; compared by TupCmpLeafs(+0x28) in SymCmpSym; MSIL path [C]
    SK_COMPLEX2 = 14,   // SymName "ComplexSym", follows +0x28 chain [C]
    SK_HASHVAR  = 15,   // only as SymAlloc argument (own pool); SymMakeHashVar then stores kind 3 [C]
    SK_FREE     = 16,   // slot is on a free list (SymFree) [C]
};

/* ---------------------------------------------------------------------------------------------------------
 * SYM: 0x60 bytes.  Allocated 32 per pool (SYMPOOL) by SymAlloc 0x10bef1d0; physical registers are the static
 * array _RegSym[] at 0x10d09f70 (stride 0x60, index = register number = RegName index).  SymNewEquiv copies
 * only the first 0x30 bytes from the base.
 * ------------------------------------------------------------------------------------------------------- */
typedef struct SSR SSR;
typedef struct SYM {
    SSR*  ssr;              // 0x00 front-end symbol, NULL for temporaries [C] SymMakeUserVar, SymName
    unsigned char kind;     // 0x04 enum SymKind [C]
    unsigned char fl5;      // 0x05 0x02 address taken (SymSetAddrTaken 0x10bf0090) [C];
                            //      0x20 has a frame home (SymSetOffsets 0x10beff60, SymCmpSym) [C]
    unsigned char fl6;      // 0x06 0x02 visited/referenced mark (SymMarkVisited 0x10bf04f0, used by GC) [C];
                            //      0x08 pointer-typed user var [C SymMakeUserVar]; 0x40 FE basetype 0xc [C],
                            //      SymCheckEquiv refuses such syms [C]
    unsigned char fl7;      // 0x07 0x10 explicit alignment (from SSR) [C]; 0x20 pointer-typed [C];
                            //      0x40 SymName prints "tb<key>" [C]; 0x80 read-only/global const [C]
    struct SYM* base;       // 0x08 equivalence-class root (self for a base) [C] SymNewBaseEquiv, SymMakeTmpReg
    struct SYM* equivNext;  // 0x0c next member of the base's equivalence chain [C] SymFree, SymSetAddrTaken
    TY    ty;               // 0x10 type word [C] SymMakeTmpReg
    unsigned short f12;     // 0x12
    void* def;              // 0x14 defining tuple ("SyDef", SymSetSyDef 0x10bf0060); 0 = multi-def tmp ("tv") [C]
    void* hsh;              // 0x18 hash vars: their HSH entry (HshInsertEntry 0x10b5f880) [C]
    unsigned int key;       // 0x1c id: assigned when the pool is created, kept across free/reuse [C];
                            //      for SK_REG = register number [C]
    int   size;             // 0x20 size in bytes (bits for _RegSym entries) [C]
    int   offset;           // 0x24 offset inside the base (bits for _RegSym; frame offset after SymSetOffsets) [C]
    union {                 // 0x28
        struct SYM* freeNext;   // while kind == SK_FREE [C] SymAlloc/SymFree
        int   frameOff;         // SK_TMP with fl5&0x20: frame offset [C] SymSetOffsets
        int   hwReg;            // _RegSym: hardware encoding (eax 0 .. edi 7, al 0 .. bh 7) [C]
        void* leaf;             // SK_COMPLEX: leaf tuple [C]; SymName reads leaf+8/+0x18
    } u28;
    unsigned char alignCode;// 0x2c log2(alignment)+1 [C] SymMakeTmpReg, SymChangeAlignment
    unsigned char pad2d[3];
    struct SYM* hshIndirNext; // 0x30 hash vars of opcode 0x27c (OPBASED): _HshIndirList link [C] HshInsertEntry
    unsigned char rest[0x60 - 0x34]; // 0x34..0x5f not mapped here
} SYM;
typedef char chk_SYM[sizeof(SYM) == 0x60 ? 1 : -1];

/* Pool: getmem(0, 0xc0c) in SymAllocPool 0x10beef50 [C]. */
typedef struct SYMPOOL {
    struct SYMPOOL* next;   // 0x00 creation-order list from BESYMTAB.poolHead [C]
    SYM*  bump;             // 0x04 next never-used slot [C]
    SYM*  end;              // 0x08 &slot[32] [C]
    SYM   slot[32];         // 0x0c keys = counter .. counter+31 at creation [C]
} SYMPOOL;
typedef char chk_SYMPOOL[sizeof(SYMPOOL) == 0xc0c ? 1 : -1];

/* _BESymTab 0x10d40e4c -> getmem(0, 0x4c), one per function (SymInit 0x10bef020 from startproc). [C] */
typedef struct BESYMTAB {
    unsigned int nextKey;   // 0x00 key counter, +32 per pool [C]
    SYMPOOL** keyMap;       // 0x04 pool by key>>5 (SymKeyToSym 0x10bef650) [C]; initial 4000 bytes
    SYMPOOL** keyMapUsed;   // 0x08 [C]
    SYMPOOL** keyMapCap;    // 0x0c doubles when full [C]
    SYMPOOL* poolHead;      // 0x10 [C]
    SYMPOOL* poolTail;      // 0x14 [C]
    SYMPOOL* curFrame;      // 0x18 kinds 4,5,13 [C]
    SYMPOOL* curGlobal;     // 0x1c kinds 7,8 [C]
    SYMPOOL* curHash;       // 0x20 kind 15, created on first hash var [C]
    SYMPOOL* curTmp;        // 0x24 kinds 0,1,2,3,6 [C]
    SYMPOOL* curOther;      // 0x28 kinds 9,10,11 [C]
    SYM* freeTmp;           // 0x2c kinds 3 (incl. freed hash vars) [C] SymFree table 0x10bef44c
    SYM* freeFrame;         // 0x30 kinds 4,5 [C]
    SYM* freeGlobal;        // 0x34 kinds 7,8 [C]
    SYM* freeOther;         // 0x38 kinds 9,10,11 [C]
    SYM* dummy;             // 0x3c SymAlloc(4) then kind=0x10: reserves key 0 [C]
    void* frameKeys;        // 0x40 sparse bit vector (bitvect.h SBV) of keys of kinds 4,5 [C]
    void* globalKeys;       // 0x44 keys of kinds 7,8 [C]
    void* modGlobalKeys;    // 0x48 keys of kinds 7,8 that are not read-only/glob-const [C] SymMakeUserVar
} BESYMTAB;
typedef char chk_BESYMTAB[sizeof(BESYMTAB) == 0x4c ? 1 : -1];

/* ---------------------------------------------------------------------------------------------------------
 * SSR: front-end symbol record read from the IL (readsym 0x10bbaea0).  Packed (fields at 0x37/0x3b/0x53).
 * Size depends on the class (ssr_sizeof 0x10bbd450): 1/0xb/0x1a 99, 2/7 0x6f, 3 0x48, 4 0x50, 5 0x43, 8 0x6d,
 * 9 0x60, 0xe 0xc4, 0x10 0x54, 0x21 0x37.  Below: the common prefix plus the data-symbol (class 1) layout.
 * ------------------------------------------------------------------------------------------------------- */
#pragma pack(push, 1)
struct SSR {
    SSR*  hashNext;         // 0x00 bucket chain (symadd 0x10bbd3a0) [C]
    char* name;             // 0x04 [C] symnames/findsym
    void* module;           // 0x08 _Module [C]
    SSR*  seg;              // 0x0c segment (class 9) SSR; FeSymIsReadOnly reads seg+0x4d/+0x53 [C]
    SYM*  sym;              // 0x10 back-end SYM of the current function (SymMakeUserVar, SymReset, SymTerm) [C]
    void* f14;              // 0x14 class 0xe: list [C]
    int   offset;           // 0x18 frame offset (locals/params) or segment offset [C] SymSetOffsets, readsym 7
    int   size;             // 0x1c size in bytes (class 1) [C]
    unsigned int flags;     // 0x20 0x200 has seg key, 0x1000 TLS, 0x2000 c2-created, 0x4000 dynamic init [C]
    unsigned char f24[4];
    unsigned int key;       // 0x28 front-end key; bucket = key & 0x3ff [C] symtablook
    int   feType;           // 0x2c FE type index [C]
    unsigned char cls;      // 0x30 IL record class: 1 data, 3 label, 4 function, 5, 9 segment, 0x21 alias [C]
    unsigned char subcls;   // 0x31 [C] ('&' = 0x26 for c2-created data)
    unsigned char fl32;     // 0x32 0x10: created with param_3 == 0 in newsym [C]
    unsigned int aliasKey;  // 0x33 class 0x21: key of the real symbol [C]
    unsigned int attr;      // 0x37 bits 0-4 FE basetype, 5-8 segclass, 10 dllimport, 14-16 sclass
                            //      (1 auto, 3 param), 25-28 alignment log2 [C]
    unsigned int attr2;     // 0x3b bit 4 explicit alignment [C]
    unsigned char rest[99 - 0x3f];
};
#pragma pack(pop)
typedef char chk_SSR_DATA[sizeof(struct SSR) == 99 ? 1 : -1];

/* Function-local and global symbol tables: 0x400 buckets, key & 0x3ff (_Symtab0 global, _Symtab = CurFunc+0x14,
 * getmem(0, 0x1000) in RdrReadProc). [C] */
#define SSR_BUCKETS 0x400

/* Value-number hash entry (hash.obj).  _HshTable has 101 buckets (HshGetKey 0x10b5f9b0: % 0x65). [C] */
typedef struct HSH {
    struct HSH* next;       // 0x00 [C]
    int   opcode;           // 0x04 [C]
    TY    ty;               // 0x08 [C]
    unsigned short pad;
    void* srcs;             // 0x0c source list (HshUseSrcList) [C]
    SYM*  var;              // 0x10 hash var holding the value (SymMakeHashVar) [C]
} HSH;
typedef char chk_HSH[sizeof(HSH) == 0x14 ? 1 : -1];

#endif
