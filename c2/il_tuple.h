// c2.dll IL tuples (tuple.obj, used everywhere).  Layouts recovered from the code; see docs/c2/il_tuple.md.
// Every claim there carries a VA; this header only states the result.
//
// One allocation type ("tuple") is used for everything that lives in the code stream and for operands:
// instructions, labels, blocks, pragmas, entry/exit, leaves (operands) and small list nodes. The byte at
// +0x08 is the KIND (TK_*), which selects the size (TupKindSize[kind], 0x10cec5b8) and the layout.
// The int at +0x04 is the OPCODE: one numbering space for x86 machine opcodes (1..0x272, names in
// Opcode_name 0x10cdf220), IL opcodes (0x274 OPILLEGAL .. 0x313) and MSIL opcodes (0x315.. 0x477),
// names in TupOpcodeName (0x10ceb3d8).  Leaves use the OP* operand opcodes 0x275..0x289.
//
// Sizes in comments are TupKindSize (CONFIRMED by the table).  Fields marked ? are unknown.
#ifndef IL_TUPLE_H
#define IL_TUPLE_H

struct SYM;   // see il_sym (symbol records; RegSym[] is an array of 0x60-byte SYMs at 0x10d09f70)
struct BB;    // see il_flowgraph (basic block; TK_BLOCK +0x20 and instr +0x24 point to one)
struct SBV;   // bitvect.h

// ---- kinds (byte +0x08) --------------------------------------------------------------------------------
enum TK {
    TK_0          = 0,   // 12 bytes; never allocated by TupAlloc in the binary (no `mov bl,0` before a call)
    // leaves (operands): mask 0x1ffe = kinds 1..12 ("is a leaf" test in TupAppendSrc 10bf2430 etc.)
    TK_REG        = 1,   // 32  OPREG                         TupMakeReg 10bf1de0, TupMakeTmpReg 10bf4db0
    TK_SYM        = 2,   // 32  OPLOCAL/OPGLOBAL (memory var) TupMakeSym 10bf1e70, TupMakeSymSimple 10bf1ea0
    TK_DATAADDR   = 3,   // 32  address of a data symbol      TupMakeDataAddr 10bf1e10 (type = TyPtrType)
    TK_CODEADDR   = 4,   // 32  OPEXTERNAL/OPINTERNAL         TupMakeCodeAddr 10bf1e40; branch targets
    TK_EA         = 5,   // 52  address expression (lea-like) TupMakeEa 10bf1ed0
    TK_INDIR      = 6,   // 52  memory reference              TupMakeIndir 10bf1f70
    TK_ICONST     = 7,   // 32  OPICONST                      TupMakeIntConst 10bf1d00
    TK_8          = 8,   // 28  (no constructor found; OPSCONST?)
    TK_FCONST     = 9,   // 36  OPFCONST                      TupMakeFloatConst 10bf1db0
    TK_TEXT       = 10,  // 28  OPTEXT                        RdrGetTuples 10bce2a0
    TK_REGSET     = 11,  // 28  OPREGSET                      TupMakeRegSet 10bf1d40
    TK_SYMSET     = 12,  // 28  OPSYMSET (points-at set, "PAS") TupMakeSymSet 10bf1d60
    // instructions (+0x09 bit 0 set by every constructor below)
    TK_INSTR      = 13,  // 48  TupMakeInstr 10bf3540, Unary 10bf3810, Binary 10bf39f0, Ternary, MultiSrc
    TK_MBINSTR    = 14,  // 48  TupMakeMbUnary 10bf38c0 (multi-byte/struct move)
    TK_CALL       = 15,  // 64  TupMakeCall 10bf43b0, TupChangeToCall 10bf4480
    TK_RETURN     = 16,  // 52  TupMakeReturn 10bf4610
    TK_QUESTION   = 17,  // 52  TupMakeQuestion 10bf3d00 (OPQUESTION, a ? b : c)
    TK_BRANCH     = 18,  // 60  TupMakeBranch 10bf4850
    TK_INTRINSIC  = 19,  // 64  TupMakeIntrinsic 10bf46e0 (OPINTRINSIC)
    TK_SWITCH     = 20,  // 64  TupMakeSwitch 10bf4980
    TK_EHINSTR    = 21,  // 52  OPSIDEEFFECT, OPEHTRY, OPPUSHSTATE, OPNEWSTATE, OPASSUME, OPPROBE (TupMakeProbe 10bf4b40)
    TK_TUPLIST    = 22,  // 56  TupMakeTupList 10bf4a30, TupMakeTupListFromStream 10bf4a60 (OPTUPLIST)
    // stream markers (not instructions: +0x09 bit 0 clear)
    TK_PRAGMA     = 23,  // 40  TupMakePragma 10bf4d20 (OPBLKSTART, OPPROLOGEND, OPUSERLABEL, OPINLINE...)
    TK_ENTRY      = 24,  // 44  OPENTRY (RdrEntry, MSILReadProc)
    TK_EXIT       = 25,  // 36  TupMakeExit 10bf4cf0 (OPEXIT)
    TK_BLOCK      = 26,  // 44  TupMakeBlock 10bf4b90 (OPBLOCK)
    TK_LABEL      = 27,  // 56  TupMakeLabel 10bf4bb0 (OPLABEL)
    TK_SPLITPOINT = 28,  // 44  ColMakeSplitPoint (OPSPLITPOINT; register allocator)
    // small list nodes (never in the stream)
    TK_BRLIST     = 29,  // 24  label's list of referencing branches/cases  TupAddToBranchList 10bf2c80
    TK_CASE       = 30,  // 32  switch case node                            TupMakeCaseListNext 10bf2350
    TK_CCLIST     = 31,  // 16  branch's list of condition-code setters     TupMakeCondSetterList 10bf2290
    TK_COUNT      = 32
};
#define TK_LEAF_MASK   0x1ffe   // kinds 1..12
#define TK_MEMREF_MASK 0x0060   // kinds 5,6 (have base/index register leaves)
#define TK_SYMREF_MASK 0x0006   // kinds 1,2 (+0x18 is a SYM*)
#define TK_VOLMASK     0x007e   // kinds 1..6 (leaf +0x14 bit 0x40 = volatile, TupHasVolatile 10bf0ca0)

