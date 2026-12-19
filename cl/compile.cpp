// cl.exe compile.obj (F:\SP\vctools\compiler\cl\tn386\releaseX86\compile.obj): the per-source-file compile driver
#define WIN32_LEAN_AND_MEAN     // winioctl.h has an enumerator named Unknown (cl.h declares the flag list)
#include <direct.h>
#include <stddef.h>
#include <share.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>

#include "cl.h"

static wchar_t mapext[] = L"map";      // 0x417bbc
static int first_batch = 1;            // 0x417bc4

template <class T> T* PstNext(T* p)
{
    return p ? p->psrctargNext : 0;
}

#define WORKLIST(st) ((worklist_s*)((char*)(st) - offsetof(worklist_s, st)))

void limit_batch_files(context_s* cx)
{
    wchar_t* sep = 0;
    wchar_t saved;
    const wchar_t* root = 0;
    int n = MaxBatchId > 199 ? 199 : MaxBatchId;
    wchar_t* name = cx->tmpname;
    if (name[1] == L':' && name[2] == L'\\') {
        sep = &name[2];
    } else if (name[0] == L'\\' && name[1] == L'\\' && (sep = wcschr(name + 2, L'\\')) != 0) {
        sep = wcschr(sep + 1, L'\\');
    }
    if (sep) {
        sep++;
        saved = *sep;
        *sep = 0;
        root = cx->tmpname;
    }
    ULARGE_INTEGER avail, total;
    if (GetDiskFreeSpaceExW(root, &avail, &total, 0) && avail.QuadPart < (unsigned)(n * 3000000))
        n = (int)(avail.QuadPart / 3000000);
    MaxBatchId = n;
    if (sep)
        *sep = saved;
}

// @ 0x40615f
static int __cdecl compare_strings(const void* a, const void* b)
{
    return wcscmp(*(const wchar_t**)a, *(const wchar_t**)b);
}

int passes(pass_type* p, context_s* cx, int last, int (*fn)(context_s*))
{
    for (; *p != 10; p++) {
        if (Passinfo[*p].active) {
            cx->pass = &Passinfo[*p];
            cx->pass->last = last;
            acquire_pass(cx);
            if ((Nerrors = fn(cx)) != 0)
                break;
        }
    }
    return Nerrors;
}

wchar_t* module_extension()
{
    if (DllFlg)
        return L"dll";
    return NoAssembly ? L"netmodule" : L"exe";
}

wchar_t* basename(wchar_t* dst, unsigned n, const wchar_t* path)
{
    _wsplitpath_s(path, 0, 0, 0, 0, dst, n, 0, 0);
    return dst;
}

wchar_t* filename(wchar_t* dst, unsigned n, const wchar_t* path)
{
    wchar_t fname[0x100];
    wchar_t ext[0x100];
    _wsplitpath_s(path, 0, 0, 0, 0, fname, 0x100, ext, 0x100);
    _wmakepath_s(dst, n, L"", L"", fname, ext);
    return dst;
}

wchar_t* pathname(wchar_t* dst, unsigned n, const wchar_t* path)
{
    wchar_t drive[3];
    wchar_t dir[0x100];
    wchar_t fname[0x100];
    _wsplitpath_s(path, drive, 3, dir, 0x100, fname, 0x100, 0, 0);
    _wmakepath_s(dst, n, drive, dir, fname, L"");
    return dst;
}

template SRCTARG* PstNext<SRCTARG>(SRCTARG*);

worklist_s* build_full_worklist(context_s* cx)
{
    worklist_s* tail = 0;
    worklist_s* head = 0;
    for (source_s* s = cx->sources; s; s = s->next) {
        if (Sourceinfo[s->type].kind == 0) {
            worklist_s* w = (worklist_s*)xnew(sizeof(worklist_s));
            w->next = 0;
            w->source = s;
            w->failed = 0;
            w->done = 0;
            w->nerrors = 0;
            w->object = 0;
            if (!head)
                head = w;
            else
                tail->next = w;
            tail = w;
        }
    }
    if (head == tail)
        BatchPassOK = 0;
    return head;
}

