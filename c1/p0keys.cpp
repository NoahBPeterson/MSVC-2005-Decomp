// p0keys.obj: the keyword table (C and C++ keywords, Microsoft extensions, __declspec names), preprocessor directive
// and #pragma name lookup. Status: src/c1/p0keys.md.
#include "c1.h"

/* local declarations: to merge into the shared headers */
enum e_token_t { TOK_NOT_FOUND = 0xb };               // the full token enum lives in the scanner modules
enum WarningNumber { };
class Symbol_t;
struct Id_t {                                         // identifier table entry
    unsigned char m_unk00[4];
    char* m_name;                                     // +0x04 [C 0x10a0b0e0]
    unsigned int m_flags;                             // +0x08 bit 16 (0x10000): keyword; bit 23 (0x800000): declspec name [C 0x10a0ac2a]
    unsigned char m_unk0c[4];
    unsigned short m_token;                           // +0x10 [C 0x10a0ac31]
};
extern Id_t* pCurId;                                  // 0x10ab5f44
void __fastcall GetIdForKeyword(char*);               // 0x10a06e70 (name in ebx): leaves the Id in pCurId
bool __cdecl warning(int level, WarningNumber, ...);  // 0x10a50aa0

class LifetimeStack {                                 // 0x10a9c8b0 Token::tokenLife (conversion to the lifetime is ours)
public:
    lifetime_e m_cur;
    operator lifetime_e() const { return m_cur; }
};
class Token : public SAClass<Token, 1> {              // 0x10 bytes [C 0x10a0b0a1]
public:
    int m_kind;                                       // +0x00
    int m_unk04;
    Id_t* m_id;                                       // +0x08
    Position m_pos;                                   // +0x0c
    static LifetimeStack tokenLife;                   // 0x10a9c8b0
};
extern Token const* const TokenTable[];               // 0x10a8a668 Token for a keyword token number [C 0x10a0b0f4]

struct PchC_s {                                       // compiler flags (bytes used by p0keys, symtable, gramut)
    int m_cbPtr;                                      // +0x00 bits, then bytes, per pointer [C 0x10a0aec0]
    bool m_msExt;                                     // +0x04 Microsoft extensions (/Ze) [C 0x10a0aec0]
    unsigned char m_pad05[2];
    bool m_f07;                                       // +0x07 [C 0x10a0aec0] (or'd into m_msExt)
    unsigned char m_pad08[0x25 - 8];
    bool m_f25;                                       // +0x25 [C 0x10a2a370]
    bool m_f26;                                       // +0x26
    unsigned char m_pad27[0x29 - 0x27];
    bool m_f29;                                       // +0x29
    unsigned char m_pad2a[0x3b - 0x2a];
    bool m_clr;                                       // +0x3b [C 0x10a09711]
    bool m_mcpp;                                      // +0x3c [C 0x10a096f0 end]
    unsigned char m_pad3d[2];
    bool m_f3f;                                       // +0x3f
};
extern PchC_s PchC;                                   // 0x10a8b2e8
extern bool g_altInt64Names;                          // 0x10a8bc9c [I]

struct s_declspec_keys {                              // 0x10 bytes, 18 entries + terminator [C 0x10a0af40]
    char const* m_name;
    int m_id;
    int m_a;
    int m_b;
};
extern const s_declspec_keys Declspec_Keys[];         // 0x10a7cc18

template<class K> bool __fastcall BucketEq(K, K);
unsigned int __fastcall GenericHash(char const*, unsigned int);
template<class K, class V, bool (__fastcall* Eq)(K, K), unsigned int (__fastcall* H)(char const*, unsigned int)>
struct DictionaryBucket {
    K m_key;                                          // +0x00
    DictionaryBucket* m_next;                         // +0x04 [I]
    V m_val;                                          // +0x08 [C 0x10a0ad13]
};
template<class K, class V, class B, unsigned int (__fastcall* H)(char const*, unsigned int)>
class DictionaryNoMoveToFront {                       // 0x0c bytes [C 0x10a0b130]
public:
    int m_one;                                        // +0x00
    int m_nBuckets;                                   // +0x04
    B** m_buckets;                                    // +0x08
    typedef B bucket_t;
    B* FindBucket(K key, bool create);
};
typedef DictionaryBucket<e_token_t, bool, BucketEq<e_token_t>, GenericHash> TokBucket_t;
typedef DictionaryNoMoveToFront<e_token_t, bool, TokBucket_t, GenericHash> TokDict_t;
template<class T, int N, int M> T* __fastcall dict_new(lifetime_e life);
extern TokDict_t* DictionaryOfSingleUnderscoreTokens; // 0x10a8bdf0

