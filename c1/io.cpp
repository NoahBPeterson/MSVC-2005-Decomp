// io.obj: small output helpers: fzswrite (a string and its NUL to the output stream) and werr (check the
// source-browser stream).
// Status: src/c1/io.md.
#include "c1.h"

#define C1_FILE "io.c"

/* local declarations: to merge into the shared headers */
extern FILE* Wstream;                                                                      // 0x10a89bcc
extern FILE* I_sbrfp;                                                                      // 0x10ab5eb4
void __fastcall fzswrite(char* s, FILE*);                                                  // 0x10a53530
void __fastcall werr(FILE*);                                                               // 0x10a53570

// @ 0x10a53530
// regs: s eax
void __fastcall fzswrite(char* s, FILE*)
{
    char c;
    do {
        putc(*s, Wstream);
        c = *s++;
    } while (c);
}

// @ 0x10a53570
void __fastcall werr(FILE*)
{
    char buf[512];
    FILE* f = I_sbrfp;

    fflush(f);
    if (ferror(f)) {
        _write(_fileno(f), buf, sizeof buf);            // (the buffer is never filled)
        if (ExecutionState != 7 && ExecutionState != 6)
            fatal_varargs(FATAL_WRITE, 0x153, "", 'e', errno);
    }
}