// near miss: aligned 87 (`i` declared before `len` gives the original's `mov [i], ebx` after the v store instead of `and [i], ebx` before it: 90 -> 87; tried: all 24 decl orders of canon/count/v/i, a copy `n = count` for the later loops; all neutral/CSEd), the original also spills r to a slot (regs: the tail piece of count has benefit -4 and is spilled, r 19/4 takes edi; the original has count's piece in edi); frame slots for canon/count/v/i permuted and count kept in edi only in the original
// The sorted -M/-m options string handed to the minimal-rebuild engine.
// @ 0x406364
static wchar_t* mr_options(context_s* cx)
{
    wchar_t* quoted = (wchar_t*)xnew(0x800);
    wchar_t* canon = (wchar_t*)xnew(0x800);
    int count = 0;
    for (flag_s* f = cx->flags; f; f = f->next)
        if (flag_these_pass_ids(f, L"Mm"))
            count++;
    wchar_t** v = (wchar_t**)xnew(count * sizeof(wchar_t*));
    int i = 0;
    int len = 0;
    for (flag_s* f = cx->flags; f; f = f->next) {
        wchar_t id = flag_these_pass_ids(f, L"Mm");
        if (id) {
            Bigbuf[0] = L'-';
            wchar_t* p = append(Bigbuf + 1, 0x3ff, f->name);
            if (f->arg) {
                if (id == L'm') {
                    if (!canonpath(canon, f->arg, 0x400))
                        wcscpy_s(canon, 0x400, f->arg);
                    _wcslwr_s(canon, 0x400);
                    strqcpy(quoted, canon);
                } else {
                    strqcpy(quoted, f->arg);
                }
                append(p, 0x400 - (p - Bigbuf), quoted);
            }
            v[i++] = xstrdup(Bigbuf);
            len += wcslen(Bigbuf) + 1;
        }
    }
    qsort(v, i, sizeof(wchar_t*), compare_strings);
    wchar_t* r = (wchar_t*)xnew((len + 1) * sizeof(wchar_t));
    wchar_t* p = r;
    for (int j = 0; j < count; j++) {
        p = append(p, len - (p - r) + 1, v[j]);
        *p++ = L' ';
    }
    p[-1] = 0;
    for (int j = 0; j < count; j++)
        xfree(v[j]);
    xfree(v);
    xfree(canon);
    xfree(quoted);
    return r;
}

// @ 0x406542
static worklist_s* to_worklist(SRCTARG* st)
{
    worklist_s* prev = 0;
    worklist_s* head = 0;
    for (; st; st = PstNext(st)) {
        worklist_s* w = WORKLIST(st);
        if (!prev)
            head = w;
        else
            prev->next = w;
        prev = w;
    }
    if (prev)
        prev->next = 0;
    return head;
}

static __forceinline SRCTARG* to_srctarg(worklist_s* w)
{
    SRCTARG* head = 0;
    SRCTARG* prev = 0;
    SRCTARG* st;
    do {
        st = &w->st;
        if (!prev)
            head = st;
        else
            prev->psrctargNext = st;
        prev = st;
    } while ((w = w->next) != 0);
    if (st)
        st->psrctargNext = 0;
    return head;
}

// @ 0x406573
static wchar_t* mapname(wchar_t* dst, unsigned n, const wchar_t* exe)
{
    wchar_t drive[3];
    wchar_t ext[0x100];
    wchar_t fname[0x100];
    wchar_t dir[0x100];
    const wchar_t* e;
    if (!Mapfile)
        return L"nul.map";
    if (Mapfilename) {
        _wsplitpath_s(Mapfilename, drive, 3, dir, 0x100, fname, 0x100, ext, 0x100);
        if (!fname[0])
            basename(fname, 0x100, exe);
        e = ext[0] ? ext : mapext;
    } else {
        _wsplitpath_s(exe, drive, 3, dir, 0x100, fname, 0x100, 0, 0);
        e = mapext;
    }
    _wmakepath_s(dst, n, drive, dir, fname, e);
    return dst;
}