// ---- opcodes (int +0x04), selected; full list in docs/c2/il_tuple.md -----------------------------------
enum {
    OP_MOV = 0x001, OP_PUSH = 0x00d, OP_POP = 0x00c, OP_LEA = 0x012, OP_ADD = 0x02d, OP_SUB = 0x032,
    OP_JCC = 0x1c6, OP_JMP = 0x1c8, OP_CALLX86 = 0x1c9, OP_MACH_LAST = 0x273,   // "_last"
    OPILLEGAL = 0x274, OPICONST = 0x275, OPSCONST, OPFCONST, OPTEXT, OPREG /*0x279*/, OPLOCAL, OPGLOBAL,
    OPBASED /*0x27c*/, OPINDEXED, OPLOCALSCALED, OPSCALED, OPSYMOFF /*0x280*/, OPSYMSEG, OPSEGOFF,
    OPEXTERNAL /*0x283*/, OPINTERNAL, OPLABOFF, OPPCREL, OPFRAMESIZE, OPREGSET /*0x288*/, OPSYMSET,
    OPASSIGN = 0x28d, OPLOAD = 0x28f, OPSTORE, OPCONVERT, OPADD = 0x2a5, OPSUB, OPMUL, OPCMP = 0x2b6,
    OPCALL = 0x2be, OPBRANCH, OPGOTO, OPSWITCH = 0x2c9, OPQUESTION = 0x2cb, OPINTRINSIC, OPTUPLIST,
    OPSIDEEFFECT = 0x2d9, OPPUSHSTATE = 0x2db, OPEHTRY = 0x2df, OPASSUME = 0x2ef, OPPROBE = 0x2f1,
    OPLABEL = 0x2f2, OPBLOCK, OPENTRY, OPEXIT, OPSPLITPOINT, OPUSERLABEL = 0x300, OP_LIMIT_ = 0x314,
    OP_FIRSTWVM = 0x315, OP_LASTWVM = 0x477
};