namespace KeywordDefs_t {
    struct kw_t {                                     // 0x18 bytes [C 0x10a0ac00]
        char const* m_name;                           // +0x00 (0 ends the table)
        int m_token;                                  // +0x04 (an e_token_t)
        int m_disabled;                               // +0x08 nonzero: not a keyword in this mode
        int m_special;                                // +0x0c nonzero: kind decides the id's token
        int m_kind;                                   // +0x10
        bool m_single;                                // +0x14 also entered as _name (Microsoft extensions)
    };
    kw_t const* __fastcall GetKeywordTable();         // 0x10a096f0
}
void __fastcall AddKeywordsToIdTable();
void __fastcall InitKeywords();
/* end local declarations */

using KeywordDefs_t::kw_t;

// directive keywords: names without their first character, grouped by first character ('_' .. '~')
static const char* const s_pkw_name[16] = {
    "efine",
    "rror",
    "ndif",
    "lse",
    "lif",
    "njected_line",
    "nclude",
    "mport",
    "fndef",
    "fdef",
    "f",
    "dent",
    "ine",
    "ragma",
    "sing",
    "ndef",
};
static const int s_pkw_tok[16] = {6, 12, 3, 2, 1, 15, 7, 14, 5, 4, 0, 13, 10, 8, 16, 9};
static const signed char s_pkw_first[32] = {0, 0, 0, 0, 0, 0, 1, 5, 5, 5, 5, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 14, 14, 16, 16, 16, 16, 16, 16, 0, 0, 0};
static const char* const s_pragma_name[58] = {
    "uto_inline",
    "lloc_text",
    "cp_store",
    "cp_assume_type",
    "cp_assume_not_type",
    "cp_assume_not_defined",
    "ss_seg",
    "onst_seg",
    "onform",
    "omponent",
    "omment",
    "ode_seg",
    "heck_stack",
    "eprecated",
    "ata_seg",
    "ndregion",
    "unction",
    "p_contract",
    "orce_align",
    "loat_control",
    "env_access",
    "drstop",
    "ntrinsic",
    "nline_recursion",
    "nline_depth",
    "nit_seg",
    "nclude_alias",
    "mplementation_key",
    "dent",
    "int",
    "essage",
    "anaged",
    "ake_public",
    "ptimize",
    "nce",
    "mp",
    "ush_macro",
    "ush",
    "refast",
    "op_macro",
    "op",
    "ointers_to_members",
    "arameter",
    "ack",
    "untime_checks",
    "egion",
    "trict_gs_check",
    "top_map_region",
    "tart_map_region",
    "kipping",
    "etlocale",
    "egment",
    "ection",
    "earch_lib",
    "ame_seg",
    "nmanaged",
    "tordisp",
    "arning",
};
static const int s_pragma_tok[58] = {0x14c, 0x141, 0x161, 0x162, 0x163, 0x164, 0x15b, 0x15c, 0x169, 0x159, 0x145, 0x149, 0x13d, 0x16a, 0x148, 0x175, 0x140, 0x16f, 0x160, 0x170, 0x16e, 0x14e, 0x13f, 0x14b, 0x14a, 0x14f, 0x154, 0x15f, 0x15a, 0x171, 0x144, 0x16b, 0x176, 0x147, 0x155, 0x16d, 0x166, 0x157, 0x172, 0x167, 0x156, 0x152, 0x153, 0x13e, 0x168, 0x174, 0x173, 0x15e, 0x15d, 0x158, 0x151, 0x146, 0x165, 0x143, 0x142, 0x16c, 0x150, 0x14d};
static const signed char s_pragma_first[32] = {0, 0, 0, 6, 7, 13, 15, 16, 21, 21, 22, 29, 29, 29, 30, 33, 33, 36, 44, 44, 46, 55, 55, 56, 57, 58, 58, 58, 58, 0, 0, 0};
const s_declspec_keys Declspec_Keys[19] = {
    { "dllimport", 6, 2, 0 },
    { "dllexport", 7, 3, 0 },
    { "inline", 3, 1, 0 },
    { "naked", 4, 1, 0 },
    { "thread", 5, 1, 0 },
    { "allocate", 8, 1, 1 },
    { "selectany", 10, 1, 0 },
    { "noreturn", 17, 1, 0 },
    { "align", 18, 1, 1 },
    { "noinline", 19, 1, 0 },
    { "intrin_type", 20, 1, 0 },
    { "deprecated", 23, 1, 0 },
    { "noalias", 24, 1, 0 },
    { "restrict", 25, 1, 0 },
    { "appdomain", 26, 1, 0 },
    { "process", 27, 1, 0 },
    { "jitintrinsic", 28, 1, 0 },
    { "strict_gs_check", 29, 1, 0 },
    { 0, 0, 0, 0 } };

