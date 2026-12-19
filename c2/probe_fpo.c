// Stand-in caller used only while converging FpoAddFunc's custom register convention.
#include "c2.h"

extern unsigned long __fastcall FpoAddFunc(FUNC* f, int ebpOff, int ebxOff, int isSeh);

__declspec(naked) void probe_fpo_addfunc_naked(void)
{
    __asm {
        mov edx, dword ptr [esp + 4]
        mov ecx, dword ptr [esp + 8]
        mov eax, dword ptr [esp + 0xc]
        push 0
        call FpoAddFunc
        add esp, 4
        ret
    }
}
