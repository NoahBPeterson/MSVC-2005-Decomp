// sigmgr.obj: source signatures for minimal rebuild (SigForPbCb over the bytes the scanner consumed).
// Status: src/c1/sigmgr.md.
#include "c1.h"

unsigned int SigMgr::level;                          // 0x10a8983c
SigMgr* SigMgr::rgSigMgrStack[0x401];                // 0x10ab78d8

static unsigned char s_zero;                         // 0x10a89840  signed for a file's final newline / a short read
static unsigned char* s_pbReadBuf;                   // 0x10a8cae4  0x7000-byte read buffer, LIFE_1 heap

// The current source file's position and seek (p0io helpers, inlined here).
static __forceinline long FtopTell()
{
    if (curFileNo == -5)
        return Ftop->m_mem->m_cb - Ftop->m_mem->m_left;
    return _tell(curFileNo);
}
static __forceinline long FtopSeek(long pos)
{
    if (curFileNo == -5) {
        MemFile_t* m = Ftop->m_mem;
        m->m_cur = m->m_base + pos;
        m->m_left = m->m_cb - pos;
        return pos;
    }
    return _lseek(curFileNo, pos, SEEK_SET);
}

#define BUF_LEFT() (Ftop->m_cbBuf + Ftop->m_bufStart - C1_CUR_CHAR())

// @ 0x10a53980
// regs: this ecx (the IPMSigMgr subobject: m_sig at +4)
void SigMgr::reset()
{
    m_sig = (unsigned long)-1;
    m_cb = 0;
    m_pbStart = C1_CUR_CHAR();
}

// @ 0x10a539b0
void SigMgr::resetCurrentSource()
{
    m_pbStart = Current_char - 1;
}

// @ 0x10a539c0
// regs: fSig [esp+4] (ppFE, ppIPM folded to &pSigMgr, &pIPMSigMgr)
bool FESigMgr::open(bool fSig, FESigMgr** ppFE, IPMSigMgr** ppIPM)
{
    if (fSig) {
        SigMgr* p = new SigMgr;
        *ppFE = p;
        *ppIPM = p;
        return true;
    }
    SigMgrStub* p = new SigMgrStub;
    *ppFE = p;
    *ppIPM = p;
    return true;
}

// @ 0x10a53a50 (noteCloseFile folds into this)
bool SigMgrStub::noteOpenFile(IPMSigMgr*)
{
    return true;
}

// @ 0x10a53a50
bool SigMgrStub::noteCloseFile(IPMSigMgr*)
{
    return true;
}

// @ 0x10a53a60
bool SigMgrStub::preceedingRgn(unsigned long*, long*)
{
    return false;
}

// @ 0x10a53a70
bool SigMgrStub::nextRgn(long, unsigned long*, long*)
{
    return false;
}

// @ 0x10a53a80
void SigMgrStub::sigNonSource(unsigned char*, long)
{
}

// @ 0x10a53a90
// regs: this esi, level edi
bool SigMgr::noteOpenFile(IPMSigMgr*)
{
    if (++level > 0x400) {
        --level;
        return false;
    }
    if (level != 0) {
        // the including file's state goes to the stack, this one starts fresh
        rgSigMgrStack[level] = new SigMgr;
        unsigned long sig = m_sig;
        long cb = m_cb;
        unsigned char* pb = m_pbStart;
        m_sig = rgSigMgrStack[level]->m_sig;
        m_cb = rgSigMgrStack[level]->m_cb;
        m_pbStart = rgSigMgrStack[level]->m_pbStart;
        rgSigMgrStack[level]->m_sig = sig;
        rgSigMgrStack[level]->m_cb = cb;
        rgSigMgrStack[level]->m_pbStart = pb;
    }
    m_pbStart = Current_char;
    return true;
}

// @ 0x10a53b40
// regs: this esi, level edi
bool SigMgr::noteCloseFile(IPMSigMgr*)
{
    sigToCurChar();
    if (level != 0) {
        SigMgr* p = rgSigMgrStack[level];
        m_sig = p->m_sig;
        m_cb = p->m_cb;
        m_pbStart = p->m_pbStart;
        delete rgSigMgrStack[level];            // reloaded: the stores through this may alias the stack
    }
    --level;                                    // also at level 0 [C 0x10a53b53: je to the decrement]
    return true;
}

// @ 0x10a53ba0
void SigMgr::freshBuf()
{
    if (Ftop)
        m_pbStart = Ftop->m_bufStart;
    else
        m_pbStart = C1_CUR_CHAR();
}

// @ 0x10a53bd0
// regs: cur ebx, this esi, n edi
void SigMgr::sigToCurChar()
{
    unsigned char* cur = C1_CUR_CHAR();
    long n = cur - m_pbStart;
    m_sig = SigForPbCb(m_pbStart, n, m_sig);
    m_cb += n;
    m_pbStart = cur;
}

// @ 0x10a53c10 (SigMgrStub::close and EnumMap<unsigned long,__int64,LHashClass<unsigned long,0>>::release fold into this)
void SigMgr::close()
{
    delete this;
}

// @ 0x10a53c10
void SigMgrStub::close()
{
    delete this;
}

// @ 0x10a53c20
// regs: this edi (IPMSigMgr subobject), esi the SigMgr
bool SigMgr::preceedingRgn(unsigned long* psig, long* pcb)
{
    sigToCurChar();
    *psig = m_sig;
    *pcb = m_cb;
    m_sig = (unsigned long)-1;
    m_cb = 0;
    return true;
}

// @ 0x10a53c60
// Sign the next cbWant bytes of the source: what is left in the scanner's buffer, then (reading ahead with
// FtopRead and seeking back) the rest of the file.
// regs: cbWant ebx, cb esi, sig edi; 8-byte aligned frame (fatal_varargs)
bool SigMgr::nextRgn(long cbWant, unsigned long* psig, long* pcb)
{
    long cb = min(cbWant, BUF_LEFT());
    unsigned long sig = SigForPbCb(C1_CUR_CHAR(), cb, (unsigned long)-1);
    long rest = cbWant - cb;
    *psig = sig;
    *pcb = cb;
    if (rest != 0) {
        long pos = FtopTell();
        if (pos == -1)
            fatal_io_CRT(FATAL_SIZE, level ? 0x157 : 0x155, tokenInputStack.m_pos.getFileName());
        if (s_pbReadBuf == 0)
            s_pbReadBuf = (unsigned char*)HeapManager::ActiveHeaps[LIFE_1].AllocEvenInl(0x7000);
        do {
            int n = FtopRead(s_pbReadBuf, (unsigned long)rest < 0x7000 ? rest : 0x7000);
            if (n == 0) {
                *psig = SigForPbCb(&s_zero, 1, sig);
                break;
            }
            sig = SigForPbCb(s_pbReadBuf, n, sig);
            *psig = sig;
            *pcb += n;
            rest -= n;
        } while (rest != 0);
        if (FtopSeek(pos) == -1)
            fatal_io_CRT(FATAL_SEEK, level ? 0x157 : 0x155, tokenInputStack.m_pos.getFileName());
    } else if (cb == BUF_LEFT() && Ftop->m_fEofNewline) {
        *psig = SigForPbCb(&s_zero, 1, sig);
    }
    return true;
}

// @ 0x10a53ed0
void SigMgr::sigNonSource(unsigned char* pb, long cb)
{
    m_sig = SigForPbCb(pb, cb, m_sig);
}

// @ 0x10a53f00
void SigMgr::adjustForCurrentChar()
{
    m_pbStart = Current_char;
}