// IL condition codes (instr +0x0a low nibble for TK_BRANCH; TK_QUESTION +0x30).  TupCCEncode 0x10cec6e0 maps
// them to x86 cc numbers (CondCodeName 0x10ce2b68), TupCCInverse 0x10cec638 negates, TupCCReverse 0x10ceb0a4
// swaps operands, TupCCUnsigned 0x10cead14 makes signed compares unsigned.
enum CC { CC_NONE, CC_EQ, CC_NE, CC_LT, CC_GT, CC_LE, CC_GE, CC_ULT, CC_UGT, CC_ULE, CC_UGE,
          CC_S, CC_NS, CC_P, CC_NP, CC_O, CC_NO };

// Type word (+0x0a, leaves and most instructions): low 12 bits = size in bytes, high nibble = class
// (TyBase 0x10ceb298; 1 signed int, 2 unsigned int, 5 x87 float, 0xc..0xf MMX/SSE; 0x8000 for set leaves).
#define TY_SIZE(t)  ((t) & 0xfff)
#define TY_CLASS(t) ((unsigned short)(t) >> 12)

// ---- common header, all kinds --------------------------------------------------------------------------
typedef struct TUPHDR {
    struct TUPLE* next;          // 0x00  stream link (instrs/markers), operand-list link (leaves), list link (nodes);
                                 //       free-list link while free (TupFree 10bf0a60)
    unsigned opcode;             // 0x04
    unsigned char kind;          // 0x08  TK_*
    unsigned char iflags;        // 0x09  bit0 = is an instruction (TupFindNextInstr 10bf5360); bit3 = non-local
                                 //       branch (OPCATCHRET..OPLEAVE, leave; TupMakeBranch 10bf4850); others ?
    unsigned short type;         // 0x0a  type word (see TY_*); TK_BRANCH: low nibble = CC, +0x0b bit0 toggled by
                                 //       TupInvertCBranchCondCode 10bf7380
} TUPHDR;
typedef char chk_TUPHDR[sizeof(TUPHDR) == 0xc ? 1 : -1];

// ---- leaves --------------------------------------------------------------------------------------------
// +0x14 lflags: 0x0f scale log2 (memrefs); 0x10 attached to an operand list (attach copies if already set:
//   TupUseLeaf 10bf1cd0); 0x20 is an address component (base/index of a memref, TupMakeEa); 0x40 volatile
//   (TK_VOLMASK kinds) / "volatile PAS" (symsets, TupRemoveVolatilePASes 10bf0d50); 0x80 ?
// +0x15 lflags2: 0x07 segment override (MdPrintOperand 10c50948); 0x20 memref registers detached
//   (TupDetachInstrMemRefRegs 10bf2a60); 0x08/0x10/0x40/0x80 used by optimizer/RA (?).
typedef struct LEAFHDR {
    TUPHDR h;                    // 0x00
    int f0c;                     // 0x0c  ?
    int stack_bias;              // 0x10  ESP-relative frame operands: written by MdmSetOperandStackLevels 10c56170,
                                 //       subtracted from the frame offset when printed (MdPrintOperand 10c50c7d)
    unsigned char lflags;        // 0x14
    unsigned char lflags2;       // 0x15
    unsigned short f16;          // 0x16  ?
} LEAFHDR;
typedef char chk_LEAFHDR[sizeof(LEAFHDR) == 0x18 ? 1 : -1];

typedef struct TREG {            // TK_REG, opcode OPREG (0x279)
    LEAFHDR l;
    struct SYM* sym;             // 0x18  pseudo register / temp (sym+0x14 = its defining tuple: TupMakeTmpCall 10bf51b0)
    struct SYM* reg;             // 0x1c  physical register = &RegSym[n] (n = reg->+0x1c, names at 0x10cec7b8);
                                 //       equals sym before allocation (TupMakeTmpReg); TupFindReg 10bf5d50 matches it
} TREG;
typedef char chk_TREG[sizeof(TREG) == 32 ? 1 : -1];

