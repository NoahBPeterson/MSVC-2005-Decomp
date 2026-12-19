// yyaction.obj: parser actions for the PCH pseudo-directives: #pragma hdrstop, the end of all parsing, and a
// #line seen while reading a precompiled header.
// Status: src/c1/yyaction.md.
#include "c1.h"

#define C1_FILE "yyaction.c"

/* local declarations: to merge into the shared headers */
enum PchXResCode_t { };
enum PchXState_t { };
class Token;
class SBRDisabled;

class SBR {                                          // source browser interface (slot 1 and 5 are used here)
    friend void __fastcall yyDoAtEndOfAllParsing();
public:
    virtual void v0() = 0;
    virtual void v1() = 0;                           // +0x04 [C 0x10a219fa]
    virtual void v2() = 0;
    virtual void v3() = 0;
    virtual void v4() = 0;
    virtual void v5(int) = 0;                        // +0x14 [C 0x10a21997] close, 0
private:
    static SBRDisabled* pSbrDisabled;                                                      // 0x10a8bdb4
};
class SBRDisabled : public SBR {                     // vtable 0x10a7e59c: every slot does nothing
public:
    virtual void v0() {}
    virtual void v1() {}
    virtual void v2() {}
    virtual void v3() {}
    virtual void v4() {}
    virtual void v5(int) {}
};
SBRDisabled* SBR::pSbrDisabled;

extern SBR* pSbr;                                                                          // 0x10a8bdac
extern bool PchCFlag;                                                                      // 0x10a8a4e3
extern unsigned char* PchCFile;                                                            // 0x10a8bcb4
extern bool PchFileCreated;                                                                // 0x10a8bcbb
extern unsigned char* PchFinalFileName;                                                    // 0x10a8bcc8
extern int Fdepth;                                                                         // 0x10a8be00
extern int Cmd_inlineparsing;                                                              // 0x10aa9d58
extern int WarnIsError;                                                                    // 0x10ab5dec
extern char* SourceBrowserNam;                                                             // 0x10ab5eb0
extern int Nerrors;                                                                        // 0x10ab5ec0
extern char* Input_file;                                                                   // 0x10ab5ef0
extern PchXState_t PchXState;                                                              // 0x10ab66f0
extern unsigned int PragmaFlags8c;                   // 0x10a8af8c bit 13 (0x2000): inside a #line body
extern unsigned int PragmaFlags90;                   // 0x10a8af90 bit 4: source browser off

PchXResCode_t __fastcall PchX();                                                           // 0x10a4bc50
void __fastcall PchCreate();                                                               // 0x10a4e410
void __fastcall PchCreateFname(unsigned char*);                                            // 0x10a14780
char* __fastcall szDerivePchName(unsigned char*);                                          // 0x10a14650
Token const* __fastcall doPoundLineBody();                                                 // 0x10a15e00
Token const* __fastcall HandleDirective(Token const*);                                     // 0x10a101e0

void __fastcall yyDoPchXLine();                                                            // 0x10a218d0
void __fastcall yyDoAtEndOfAllParsing();                                                   // 0x10a21910
void __fastcall yyDoHdrstop();                                                             // 0x10a219e0

#define ERR_PCH_NOT_CREATED ((ErrorNumber)0xb29)
#define TOKEN_LINE_DIRECTIVE 0x1ad

// @ 0x10a218d0
void __fastcall yyDoPchXLine()
{
    if (PchX() != 1) {
        PragmaFlags8c |= 0x2000;
        Token const* t = doPoundLineBody();
        PragmaFlags8c &= ~0x2000u;
        if (*(int const*)t == TOKEN_LINE_DIRECTIVE)
            HandleDirective(t);
    }
}

// @ 0x10a21910
void __fastcall yyDoAtEndOfAllParsing()
{
    if (!PchCFlag || PchFileCreated) {
        if (PchXState != 0)
            PchX();
    } else if (PchCFile == 0) {
        if (PchPFile == 0)
            PchPFile = (unsigned char*)szDerivePchName((unsigned char*)Input_file);
        PchFinalFileName = PchPFile;
        PchCreate();
    } else if ((unsigned int)(1 < WarnIsError) + Nerrors == 0) {
        error(ERR_PCH_NOT_CREATED, PchCFile);
    }
    if (SourceBrowserNam)
        pSbr->v5(0);
    Cmd_inlineparsing = 1;
    if (!SBR::pSbrDisabled) {
        SBR::pSbrDisabled = new SBRDisabled;       // operator new: malloc, fatal(NOMEM) (inlined)
    }
    pSbr = SBR::pSbrDisabled;
    PragmaFlags90 |= 0x10;
}

// @ 0x10a219e0
void __fastcall yyDoHdrstop()
{
    if (PchXState == 0) {
        if (PchCFlag && PchCFile == 0 && !PchFileCreated && Fdepth < 1) {
            pSbr->v1();
            PchCreateFname((unsigned char*)Input_file);
            PchCreate();
            pSbr->v1();
        }
    } else if (Fdepth == 0) {
        PchX();
    }
}
