// agrammar.obj: the inline assembler's grammar: a yacc-generated LALR(1) parser (asm_yyparse) over the tokens asm_yylex
// produces, with the semantic actions that build s_atree operand trees and drive the assembler (Assemble, SetOpcodes...).
// The parse tables are the original's, read from the image; the six-line yacc skeleton is standard (yypact/yytable/
// yycheck/yydefact/yyr1/yyr2/yypgoto, plus an exception table for default reductions and a table of error-recovery
// states). Status: src/c1/agrammar.md.
#include "c1.h"

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
struct Id_t { unsigned int m_unk0; char* m_name; unsigned int m_flags; };
class spId_t { public: Id_t* m_id; };
enum e_token_t { };
enum PRAGMA_TYPE { };
struct s_atree { short m_kind; unsigned char m_x2[2]; long m_val; long m_reg; };
struct s_opnd { Symbol_t* m_sym; long m_off; unsigned char m_flags; unsigned char m_pad9[3]; };
struct s_opndinfo { s_opnd* m_op; };

union s_lextype { int w[10]; };                       // the semantic value of a token or nonterminal, 0x28 bytes
class Token {                                         // an assembler token: the token number and its value
public:
    int m_tok;
    int m_pad;
    s_lextype m_val;
};
C1_SIZE(s_lextype, 0x28);

class Symbol_t {
public:
    unsigned char m_pad[0x18];
    Type_t const* m_type;                             // +0x18
};
class Type_t {
public:
    Type_t const* getMostBasicType() const;                                                 // 0x10a05e80
    Symbol_t* getUDTTag() const;                                                            // 0x10a265b0
    unsigned long getSizeofAllocation() const;                                              // 0x10a31ac0
};

extern s_lextype yyval;                                                                    // 0x10aa4900
extern Token gNoToken;                                                                     // 0x10abc590
extern char const* const MLTable[];                                                        // 0x10a746f0
extern unsigned int const Tokstrings_optype[];                                             // 0x10a767d0
extern signed char sizeof_bt[];                                                            // 0x10a7524c
extern unsigned char const AsmSizeOfPtr[];                                                 // 0x10a71d6e
extern Type_t const* gTypeVarargFn;                                                        // 0x10a8a5bc
extern Symbol_t* EsuSym;                                                                   // 0x10ab89e4
extern bool SawPTR;                                                                        // 0x10ab6321
extern int NumOperands;                                                                    // 0x10abb2e8
extern int NeedOperand;                                                                    // 0x10abb2f0
extern int AbsPTR;                                                                         // 0x10abb2f4
extern int SawPeriod;                                                                      // 0x10abb2f8
extern int InBracket;                                                                      // 0x10abb2fc
extern int CurlyCount;                                                                     // 0x10abb300
extern s_opndinfo* pCurrentOperand;                                                        // 0x10ab9b24

Token const* __fastcall asm_yylex();                                                       // 0x10a68fa0
void __fastcall freemem(lifetime_e);                                                       // 0x10a01d70
void __fastcall op_pragma(PRAGMA_TYPE);                                                    // 0x10a3d2a0
void __fastcall AsmDefineLabel(spId_t);                                                    // 0x10a29fe0
int __fastcall AsmExitEol(e_token_t);                                                      // 0x10a69480
void __fastcall ClearInstruction();                                                        // 0x10a69500
s_opndinfo* __fastcall ResetOperand(int);                                                  // 0x10a69590
void __fastcall SetOpcodes(short);                                                         // 0x10a695e0
void __fastcall AsmPTR(unsigned char);                                                     // 0x10a69610
void __fastcall JmpMCode(short);                                                           // 0x10a69690
long __fastcall AsmTypeOpr(Symbol_t*);                                                     // 0x10a696f0
long __fastcall AsmLengthOpr(Symbol_t*);                                                   // 0x10a69730
unsigned char __fastcall AsmSetSize(long);                                                 // 0x10a69760
long __fastcall AsmStructOffset(Id_t*);                                                    // 0x10a697d0
Symbol_t* __fastcall AsmSearchSymbol(Id_t*, int);                                          // 0x10a69a00
int __fastcall AsmContext();                                                               // 0x10a69ae0
void __cdecl asm_error(ErrorNumber, ...);                                                  // 0x10a69bc0
void __fastcall Directive(short, long);                                                    // 0x10a69c40
void __fastcall Assemble();                                                                // 0x10a6bf20
s_atree* __fastcall AsmConstOp(short, s_atree*, s_atree*);                                 // 0x10a6c0f0
s_atree* __fastcall AsmScaleOp(short, s_atree*, s_atree*);                                 // 0x10a6c3e0
s_atree* __fastcall AsmOp(short, s_atree*, s_atree*);                                      // 0x10a6c4b0
s_atree* __fastcall AsmConstUnOp(short, s_atree*);                                         // 0x10a6c5e0
s_atree* __fastcall AsmConstVal(long);                                                     // 0x10a6c6a0
s_atree* __fastcall AsmSymbol(Id_t*);                                                      // 0x10a6c6c0
s_atree* __fastcall AsmColonOpr(short, s_atree*);                                          // 0x10a6c880
s_atree* __fastcall AsmSegOpr(s_atree*);                                                   // 0x10a6c910
s_atree* __fastcall AsmOffsetOpr(s_atree*);                                                // 0x10a6c970
s_atree* __fastcall Register(short);                                                       // 0x10a6cba0
s_atree* __fastcall FloatReg(short, long);                                                 // 0x10a6cc80
__declspec(noreturn) void __cdecl fatal(FatalNumber n);                                    // 0x10a508b0