typedef struct TSYM {            // TK_SYM / TK_DATAADDR / TK_CODEADDR: OPLOCAL, OPGLOBAL, OPEXTERNAL, OPINTERNAL
    LEAFHDR l;
    struct SYM* sym;             // 0x18  (code addr of a label: sym+0x30 == 3 and sym+0x33 = the TK_LABEL tuple)
    int f1c;                     // 0x1c  ?
} TSYM;
typedef char chk_TSYM[sizeof(TSYM) == 32 ? 1 : -1];

typedef struct TICONST {         // TK_ICONST, OPICONST
    LEAFHDR l;
    __int64 value;               // 0x18  normalized by TupFixIval 10bf7210; compared as 64-bit (TupCmpLeafs 10bf6d20)
} TICONST;
typedef char chk_TICONST[sizeof(TICONST) == 32 ? 1 : -1];

#pragma pack(push, 4)
typedef struct TFCONST {         // TK_FCONST, OPFCONST
    LEAFHDR l;
    unsigned value[3];           // 0x18  10-byte long double + pad (TupMakeFloatConst copies 3 dwords)
} TFCONST;
#pragma pack(pop)
typedef char chk_TFCONST[sizeof(TFCONST) == 36 ? 1 : -1];

typedef struct TSET {            // TK_REGSET / TK_SYMSET / TK_TEXT / TK_8
    LEAFHDR l;
    unsigned value;              // 0x18  REGSET: set value; SYMSET: PAS index (bit set in a global SBV); TEXT: ptr
} TSET;
typedef char chk_TSET[sizeof(TSET) == 28 ? 1 : -1];

typedef struct TMEM {            // TK_EA (address) / TK_INDIR (memory): OPBASED..OPPCREL addressing forms
    LEAFHDR l;
    struct SYM* sym_f18;         // 0x18  ? (not set by TupMakeEa/TupMakeIndir)
    unsigned pas;                // 0x1c  INDIR: alias (PAS) index, compared when FTupCmpIndirPasIndex
    unsigned char align;         // 0x20  INDIR: alignment log2 (MscRestrictAlign), compared when FTupCmpIndirAlign
    unsigned char pad21[3];
    struct SYM* sym;             // 0x24  base symbol (NULL = none)
    int disp;                    // 0x28  displacement
    struct TUPLE* base;          // 0x2c  base register leaf (TK_REG, lflags 0x20), shared with the instr's src list
    struct TUPLE* index;         // 0x30  index register leaf; scale = 1 << (lflags & 0xf)
} TMEM;
typedef char chk_TMEM[sizeof(TMEM) == 52 ? 1 : -1];

// ---- instructions and stream markers --------------------------------------------------------------------
typedef struct INSTRHDR {        // kinds 13..22, also the head of 23..28
    TUPHDR h;
    int f0c;                     // 0x0c  ?
    struct TUPLE* prev;          // 0x10  stream back link
    unsigned short line;         // 0x14  line offset (from global LineOffset 0x10d0d6fc at creation)
    unsigned short f16;          // 0x16  ?
    void* region;                // 0x18  region (TupGetRegion 10bf78b0; instrs and labels)
    unsigned short seqno;        // 0x1c  number from TupNumberTuplesInRange 10bf72f0; byte reused as encoded
                                 //       length by EncSetOffsets 10b24480
    unsigned short f1e;          // 0x1e  ?
    void* aux20;                 // 0x20  BLOCK: BB*; EXIT/PRAGMA: operand; PROBE: probe record; ENTRY: function
                                 //       info; instr: Pogo branch counts (LiPrintInstr 10b89f70)
    void* bb_or_label;           // 0x24  instr: owning BB (TupSetInstrBlock 10bf7330); LABEL: label SYM*;
                                 //       ENTRY: formal parameter list
} INSTRHDR;
typedef char chk_INSTRHDR[sizeof(INSTRHDR) == 0x28 ? 1 : -1];

