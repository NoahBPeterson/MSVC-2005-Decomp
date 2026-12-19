// crypto.obj: a CryptoAPI hash (MD5) wrapper, used for the PCH/minimal-rebuild signature.
// Status: src/c1/crypto.md.
#include "c1.h"

#define C1_FILE "crypto.c"

/* local declarations: to merge into the shared headers */
class CryptAPIWrapper {
protected:
    static unsigned long m_hCryptProv;                                                     // 0x10ab70c8
};
class HashAPIWrapper : public CryptAPIWrapper {
public:
    HashAPIWrapper(unsigned char alg);                                                     // 0x10a50260
    void GetHash(unsigned char* out, unsigned long cb) const;                              // 0x10a502c0
private:
    HCRYPTHASH m_hHash;                              // +0x00
};

unsigned long CryptAPIWrapper::m_hCryptProv;

// @ 0x10a50260
// regs: this esi
HashAPIWrapper::HashAPIWrapper(unsigned char)
{
    if (m_hCryptProv == 0) {
        if (!CryptAcquireContextW((HCRYPTPROV*)&m_hCryptProv, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
            fatal((FatalNumber)0x79);
    }
    m_hHash = 0;
    if (!CryptCreateHash(m_hCryptProv, CALG_MD5, 0, 0, &m_hHash))
        fatal((FatalNumber)0x79);
}

// @ 0x10a502c0
// regs: this esi
void HashAPIWrapper::GetHash(unsigned char* out, unsigned long) const
{
    DWORD cbLen = 4;
    DWORD cbHash = 0x10;
    BYTE size[4];

    if (!CryptGetHashParam(m_hHash, HP_HASHSIZE, size, &cbLen, 0))
        fatal((FatalNumber)0x79);
    if (!CryptGetHashParam(m_hHash, HP_HASHVAL, out, &cbHash, 0))
        fatal((FatalNumber)0x79);
}
