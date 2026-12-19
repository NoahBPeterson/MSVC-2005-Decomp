// scratchbuf.obj: CScratchBuffer, a growable scratch area: address space is reserved up front and committed on
// demand from an access-violation handler (CheckException finds the buffer that owns the faulting address).
// Status: src/c1/scratchbuf.md.
#include "c1.h"

#define C1_FILE "scratchbuf.c"

/* local declarations: to merge into the shared headers */
class CScratchBuffer {
    LTCG_ROOTS;
public:
    void Create(unsigned int cbMax, unsigned int cbInit);                                  // 0x10a0e800
    static bool __fastcall CheckException(struct _EXCEPTION_POINTERS* ep);                 // 0x10a0e890
private:
    bool RecoverFromException(unsigned char* addr);                                        // 0x10a0e8f0
    unsigned int m_cbMax;                            // +0x00 reserved bytes (page multiple), not counting a guard page
    unsigned int m_cbCommitted;                      // +0x04 committed bytes
    unsigned char* m_base;                           // +0x08
    unsigned char m_f0c;                             // +0x0c
    unsigned char m_f0d;                             // +0x0d
    static CScratchBuffer* m_buffers[64];                                                  // 0x10a9c7b0
};

CScratchBuffer* CScratchBuffer::m_buffers[64];

// @ 0x10a0e800
// regs: this esi, cbMax ecx
void CScratchBuffer::Create(unsigned int cbMax, unsigned int cbInit)
{
    unsigned int page = systemInfo.dwPageSize;
    m_f0c = 0;
    m_f0d = 1;
    m_cbMax = (cbMax + page - 1) & ~(page - 1);
    m_cbCommitted = (page - 1 + cbInit) & ~(page - 1);
    m_base = (unsigned char*)VirtualAlloc(NULL, m_cbMax + page, MEM_RESERVE, PAGE_READWRITE);
    if (!m_base)
        fatal(FATAL_NOMEM);
    if (!VirtualAlloc(m_base, m_cbCommitted, MEM_COMMIT, PAGE_READWRITE))
        fatal(FATAL_NOMEM);
    int i = 0;
    while (m_buffers[i])
        i++;
    m_buffers[i] = this;
}

// A write fault inside some buffer's reserved range (past what is committed) is repaired by committing more.
// @ 0x10a0e890
// regs: ep eax
bool __fastcall CScratchBuffer::CheckException(_EXCEPTION_POINTERS* ep)
{
    EXCEPTION_RECORD* rec = ep->ExceptionRecord;
    if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->ExceptionInformation[0] == 1) {
        unsigned int addr = (unsigned int)rec->ExceptionInformation[1];
        int i = 0;
        CScratchBuffer* b;
        while ((b = m_buffers[i]) == 0 || addr < (unsigned int)(b->m_cbCommitted + b->m_base) ||
               (unsigned int)(b->m_base + systemInfo.dwPageSize + b->m_cbMax) <= addr) {
            if (++i > 0x3f)
                return false;
        }
        return b->RecoverFromException((unsigned char*)addr);
    }
    return false;
}

// Commit more (doubling) until the address is covered; running out of reservation is fatal.
// @ 0x10a0e8f0
// regs: this esi, addr eax
bool CScratchBuffer::RecoverFromException(unsigned char* addr)
{
    unsigned char* base = m_base;
    unsigned int committed = m_cbCommitted;
    if (m_cbMax <= committed)
        fatal(FATAL_NOMEM);
    for (;;) {
        if (m_cbMax < committed * 2) {
            if (!VirtualAlloc(m_base + committed, m_cbMax - committed, MEM_COMMIT, PAGE_READWRITE))
                fatal(FATAL_NOMEM);
            committed = m_cbMax;
        } else {
            if (!VirtualAlloc(m_base + committed, committed, MEM_COMMIT, PAGE_READWRITE))
                fatal(FATAL_NOMEM);
            committed = m_cbCommitted * 2;
        }
        m_cbCommitted = committed;
        if ((unsigned int)(addr - base) + 1 <= committed)
            return true;
    }
}
