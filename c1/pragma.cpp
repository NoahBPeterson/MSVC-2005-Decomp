// pragma.obj: the pragma state word: PstatGetStatus packs the flags that #pragma push/pop saves, PstatSetFlags
// restores them.
// Status: src/c1/pragma.md.
#include "c1.h"

#define C1_FILE "pragma.c"

/* local declarations: to merge into the shared headers */
class Symbol_t;
struct Id_t { unsigned char m_x0[4]; char* m_name; unsigned int m_flags; };               // +0x08 bit 29: ...
class Symbol_t {
public:
    unsigned char m_x00[8];
    Id_t* m_id;                                      // +0x08
    unsigned char m_x0c[0x14];
    unsigned int m_sc;                               // +0x20 bit 4: ...
};
extern Symbol_t* Current_function;                                                         // 0x10ab5f40
extern bool* PstatFlagPtrs[30];                      // 0x10a89850 the flag bytes the word covers (bit 31 first)
extern Id_t* PstatSpecialId;                         // 0x10a8ae74
unsigned long __fastcall PstatGetStatus();                                                 // 0x10a53600
void __fastcall PstatSetFlags(unsigned long);                                              // 0x10a536b0

// @ 0x10a53600
unsigned long __fastcall PstatGetStatus()
{
    unsigned long status = 0;

    for (int i = 0; i < 30; i++) {
        bool* p = PstatFlagPtrs[i];
        if (p && *p)
            status |= 0x80000000u >> i;
    }
    if (Current_function &&
        ((Current_function->m_sc & 0x10) ||
         ((Current_function->m_id->m_flags >> 29 & 1) && Current_function->m_id != PstatSpecialId)))
        status |= 0x100;
    return status;
}

// @ 0x10a536b0
// regs: flags eax
void __fastcall PstatSetFlags(unsigned long flags)
{
    for (int i = 0; i < 30; i++) {
        bool* p = PstatFlagPtrs[i];
        if (p)
            *p = (int)(flags << i) < 0;
    }
}
