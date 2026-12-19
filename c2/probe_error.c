/* Stand-in callers for error.obj functions whose calls LTCG folded or whose callers pass more arguments than the
 * generated forwarder (hand-written, never scored).
 * tools/ltcg.py --all-internal generates a forwarder for every internal function that no hand stand-in calls;
 * naming one here stops the generated forwarder, so this file has one probe_<function> per function that needs a
 * caller and must be linked as:
 *     ltcg.py c2.dll src/c2/error.c src/c2/probe_error.c [src/c2/bitvect.c] --all-internal
 * A stand-in the module does not call is harmless (nothing else uses its name): it is exported and never scored.
 */
#include "c2.h"

/* WillEmitWarning keeps its code in eax and its level in edx (esi gets the code only to call GetWarnLevel). */
void __cdecl probe_WillEmitWarning(unsigned code, int level)
{
    WillEmitWarning(code, level);
}

/* warning/warning_sz take their first argument in ecx. */
void __cdecl probe_warning(unsigned level, int code)
{
    warning(level, code);
}

void __cdecl probe_warning_sz(unsigned level, int code)
{
    warning_sz(level, code);
}

/* error/fatal/fatal_sz/fatalnoexit: the generated forwarder calls them with its parameters in registers, so they
 * can read neither the code from the stack nor the varargs; c2's callers pass a format argument. */
void __cdecl probe_error_varargs(wchar_t* s)
{
    error(99, s);
}

void __cdecl probe_fatal_varargs(wchar_t* s)
{
    fatal(99, s);
}

void __cdecl probe_fatal_sz_varargs(wchar_t* s)
{
    fatal_sz(99, s);
}

void __cdecl probe_fatalnoexit_varargs(wchar_t* s)
{
    fatalnoexit(99, s);
}
