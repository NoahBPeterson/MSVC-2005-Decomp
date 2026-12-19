// db.obj (link.exe 0x4325a0-0x432690): reads the debug-flag list (LINK_DB environment variable or the argument): every
// number in it switches on one entry of the 0x37-byte flag table. Status: db.md.
#include "link.h"

/* local declarations: to merge into the shared headers */
extern unsigned char rgfDb[0x37];                       // 0x4a624c one byte per debug flag

// @ 0x004325a0 regs: eax=szFlags (the second argument is unused: every caller passes the same constant)
void __stdcall dbsetflags(const wchar_t* szFlags, const wchar_t* szUnused)
{
    wchar_t* szEnv = NULL;
    if (szFlags == NULL) {
        _wdupenv_s(&szEnv, NULL, L"LINK_DB");
        szFlags = szEnv;
        if (szFlags == NULL)
            return;
    }
    // skip to the first digit
    while (*szFlags != 0 && !iswdigit(*szFlags))
        szFlags++;
    unsigned int n;
    while (swscanf_s(szFlags, L"%u", &n) == 1) {
        if (n <= 0x36)
            rgfDb[n] = 1;
        // skip the digits of this number, then the separator up to the next digit
        while (*szFlags != 0 && iswdigit(*szFlags))
            szFlags++;
        while (*szFlags != 0 && !iswdigit(*szFlags))
            szFlags++;
    }
    free(szEnv);
}