// the parser's state
static Token const* g_lookahead = &gNoToken;                                               // 0x10a8980c (yychar)
static int yynerrs;                                                                        // 0x10a89810
static short yyerrflag;                                                                    // 0x10a89814
static short yyss[151];                                                                    // 0x10ab99f8 the state stack
static s_lextype yyvs[150];                                                                // 0x10ab9b28 the value stack

// the tables
static short yypact[140] = {
    -32, -32, -1000, 42, 39, -12, -1000, -1000, -1000, -1000, -28, 61,
    -1000, -45, -43, -1000, -41, -1000, -1000, -1000, -1000, -1000, -18, 1,
    -1000, -1000, -1000, 59, -1000, 172, 6, 1, 1, 1, 1, 1,
    1, 55, -31, -14, -16, -1000, -1000, -1000, -30, 1, 80, 78,
    8, 7, 51, -1000, -1000, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1000, 37,
    19, -1000, 137, 54, 54, 54, 54, 54, 1, -37, -1000, -1000,
    -1000, -1000, -1000, -1000, -1000, 54, 1, 1, 1, -1000, 1, -1000,
    -1000, 1, 1, 57, 57, 197, 197, 225, 66, 66, 66, 66,
    66, 66, 57, 57, 57, 111, 111, 18, 1, -1000, -1000, 1,
    -1000, 54, 48, 54, 54, 54, 54, 102, -1000, -1000, 1, 1,
    172, -1000, -1000, -1000, -1000, 0, 0, 0,
};
static unsigned short yytable[261] = {
    6, 29, 30, 28, 19, 20, 21, 15, 122, 84, 32, 83,
    82, 85, 88, 35, 40, 36, 45, 17, 44, 39, 38, 33,
    34, 94, 92, 25, 87, 51, 86, 31, 11, 74, 73, 75,
    76, 77, 78, 79, 37, 46, 49, 48, 47, 43, 41, 42,
    89, 72, 71, 95, 93, 70, 118, 99, 100, 101, 102, 103,
    104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115,
    117, 9, 66, 69, 8, 64, 65, 133, 96, 80, 73, 121,
    69, 81, 52, 18, 67, 68, 53, 54, 70, 123, 124, 125,
    91, 126, 90, 127, 119, 70, 128, 58, 59, 60, 61, 62,
    63, 57, 66, 97, 55, 64, 65, 56, 116, 131, 129, 66,
    69, 132, 64, 65, 67, 68, 53, 54, 2, 69, 7, 134,
    135, 136, 130, 53, 54, 70, 58, 59, 60, 61, 62, 63,
    57, 66, 70, 55, 64, 65, 56, 98, 27, 16, 26, 69,
    23, 14, 22, 67, 68, 53, 54, 13, 12, 10, 5, 3,
    120, 1, 50, 24, 70, 58, 59, 60, 61, 62, 63, 57,
    66, 0, 55, 64, 65, 56, 0, 0, 0, 0, 69, 0,
    0, 0, 67, 68, 53, 54, 58, 59, 60, 61, 62, 63,
    57, 66, 0, 70, 64, 65, 0, 0, 0, 0, 0, 69,
    0, 0, 0, 67, 68, 53, 54, 0, 4, 0, 58, 59,
    60, 61, 62, 63, 70, 66, 0, 0, 64, 65, 0, 0,
    0, 0, 0, 69, 0, 0, 0, 67, 68, 53, 54, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 70,
};
static short yycheck[140] = {
    -1000, -5, -6, -7, 256, -8, 32, -6, 34, 34, -9, 44,
    -10, -11, -13, 35, -16, 47, 26, 49, 48, 47, -12, -14,
    -1, 45, -15, -17, -18, -2, -3, 30, 9, 22, 23, 14,
    16, 39, 21, 20, 15, 45, 46, 44, 19, 17, 40, 43,
    42, 41, -4, 28, 27, 24, 25, 10, 13, 7, 1, 2,
    3, 4, 5, 6, 11, 12, 8, 22, 23, 18, 35, 44,
    43, 28, -2, -3, -3, -3, -3, -3, 26, 30, 43, 42,
    40, 44, 44, 44, 44, -3, 18, 18, 18, 44, 18, 44,
    29, -23, -19, -2, -2, -2, -2, -2, -2, -2, -2, -2,
    -2, -2, -2, -2, -2, -2, -2, -2, -22, 35, 35, -24,
    31, -3, 45, -3, -3, -3, -3, -2, -18, -2, -20, -21,
    -2, 31, 29, -2, -2, 0, 0, 0,
};
static short yydefact[140] = {
    6, -2, 1, 0, 0, 8, 7, 2, 3, 4, -2, 0,
    5, 0, 0, 16, 20, 21, 9, 11, 13, 22, 17, 23,
    12, 18, 14, 24, 25, 28, 52, 0, 0, 0, 0, 0,
    0, 71, 0, 0, 0, 66, 67, 68, 0, 0, 0, 0,
    0, 0, 0, 80, 26, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 50, 0,
    0, 82, 0, 54, 55, 56, 57, 58, 0, 0, 60, 61,
    62, 63, 64, 65, 69, 70, 0, 0, 0, 77, 0, 78,
    79, 0, 0, 29, 30, 31, 32, 33, 34, 35, 36, 37,
    38, 39, 40, 41, 42, 43, 44, 45, 0, 46, 48, 0,
    53, 59, 0, 73, 74, 75, 76, 0, 27, 51, 0, 0,
    83, 72, 81, 47, 49, 0, 3, 34,
};
static short yyr1[84] = {
    0, 5, 5, 6, 6, 7, 8, 8, 9, 9, 10, 12,
    10, 14, 10, 11, 11, 1, 1, 13, 13, 16, 16, 15,
    15, 17, 19, 17, 18, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 20, 2,
    21, 2, 22, 2, 2, 3, 3, 3, 3, 3, 3, 3,
    3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
    3, 3, 3, 3, 3, 3, 3, 3, 23, 3, 24, 4,
};
static unsigned short yyr2[84] = {
    0, 1, 2, 2, 2, 3, 0, 1, 0, 2, 0, 0,
    4, 0, 4, 0, 1, 0, 1, 0, 1, 1, 2, 0,
    1, 1, 0, 4, 1, 3, 3, 3, 3, 3, 3, 3,
    3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 0, 5,
    0, 5, 0, 4, 1, 3, 2, 2, 2, 2, 2, 3,
    2, 2, 2, 2, 2, 2, 1, 1, 1, 2, 2, 1,
    4, 3, 3, 3, 3, 2, 2, 2, 0, 4, 0, 4,
};
static unsigned short yypgoto[25] = {
    0, 171, 1, 2, 170, 169, 128, 167, 166, 165, 164, 163,
    158, 157, 156, 154, 153, 152, 3, 151, 134, 117, 116, 111,
    100,
};
static short yyexc[9] = {
    3, 34, 8,
    4, 34, 9,
    -1000, 0, 0,
};
static short yyexca[1404] = {
    0, -1, 34, 6, 35, 6, 44, 6, 47, 6, 48, 6,
    49, 6, -2, 0, 48, 19, 49, 15, -2, 10, 19988, 4264,
    19980, 4264, 19972, 4264, 19964, 4264, 19956, 4264, 19948, 4264, 19940, 4264,
    19932, 4264, 19920, 4264, 19908, 4264, 19900, 4264, 19892, 4264, 19884, 4264,
    19876, 4264, 19868, 4264, 19856, 4264, 19844, 4264, 19836, 4264, 19828, 4264,
    19820, 4264, 19812, 4264, 19804, 4264, 19792, 4264, 19784, 4264, 19780, 4264,
    19772, 4264, 19764, 4264, 19756, 4264, 19748, 4264, 20244, 4264, 19740, 4264,
    19732, 4264, 19724, 4264, 19716, 4264, 19708, 4264, 19700, 4264, 19692, 4264,
    19684, 4264, 19676, 4264, 19672, 4264, 19668, 4264, 19664, 4264, 19660, 4264,
    19656, 4264, 19652, 4264, 19648, 4264, 11080, 4264, 19644, 4264, 11076, 4264,
    19636, 4264, 19632, 4264, 19628, 4264, 19620, 4264, 19612, 4264, 19608, 4264,
    19604, 4264, 19592, 4264, 19580, 4264, 19568, 4264, 19556, 4264, 19544, 4264,
    19532, 4264, 19524, 4264, 19516, 4264, 19508, 4264, 19500, 4264, 19492, 4264,
    19484, 4264, 19476, 4264, 19468, 4264, 19460, 4264, 19452, 4264, 19444, 4264,
    19436, 4264, 19428, 4264, 19420, 4264, 19412, 4264, 19404, 4264, 19396, 4264,
    19388, 4264, 19380, 4264, 19368, 4264, 19360, 4264, 19348, 4264, 19336, 4264,
    19324, 4264, 19312, 4264, 19304, 4264, 19296, 4264, 19288, 4264, 19280, 4264,
    19272, 4264, 19264, 4264, 19260, 4264, 19252, 4264, 19244, 4264, 19236, 4264,
    19228, 4264, 19220, 4264, 19212, 4264, 19204, 4264, 19196, 4264, 19188, 4264,
    19180, 4264, 19172, 4264, 19164, 4264, 19156, 4264, 19148, 4264, 19140, 4264,
    19132, 4264, 19124, 4264, 19116, 4264, 19108, 4264, 19100, 4264, 19092, 4264,
    19084, 4264, 19076, 4264, 19068, 4264, 19060, 4264, 19052, 4264, 19044, 4264,
    19036, 4264, 19028, 4264, 19020, 4264, -11040, 4263, 19012, 4264, 19004, 4264,
    18996, 4264, 18988, 4264, 18980, 4264, 18972, 4264, 18964, 4264, 18956, 4264,
    18948, 4264, 18940, 4264, 18932, 4264, 18924, 4264, 18916, 4264, 18908, 4264,
    18900, 4264, 18892, 4264, 18884, 4264, 18876, 4264, 18868, 4264, 18860, 4264,
    18852, 4264, 18844, 4264, 18836, 4264, 18828, 4264, 18820, 4264, 18812, 4264,
    18804, 4264, 18796, 4264, 18788, 4264, 18780, 4264, 18776, 4264, 18772, 4264,
    18768, 4264, 18760, 4264, 18756, 4264, 18752, 4264, 18748, 4264, 18744, 4264,
    18740, 4264, 18736, 4264, 18728, 4264, 18720, 4264, 18712, 4264, 18704, 4264,
    18696, 4264, 18688, 4264, 18684, 4264, 18680, 4264, 19664, 4264, 19652, 4264,
    18676, 4264, 18672, 4264, 18664, 4264, 18660, 4264, 18652, 4264, 18644, 4264,
    18636, 4264, 18628, 4264, 18620, 4264, 18616, 4264, 18612, 4264, 18604, 4264,
    18596, 4264, 18588, 4264, 18580, 4264, 18572, 4264, 18564, 4264, 18560, 4264,
    18552, 4264, 18544, 4264, 18536, 4264, 18532, 4264, 18524, 4264, 18520, 4264,
    18512, 4264, 18504, 4264, 18500, 4264, 18492, 4264, 18484, 4264, -4296, 4263,
    18476, 4264, 18468, 4264, 18460, 4264, 18452, 4264, 18444, 4264, 18436, 4264,
    18428, 4264, 18420, 4264, 18412, 4264, 18404, 4264, 18396, 4264, 18388, 4264,
    18380, 4264, 18376, 4264, 18368, 4264, 18360, 4264, 18352, 4264, 18344, 4264,
    18336, 4264, 18332, 4264, 18328, 4264, 18320, 4264, 18312, 4264, 18304, 4264,
    18296, 4264, 18288, 4264, 18280, 4264, 18272, 4264, 18268, 4264, 18756, 4264,
    18260, 4264, 18252, 4264, 18244, 4264, 18236, 4264, 18232, 4264, 18224, 4264,
    18216, 4264, 18208, 4264, 18204, 4264, 18196, 4264, 18188, 4264, 18180, 4264,
    18172, 4264, 18164, 4264, 18156, 4264, 18148, 4264, 18144, 4264, 18136, 4264,
    18128, 4264, 18120, 4264, 18112, 4264, 18108, 4264, 18100, 4264, 18092, 4264,
    -4300, 4263, 18084, 4264, 18076, 4264, 18068, 4264, 18060, 4264, 18056, 4264,
    18048, 4264, 18040, 4264, 18032, 4264, 18024, 4264, 18016, 4264, 18008, 4264,
    18000, 4264, 17992, 4264, 17984, 4264, 17980, 4264, 17972, 4264, 17968, 4264,
    17960, 4264, 9508, 4264, -4332, 4263, 17952, 4264, 17944, 4264, 17936, 4264,
    17932, 4264, 17924, 4264, 17916, 4264, 17908, 4264, 17904, 4264, 17896, 4264,
    17892, 4264, 17888, 4264, 17884, 4264, 17880, 4264, 17876, 4264, 17872, 4264,
    17868, 4264, 17864, 4264, 17860, 4264, 18332, 4264, 18108, 4264, 17856, 4264,
    20228, 4264, 17852, 4264, 17848, 4264, 10916, 4264, 17844, 4264, 17840, 4264,
    17868, 4264, -4344, 4263, 17836, 4264, 17832, 4264, 17828, 4264, 17824, 4264,
    17820, 4264, 17816, 4264, 17864, 4264, 17812, 4264, 17808, 4264, 17804, 4264,
    17800, 4264, -11040, 4263, 17796, 4264, 20240, 4264, 17792, 4264, 17788, 4264,
    17780, 4264, 20156, 4264, 17776, 4264, 17772, 4264, 17768, 4264, 11012, 4264,
    17764, 4264, 11924, 4264, 11080, 4264, 17760, 4264, 17756, 4264, 17748, 4264,
    17740, 4264, 17732, 4264, 17724, 4264, 17720, 4264, 17712, 4264, 17704, 4264,
    17696, 4264, 17688, 4264, 17684, 4264, 17680, 4264, 17676, 4264, 17672, 4264,
    17668, 4264, 17664, 4264, 17660, 4264, 17656, 4264, 17648, 4264, 17644, 4264,
    17636, 4264, 17632, 4264, 17628, 4264, 17620, 4264, 17612, 4264, 20160, 4264,
    17608, 4264, 18604, 4264, 17600, 4264, 17592, 4264, 17584, 4264, 17576, 4264,
    17568, 4264, 17560, 4264, 17556, 4264, 17548, 4264, 17540, 4264, 17532, 4264,
    17524, 4264, 17516, 4264, 17508, 4264, 17500, 4264, 17492, 4264, 17484, 4264,
    17476, 4264, 17468, 4264, 17460, 4264, 17456, 4264, 17448, 4264, 17440, 4264,
    17432, 4264, 17428, 4264, 17420, 4264, 17412, 4264, 17404, 4264, 17396, 4264,
    17388, 4264, 17380, 4264, 17372, 4264, 17364, 4264, 17356, 4264, 17348, 4264,
    17340, 4264, 17332, 4264, 17324, 4264, 17316, 4264, 17308, 4264, 17300, 4264,
    17292, 4264, 17284, 4264, 17280, 4264, 17272, 4264, 17264, 4264, 17260, 4264,
    17252, 4264, 17244, 4264, 17236, 4264, 17228, 4264, 17220, 4264, 17212, 4264,
    -2608, 4263, 17648, 4264, 17204, 4264, 17196, 4264, 17188, 4264, 17180, 4264,
    17172, 4264, 17164, 4264, 17156, 4264, 17144, 4264, 20096, 4264, -11080, 4263,
    20060, 4264, 17136, 4264, 17128, 4264, 17120, 4264, 17112, 4264, 17108, 4264,
    17104, 4264, 17100, 4264, 17096, 4264, 9440, 4264, -9172, 4263, 17088, 4264,
    17080, 4264, 17072, 4264, 17064, 4264, -11056, 4263, 17052, 4264, 17040, 4264,
    17028, 4264, 17016, 4264, 17008, 4264, 16996, 4264, 16984, 4264, 16972, 4264,
    16960, 4264, 16952, 4264, 16944, 4264, 16936, 4264, 16928, 4264, 16920, 4264,
    16912, 4264, 16904, 4264, 16896, 4264, 16888, 4264, 16880, 4264, 16872, 4264,
    16864, 4264, 16856, 4264, 16848, 4264, 16840, 4264, 16832, 4264, 16824, 4264,
    16820, 4264, 16812, 4264, 16804, 4264, 16800, 4264, 16792, 4264, 16784, 4264,
    16776, 4264, 16768, 4264, 16764, 4264, 16756, 4264, 16748, 4264, 16740, 4264,
    16732, 4264, 16724, 4264, 16716, 4264, 16708, 4264, 16700, 4264, 16692, 4264,
    16680, 4264, 16668, 4264, 16656, 4264, 16644, 4264, 16632, 4264, 16624, 4264,
    -9152, 4263, 16616, 4264, 16612, 4264, 16604, 4264, 16600, 4264, -11080, 4263,
    16592, 4264, 16584, 4264, 16576, 4264, 16568, 4264, 16560, 4264, 16552, 4264,
    16544, 4264, 16536, 4264, 16528, 4264, 16520, 4264, 16512, 4264, 16504, 4264,
    16496, 4264, 16488, 4264, 16476, 4264, 16468, 4264, 16460, 4264, 16452, 4264,
    16444, 4264, 16436, 4264, 16428, 4264, 16420, 4264, 16412, 4264, 16404, 4264,
    16396, 4264, 16388, 4264, 16380, 4264, 16372, 4264, 16364, 4264, 16356, 4264,
    16348, 4264, 16340, 4264, 16332, 4264, 16324, 4264, 16316, 4264, 16308, 4264,
    16300, 4264, 16292, 4264, 16284, 4264, 16276, 4264, 16268, 4264, 16260, 4264,
    16252, 4264, 16244, 4264, 16236, 4264, 16228, 4264, 16220, 4264, 16212, 4264,
    16204, 4264, 16196, 4264, 16188, 4264, 16180, 4264, 16172, 4264, 16164, 4264,
    16156, 4264, 16148, 4264, 16140, 4264, 16132, 4264, -9132, 4263, 16124, 4264,
    16116, 4264, 16108, 4264, 16100, 4264, 16092, 4264, 16084, 4264, 16076, 4264,
    16068, 4264, 16060, 4264, 16052, 4264, 16044, 4264, 16036, 4264, 16028, 4264,
    16020, 4264, 16012, 4264, 16004, 4264, 15996, 4264, 15988, 4264, 15980, 4264,
    15972, 4264, 15964, 4264, 15956, 4264, 15948, 4264, -9152, 4263, 15944, 4264,
    15940, 4264, 15936, 4264, 15932, 4264, 15928, 4264, 15920, 4264, 15912, 4264,
    15908, 4264, 15904, 4264, 15896, 4264, 15888, 4264, 15880, 4264, 15876, 4264,
    15868, 4264, 15860, 4264, 15852, 4264, 15848, 4264, 15840, 4264, 15832, 4264,
    15824, 4264, 15816, 4264, 15808, 4264, 15800, 4264, 15796, 4264, 11080, 4264,
    15788, 4264, 15780, 4264, 15772, 4264, 15768, 4264, 15760, 4264, 11084, 4264,
    11068, 4264, 19644, 4264, 15752, 4264, 15744, 4264, 15736, 4264, 15728, 4264,
    15720, 4264, 15712, 4264, 17676, 4264, 17672, 4264, 17668, 4264, 15704, 4264,
    15696, 4264, 15692, 4264, 20076, 4264, 15688, 4264, 20064, 4264, 17660, 4264,
    17648, 4264, 15684, 4264, 15680, 4264, 15672, 4264, 15664, 4264, 15660, 4264,
    15656, 4264, 15648, 4264, 15640, 4264, 15632, 4264, 15624, 4264, 15616, 4264,
    15608, 4264, 15600, 4264, 15592, 4264, 15584, 4264, 15576, 4264, 15568, 4264,
    15560, 4264, 15552, 4264, 15544, 4264, 15536, 4264, 15532, 4264, 15524, 4264,
    15520, 4264, 15516, 4264, 15512, 4264, 15504, 4264, 15500, 4264, 15492, 4264,
    15488, 4264, 15480, 4264, 15472, 4264, 15464, 4264, 15460, 4264, 15456, 4264,
    20160, 4264, 15452, 4264, 17608, 4264, 15448, 4264, 15440, 4264, 15432, 4264,
    15424, 4264, 15416, 4264, 15412, 4264, 15404, 4264, 15396, 4264, 15392, 4264,
    15388, 4264, 15380, 4264, 15372, 4264, 15368, 4264, 15360, 4264, 15352, 4264,
    -9152, 4263, 15344, 4264, 15336, 4264, 15332, 4264, 15328, 4264, 9508, 4264,
};
static unsigned char yyexcaIndex[140] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0,
    175, 0, 0, 0, 189, 0, 0, 0, 188, 0, 0, 0,
    195, 0, 0, 0, 197, 0, 0, 0, 208, 0, 0, 0,
    168, 0, 0, 0, 188, 1, 0, 0, 198, 0, 0, 0,
    199, 0, 0, 0, 15, 0, 0, 0, 163, 0, 0, 0,
    193, 0, 0, 0, 147, 0, 0, 0, 126, 0, 0, 0,
    0, 0, 0, 0, 6, 1, 0, 0, 186, 0, 0, 0,
    185, 0, 0, 0, 180, 0, 0, 0, 187, 0, 0, 0,
    4, 1, 0, 0, 5, 1, 0, 0, 173, 2, 0, 0,
    2, 0, 0, 0, 14, 1, 0, 0, 100, 1, 0, 0,
    13, 1, 0, 0, 99, 1, 0, 0, 46, 0, 0, 0,
    177, 2, 0, 0, 12, 1, 0, 0,
};

