/* Not original code. Stand-in callers that keep loadui.c's three functions out of the
   exported set so LTCG may give them the custom register conventions of the original.
   Deliberately does NOT include loadui.c (that source is compiled separately). */
#include <windows.h>

extern long __fastcall LoadUILibrary(const wchar_t* dir, HINSTANCE* phInst, wchar_t* outPath);
extern void* __fastcall LoadSearchPath(int unused1, int unused2, wchar_t* outPath);
extern void* __fastcall LoadCLUI(int unused1, int unused2);

extern void __cdecl c2root_use(void*);

void probe_call_loadui_library(const wchar_t* a, HINSTANCE* b, wchar_t* c)
{
    c2root_use((void*)LoadUILibrary(a, b, c));
}

void probe_call_loadui_search(wchar_t* a)
{
    c2root_use(LoadSearchPath(0, 0, a));
}

void probe_call_loadui_clui(int a, int b)
{
    c2root_use(LoadCLUI(a, b));
}