// near miss: aligned 258, the original hoists 0x100 into edi and GS-copies cx to a stack slot; ours keeps cx in edi; local sz variable (127 only when volatile), decl order, src/switch spellings neutral
wchar_t* replaca(wchar_t* dst, unsigned n, const wchar_t* fmt, context_s* cx)
{
    wchar_t buf[0x100];
    wchar_t* p = dst;
    const wchar_t* src;
    if (!cx->source)
        src = L"";
    else
        src = cx->source->name3;
    while (*fmt) {
        switch (*fmt++) {
        default:
            *p++ = fmt[-1];
            break;
        case L'%':
        *p = 0;
        switch (*fmt++) {
        case L'B':
            basename(buf, 0x100, src);
            _wcsupr_s(buf, 0x100);
            p = concat(p, n - (p - dst), buf);
            break;
        case L'F':
            p = concat(p, n - (p - dst), cx->source->fullname);
            break;
        case L'%':
            *p++ = L'%';
            break;
        case L'X':
            p = concat(p, n - (p - dst), module_extension());
            break;
        case L'b':
            basename(buf, 0x100, src);
            p = concat(p, n - (p - dst), buf);
            break;
        case L'f':
            p = concat(p, n - (p - dst), src);
            break;
        case L'm': {
            wchar_t* exe = (wchar_t*)xnew(0x800);
            replaca(exe, 0x400, Exefilename, cx);
            mapname(p, n - (p - dst), exe);
            p += wcslen(p);
            xfree(exe);
            break;
        }
        case L't': {
            if (cx->source && !Keepfiles) {
                if (!cx->source->ilfile)
                    cx->source->ilfile = get_ilfile();
                p = concat(p, n - (p - dst), cx->source->ilfile);
            } else {
                p = concat(p, n - (p - dst), cx->tmpname);
            }
            if (cx->pass && wcschr(L"AT", cx->pass->id))
                p = concat(p, n - (p - dst), L"ast");
            break;
        }
        case L'x':
            pathname(buf, 0x100, Exefilename);
            p = concat(p, n - (p - dst), buf);
            break;
        default:
            __assume(0);
        }
        break;
        }
    }
    *p = 0;
    return dst;
}

// `while (*p) switch (*p++)`: the int conversion of the char precedes p++ in the IL, so the scheduler's tie puts
// `movzx eax,ax` before both `inc esi` (c2sched region 2; with `c = *p; p++; switch (c)` the first inc wins the tie)
int replaca_strlen(const wchar_t* p, context_s* cx)
{
    const wchar_t* fmt = p;
    int n = 0;
    wchar_t buf[0x100];
    const wchar_t* src;
    if (!cx->source)
        src = L"";
    else
        src = cx->source->name3;
    while (*p) {
        switch (*p++) {
        case L'"':
        case L'\\':
            n += 2;
            break;
        case L'%':
            switch (*p++) {
            case L'%':
                n++;
                break;
            case L'B':
            case L'b':
                basename(buf, 0x100, src);
                n += strqlen(buf);
                break;
            case L'F':
                n += strqlen(cx->source->fullname);
                break;
            case L'X':
                n += 9;
                break;
            case L'f':
                n += strqlen(src);
                break;
            case L'm':
                n += 0x400;
                break;
            case L't':
                n += strqlen(cx->tmpname);
                if (cx->pass && wcschr(L"AT", cx->pass->id))
                    n += 3;
                break;
            case L'x':
                pathname(buf, 0x100, Exefilename);
                n += strqlen(buf);
                break;
            default:
                cmderr(0x1f66, fmt);
            }
            break;
        default:
            n++;
            break;
        }
    }
    return n;
}

// near miss: aligned 19, lists arrives in edi here but eax in the original (compile() has no free callee-saved reg at the call site there: it shrink-wraps push edi after mr_prepare, so fixing compile() should fix this); FOpenW result tested with cmp eax,ebx in the original. Levers found: NoMinRebuildAnalysis tested positively with a separate `res` result variable (56->22), w->st.szSbr store (22->19)
// Open the minimal-rebuild engine and build the source/target list for it.
// @ 0x406a31
static worklist_s* mr_prepare(CAList* lists, context_s* cx, worklist_s* wl)
{
    long ec;
    MREngine* mre;
    MREDrv* drv;
    SRCTARG* prev = 0;
    if (!MinimalRebuild || !MinRebuildOK) {
        MinRebuildOK = 0;
        return wl;
    }
    if (!NoMinRebuildAnalysis) {
        if (!MREngine::FOpenW(&mre, IdbFileName, ec, Bigbuf, 0x400, Reproducable, 1)) {
            cmdwarn(0x2344);
            MinRebuildOK = 0;
            return wl;
        }
        mre->QueryMreDrv(drv);
        drv->OneTimeInit();
    }
    lists->pOutOfDate = 0;
    lists->pCheck = 0;
    lists->pTargets = 0;
    lists->pSucceeded = 0;
    lists->pFailed = 0;
    cx->uptodate = 0;
    cx->uptodate_tail = (SRCTARG*)&cx->uptodate;
    wchar_t* opts = mr_options(cx);
    for (worklist_s* w = wl; w; w = w->next) {
        source_s* s = w->source;
        cx->source = s;
        cc_switches(cx);
        SRCTARG* st = &w->st;
        st->psrctargNext = 0;
        if (!prev) {
            if (NoMinRebuildAnalysis)
                lists->pOutOfDate = st;
            else
                lists->pCheck = st;
        } else {
            prev->psrctargNext = st;
        }
        prev = st;
        st->fCpp = s->type == 1 || s->type == 2 || s->type == 3;
        st->szSrc = s->name;
        st->szTarg = xstrdup(Object);
        st->szOptions = opts;
        w->st.szSbr = xstrdup(SbrFileName);
    }
    worklist_s* res;
    if (!NoMinRebuildAnalysis) {
        res = wl;
        if (MinRebuildOK) {
            if (drv->FFilesOutOfDate(lists))
                res = to_worklist(lists->pOutOfDate);
            else if (MinRebuildOK) {
                cmdwarn(0x2344);
                MinRebuildOK = 0;
            }
        }
        if (!drv->FRelease() && MinRebuildOK) {
            cmdwarn(0x2344);
            MinRebuildOK = 0;
        }
        if (!mre->FClose(MinRebuildOK) && MinRebuildOK) {
            cmdwarn(0x2344);
            MinRebuildOK = 0;
        }
    } else {
        res = wl;
        MinRebuildOK = 0;
    }
    return res;
}