#define V(n) (&top[-(n)])                             /* $last = V(0), the one below it V(1), ... */
#define TREE(n) ((s_atree*)V(n)->w[0])
#define ID(n) ((Id_t*)V(n)->w[0])
#define SH(n) ((short)V(n)->w[0])

// ---------------------------------------------------------------------------------------------------- code

// @ 0x10a68480
// a default semantic value for the token the error recovery pretends to have seen (all fields -1 but the few it sets)
static s_lextype* __fastcall yydefaultval(s_lextype* v, int tok)
{
    for (int i = 0; i < 10; ++i)
        v->w[i] = -1;
    switch (tok) {
    case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2f: case 0x30: case 0x31:
        v->w[1] = 0;
        v->w[0] = 0;
        break;
    case 0x2b:
        v->w[6] = (int)gTypeVarargFn;
        break;
    case 0x2c:
        v->w[0] = 0;
        break;
    case 0x2d:
        v->w[2] = 0;
        v->w[3] = 0;
        break;
    default:
        v->w[0] = tok;
        v->w[1] = tok >> 31;
        break;
    }
    return v;
}

// @ 0x10a683f0
// "expected ..." at the lookahead (the state is passed along for the message)
static void __fastcall yyexpect(int state)
{
    char const* name;
    if (g_lookahead->m_tok == 0x2c && (name = ((Id_t*)g_lookahead->m_val.w[0])->m_name) != 0 && *name != 0) {
        asm_error((ErrorNumber)0x960, NeedOperand ? NumOperands + 0x140 : 0x143, name, state);
        return;
    }
    asm_error((ErrorNumber)0x960, NeedOperand ? NumOperands + 0x140 : 0x143, MLTable[g_lookahead->m_tok], state);
}