// @ 0x10a096f0
// The table is built on first use: its Microsoft-extension rows depend on the compiler's mode flags.
kw_t const* __fastcall KeywordDefs_t::GetKeywordTable()
{
    static const kw_t table[] = {
    { "auto", 174, 0, 0, 0, 0 },  // 0
    { "break", 31, 0, 0, 0, 0 },  // 1
    { "case", 59, 0, 0, 0, 0 },  // 2
    { "char", 179, 0, 0, 0, 0 },  // 3
    { "const", 208, 0, 0, 0, 0 },  // 4
    { "continue", 34, 0, 0, 0, 0 },  // 5
    { "default", 60, 0, 0, 0, 0 },  // 6
    { "do", 37, 0, 0, 0, 0 },  // 7
    { "double", 182, 0, 0, 0, 0 },  // 8
    { "else", 41, 0, 0, 0, 0 },  // 9
    { "enum", 198, 0, 0, 0, 0 },  // 10
    { "extern", 176, 0, 0, 0, 0 },  // 11
    { "float", 181, 0, 0, 0, 0 },  // 12
    { "for", 43, 0, 0, 0, 0 },  // 13
    { "goto", 44, 0, 0, 0, 0 },  // 14
    { "if", 40, 0, 0, 0, 0 },  // 15
    { "int", 180, 0, 0, 0, 0 },  // 16
    { "long", 184, 0, 0, 0, 0 },  // 17
    { "register", 177, 0, 0, 0, 0 },  // 18
    { "return", 51, 0, 0, 0, 0 },  // 19
    { "short", 183, 0, 0, 0, 0 },  // 20
    { "signed", 186, 0, 0, 0, 0 },  // 21
    { "sizeof", 56, 0, 0, 0, 0 },  // 22
    { "static", 175, 0, 0, 0, 0 },  // 23
    { "struct", 199, 0, 0, 0, 0 },  // 24
    { "switch", 58, 0, 0, 0, 0 },  // 25
    { "typedef", 178, 0, 0, 0, 0 },  // 26
    { "union", 200, 0, 0, 0, 0 },  // 27
    { "unsigned", 187, 0, 0, 0, 0 },  // 28
    { "void", 185, 0, 0, 0, 0 },  // 29
    { "volatile", 209, 0, 0, 0, 0 },  // 30
    { "while", 38, 0, 0, 0, 0 },  // 31
    { "__inline", 289, 0, 0, 0, 1 },  // 32
    { "__cdecl", 203, 0, 0, 0, 1 },  // 33
    { "__based", 11, 0, 0, 0, 1 },  // 34
    { "__compileBreak", 432, 0, 0, 0, 0 },  // 35
    { "__compile_av", 419, 0, 0, 0, 0 },  // 36
    { "__feacpBreak", 433, 0, 0, 0, 0 },  // 37
    { "__feacp_av", 420, 0, 0, 0, 0 },  // 38
    { "__feacp_fatal", 421, 0, 0, 0, 0 },  // 39
    { "__pragma", 314, 0, 0, 0, 0 },  // 40
    { "__stdcall", 204, 0, 0, 0, 1 },  // 41
    { "__clrcall", 308, 0, !PchC.m_clr, 11, 0 },  // 42
    { "__thiscall", 206, 1, 0, 0, 0 },  // 43
    { "__declspec", 276, 0, 0, 0, 1 },  // 44
    { "asm", 81, 1, 0, 0, 0 },  // 45
    { "catch", 82, 1, 0, 0, 0 },  // 46
    { "class", 197, 1, 0, 0, 0 },  // 47
    { "const_cast", 285, 1, 0, 0, 0 },  // 48
    { "delete", 62, 1, 0, 0, 0 },  // 49
    { "dynamic_cast", 287, 1, 0, 0, 0 },  // 50
    { "explicit", 292, 1, 0, 0, 0 },  // 51
    { "export", 293, 1, 1, 6, 0 },  // 52
    { "friend", 291, 1, 0, 0, 0 },  // 53
    { "inline", 289, 1, 0, 0, 0 },  // 54
    { "mutable", 290, 1, 0, 0, 0 },  // 55
    { "namespace", 119, 1, 0, 0, 0 },  // 56
    { "new", 61, 1, 0, 0, 0 },  // 57
    { "operator", 72, 1, 0, 0, 0 },  // 58
    { "private", 258, 1, 0, 0, 0 },  // 59
    { "protected", 259, 1, 0, 0, 0 },  // 60
    { "public", 260, 1, 0, 0, 0 },  // 61
    { "reinterpret_cast", 284, 1, 0, 0, 0 },  // 62
    { "static_cast", 286, 1, 0, 0, 0 },  // 63
    { "template", 84, 1, 0, 0, 0 },  // 64
    { "this", 67, 1, 0, 0, 0 },  // 65
    { "throw", 87, 1, 0, 0, 0 },  // 66
    { "try", 88, 1, 0, 0, 0 },  // 67
    { "typeid", 48, 1, 0, 0, 0 },  // 68
    { "typename", 123, 1, 0, 0, 0 },  // 69
    { "using", 120, 1, 0, 0, 0 },  // 70
    { "virtual", 127, 1, 0, 0, 0 },  // 71
    { "__single_inheritance", 270, 0, 1, 2, 1 },  // 72
    { "__multiple_inheritance", 271, 0, 1, 2, 1 },  // 73
    { "__virtual_inheritance", 272, 0, 1, 2, 1 },  // 74
    { "__novtordisp", 269, 0, 1, 2, 1 },  // 75
    { "__uuidof", 125, 0, 1, 2, 1 },  // 76
    { "__resume", 315, 0, 1, 3, 0 },  // 77
    { "__nounwind", 316, 0, 1, 3, 0 },  // 78
    { "cdecl", 203, !PchC.m_msExt, 0, 0, 0 },  // 79
    { "__try", 75, 0, 0, 0, 1 },  // 80
    { "__except", 76, 0, 0, 0, 1 },  // 81
    { "__finally", 77, 0, 0, 0, 1 },  // 82
    { "__leave", 90, 0, 0, 0, 1 },  // 83
    { "__asm", 10, 0, 0, 4, 1 },  // 84
    { "__fastcall", 205, 0, 0, 8, 1 },  // 85
    { "__unaligned", 215, 0, 1, 4, 1 },  // 86
    { "__alignof", 89, 0, 0, 0, 1 },  // 87
    { "__builtin_alignof", 89, 0, 0, 0, 1 },  // 88
    { "__wchar_t", 298, 0, 0, 4, 0 },  // 89
    { "__restrict", 207, 0, 0, 4, 1 },  // 90
    { "__ptr64", 210, 0, 0, 4, 1 },  // 91
    { "__ptr32", 211, 0, 0, 4, 1 },  // 92
    { "__uptr", 212, 0, 0, 4, 1 },  // 93
    { "__sptr", 213, 0, 0, 4, 1 },  // 94
    { "__w64", 214, 0, 0, 0, 1 },  // 95
    { "__forceinline", 296, 0, 0, 4, 1 },  // 96
    { "__assume", 128, 0, 0, 4, 1 },  // 97
    { "__int8", 188, 0, (PchC.m_cbPtr < 4), 4, 1 },  // 98
    { "__int16", 189, 0, (PchC.m_cbPtr < 4), 4, 1 },  // 99
    { "__int32", 190, 0, (PchC.m_cbPtr < 4), 4, 1 },  // 100
    { "__int64", 191, 0, (PchC.m_cbPtr < 8), 4, 1 },  // 101
    { "__int128", 192, 0, 1, 4, 0 },  // 102
    { "wchar_t", 298, 1, 0, 0, 0 },  // 103
    { "and", 13, 1, 0, 0, 0 },  // 104
    { "and_eq", 236, 1, 0, 0, 0 },  // 105
    { "bitand", 12, 1, 0, 0, 0 },  // 106
    { "or", 25, 1, 0, 0, 0 },  // 107
    { "or_eq", 234, 1, 0, 0, 0 },  // 108
    { "bitor", 24, 1, 0, 0, 0 },  // 109
    { "xor", 29, 1, 0, 0, 0 },  // 110
    { "xor_eq", 237, 1, 0, 0, 0 },  // 111
    { "compl", 28, 1, 0, 0, 0 },  // 112
    { "not", 17, 1, 0, 0, 0 },  // 113
    { "not_eq", 224, 1, 0, 0, 0 },  // 114
    { "bool", 193, 1, 0, 0, 0 },  // 115
    { "true", 194, 1, 0, 0, 0 },  // 116
    { "false", 195, 1, 0, 0, 0 },  // 117
    { "__try_cast", 297, 0, !PchC.m_mcpp, 10, 0 },  // 118
    { "__property", 129, 0, !PchC.m_mcpp, 10, 0 },  // 119
    { "__sealed", 387, 0, !PchC.m_mcpp, 10, 0 },  // 120
    { "__abstract", 388, 0, !PchC.m_mcpp, 10, 0 },  // 121
    { "__delegate", 301, 0, !PchC.m_mcpp, 10, 0 },  // 122
    { "__gc", 144, 0, !PchC.m_mcpp, 10, 0 },  // 123
    { "__nogc", 306, 0, !PchC.m_mcpp, 10, 0 },  // 124
    { "__pin", 307, 0, !PchC.m_mcpp, 10, 0 },  // 125
    { "__box", 130, 0, !PchC.m_mcpp, 10, 0 },  // 126
    { "__value", 145, 0, !PchC.m_mcpp, 10, 0 },  // 127
    { "__newslot", 294, 0, !PchC.m_mcpp, 10, 0 },  // 128
    { "__interface", 299, 0, 1, 7, 0 },  // 129
    { "__identifier", 311, 0, 0, 2, 0 },  // 130
    { "__event", 302, 1, 1, 7, 0 },  // 131
    { "__raise", 303, 1, 1, 7, 0 },  // 132
    { "__hook", 304, 1, 1, 7, 0 },  // 133
    { "__unhook", 305, 1, 1, 7, 0 },  // 134
    { "__typeof", 132, 1, !PchC.m_mcpp, 10, 0 },  // 135
    { "__super", 300, 1, 1, 7, 0 },  // 136
    { "__if_exists", 309, 1, 1, 2, 0 },  // 137
    { "__if_not_exists", 310, 1, 1, 2, 0 },  // 138
    { "__is_class", 389, 0, 1, 2, 0 },  // 139
    { "__is_union", 390, 0, 1, 2, 0 },  // 140
    { "__is_enum", 391, 0, 1, 2, 0 },  // 141
    { "__is_polymorphic", 392, 0, 1, 2, 0 },  // 142
    { "__is_empty", 393, 0, 1, 2, 0 },  // 143
    { "__has_trivial_constructor", 394, 0, 1, 2, 0 },  // 144
    { "__has_trivial_copy", 395, 0, 1, 2, 0 },  // 145
    { "__has_trivial_assign", 396, 0, 1, 2, 0 },  // 146
    { "__has_trivial_destructor", 397, 0, 1, 2, 0 },  // 147
    { "__has_virtual_destructor", 398, 0, 1, 2, 0 },  // 148
    { "__has_nothrow_constructor", 399, 0, 1, 2, 0 },  // 149
    { "__has_nothrow_copy", 400, 0, 1, 2, 0 },  // 150
    { "__has_nothrow_assign", 401, 0, 1, 2, 0 },  // 151
    { "__is_pod", 402, 0, 1, 2, 0 },  // 152
    { "__is_abstract", 403, 0, 1, 2, 0 },  // 153
    { "__is_base_of", 404, 0, 1, 2, 0 },  // 154
    { "__is_convertible_to", 405, 0, 1, 2, 0 },  // 155
    { "__is_ref_class", 406, 0, 1, 2, 0 },  // 156
    { "__is_value_class", 407, 0, 1, 2, 0 },  // 157
    { "__is_simple_value_class", 408, 0, 1, 2, 0 },  // 158
    { "__is_interface_class", 409, 0, 1, 2, 0 },  // 159
    { "__is_delegate", 410, 0, 1, 2, 0 },  // 160
    { "__is_ref_array", 411, 0, 1, 2, 0 },  // 161
    { "__is_sealed", 412, 0, 1, 2, 0 },  // 162
    { "__has_finalizer", 413, 0, 1, 2, 0 },  // 163
    { "__has_copy", 414, 0, 1, 2, 0 },  // 164
    { "__has_assign", 415, 0, 1, 2, 0 },  // 165
    { "__has_user_destructor", 416, 0, 1, 2, 0 },  // 166
    { "__CURSOR__", 133, 1, 0, 0, 0 },  // 167
    { 0, 0, 0, 0, 0, 0 },  // 168
    };
    return table;
}