typedef struct TINSTR {          // TK_INSTR / TK_MBINSTR (48)
    INSTRHDR i;
    struct TUPLE* src;           // 0x28  source operand list (leaves linked through +0x00)
    struct TUPLE* dst;           // 0x2c  destination operand list
} TINSTR;
typedef char chk_TINSTR[sizeof(TINSTR) == 48 ? 1 : -1];

typedef struct TCALL {           // TK_CALL (64); src[0] = call target, dst = result
    TINSTR x;
    int f30;                     // 0x30  ?
    void* descr;                 // 0x34  call descriptor (read by TupGetCallSignature 10bf3fb0)
    int f38;                     // 0x38  ?
    unsigned short f3c;          // 0x3c  ?
    unsigned char callflags;     // 0x3e  constructor argument (TupMakeCall, TupChangeToCall)
    unsigned char f3f;
} TCALL;
typedef char chk_TCALL[sizeof(TCALL) == 64 ? 1 : -1];

typedef struct TRETURN { TINSTR x; int f30; } TRETURN;                    // 52
typedef char chk_TRETURN[sizeof(TRETURN) == 52 ? 1 : -1];

typedef struct TQUESTION { TINSTR x; unsigned char cc; char pad[3]; } TQUESTION;   // 52, +0x30 condition
typedef char chk_TQUESTION[sizeof(TQUESTION) == 52 ? 1 : -1];

typedef struct TBRANCH {         // TK_BRANCH (60); src[0] = target (TK_CODEADDR), src[1] = condition operand
    TINSTR x;
    struct TUPLE* ccsetters;     // 0x30  TK_CCLIST list
    int f34, f38;                // 0x34  ?
} TBRANCH;
typedef char chk_TBRANCH[sizeof(TBRANCH) == 60 ? 1 : -1];

typedef struct TINTRIN {         // TK_INTRINSIC (64)
    TINSTR x;
    unsigned short intrin;       // 0x30  intrinsic number (0x6eb turns the tuple into an OPCALL in TupFree)
    unsigned short f32;
    int f34, f38, f3c;
} TINTRIN;
typedef char chk_TINTRIN[sizeof(TINTRIN) == 64 ? 1 : -1];

typedef struct TSWITCH {         // TK_SWITCH (64); src[0] = selector
    TINSTR x;
    struct TUPLE* deflt;         // 0x30  default label tuple (registered in its branch list)
    struct TUPLE* cases;         // 0x34  TK_CASE list
    int f38, f3c;
} TSWITCH;
typedef char chk_TSWITCH[sizeof(TSWITCH) == 64 ? 1 : -1];

typedef struct TEHINSTR { TINSTR x; void* aux; } TEHINSTR;                 // 52, +0x30 EH info / OPASSUME list
typedef char chk_TEHINSTR[sizeof(TEHINSTR) == 52 ? 1 : -1];

typedef struct TTUPLIST { TINSTR x; struct TUPLE* list; int f34; } TTUPLIST; // 56, +0x30 detached sub-stream
typedef char chk_TTUPLIST[sizeof(TTUPLIST) == 56 ? 1 : -1];

typedef struct TPRAGMA { INSTRHDR i; } TPRAGMA;                              // 40
typedef char chk_TPRAGMA[sizeof(TPRAGMA) == 40 ? 1 : -1];
typedef struct TENTRY { INSTRHDR i; int f28; } TENTRY;                       // 44
typedef char chk_TENTRY[sizeof(TENTRY) == 44 ? 1 : -1];
typedef struct TEXIT { TUPHDR h; int f0c; struct TUPLE* prev; unsigned short line, f16; int f18, f1c;
                       int value; } TEXIT;                                   // 36, +0x20 value
