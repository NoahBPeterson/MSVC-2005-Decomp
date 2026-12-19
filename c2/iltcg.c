// c2.dll iltcg.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\iltcg.obj): LTCG object-file IL import. Opens the
// COFF object a /GL module came from (through the linker's objf::ObjectCode) and records where each ".cil$x"
// IL section is. First draft: see iltcg.md.
#include "c2.h"
#include <string.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

#define OBJF_CALL(o, slot) ((OBJFMETHOD)(o)->vt[slot])(o)

// 10b60960 (static) regs: name in esi (IltcgImportSection's own call site) IltcgSectionKind: which IL section
// is this? ".cil$d/e/f/g/i/m/p/s" -> 4/2/6/0/3/5/7/1, else -1
// @ 0x10b60960
int __fastcall IltcgSectionKind(char* name)
{
    int k;
    if (strncmp(".cil$", name, 5) != 0)
        return -1;
    switch (name[5]) {
    case 'd': k = 4; break;
    case 'e': k = 2; break;
    case 'f': k = 6; break;
    case 'g': k = 0; break;
    case 'i': k = 3; break;
    case 'm': k = 5; break;
    case 'p': k = 7; break;
    case 's': k = 1; break;
    default: k = -1;
    }
    return k;
}

// 10b60a00 (static) regs: sec in eax, obj in edx, map on the stack (ret addr + 8) IltcgImportSection: one
// section of the object: remember its size and offset, hand it to LtcgProcessSection
// @ 0x10b60a00
void __fastcall IltcgImportSection(OBJFOBJ* sec, ILTCGOBJ* obj, void* map)
{
    OBJFOBJ* hdr = 0;
    unsigned size;
    unsigned char* data;
    char* name;
    int k;

    ((void (__fastcall *)(OBJFOBJ*, OBJFOBJ**))sec->vt[3])(sec, &hdr);     // the section header object
    size = ((unsigned (__fastcall *)(OBJFOBJ*))sec->vt[5])(sec);            // its size
    data = ((unsigned char* (__fastcall *)(OBJFOBJ*))sec->vt[27])(sec);     // its data in the mapped file
    name = *(char**)((char*)hdr + 0xc);
    k = IltcgSectionKind(name);
    if (k >= 0) {
        obj->size[k] = size;
        obj->offset[k] = (unsigned)(data - (unsigned char*)map);
    }
    LtcgProcessSection(name, data, size);
    if (hdr != 0 && --hdr->refs == 0)
        ((void (__fastcall *)(OBJFOBJ*, int))hdr->vt[0])(hdr, 1);
}

// 10b60a90 regs: end in eax, name in ecx, off on the stack IltcgInit: map the object file and walk its
// sections (the ".cil$" ones are the IL)
// @ 0x10b60a90
void __fastcall IltcgInit(unsigned short* name, unsigned long end, unsigned long off)
{
    OBJFOBJ* code = 0;      // the ObjectCode
    OBJFOBJ* sections = 0;  // its section enumerator
    OBJFOBJ* item;
    unsigned size[2];
    unsigned char* map;
    ILTCGOBJ* obj;
    unsigned skip;
    int n;

    // 15.00 name is IltcgInit(unsigned short*, unsigned long, unsigned long); the 14.00 callee takes
    // (name, size out, pch) with off as its 2nd argument (see work/fleet/iltcg.md)
    map = (unsigned char*)(LtcgMapFile(name, &size[1], 0));
    skip = 0x2c;
    if (map + end != 0 && *(unsigned short*)(map + end + 4) == 1)
        skip = 0x20;
    obj = (ILTCGOBJ*)LtcgNewObj(Module);
    ((void (__cdecl *)(OBJFOBJ**, int, void*, unsigned, unsigned short*, unsigned short*, unsigned,
                       unsigned))ObjFCreateFromBytesW)(&code, 0xc13, map, size[1], name, 0, skip + end,
                                                       off - skip);
    n = ((int (__fastcall *)(OBJFOBJ*))code->vt[0x2c / 4])(code);                         // section count
    ((void (__fastcall *)(OBJFOBJ*, OBJFOBJ**))code->vt[0x34 / 4])(code, &sections);      // enumerator
    if (n > 0) {
        do {
            OBJF_CALL(sections, 2);                                                        // next
            ((void (__fastcall *)(OBJFOBJ*, OBJFOBJ**))sections->vt[3])(sections, &item);   // current
            IltcgImportSection(item, obj, map);
        } while (--n);
    }
    OBJF_CALL(sections, 0);
    if (sections != 0 && --sections->refs == 0)
        ((void (__fastcall *)(OBJFOBJ*, int))sections->vt[0])(sections, 1);
    if (code != 0 && --code->refs == 0)
        ((void (__fastcall *)(OBJFOBJ*, int))code->vt[0])(code, 1);
}