// near miss: aligned 41 (was 66: the up-to-date arm written twice, `if (!A) {..} else if (szSbr && !B) {..} else`, puts it right after the first test as in the original; the tail merge then keeps our second copy where the original keeps the first; tried: decl order/initialisers for uptodate; neutral), r stays live in esi across the inlined to_srctarg in the original so its head goes to a slot; drv/uptodate frame slots swapped and the inlined to_srctarg head kept in a slot; declaration order and branch polarity are neutral
// Report the last round's results to the engine and get the next round of out-of-date files.
// @ 0x406c10
static worklist_s* mr_next(context_s* cx, CAList* lists)
{
    long ec;
    MREngine* mre;
    MREDrv* drv;
    SRCTARG* next;
    SRCTARG* uptodate;
    worklist_s* r;
    if (!MinimalRebuild || !MinRebuildOK || (!lists->pOutOfDate && !lists->pCheck && !lists->pTargets))
        return 0;
    if (!MREngine::FOpenW(&mre, IdbFileName, ec, Bigbuf, 0x400, Reproducable, 1)) {
        cmdwarn(0x2344);
        MinRebuildOK = 0;
        return to_worklist(lists->pCheck);
    }
    mre->QueryMreDrv(drv);
    for (SRCTARG* st = lists->pOutOfDate; st; st = next) {
        next = PstNext(st);
        drv->FSuccessfulCompile(!WORKLIST(st)->failed, st->szSrc, st->szTarg);
        if (WORKLIST(st)->failed) {
            st->psrctargNext = lists->pFailed;
            lists->pFailed = st;
        } else {
            st->psrctargNext = lists->pSucceeded;
            lists->pSucceeded = st;
        }
    }
    lists->pOutOfDate = 0;
    uptodate = 0;
    for (SRCTARG* st = lists->pTargets; st; st = next) {
        next = PstNext(st);
        source_s* s = WORKLIST(st)->source;
        if (!drv->FUpdateTargetFile(st->szTarg, 0)) {
            st->psrctargNext = uptodate;
            uptodate = st;
        } else if (st->szSbr && !drv->FUpdateTargetFile(st->szSbr, 1)) {
            st->psrctargNext = uptodate;
            uptodate = st;
        } else {
            Action = 1;
            source_s* n = newsource(st->szTarg, (source_type)4);
            n->next = s->next;
            s->next = n;
            SRCTARG* tail = cx->uptodate_tail;
            st->psrctargNext = tail->psrctargNext;
            tail->psrctargNext = st;
            cx->uptodate_tail = st;
        }
    }
    lists->pTargets = 0;
    if (lists->pCheck) {
        r = to_worklist(lists->pCheck);
        if (drv->FFilesOutOfDate(lists))
            r = to_worklist(lists->pOutOfDate);
        else {
            cmdwarn(0x2344);
            MinRebuildOK = 0;
        }
    } else {
        r = 0;
    }
    if (uptodate) {
        if (!r) {
            lists->pOutOfDate = uptodate;
        } else {
            if (!MinRebuildOK)
                lists->pOutOfDate = to_srctarg(r);
            SRCTARG* t = lists->pOutOfDate;
            while (t->psrctargNext)
                t = PstNext(t);
            t->psrctargNext = uptodate;
        }
        r = to_worklist(lists->pOutOfDate);
    }
    if (!drv->FRelease() && MinRebuildOK) {
        cmdwarn(0x2344);
        MinRebuildOK = 0;
    }
    if (!mre->FClose(1) && MinRebuildOK) {
        cmdwarn(0x2344);
        MinRebuildOK = 0;
    }
    return r;
}