// @ 0x10a0ac00
void __fastcall AddKeywordsToIdTable()
{
    kw_t const* kw = KeywordDefs_t::GetKeywordTable();
    for (; kw->m_name; ++kw) {
        GetIdForKeyword((char*)kw->m_name);
        Id_t* id = pCurId;
        id->m_flags |= 0x10000;
        id->m_token = (unsigned short)kw->m_token;
        if (kw->m_disabled) {
            id->m_flags &= ~0x10000u;
            continue;
        }
        if (kw->m_special) {
            switch (kw->m_kind) {
            case 1:
                id->m_token = 0x1ae;
                break;
            case 3:                                   // the keyword also exists without its two leading underscores
                GetIdForKeyword((char*)kw->m_name + 2);
                id = pCurId;
                if (!(id->m_flags & 0x10000)) {
                    id->m_flags |= 0x10000;
                    id->m_token = (unsigned short)kw->m_token;
                    id->m_flags &= ~0x10000u;
                }
                break;
            case 8:
                if (g_altInt64Names)
                    id->m_token = 0xcb;
                break;
            }
        }
        if (PchC.m_msExt && kw->m_single) {           // _name for __name
            GetIdForKeyword((char*)kw->m_name);
            GetIdForKeyword((char*)kw->m_name + 1);
            id = pCurId;
            id->m_flags |= 0x10000;
            id->m_token = (unsigned short)kw->m_token;
            if (kw->m_kind == 8 && g_altInt64Names)
                id->m_token = 0xcb;
            else
                id->m_token = (unsigned short)kw->m_token;
            if (!DictionaryOfSingleUnderscoreTokens)
                DictionaryOfSingleUnderscoreTokens = dict_new<TokDict_t, 127, 128>(LIFE_1);
            DictionaryOfSingleUnderscoreTokens->FindBucket((e_token_t)kw->m_token, true)->m_val = true;
        }
    }
    for (int i = 0; Declspec_Keys[i].m_name; ++i) {
        GetIdForKeyword((char*)Declspec_Keys[i].m_name);
        Id_t* id = pCurId;
        id->m_flags |= 0x800000;
        if (!(id->m_flags & 0x10000))
            id->m_token = (unsigned short)i;
    }
}