typedef char chk_TEXIT[sizeof(TEXIT) == 36 ? 1 : -1];
typedef struct TBLOCK { INSTRHDR i; int f28; } TBLOCK;                       // 44, +0x20 = BB*
typedef char chk_TBLOCK[sizeof(TBLOCK) == 44 ? 1 : -1];

typedef struct TLABEL {          // TK_LABEL (56)
    INSTRHDR i;                  // +0x24 = label SYM* (sym+0x33 points back; sym+0x3b = reference count)
    struct TUPLE* refs;          // 0x28  TK_BRLIST of branches/cases targeting it; head->tail at +0x14
    struct TUPLE* aliases;       // 0x2c  other labels merged into this one (TupRemoveLabel 10bf1070)
    int f30, f34;
} TLABEL;
typedef char chk_TLABEL[sizeof(TLABEL) == 56 ? 1 : -1];

typedef struct TSPLIT { INSTRHDR i; int f28; } TSPLIT;                       // 44, +0x20 = SBV*
typedef char chk_TSPLIT[sizeof(TSPLIT) == 44 ? 1 : -1];

// ---- list nodes ------------------------------------------------------------------------------------------
typedef struct TBRLIST {         // TK_BRLIST (24)
    TUPHDR h;                    // h.next = next node
    struct TUPLE* tup;           // 0x0c  branch / switch tuple, or a TK_CASE node
    int f10;
    struct TUPLE* tail;          // 0x14  valid in the head node only
} TBRLIST;
typedef char chk_TBRLIST[sizeof(TBRLIST) == 24 ? 1 : -1];

typedef struct TCASE {           // TK_CASE (32)
    TUPHDR h;                    // h.next = next case
    int v0c;                     // 0x0c  case value (third argument of TupMakeCaseListNext)
    int v10;                     // 0x10  case value (second argument), with v0c a 64-bit value or a range (?)
    struct TUPLE* label;         // 0x14  target label tuple
    struct TUPLE* sw;            // 0x18  owning switch
    int f1c;
} TCASE;
typedef char chk_TCASE[sizeof(TCASE) == 32 ? 1 : -1];

typedef struct TCCLIST { TUPHDR h; struct TUPLE* setter; } TCCLIST;        // 16, +0x0c = cc-setting instr
typedef char chk_TCCLIST[sizeof(TCCLIST) == 16 ? 1 : -1];

// The generic handle used by all Tup* functions.
typedef struct TUPLE {
    union {
        TUPHDR h; LEAFHDR leaf; TREG reg; TSYM sym; TICONST icon; TFCONST fcon; TSET set; TMEM mem;
        INSTRHDR ins; TINSTR instr; TCALL call; TBRANCH br; TSWITCH sw; TINTRIN intrin; TLABEL label;
        TBRLIST brl; TCASE cs; TCCLIST ccl;
    } u;
} TUPLE;   // biggest kinds are 64 bytes (CALL, INTRINSIC, SWITCH)
typedef char chk_TUPLE[sizeof(TUPLE) == 64 ? 1 : -1];

extern int TupKindSize[TK_COUNT];          // 0x10cec5b8
extern TUPLE* TupSizeFreeList[];           // 0x10d430c0, indexed by byte size
extern const char* TupOpcodeName[0x478];   // 0x10ceb3d8
extern const char* Opcode_name[0x274];     // 0x10cdf220 (machine opcodes only)
extern signed char Opcode_oprnum[];        // 0x10cdfbf0  operands printed
extern unsigned char Opcode_byte2[];       // 0x10cdfe70  ModRM /digit (reg field << 3)
extern unsigned char Opcode_opbyte[][6];   // 0x10ce00f0  opcode bytes, one per form
extern unsigned char Opcode_form[][6];     // 0x10ce0fa8  encoding form ids
extern unsigned Opcode_dope[];             // 0x10ce1e60  property bits (0x800 dst printed first, 0x100 prefix,
                                           //             0x1 x87, 0x1000 commutative?; see doc)
extern signed char Opcode_numdsts[];       // 0x10ce2830  number of dsts (100 = variable)
#endif