// Write the linker response file (<tmpname>lk).
// @ 0x406e48
static void write_link_response(context_s* cx)
{
    wchar_t* buf = (wchar_t*)xnew(0x800);
    wchar_t* buf2 = (wchar_t*)xnew(0x800);
    passinfo_s* pi = cx->pass;
    FILE* fp;
    wcscpy_s(buf, 0x400, cx->tmpname);
    wcscat_s(buf, 0x400, L"lk");
    if (Nospawn) {
        fp = 0;
    } else {
        fp = _wfsopen(buf, L"wb", _SH_DENYNO);
        if (!fp)
            cmderr(0x1f52);
        echofprintf(fp, L"\xfeff");
    }
    for (flag_s* f = cx->flags; f; f = f->next) {
        if (flag_this_pass(f, pi)) {
            if (!(f->flags & 8))
                echofprintf(fp, L"%c", pi->prefix);
            echofprintf(fp, L"%s", replaca(buf, 0x400, f->name, cx));
            if (f->arg) {
                if (!(f->flags & 4))
                    echofprintf(fp, L" ");
                strqcpy(buf, replaca(buf2, 0x400, f->arg, cx));
                echofprintf(fp, L"%s", buf);
            }
            echofprintf(fp, L"\r\n");
        }
    }
    for (source_s* s = cx->sources; s; s = s->next) {
        if (s->type == 6) {
            strqcpy(buf, s->fullname);
            echofprintf(fp, L"%cdef:%s\r\n", pi->prefix, buf);
        }
    }
    for (source_s* s = cx->sources; s; s = s->next) {
        if (Sourceinfo[s->type].kind == 1 && s->type != 6) {
            strqcpy(buf, s->fullname);
            echofprintf(fp, L"%s\r\n", buf);
        }
    }
    if (fp)
        fclose(fp);
    xfree(buf2);
    xfree(buf);
}

// Edit and Continue: describe the compile in ENC_* environment variables for the back end.
// @ 0x40701f
static void set_enc_environment(context_s* cx, const wchar_t* exe)
{
    wchar_t* cwd = 0;
    wchar_t* buf = (wchar_t*)xnew(0x800);
    wchar_t* buf2 = (wchar_t*)xnew(0x800);
    size_t n;
    if (_wgetcwd(buf, 0x400)) {
        n = wcslen(buf) + 1;
        cwd = (wchar_t*)xnew(n * sizeof(wchar_t));
        wcscpy_s(cwd, n, buf);
    }
    const wchar_t* cc = fullccpath();
    n = wcslen(cc) + 1;
    wchar_t* cl = (wchar_t*)xnew(n * sizeof(wchar_t));
    wcscpy_s(cl, n, cc);
    unsigned m = replaca_strlen(L"%f", cx) + 1;
    wchar_t* src = (wchar_t*)xnew(m * sizeof(wchar_t));
    replaca(src, m, L"%f", cx);
    Bigbuf[0] = 0;
    canonpath(Bigbuf, PdbName, 0x400);
    complete_filename(L"pdb", Bigbuf, 0x400, L"vc80");
    n = wcslen(Bigbuf) + 1;
    wchar_t* pdb = (wchar_t*)xnew(n * sizeof(wchar_t));
    wcscpy_s(pdb, n, Bigbuf);

    int len = 0;
    for (flag_s* f = cx->cmdflags; f; f = f->next) {
        if ((f->flags & 0xa0) != 0x80 && wcscmp(f->name, L"ZX")) {
            len += wcslen(f->name) + 2;
            if (f->arg) {
                if (f->flags & 0x20)
                    len += replaca_strlen(f->arg, cx);
                else
                    len += strqlen(f->arg);
            }
        }
    }
    if (!ForceType)
        len += 4;
    len += 3;
    wchar_t* cmd = (wchar_t*)xnew(len * sizeof(wchar_t));
    *cmd = 0;
    wchar_t* p = cmd;
    for (flag_s* f = cx->cmdflags; f; f = f->next) {
        if ((f->flags & 0xa0) != 0x80 && wcscmp(f->name, L"ZX")) {
            p = append(p, len - (p - cmd), L"-");
            p = append(p, len - (p - cmd), f->name);
            if (f->arg) {
                if (f->flags & 0x20) {
                    replaca(buf2, 0x400, f->arg, cx);
                    strqcpy(buf, buf2);
                    p = append(p, len - (p - cmd), buf);
                } else {
                    strqcpy(buf2, f->arg);
                    p = append(p, len - (p - cmd), buf2);
                }
            }
            p = append(p, len - (p - cmd), L" ");
        }
    }
    if (!ForceType) {
        p = append(p, len - (p - cmd), cx->source->type ? L"-TP" : L"-TC");
        p = append(p, len - (p - cmd), L" ");
    }
    append(p, len - (p - cmd), L"-X");
    if (Verbose) {
        if (cwd)
            print(2, L"%s=%s\n", L"ENC_CWD", cwd);
        if (cl)
            print(2, L"%s=%s\n", L"ENC_CL", cl);
        if (src)
            print(2, L"%s=%s\n", L"ENC_SRC", src);
        if (pdb)
            print(2, L"%s=%s\n", L"ENC_PDB", pdb);
        print(2, L"%s=%s\n", L"ENC_CMD", cmd);
    }
    if (!Nospawn
        && ((cwd && _wputenv_s(L"ENC_CWD", cwd)) || _wputenv_s(L"ENC_CL", cl) || _wputenv_s(L"ENC_SRC", src)
            || (pdb && _wputenv_s(L"ENC_PDB", pdb)) || _wputenv_s(L"ENC_CMD", cmd)))
        cmderr(0x1f5d, exe);
    xfree(cmd);
    xfree(pdb);
    xfree(src);
    xfree(cl);
    xfree(cwd);
    xfree(buf2);
    xfree(buf);
}