// @ 0x10a0ad90
// regs: s eax
e_token_t __fastcall is_pkeyword(char* s)
{
    char c = s[0];
    if (c < '_')
        return TOK_NOT_FOUND;
    int lo = s_pkw_first[c - '_'];
    int hi = s_pkw_first[c - '_' + 1];
    for (int i = lo; i != hi; ++i)
        if (strcmp(s_pkw_name[i], s + 1) == 0)
            return (e_token_t)s_pkw_tok[i];
    return TOK_NOT_FOUND;
}

// @ 0x10a0ae30
// regs: s eax
int __fastcall is_pragma(char* s)
{
    char c = s[0];
    if (c < '_')
        return -1;
    int lo = s_pragma_first[c - '_'];
    int hi = s_pragma_first[c - '_' + 1];
    for (int i = lo; i != hi; ++i)
        if (strcmp(s_pragma_name[i], s + 1) == 0)
            return s_pragma_tok[i];
    return -1;
}

// @ 0x10a0aec0
void __fastcall InitKeywords()
{
    PchC.m_msExt = PchC.m_msExt || PchC.m_f07;
    PchC.m_cbPtr /= 8;                                // bits to bytes
    if (PchC.m_cbPtr != 0) {
        if (PchC.m_cbPtr != 4 && PchC.m_cbPtr != 8)
            warning(1, (WarningNumber)0x2b8, PchC.m_cbPtr * 8, 0x20);
        else
            goto ok;
    }
    PchC.m_cbPtr = 4;
ok:
    AddKeywordsToIdTable();
}