// @ 0x10a68510
static void __fastcall yyerror(char const* msg)
{
    if (*msg == 'y')                                  // "yacc stack overflow"
        fatal((FatalNumber)0x1a);
    char const* name;
    int ctx = NeedOperand ? NumOperands + 0x140 : 0x143;
    if (g_lookahead->m_tok == 0x2c && (name = ((Id_t*)g_lookahead->m_val.w[0])->m_name) != 0 && *msg != 0)
        ;
    else
        name = MLTable[g_lookahead->m_tok];
    asm_error((ErrorNumber)0x960, ctx, name);
    NeedOperand = 1;
}

// @ 0x10a685a0
int __fastcall asm_yyparse()
{
    int state = 0;
    short* ps = yyss;
    s_lextype* vsp = yyvs - 1;                        // the top of the value stack before the next push
    Token const* tok;
    s_lextype* top;
    int n;

newstate:
    tok = g_lookahead;
    top = vsp + 1;
    *ps = (short)state;
    *top = yyval;
backup:
    n = yypact[state];
    if (n > -1000) {
        if (tok == &gNoToken)
            g_lookahead = tok = asm_yylex();
        unsigned short idx = (unsigned short)(n + tok->m_tok);
        if (idx <= 0x104 && yycheck[yytable[idx]] == tok->m_tok) {
            state = yytable[idx];                     // shift
            yyval = tok->m_val;
            g_lookahead = &gNoToken;
            if (yyerrflag > 0)
                --yyerrflag;
            vsp = top;
            goto next;
        }
    }
    n = yydefact[state];
    if (n == -2) {                                    // consult the exception list for this state
        if (tok == &gNoToken)
            g_lookahead = tok = asm_yylex();
        short const* p = &yyexca[yyexcaIndex[state]];
        while (p[0] != tok->m_tok && p[0] > -1)
            p += 2;
        n = p[1];
        if (n < 0)
            return 0;                                 // accept
    }
    if (n == 0) {
        // a syntax error
        switch (yyerrflag) {
        case 0: {
            int k = 0;
            for (short e = 3; state > e; ) {          // find the first recovery entry at or beyond this state
                e = yyexc[k + 3];
                k += 3;
                if (e == -1000)
                    break;
            }
            if (state == yyexc[k]) {
                int sym = yyexc[k + 1];
                if (sym < 0) {
                    ++yyerrflag;
                    sym = -sym;
                }
                if (yyerrflag <= 1) {
                    if (g_lookahead == 0)
                        asm_error((ErrorNumber)0x80c);
                    else
                        yyexpect(state);
                }
                s_lextype tmp;
                yyval = *yydefaultval(&tmp, sym);
                state = yyexc[k + 2];
                vsp = top;
                goto next;
            }
            yyerror("syntax error");
            ++yynerrs;
        }
            // fall through
        case 1:
        case 2:
            yyerrflag = 3;
            vsp = top;
            for (;;) {
                if (ps < yyss) {
                    yyerrflag = 3;
                    return 1;
                }
                unsigned short j = (unsigned short)(yypact[*ps] + 0x100);
                if (j < 0x105 && yycheck[yytable[j]] == 0x100) {
                    state = yytable[j];
                    break;
                }
                --ps;
                --vsp;
            }
            goto next;
        case 3:
            if (tok->m_tok == 0)
                return 1;
            g_lookahead = &gNoToken;
            tok = &gNoToken;
            goto backup;
        default:
            break;
        }
    }

    {   // reduce by rule n
        int lhs = yyr1[n];
        int len = yyr2[n];
        s_lextype* newtop = top - len;
        ps -= len;
        yyval = newtop[1];
        int g = yypgoto[lhs];
        unsigned short j = (unsigned short)(*ps + g + 1);
        int st;
        if ((short)j < 0x105 && (st = yytable[(short)j], yycheck[st] == -lhs))
            ;
        else
            st = yytable[g];
        state = st;

        switch (n) {
        case 4:
            yyerrflag = 0;
            // fall through
        case 3:
            if (V(0)->w[0] == 0x1ab)
                op_pragma((PRAGMA_TYPE)1);
            freemem(LIFE_3);
            if (AsmExitEol((e_token_t)V(0)->w[0]))
                return 1;
            ClearInstruction();
            break;
        case 7:
            ++CurlyCount;
            break;
        case 9: {
            spId_t id; id.m_id = ID(1);
            AsmDefineLabel(id);
            break;
        }
        case 0xc:
            Directive(SH(2), V(0)->w[2]);
            break;
        case 0xd:
            NeedOperand = 1;
            SetOpcodes(SH(0));
            break;
        case 0xf:
            SawPeriod = 0;
            break;
        case 0x10:
        case 0x32:
            SawPeriod = 1;
            break;
        case 0x11:
            NumOperands = 0;
            yyval.w[2] = 0;
            yyval.w[3] = 0;
            break;
        case 0x12:
            yyval.w[0] = V(0)->w[0];
            yyval.w[1] = V(0)->w[1];
            yyval.w[2] = V(0)->w[2];
            yyval.w[3] = V(0)->w[3];
            NumOperands = 1;
            break;
        case 0x15:
        case 0x16:
            SetOpcodes(SH(0));
            // fall through
        case 0xe:
            Assemble();
            break;
        case 0x18:
            ++NumOperands;
            break;
        case 0x1a:
            if (NumOperands < 2) {
                ++NumOperands;
                pCurrentOperand = ResetOperand(NumOperands);
            }
            break;
        case 0x1c: {
            s_atree* t = TREE(0);
            if (t->m_kind != 3) {
                pCurrentOperand->m_op->m_off += t->m_val;
                pCurrentOperand->m_op->m_flags |= 2;
            }
            break;
        }
        case 0x1d: {
            s_atree* t = TREE(0);
            if (t->m_kind == 0)
                yyval.w[0] = (int)AsmScaleOp(SH(1), t, TREE(2));
            else
                yyval.w[0] = (int)AsmScaleOp(SH(1), TREE(2), t);
            break;
        }
        case 0x1e: case 0x21: case 0x24: case 0x27: case 0x2a:
        case 0x1f: case 0x22: case 0x25: case 0x28:
        case 0x20: case 0x23: case 0x26: case 0x29:
            yyval.w[0] = (int)AsmConstOp(SH(1), TREE(0), TREE(2));
            break;
        case 0x2b:
        case 0x2c:
            yyval.w[0] = (int)AsmOp(SH(1), TREE(2), TREE(0));
            break;
        case 0x2d: {
            SawPTR = true;
            AbsPTR = 1;
            s_atree* t = TREE(2);
            if (t->m_kind == 0 && t->m_val == 0xffff)
                JmpMCode(0x48);
            else if (t->m_kind == 0 && t->m_val == 0xfffe)
                JmpMCode(0x49);
            else
                asm_error((ErrorNumber)0x968, AsmContext());
            yyval.w[0] = V(0)->w[0];
            break;
        }
        case 0x2e: {
            SawPeriod = 1;
            Symbol_t* sym = AsmSearchSymbol(ID(1), 0);
            EsuSym = sym->m_type->getMostBasicType()->getUDTTag();
            break;
        }
        case 0x2f:
        case 0x31:
            SawPeriod = 0;
            yyval.w[0] = (int)AsmOp(SH(2), (s_atree*)V(4)->w[0], TREE(0));
            break;
        case 0x30:
            SawPeriod = 1;
            EsuSym = ((Type_t const*)V(1)->w[6])->getMostBasicType()->getUDTTag();
            break;
        case 0x33:
            SawPeriod = 0;
            // fall through
        case 0x53:
            yyval.w[0] = (int)AsmOp(SH(2), (s_atree*)V(3)->w[0], TREE(0));
            break;
        case 0x35:
            yyval.w[0] = V(1)->w[0];
            break;
        case 0x36: case 0x37: case 0x38: case 0x39: case 0x3a:
            yyval.w[0] = (int)AsmConstUnOp(SH(1), TREE(0));
            break;
        case 0x3b:
            yyval.w[0] = (int)AsmColonOpr(SH(2), TREE(0));
            break;
        case 0x3c:
            yyval.w[0] = (int)AsmConstVal(((Type_t const*)V(0)->w[6])->getSizeofAllocation());
            break;
        case 0x3d:
            yyval.w[0] = (int)AsmConstVal(sizeof_bt[Tokstrings_optype[V(0)->w[0]] & 0xf]);
            break;
        case 0x3e:
            yyval.w[0] = (int)AsmConstVal(AsmSizeOfPtr[SH(0)]);
            break;
        case 0x3f:
            yyval.w[0] = (int)AsmConstVal(AsmTypeOpr(AsmSearchSymbol(ID(0), 1)));
            break;
        case 0x40:
            yyval.w[0] = (int)AsmConstVal(AsmSearchSymbol(ID(0), 0)->m_type->getSizeofAllocation());
            break;
        case 0x41:
            yyval.w[0] = (int)AsmConstVal(AsmLengthOpr(AsmSearchSymbol(ID(0), 0)));
            break;
        case 0x42:
        case 0x43:
            yyval.w[0] = (int)AsmConstVal(V(0)->w[2]);
            break;
        case 0x44:
            if (SawPeriod == 0) {
                yyval.w[0] = (int)AsmSymbol(ID(0));
            } else {
                yyval.w[0] = (int)AsmConstVal(AsmStructOffset(ID(0)));
                SawPeriod = 0;
            }
            break;
        case 0x45:
            yyval.w[0] = (int)AsmSegOpr(AsmSymbol(ID(0)));
            break;
        case 0x46:
            yyval.w[0] = (int)AsmOffsetOpr(TREE(0));
            break;
        case 0x47:
            yyval.w[0] = (int)Register(SH(0));
            break;
        case 0x48:
            yyval.w[0] = (int)FloatReg(SH(3), V(1)->w[2]);
            break;
        case 0x49:
            SawPTR = true;
            AbsPTR = 0;
            AsmPTR(AsmSizeOfPtr[SH(2)]);
            yyval.w[0] = V(0)->w[0];
            break;
        case 0x4a:
            SawPTR = true;
            AbsPTR = 0;
            AsmPTR(AsmSetSize(((Type_t const*)V(2)->w[6])->getSizeofAllocation()));
            yyval.w[0] = V(0)->w[0];
            break;
        case 0x4b:
            SawPTR = true;
            AbsPTR = 0;
            AsmPTR(AsmSetSize(sizeof_bt[Tokstrings_optype[V(2)->w[0]] & 0xf]));
            yyval.w[0] = V(0)->w[0];
            break;
        case 0x4c:
            SawPTR = true;
            AbsPTR = 1;
            JmpMCode(SH(2));
            yyval.w[0] = V(0)->w[0];
            break;
        case 0x4d:
            SawPTR = false;
            AbsPTR = 1;
            if ((Tokstrings_optype[V(1)->w[0]] & 0x1f) == 0x12)
                JmpMCode(0x47);
            else
                asm_error((ErrorNumber)0x969, AsmContext());
            yyval.w[0] = (int)AsmSymbol(ID(0));
            break;
        case 0x4e:
            SawPTR = false;
            AbsPTR = 1;
            JmpMCode(SH(1));
            yyval.w[0] = (int)AsmSymbol(ID(0));
            break;
        case 0x4f:
        case 0x51:
            InBracket = 0;
            yyval.w[0] = V(1)->w[0];
            break;
        case 0x50:
        case 0x52:
            if (InBracket)
                asm_error((ErrorNumber)0x97a, MLTable[V(0)->w[0]], AsmContext());
            InBracket = 1;
            break;
        default:
            break;
        }
        vsp = newtop;
    }

next:
    ++ps;
    if (ps > &yyss[150]) {
        yyerror("yacc stack overflow");
        return 1;
    }
    goto newstate;
}
