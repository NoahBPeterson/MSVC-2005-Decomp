// ilsink.obj: the IL sink's output file: open, flush, close.
// Status: src/c1/ilsink.md.
#include "c1.h"

#define C1_FILE "ilsink.c"

/* local declarations: to merge into the shared headers */
extern bool Prep;                                                                          // 0x10a8bcdd
extern bool Out_funcdef;                                                                   // 0x10ab1de3
extern int WarnIsError;                                                                    // 0x10ab5dec
extern int Nerrors;                                                                        // 0x10ab5ec0
unsigned short* __fastcall ANSIToW(char const*, lifetime_e);                               // 0x10a19bf0

class ILSink {
public:
    void fopen(char* name, char* ext, char* mode);                                         // 0x10a53730
    int fclose();                                                                          // 0x10a53830
    void flushFile();                                                                      // 0x10a53870
    void closeFile();                                                                      // 0x10a53900

    unsigned char* m_start;                          // +0x00 buffer start
    unsigned char* m_cur;                            // +0x04 next free byte
    unsigned char m_unk08[0x18];
    FILE* m_file;                                    // +0x20
    bool m_ok;                                       // +0x24 no write has failed
    char m_name[0x30a];                              // +0x25 output file name
    unsigned char m_pad[3];
};

#define NO_ERRORS() (((unsigned int)(1 < WarnIsError) + Nerrors) == 0)
#define SHUTTING_DOWN() (ExecutionState == 7 || ExecutionState == 6)

// @ 0x10a53730
// regs: name eax, ext ecx
void ILSink::fopen(char* name, char* ext, char* mode)
{
    if (strcmp(name, "nul") == 0)
        ext = 0;
    char* file = m_name;
    strcpy_s(file, 0x30a, name);
    if (ext)
        strcat_s(file, 0x30a, ext);
    int cch = (int)strlen(file) + 1;
    wchar_t* wname = (wchar_t*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((cch * 2 + 3) & ~3);
    UTF8ToUnicodeCch((unsigned char*)file, cch, wname, cch);
    wchar_t* wmode = (wchar_t*)ANSIToW(mode, LIFE_3);
    m_file = _wfsopen(wname, wmode, 0x40 /* _SH_DENYNO */);
    if (!m_file && !SHUTTING_DOWN()) {
        if (!file)
            file = "";
        fatal_varargs(FATAL_OPEN, 0x153, file, 'e', errno);
    }
    setvbuf(m_file, NULL, _IOFBF, 0x1000);
}

// @ 0x10a53830
// regs: this esi
int ILSink::fclose()
{
    if (!m_file)
        return ((unsigned int)(1 < WarnIsError) + Nerrors != 0) - 1;
    flushFile();
    int r = ::fclose(m_file);
    m_file = 0;
    return r;
}

// @ 0x10a53870
// regs: this eax
void ILSink::flushFile()
{
    size_t cb = m_cur - m_start;
    if (cb == 0)
        return;
    if (NO_ERRORS() && !Prep && !Out_funcdef &&
        (!m_ok || cb != fwrite(m_start, 1, cb, m_file)) && !SHUTTING_DOWN()) {
        char* name = m_name;
        if (!name)
            name = "";
        fatal_varargs((FatalNumber)0x58, 0x153, name, 'e', errno);
    }
    m_cur = m_start;
}

// @ 0x10a53900
// regs: this esi
void ILSink::closeFile()
{
    if (!m_file) {
        IOGlobalVal = ((unsigned int)(1 < WarnIsError) + Nerrors != 0) - 1;
    } else {
        flushFile();
        IOGlobalVal = ::fclose(m_file);
        m_file = 0;
    }
    if (IOGlobalVal == -1 && !SHUTTING_DOWN())
        fatal_varargs(FATAL_CLOSE, 0x153, "", 'e', errno);
}