// @ 0x10a0af40
// regs: id edx
char* __fastcall GetDeclspecName(int id)
{
    // [C 0x10a0af4e: the loop ends at 0x10a7cdfc, 30 entries on, not at the terminator]
    for (int i = 0; i < 30; ++i)
        if (Declspec_Keys[i].m_id == id)
            return (char*)Declspec_Keys[i].m_name;
    return 0;
}

// @ 0x10a0af70
Token const* __fastcall GetTokenForDisabledKeyword(Id_t*)
{
    Id_t* id = pCurId;
    int kind = -1;
    int tok = 0;
    for (int i = 0; i < 0x28b0 / (int)sizeof(kw_t); ++i) {
        if (strcmp(KeywordDefs_t::GetKeywordTable()[i].m_name, id->m_name) == 0) {
            kind = KeywordDefs_t::GetKeywordTable()[i].m_kind;
            tok = KeywordDefs_t::GetKeywordTable()[i].m_token;
            break;
        }
    }
    switch (kind) {
    case 1:
        warning(1, (WarningNumber)0xe2, id);
        return 0;
    case 2:
        warning(1, (WarningNumber)0xe9, id);
        return 0;
    case 3:
        warning(1, (WarningNumber)0xea, id);
        return 0;
    case 4:
        warning(1, (WarningNumber)0xeb, id);
        return 0;
    case 6: {
        if (PchC.m_msExt)
            warning(1, (WarningNumber)0xed, id);
        else
            error((ErrorNumber)0x918, id);
        Token* t = new (Token::tokenLife) Token;
        if (t) {
            t->m_id = id;
            t->m_kind = 2;
            t->m_pos = tokenInputStack.m_pos;
        }
        return t;
    }
    case 10:
        warning(1, (WarningNumber)0x3d4, id);
        break;
    case 11:
        error((ErrorNumber)0xc79, 0x49, id);
        break;
    default:
        __assume(0);
    }
    GetIdForKeyword(id->m_name);
    pCurId->m_token = (unsigned short)tok;
    return TokenTable[tok];
}

// @ 0x10a0b130
// (tools/msvc.py cannot pass its >255-character /EXPORT name: build with /DC1_SKIP_LONG_NAMES to leave it out)
#ifndef C1_SKIP_LONG_NAMES
// regs: life folded (LIFE_1)
template<class T, int N, int M> T* __fastcall dict_new(lifetime_e life)
{
    T* d = new (life) T;
    if (!d)
        return 0;
    d->m_nBuckets = N;
    d->m_one = 1;
    d->m_buckets = new (life) typename T::bucket_t*[N];
    return d;
}
template TokDict_t* __fastcall dict_new<TokDict_t, 127, 128>(lifetime_e);
#endif
