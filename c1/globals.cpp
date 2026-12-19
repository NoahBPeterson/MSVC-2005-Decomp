// globals.obj: PDBManager_t's constructor and Buffer's default allocator (malloc with fatal(NOMEM)).
// Status: src/c1/globals.md.
#include "c1.h"

#define C1_FILE "globals.c"

/* local declarations: to merge into the shared headers */
extern bool fSkipPDBOpen;                                                                  // 0x10a8cefd

class PDBManager_t {
public:
    PDBManager_t();                                                                        // 0x10a29550
    unsigned long m_pdb;                             // +0x00
    unsigned long m_unk04;                           // +0x04
    unsigned long m_tpi;                             // +0x08
    unsigned long m_unk0c;                           // +0x0c
    unsigned long m_unk10;                           // +0x10
    unsigned long m_unk14;                           // +0x14
    bool m_f18;                                      // +0x18
    bool m_f19;                                      // +0x19
};

class BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb) = 0;
    virtual void DeAlloc(unsigned char* p) = 0;
};
class BufferDefaultAllocator : public BufferAllocator {
public:
    virtual unsigned char* Alloc(long cb);                                                 // 0x10a295a0
    virtual void DeAlloc(unsigned char* p);                                                // 0x10a295c0
};
class Buffer {
protected:
    static BufferAllocator* __fastcall GetDefaultAllocator();                              // 0x10a29570
};

// @ 0x10a29550
// regs: this eax
PDBManager_t::PDBManager_t()
{
    if (!fSkipPDBOpen) {
        m_pdb = 0;
        m_unk04 = 0;
        m_tpi = 0;
        m_unk14 = 0;
        m_f18 = false;
        m_f19 = false;
        m_unk0c = 0;
    }
}

// @ 0x10a29570
BufferAllocator* __fastcall Buffer::GetDefaultAllocator()
{
    static BufferDefaultAllocator DefaultAllocator;                  // 0x10abc77c, guard 0x10abc780
    return &DefaultAllocator;
}

// @ 0x10a295a0
unsigned char* BufferDefaultAllocator::Alloc(long cb)
{
    unsigned char* p = (unsigned char*)malloc(cb);
    if (!p)
        fatal(FATAL_NOMEM);
    return p;
}

// @ 0x10a295c0
void BufferDefaultAllocator::DeAlloc(unsigned char* p)
{
    if (p)
        free(p);
}