// The link pass.
// @ 0x40742e
static int dolink(context_s* cx)
{
    wchar_t cmd[0x800];
    wchar_t exename[0x402];
    Action = 1;
    wchar_t* quoted = (wchar_t*)xnew(0x800);
    passinfo_s* pi = cx->pass;
    const wchar_t* exe = pi->exe;
    const wchar_t* host = pi->host;
    wchar_t* p = cmd;
    if (host) {
        strqcpy(quoted, host);
        p = append(cmd, 0x800, quoted);
    }
    strqcpy(quoted, exe);
    p = append(p, 0x800 - (p - cmd), quoted);
    write_link_response(cx);
    p = append(p, 0x800 - (p - cmd), L" /link ");
    switch (ErrorReportingGetMode()) {
    case 1:
        p = append(p, 0x800 - (p - cmd), L"/errorreport:prompt ");
        break;
    case 2:
        p = append(p, 0x800 - (p - cmd), L"/errorreport:queue ");
        break;
    case 3:
        p = append(p, 0x800 - (p - cmd), L"/errorreport:send ");
        break;
    default:
        p = append(p, 0x800 - (p - cmd), L"/errorreport:none ");
        break;
    }
    p = append(p, 0x800 - (p - cmd), L"@");
    p = append(p, 0x800 - (p - cmd), cx->tmpname);
    p = append(p, 0x800 - (p - cmd), L"lk");
    if (wcslen(cmd) < 0x800) {
    wchar_t** argv = sztoszv(cmd, 0);
    if (Verbose)
        print(2, L"`%s'\n", cmd);
    int r = 0;
    if (!Nospawn) {
        if (Time)
            starttiming();
        if (host)
            r = execute((driver_phases)1, pi, host, 0, argv);
        else
            r = execute((driver_phases)1, pi, exe, pi->path, argv);
        if (Time)
            endtiming(exe);
    }
    if ((unsigned)strqlen(Exefilename) >= 0x402)
        cmderr(0x1f66, Exefilename);
    strqcpy(exename, Exefilename);
    xfree(argv);
    xfree(quoted);
    return r;
    }
    cmderr(0);

}

