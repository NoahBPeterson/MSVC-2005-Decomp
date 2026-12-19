// c2.dll utccom.obj: stand-ins for the CRT pieces the SEH wrappers reference (/NODEFAULTLIB link: an unresolved
// __except_handler4 in .sxdata crashes link.exe's BuildImage). Never original code.
unsigned __security_cookie = 0xbb40e64e;
int __cdecl _except_handler4(void* rec, void* frame, void* ctx, void* disp) { return 1; }