// near miss: aligned 308 (was 768: `int enc`, not bool, fixed the frame); the original keeps cx in ebx, f in edi, argc in a slot; ours has f in ebx, argc in edi (zero hoisted into edi) and cx in a slot; decl order of buf/pi/host/argc/len and r/argc/*av zero spellings neutral
int dopass(context_s* cx)
{
    Action = 1;
    wchar_t* buf = (wchar_t*)xnew(0x800);
    wchar_t* buf2 = (wchar_t*)xnew(0x800);
    passinfo_s* pi = cx->pass;
    source_s* source = cx->source;
    const wchar_t* exe = pi->exe;
    if (XMLdocFileName && pi->id == L'1')
        cmdwarn(0x2348);
    const wchar_t* host = pi->host;
    int argc = 0;
    unsigned len = strqlen(exe) + 1;
    if (host) {
        len += strqlen(host) + 1;
        argc = 1;
    }
    for (flag_s* f = cx->flags; f; f = f->next) {
        if (flag_this_pass(f, pi)) {
            len += replaca_strlen(f->name, cx) + 2;
            argc++;
            if (f->arg) {
                len += replaca_strlen(f->arg, cx) + 2;
                argc++;
            }
        }
    }
    wchar_t** argv = (wchar_t**)xnew((argc + 2) * sizeof(wchar_t*));
    wchar_t* cmd = (wchar_t*)xnew(len * sizeof(wchar_t));
    argv[0] = cmd;
    wchar_t** av = argv + 1;
    wchar_t* p;
    if (host) {
        strqcpy(buf, host);
        p = append(cmd, len, buf);
        *av++ = ++p;
        if (pi->isdll)
            wcscpy_s(buf, 0x400, exe);
        else
            strqcpy(buf, exe);
        p = append(p, len - (p - cmd), buf);
    } else {
        strqcpy(buf, exe);
        p = append(cmd, len, buf);
    }
    for (flag_s* f = cx->flags; f; f = f->next) {
        if (flag_this_pass(f, pi)) {
            wchar_t* q = p + 1;
            *av++ = q;
            if (!(f->flags & 8))
                *q++ = pi->prefix;
            p = append(q, len - (q - cmd), replaca(buf, 0x400, f->name, cx));
            if (f->arg) {
                if (!(f->flags & 4))
                    *av++ = ++p;
                if (pi->isdll)
                    wcscpy_s(buf, 0x400, replaca(buf2, 0x400, f->arg, cx));
                else
                    strqcpy(buf, replaca(buf2, 0x400, f->arg, cx));
                p = append(p, len - (p - cmd), buf);
            }
        }
    }
    int enc;
    if (EnableENC && wcschr(L"2", pi->id)) {
        enc = 1;
        set_enc_environment(cx, exe);
    } else {
        enc = 0;
    }
    *av = 0;
    if (Verbose) {
        CConsoleLock lock;
        print(2, L"`");
        wchar_t** a = argv;
        if (host) {
            print(2, L"%s ", host);
            a++;
        }
        print(2, L"%s", exe);
        while (*++a)
            print(2, L" %s", *a);
        print(2, L"'\n");
    }
    int r = 0;
    if (!Nospawn) {
        if (Time)
            starttiming();
        if (host)
            r = execute((driver_phases)3, pi, host, 0, argv);
        else if (pi->id == L'U' || pi->id == L'V' || source->type == 0xb)
            r = execute((driver_phases)2, pi, exe, pi->path, argv);
        else
            r = execute((driver_phases)0, pi, exe, pi->path, argv);
        if (Time)
            endtiming(exe);
    }
    if (enc && !Nospawn) {
        _wputenv_s(L"ENC_CWD", L"");
        _wputenv_s(L"ENC_CL", L"");
        _wputenv_s(L"ENC_SRC", L"");
        _wputenv_s(L"ENC_PDB", L"");
        _wputenv_s(L"ENC_CMD", L"");
    }
    xfree(argv);
    xfree(cmd);
    xfree(buf2);
    xfree(buf);
    return r;
}

void post_compile(context_s* cx)
{
    source_s* s;
    for (s = cx->sources; s && s->type != 4; s = s->next)
        ;
    cx->source = s ? s : cx->sources;
    cc_switches(cx);
    Nerrors = passes(Sourceinfo[4].passes, cx, 1, dolink);
    if (Nerrors)
        return;
    source_s* n = newsource(Exefilename, (source_type)0xb);
    n->next = cx->sources->next;
    cx->sources->next = n;
    source_s* next;
    for (s = cx->sources; s; s = next) {
        next = s->next;
        if (Sourceinfo[s->type].kind == 2) {
            cx->source = s;
            if ((Nerrors = passes(Sourceinfo[s->type].passes, cx, 1, dopass)) != 0)
                return;
        }
    }
}

// near miss: aligned 245, the original keeps 0 in ebx, w in ebx/p in esi and the pass-list address in a slot; ours has list in esi, p in ebx, w spilled; local decl order, p-init order, si->passes, while/for forms, condition order all neutral
// Run the compile passes over one batch of sources; returns the number that failed.
// @ 0x407b49
static int compile_batch(context_s* cx, worklist_s* wl)
{
    wchar_t buf[0x400];
    pass_type* const* list = &Sourceinfo[wl->source->type].passes;
    int nfailed = 0;
    int npasses = 0;
    pass_type* p;
    for (p = *list; *p != 10; p++)
        if (Passinfo[*p].active)
            npasses++;
    int batch;
    int ipass;
    if (BatchPasses && BatchPassOK && npasses > 1) {
        cx->batch = wl;
        p = *list;
        batch = 1;
        ipass = 0;
    } else {
        cx->batch = 0;
        batch = 0;
    }
    do {
        if (batch) {
            if (!Passinfo[*p].active)
                continue;
            if (ipass++ > 0) {
                worklist_s* prev = 0;
                worklist_s* w = wl;
                do {
                    worklist_s* n = w->next;
                    w->next = prev;
                    prev = w;
                    w = n;
                } while (w);
                wl = prev;
                cx->batch = wl;
            }
            cx->pass = &Passinfo[*p];
            cx->source = wl->source;
            if (ipass == 1) {
                if (first_batch)
                    first_batch = 0;
                else
                    print(2, get_message(0x83));
            } else if (ipass == 2 && npasses > 2) {
                print(2, get_message(0x84));
            } else if (ipass == npasses && !fLTCG) {
                print(2, get_message(0x85));
            }
        }
        for (worklist_s* w = wl; w; w = w->next) {
            if (batch && w->failed)
                continue;
            source_s* s = w->source;
            cx->source = s;
            cc_switches(cx);
            if (!batch || ipass <= 1)
                print(2, L"%s\n", filename(buf, 0x400, s->name));
            if (batch) {
                acquire_pass(cx);
                if (!w->next)
                    cx->pass->last = 1;
                else
                    cx->pass->last = 0;
                Nerrors = dopass(cx);
            } else {
                Nerrors = passes(*list, cx, 1, dopass);
            }
            if (Nerrors) {
                nfailed++;
                w->failed = 1;
                if (batch)
                    rm_il(1);
            }
            if (batch && ipass != npasses)
                continue;
            if (Object) {
                source_s* n = newsource(Object, (source_type)4);
                n->next = s->next;
                s->next = n;
            }
            rm_il(1);
        }
        if (!batch)
            break;
    } while (*++p != 10);
    cx->batch = 0;
    return nfailed;
}

// Not the /GS decision (docs/c2/frame.md 3.6): the original shadows cx too (limit_batch_files writes through a
// pointer loaded from it) but keeps the copy in ebx throughout; ours spills ebx in the loop, so the copy gets a slot
// (frame 0x828 vs 0x824) and the same-file register conventions of mr_prepare/compile_batch shift. Find what takes
// ebx in our loop (tools/c2trace.py, @Spillcosts@12).
// near miss: aligned 305, the original pushes esi/edi after mr_prepare (shrink-wrapped) and reloads n->source in the batch loop; ours CSEs it into a register and GS-copies cx; decl order, while/for, short temp for batch, comma-step neutral
void compile(context_s* cx)
{
    CAList lists;
    int failed = 0;
    wchar_t buf[0x400];
    limit_batch_files(cx);
    worklist_s* w = mr_prepare(&lists, cx, build_full_worklist(cx));
    while (w || (w = mr_next(cx, &lists)) != 0) {
        while (w) {
            pass_type* passes = Sourceinfo[w->source->type].passes;
            w->source->batch = 0;
            worklist_s* last = w;
            worklist_s* n;
            for (n = w->next; n && Sourceinfo[n->source->type].passes == passes && last->source->batch < MaxBatchId;
                 n = n->next) {
                n->source->batch = last->source->batch + 1;
                last = n;
            }
            last->next = 0;
            failed |= compile_batch(cx, w);
            w = n;
        }
        w = mr_next(cx, &lists);
    }
    {
        CConsoleLock lock;
        if (cx->uptodate) {
            print(2, get_message(0x82));
            SRCTARG* next;
            for (SRCTARG* st = cx->uptodate; st; st = next) {
                next = PstNext(st);
                print(2, L"%s\n", filename(buf, 0x400, WORKLIST(st)->source->name));
                st->psrctargNext = lists.pSucceeded;
                lists.pSucceeded = st;
            }
        }
    }
    if (failed)
        Nerrors = failed;
    else
        post_compile(cx);
}
