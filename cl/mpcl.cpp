// cl.exe mpcl.obj (F:\SP\vctools\compiler\cl\tn386\releaseX86\mpcl.obj): /MP multi-process compile support
//
// The driver started with /MP becomes a scheduler: it spawns MPCount-1 copies of itself as servers
// (start_server), talks to each over a pair of pipes (PipeProcessChannel), and hands them actions from a queue
// (whole-file compiles, or single passes when batching). worker_thread runs one server conversation;
// MP_server_main is the other end, run by the child cl.exe.
#define WIN32_LEAN_AND_MEAN     // winioctl.h has an enumerator named Unknown (cl.h declares the flag list)
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>

#include "cl.h"

// @ 0x4014b8 swprintf  (swprintf.inl's static inline: link.exe /OPT:ICF folded this copy into clmain's)

inline void* __cdecl operator new(size_t n) { return xnew(n); }
void __cdecl operator delete(void* p);

// a /MP protocol failure: the exception the worker and server frames catch (__except code 1)
#define MP_FAIL() RaiseException(1, 0, 0, 0)

class ProcessChannel;

struct action_t {
    int kind;                   // 0x00: 0 = run one pass, 1 = compile a file, 3 = server shutdown
    worklist_s* w;              // 0x04
    source_s* src;              // 0x08
    int pass;                   // 0x0c: index into Sourceinfo[src->type].passes
    int batch;                  // 0x10
    action_t* next;             // 0x14

    action_t(int k = 0) : kind(k), w(0), src(0), pass(0), batch(0) {}
    action_t(int kind, worklist_s* w, int batch);
    action_t(ProcessChannel* ch);
    ~action_t();
    int is_last_pass();
    int is_active_pass();
    void send(ProcessChannel* ch);
};

class ProcessChannel {
public:
    HANDLE process;             // 0x04

    ProcessChannel() : process(INVALID_HANDLE_VALUE) {}
    ProcessChannel(HANDLE p) : process(p) {}
    virtual void write(const void* p, unsigned long n) = 0;
    virtual void read(void* p, unsigned long n) = 0;
    virtual void close() = 0;

    void write_int(int v) { write(&v, sizeof v); }
    int read_int();
    size_t read_size_t();
    void expect_int(int v);
    void write_string(const wchar_t* s);
    wchar_t* read_string();
    void write_source(source_s* s);
    source_s* read_source();
    void read_robust(void* p, unsigned long n);
    int read_int_robust();
    void expect_int_robust(int v);
    void kill();
};

class PipeProcessChannel : public ProcessChannel {
public:
    HANDLE hwrite;              // 0x08
    HANDLE hread;               // 0x0c

    // __forceinline: plain `inline` is not inlined into MP_server_main (inliner budget?); the original is
    __forceinline PipeProcessChannel(HANDLE w, HANDLE r) : hwrite(w), hread(r) {}
    PipeProcessChannel(HANDLE proc, HANDLE r, HANDLE w) : ProcessChannel(proc), hwrite(w), hread(r) {}
    virtual void write(const void* p, unsigned long n);
    virtual void read(void* p, unsigned long n);
    virtual void close();
};

// An intrusive FIFO of T (T has a `next`); `sentinel.next` is the head. `sync` adds a critical section.
template <class T> class Queue {
public:
    int sync;                   // 0x00
    CRITICAL_SECTION cs;        // 0x04
    T sentinel;                 // 0x1c: sentinel.next (0x30) is the head
    T* tail;                    // 0x34
    int count;                  // 0x38

    Queue(int sync = 0) : sync(sync)
    {
        if (this->sync)
            InitializeCriticalSection(&cs);
        sentinel.next = tail = &sentinel;
        count = 0;
    }
    ~Queue()
    {
        T* p = sentinel.next;
        while (p != &sentinel) {
            T* n = p->next;
            delete p;
            p = n;
        }
        if (sync)
            DeleteCriticalSection(&cs);
    }
    void lock() { EnterCriticalSection(&cs); }
    void unlock() { LeaveCriticalSection(&cs); }
    T* try_head_nosync()
    {
        if (tail == &sentinel)
            return 0;
        T* p = sentinel.next;
        sentinel.next = p->next;
        p->next = 0;
        if (tail == p)
            tail = &sentinel;
        count--;
        return p;
    }
    T* head()
    {
        lock();
        while (tail == &sentinel) {
            unlock();
            Sleep(0);
            lock();
        }
        T* p = sentinel.next;
        sentinel.next = p->next;
        p->next = 0;
        if (tail == p)
            tail = &sentinel;
        count--;
        unlock();
        return p;
    }
    // `moved++` comes first in the block: eax then holds the result across the whole splice, so the splice's
    // temporaries take ebx/edi, q.tail is re-read after the first store, and q.count is cleared with `and`.
    int append_nosync(Queue& q)
    {
        int moved = 0;
        if (q.tail != &q.sentinel) {
            moved++;
            tail->next = q.sentinel.next;
            tail = q.tail;
            tail->next = &sentinel;
            q.tail = &q.sentinel;
            q.sentinel.next = &q.sentinel;
            count += q.count;
            q.count = 0;
        }
        return moved;
    }
    int size() const
    {
        EnterCriticalSection((CRITICAL_SECTION*)&cs);
        int n = count;
        LeaveCriticalSection((CRITICAL_SECTION*)&cs);
        return n;
    }
    int add_head_nosync(T* p)
    {
        if (tail == &sentinel)
            tail = p;
        p->next = sentinel.next;
        sentinel.next = p;
        return ++count;
    }
    void clean()
    {
        if (sync)
            lock();
        T* p = sentinel.next;
        while (p != &sentinel) {
            T* n = p->next;
            delete p;
            p = n;
        }
        count = 0;
        tail = &sentinel;
        sentinel.next = &sentinel;
        if (sync)
            unlock();
    }
    int add_tail_nosync(T* p)
    {
        p->next = &sentinel;
        tail->next = p;
        tail = p;
        return ++count;
    }
    int add_tail(T* p)
    {
        lock();
        int n = add_tail_nosync(p);
        unlock();
        return n;
    }
    int add_head(T* p)
    {
        lock();
        int n = add_head_nosync(p);
        unlock();
        return n;
    }
};

// ---- globals ----
int MPCount;                            // 0x417bf4
int MPSyncErrors;                       // 0x417bf8
long progress;                          // 0x417bfc
long current_batch_sources;             // 0x41a298
CRITICAL_SECTION critical_section;      // 0x41a29c
int is_server_run;                      // 0x41a2b4
action_t* (*get_action)();              // 0x41a2b8
long remaining_passes;                  // 0x41a2bc
worklist_s* wlist;                      // 0x41a2c0
long status;                            // 0x41a2c4
unsigned next_batch;                    // 0x41a2c8
unsigned num_batches;                   // 0x41a2cc
int MP_batching;                        // 0x41a2d0
Queue<action_t>* batches;               // 0x41a2d4
wchar_t server_filename[1024];          // 0x41a2d8
int MPSeen;                             // 0x41aad8
wchar_t* MPParams;                      // 0x41aadc
int MPLowPriority;                      // 0x41aae0
int MPCancel;                           // 0x41aae4
int MPDebug;                            // 0x41aae8
int MPAllowBatching;                    // 0x41aaec
HANDLE g_hMutex;                        // 0x41aaf0
Queue<action_t> work_queue(1);          // 0x41ab30
Queue<action_t> refill_stack(1);        // 0x41aaf4
__declspec(thread) unsigned long MP_index;   // .tls+4

// ---- action_t ----
action_t::action_t(int kind, worklist_s* w, int batch)
    : kind(kind), w(w), pass(0), batch(batch)
{
    if (w)
        src = w->source;
    else
        src = 0;
}

action_t::~action_t()
{
    if (!w || w->source != src)
        xfree(src);
}

void init_mutex()
{
    wchar_t name[256];
    wchar_t value[20];
    SECURITY_ATTRIBUTES sa;
    swprintf(name, 256, L"MPCL_MUTEX_%d", GetCurrentProcessId());
    sa.nLength = sizeof sa;
    sa.lpSecurityDescriptor = 0;
    sa.bInheritHandle = TRUE;
    g_hMutex = CreateMutexW(&sa, FALSE, name);
    swprintf(value, 20, L"%.16X", g_hMutex);
    SetEnvironmentVariableW(L"MPCL_MUTEX_HANDLE", value);
}

void close_mutex()
{
    if (g_hMutex)
        CloseHandle(g_hMutex);
}

#pragma warning(push)
#pragma warning(disable : 4716)   // MP_is_server has no return value
int MP_is_server()
{
    wchar_t buf[10];
    if (GetEnvironmentVariableW(L"MPCL_SERVER_373011", buf, 10))
        is_server_run = wcscmp(buf, L"bananana") == 0;
}   // the original has no return value: it returns whatever eax holds
#pragma warning(pop)

int action_t::is_last_pass()
{
    return Sourceinfo[src->type].passes[pass + 1] == PASS_END;
}

int action_t::is_active_pass()
{
    return Passinfo[Sourceinfo[src->type].passes[pass]].flags & 1;
}

struct read_args {
    ProcessChannel* ch;
    void* p;
    unsigned long n;
    int ok;
};

unsigned long __stdcall ProcessChannel_read_thread(void* arg)
{
    read_args* a = (read_args*)arg;
    __try {
        a->ch->read(a->p, a->n);
        a->ok = 1;
    } __except (GetExceptionCode() == 1) {
        ((read_args*)arg)->ok = 0;
    }
    return 0;
}

int ProcessChannel::read_int()
{
    int v;
    read(&v, sizeof v);
    return v;
}

size_t ProcessChannel::read_size_t()
{
    size_t v;
    read(&v, sizeof v);
    return v;
}

void ProcessChannel::expect_int(int v)
{
    if (v != read_int())
        MP_FAIL();
}

void ProcessChannel::write_string(const wchar_t* s)
{
    int n = wcslen(s) * sizeof(wchar_t);
    write(&n, sizeof n);
    write(s, n + sizeof(wchar_t));
}

wchar_t* ProcessChannel::read_string()
{
    int n = read_int();
    wchar_t* s = (wchar_t*)xnew(n + 2);
    read(s, n + 2);
    return s;
}

void ProcessChannel::write_source(source_s* s)
{
    int size = 0;
    size += sizeof(int) + (wcslen(s->name) + 1) * sizeof(wchar_t);
    size += sizeof(int) + (wcslen(s->fullname) + 1) * sizeof(wchar_t);
    size += sizeof(int) + (wcslen(s->name3) + 1) * sizeof(wchar_t) + sizeof(int) + 2 * sizeof(short);
    write(&size, sizeof size);
    write_string(s->name);
    write_string(s->fullname);
    write_string(s->name3);
    write(&s->type, sizeof s->type);
    write(&s->f18, sizeof s->f18);
    write(&s->batch, sizeof s->batch);
}

source_s* ProcessChannel::read_source()
{
    int size;
    read(&size, sizeof size);
    source_s* s = (source_s*)xnew(size + sizeof(source_s));
    char* p = (char*)(s + 1);
    read(p, size);
    int len = *(int*)p;
    p += sizeof(int);
    s->name = (wchar_t*)p;
    p += len + sizeof(wchar_t);
    len = *(int*)p;
    p += sizeof(int);
    s->fullname = (wchar_t*)p;
    p += len + sizeof(wchar_t);
    len = *(int*)p;
    p += sizeof(int);
    s->name3 = (wchar_t*)p;
    s->ilfile = 0;
    p += len + sizeof(wchar_t);
    s->type = (source_type)*(int*)p;
    p += sizeof(int);
    s->f18 = *(short*)p;
    s->batch = *(short*)(p + sizeof(short));
    s->next = 0;
    return s;
}

void PipeProcessChannel::close()
{
    CloseHandle(hread);
    CloseHandle(hwrite);
}

void __cdecl operator delete(void* p)
{
    xfree(p);
}

// Debug tracing, compiled out. `inline` matters: a varargs function is never inlined, so it is emitted out of line
// as a COMDAT after its callers, and they don't see its (empty) register usage: `pop ecx` cleanups, not `add esp`.
inline void thread_print(const wchar_t* fmt, ...)
{
}

void sync_print(int fd, const wchar_t* fmt, ...)
{
    __try {
        WaitForSingleObject(g_hMutex, INFINITE);
        int len;
        wchar_t* s = format(&len, fmt, (char*)(&fmt + 1));
        _write_helper(fd, s, len);
        xfree(s);
    } __finally {
        ReleaseMutex(g_hMutex);
    }
}

int NT_err(int ok)
{
    if (!ok)
        MP_FAIL();
    return ok;
}

size_t env_size(const wchar_t* env)
{
    const wchar_t* p = env;
    while (*p) {
        while (*p)
            p++;
        p++;
    }
    return p - env;
}

wchar_t* copy_env(wchar_t* dst, size_t n, const wchar_t* src)
{
    size_t i = 0;
    while (*src) {
        while (*src) {
            if (i >= n)
                cmderr(0);
            *dst++ = *src++;
            i++;
        }
        *dst++ = 0;
        i++;
        src++;
    }
    return dst;
}

void* decode_handle(const wchar_t* s)
{
    void* h;
    swscanf_s(s, L"%p", &h);
    return h;
}

void get_mutex()
{
    wchar_t buf[20];
    if (!g_hMutex) {
        NT_err(GetEnvironmentVariableW(L"MPCL_MUTEX_HANDLE", buf, 20) != 0);
        if (swscanf_s(buf, L"%p", &g_hMutex) != 1)
            g_hMutex = 0;
    }
}

void insert_mp_diag_mutex_switch()
{
    wchar_t buf[20];
    if (g_hMutex) {
        NT_err(GetEnvironmentVariableW(L"MPCL_MUTEX_HANDLE", buf, 20) != 0);
        if (MPSyncErrors)
            appendflag(&Context->flags, newflag(L"MPdiagMutex", buf, L"1PAT2", 0));
    }
}

void progress_indication_batching(action_t* a)
{
    wchar_t buf[1024];
    int changed;
    long n = a->pass + a->batch * 4;
    EnterCriticalSection(&critical_section);
    if (n <= progress) {
        changed = 0;
    } else {
        changed = 1;
        progress = n;
    }
    LeaveCriticalSection(&critical_section);
    if (changed) {
        if (a->pass == 0) {
            if (n)
                sync_print(2, get_message(0x83));
        } else if (!a->is_last_pass())
            sync_print(2, get_message(0x84));
        else if (!fLTCG)
            sync_print(2, get_message(0x85));
    }
    if (a->pass == 0)
        sync_print(2, L"%s\n", filename(buf, 1024, a->src->name));
}

void schedule_next_batch()
{
    if (next_batch < num_batches) {
        current_batch_sources = batches[next_batch].count;
        work_queue.append_nosync(batches[next_batch]);
        next_batch++;
    }
}

action_t* get_action_nonbatching()
{
    return work_queue.head();
}

void CreatePipe_robust(HANDLE* r, HANDLE* w, SECURITY_ATTRIBUTES* sa, unsigned long size)
{
    int tries = 1;
    while (!CreatePipe(r, w, sa, size)) {
        if (GetLastError() != ERROR_PIPE_BUSY)
            MP_FAIL();
        else {
            if (++tries > 5) {
                MP_FAIL();
                break;
            }
            Sleep(250);
        }
    }
}

void MP_get_mutex()
{
    get_mutex();
}

action_t::action_t(ProcessChannel* ch) : w(0), src(0), batch(0)
{
    kind = ch->read_int();
    switch (ch->read_int()) {
    case 0:
        src = 0;
        break;
    case 1:
        src = ch->read_source();
        break;
    default:
        MP_FAIL();
    }
    pass = ch->read_int();
}

void action_t::send(ProcessChannel* ch)
{
    ch->write_int(kind);
    if (src) {
        ch->write_int(1);
        ch->write_source(src);
    } else
        ch->write_int(0);
    ch->write_int(pass);
}

void ProcessChannel::read_robust(void* p, unsigned long n)
{
    HANDLE h[2];
    read_args a;
    h[0] = INVALID_HANDLE_VALUE;
    h[1] = INVALID_HANDLE_VALUE;
    __try {
        a.ch = this;
        a.p = p;
        a.n = n;
        a.ok = 0;
        h[0] = CreateThread(0, 0, ProcessChannel_read_thread, &a, 0, (DWORD*)&p);
        NT_err(h[0] != 0);
        h[1] = process;
        switch (WaitForMultipleObjects(2, h, FALSE, INFINITE)) {
        case WAIT_OBJECT_0:
            if (!a.ok)
                MP_FAIL();
            break;
        case WAIT_OBJECT_0 + 1:     // the server process died
            MP_FAIL();
            break;
        default:
            MP_FAIL();
            break;
        }
    } __finally {
        if (h[0] != INVALID_HANDLE_VALUE)
            CloseHandle(h[0]);
    }
}

int ProcessChannel::read_int_robust()
{
    int v;
    read_robust(&v, sizeof v);
    return v;
}

void ProcessChannel::expect_int_robust(int v)
{
    if (v != read_int_robust())
        MP_FAIL();
}

void ProcessChannel::kill()
{
    write_int(0x29a);
    expect_int(0x298);
    WaitForSingleObject(process, INFINITE);
    CloseHandle(process);
}

void PipeProcessChannel::write(const void* p, unsigned long n)
{
    DWORD written;
    NT_err(WriteFile(hwrite, p, n, &written, 0));
}

void PipeProcessChannel::read(void* p, unsigned long n)
{
    unsigned long left = n;
    while (left > 0) {
        NT_err(ReadFile(hread, p, left, &n, 0));
        left -= n;
        p = (char*)p + n;
    }
}

wchar_t* merge_env(const wchar_t* extra)
{
    wchar_t* env = GetEnvironmentStringsW();
    size_t n = env_size(env) + env_size(extra);
    wchar_t* buf = (wchar_t*)xnew((n + 1) * sizeof(wchar_t));
    wchar_t* p = copy_env(buf, n - 1, extra);
    p = copy_env(p, n - (p - buf) - 1, env);
    *p = 0;
    return buf;
}

// `mov eax,[esi]; sub eax,0; je`: a linear switch in the sub form (cases 0 and 1 score 1, isel.md 9.5) whose last
// node is not compared because the default is __assume(0)
void dispatch_compilation(ProcessChannel* ch, action_t* a)
{
    Action = 1;
    switch (a->kind) {
    case 0:
        thread_print(L"", a->src->fullname, a->pass);
        break;
    case 1:
        thread_print(L"", a->src->fullname);
        break;
    default:
        __assume(0);
    }
    ch->write_int(0x29b);
    a->send(ch);
    ch->expect_int(0x298);
    ch->expect_int_robust(0x299);
    a->w->nerrors = ch->read_int();
    if (a->w->object)
        xfree(a->w->object);
    if (ch->read_int() - 0x29c != 0)
        a->w->object = 0;
    else
        a->w->object = ch->read_string();
}

action_t* get_action_batching()
{
    for (;;) {
        work_queue.lock();
        action_t* a = work_queue.try_head_nosync();
        if (!a) {
            refill_stack.lock();
            if (refill_stack.size())
                work_queue.append_nosync(refill_stack);
            else if (next_batch < num_batches)
                schedule_next_batch();
            refill_stack.unlock();
        }
        work_queue.unlock();
        if (a)
            return a;
        Sleep(0);
    }
}

void schedule_next_pass(action_t* a)
{
    if (!a->w->nerrors)
        InterlockedDecrement(&remaining_passes);
    else {
        for (int i = a->pass; Sourceinfo[a->src->type].passes[i] != PASS_END; i++)
            InterlockedDecrement(&remaining_passes);
    }
    if (!a->is_last_pass()) {
        a->pass++;
        refill_stack.add_head(a);
    } else
        a->w->done = 1;
}

void schedule_death()
{
    for (int i = 0; i < MPCount; i++)
        work_queue.add_tail(new action_t(3));
}

void init_work_queue()
{
    for (worklist_s* w = wlist; w; w = w->next) {
        action_t* a = new action_t(1);
        a->w = w;
        a->src = w->source;
        work_queue.add_tail(a);
    }
    schedule_death();
}

void init_batches()
{
    worklist_s* w;
    int i;
    num_batches = 0;
    for (w = wlist; w; num_batches++) {
        pass_type* p = Sourceinfo[w->source->type].passes;
        i = 0;
        do {
            if (p != Sourceinfo[w->source->type].passes || i >= MaxBatchId + 1)
                break;
            w = w->next;
            i++;
        } while (w);
    }
    batches = new Queue<action_t>[num_batches];
    w = wlist;
    for (unsigned b = 0; b < num_batches; b++) {
        pass_type* p = Sourceinfo[w->source->type].passes;
        i = 0;
        do {
            if (p != Sourceinfo[w->source->type].passes || i >= MaxBatchId + 1)
                break;
            action_t* a = new action_t(0, w, b);
            Queue<action_t>& q = batches[b];
            a->next = &q.sentinel;
            q.tail->next = a;
            q.count++;
            q.tail = a;
            w = w->next;
            i++;
        } while (w);
    }
}

void free_batches()
{
    for (unsigned b = 0; b < num_batches; b++)
        batches[b].clean();
    delete[] batches;
}

// Frame slots (frame.md rules 3, 4, 6): one block-scoped `h` serves both DuplicateHandle calls, so it has 4 uses, is
// coloured right after `p` and joins p's slot (as `process` does later); with one `h` per block each has 2 uses, comes
// after `vars` in the base order and joins the newest compatible slot, which is vars'. The (process, read, write)
// constructor order makes the inlined constructor load parent_write first, which breaks the 5/5 use tie with
// parent_read the original's way.
ProcessChannel* start_server(int id)
{
    STARTUPINFOW self;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    SECURITY_ATTRIBUTES sa;
    HANDLE child_read, child_write;
    wchar_t* vars;
    HANDLE parent_read, parent_write;
    wchar_t num[10];

    sa.nLength = sizeof sa;
    sa.lpSecurityDescriptor = 0;
    sa.bInheritHandle = TRUE;
    GetStartupInfoW(&self);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    GetCurrentProcess();
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    CreatePipe_robust(&child_read, &parent_write, &sa, 0);
    CreatePipe_robust(&parent_read, &child_write, &sa, 0);
    {
        HANDLE h;
        NT_err(DuplicateHandle(GetCurrentProcess(), parent_write, GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS));
        CloseHandle(parent_write);
        parent_write = h;
        NT_err(DuplicateHandle(GetCurrentProcess(), parent_read, GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS));
        CloseHandle(parent_read);
        parent_read = h;
    }

    vars = (wchar_t*)xnew(95 * sizeof(wchar_t));
    {
        size_t left = 95;
        swprintf_s(num, 9, L"%p", child_write);
        int n = swprintf(vars, left, L"%s=%s", L"MPCL_WRITE_PIPE_HANDLE", num);
        wchar_t* p = vars + n + 1;
        left -= n + 1;
        swprintf_s(num, 9, L"%p", child_read);
        n = swprintf(p, left, L"%s=%s", L"MPCL_READ_PIPE_HANDLE", num);
        p += n + 1;
        left -= n + 1;
        n = swprintf(p, left, L"%s=%d", L"MPCL_SERVER_ID", id);
        p[n + 1] = 0;
    }

    wchar_t* env = merge_env(vars);
    if (!CreateProcessW(server_filename, GetCommandLineW(), 0, 0, TRUE, CREATE_UNICODE_ENVIRONMENT, env, 0, &si, &pi)) {
        thread_print(L"");
        MP_FAIL();
    }
    HANDLE process = pi.hProcess;
    if (MPLowPriority)
        SetThreadPriority(pi.hThread, THREAD_PRIORITY_BELOW_NORMAL);
    CloseHandle(pi.hThread);
    CloseHandle(child_write);
    CloseHandle(child_read);
    xfree(env);
    xfree(vars);
    return new PipeProcessChannel(process, parent_read, parent_write);
}

void MP_server_main()
{
    int done = 0;
    passinfo_s* last = 0;
    __try {
        wchar_t buf[10];
        Action = 1;
        is_server_run = 1;
        insert_mp_diag_mutex_switch();
        NT_err(GetEnvironmentVariableW(L"MPCL_WRITE_PIPE_HANDLE", buf, 9) != 0);
        HANDLE w = decode_handle(buf);
        NT_err(GetEnvironmentVariableW(L"MPCL_READ_PIPE_HANDLE", buf, 9) != 0);
        HANDLE r = decode_handle(buf);
        ProcessChannel* ch = new PipeProcessChannel(w, r);
        NT_err(GetEnvironmentVariableW(L"MPCL_SERVER_ID", buf, 10) != 0);
        MP_index = _wtoi(buf);
        thread_print(L"");
        ch->write_int(0x298);
        switch (ch->read_int()) {
        case 0x29e:
            MP_batching = 1;
            break;
        case 0x29f:
            MP_batching = 0;
            break;
        default:
            MP_FAIL();
        }
        while (!done) {
            switch (ch->read_int()) {
            case 0x29a:
                ch->write_int(0x298);
                thread_print(L"");
                ch->close();
                delete ch;
                passes(MP_Cleanup_passes, Context, 0, dopass);
                done = 1;
                break;
            case 0x29b: {
                action_t* a = new action_t(ch);
                ch->write_int(0x298);
                switch (a->kind) {
                case 0: {
                    passinfo_s* pi = &Passinfo[Sourceinfo[a->src->type].passes[a->pass]];
                    if (last && pi != last) {
                        ShutDownDLL(last);
                        last = pi;
                    }
                    Context->pass = pi;
                    Context->source = a->src;
                    cc_switches(Context);
                    acquire_pass(Context);
                    Context->pass->flags &= ~8;
                    thread_print(L"", a->src->fullname, a->pass);
                    Nerrors = dopass(Context);
                    thread_print(L"");
                    ch->write_int(0x299);
                    ch->write_int(Nerrors);
                    if (Nerrors)
                        rm_il(1);
                    if (Object) {
                        thread_print(L"", Object);
                        ch->write_int(0x29c);
                        ch->write_string(Object);
                    } else {
                        thread_print(L"");
                        ch->write_int(0x29d);
                    }
                    if (a->is_last_pass())
                        rm_il(1);
                    break;
                }
                case 1: {
                    int kind = a->src->type;
                    Context->source = a->src;
                    cc_switches(Context);
                    thread_print(L"", a->src->fullname);
                    Nerrors = passes(Sourceinfo[kind].passes, Context, 0, dopass);
                    thread_print(L"");
                    ch->write_int(0x299);
                    ch->write_int(Nerrors);
                    if (Object) {
                        thread_print(L"", Object);
                        ch->write_int(0x29c);
                        ch->write_string(Object);
                    } else {
                        thread_print(L"");
                        ch->write_int(0x29d);
                    }
                    rm_il(1);
                    delete a;
                    break;
                }
                default:
                    thread_print(L"");
                    MP_FAIL();
                }
                break;
            }
            }
        }
    } __except (GetExceptionCode() == 1) {
    }
}

unsigned long __stdcall worker_thread(void* arg)
{
    wchar_t buf[1024];
    int done = 0;
    MP_index = (unsigned long)arg;
    __try {
        ProcessChannel* ch = start_server(MP_index);
        ch->expect_int(0x298);
        if (MP_batching)
            ch->write_int(0x29e);
        else
            ch->write_int(0x29f);
        while (!done && !status) {
            action_t* a = get_action();
            switch (a->kind) {
            case 0:
                if (a->is_active_pass()) {
                    progress_indication_batching(a);
                    dispatch_compilation(ch, a);
                }
                schedule_next_pass(a);
                if (!remaining_passes)
                    schedule_death();
                break;
            case 1:
                Action = 1;
                sync_print(2, L"%s\n", filename(buf, 1024, a->src->name));
                dispatch_compilation(ch, a);
                a->w->done = 1;
                xfree(a);
                break;
            default:
                xfree(a);
                ch->kill();
                ch->close();
                done = 1;
                break;
            }
        }
        delete ch;
    } __except (GetExceptionCode() == 1) {
        InterlockedExchange(&status, 1);
        thread_print(L"");
    }
    return 0;
}

void MP_main()
{
    worklist_s* w;
    int i;
    is_server_run = 0;
    init_mutex();
    status = 0;
    InitializeCriticalSection(&critical_section);
    MaxBatchId = 9;
    limit_batch_files(Context);
    wlist = build_full_worklist(Context);
    i = 0;
    for (w = wlist; w; w = w->next)
        w->source->batch = i++;
    int maxactive = 0;
    for (w = wlist; w; w = w->next) {
        int n = 0;
        for (pass_type* p = Sourceinfo[w->source->type].passes; *p != PASS_END; p++) {
            remaining_passes++;
            if (Passinfo[*p].flags & 1)
                n++;
        }
        if (n > maxactive)
            maxactive = n;
    }
    thread_print(L"", remaining_passes);
    MP_batching = MPAllowBatching && BatchPassOK && maxactive > 1 ? 1 : 0;
    Context->batch = MP_batching ? wlist : 0;
    get_action = get_action_batching;
    if (!MP_batching)
        get_action = get_action_nonbatching;
    NT_err(GetModuleFileNameW(0, server_filename, 1024));
    SetEnvironmentVariableW(L"MPCL_SERVER_373011", L"bananana");
    if (MP_batching) {
        progress = -1;
        init_batches();
    }
    if (!MP_batching)
        init_work_queue();
    HANDLE* threads = (HANDLE*)xnew(MPCount * sizeof(HANDLE));
    DWORD tid;
    for (i = 1; i < MPCount; i++)
        threads[i] = CreateThread(0, 0, worker_thread, (void*)i, 0, &tid);
    worker_thread(0);
    MP_index = (unsigned long)-1;
    WaitForMultipleObjects(MPCount - 1, threads + 1, TRUE, INFINITE);
    for (i = 1; i < MPCount; i++)
        CloseHandle(threads[i]);
    xfree(threads);
    if (MP_batching)
        free_batches();
    Nerrors = 0;
    for (w = wlist; w && !Nerrors; w = w->next)
        Nerrors = w->nerrors;
    if (status == 1)
        cmderr(0x1f68);
    if (!Nerrors) {
        for (w = wlist; w; w = w->next) {
            if (w->done && w->object) {
                source_s* s = newsource(w->object, SRC_OBJ);
                s->next = w->source->next;
                w->source->next = s;
            }
        }
        post_compile(Context);
    }
    close_mutex();
    for (w = wlist; w; w = w->next)
        if (w->object)
            xfree(w->object);
    DeleteCriticalSection(&critical_section);
}

// Dynamic initializers and atexit destructors of the two queues (compiler-generated; bound by decorated name)
// @ 0x40c7e3 ??__Ework_queue@@YAXXZ
// @ 0x40c7fb ??__Erefill_stack@@YAXXZ
// @ 0x40c813 ??__Fwork_queue@@YAXXZ
// @ 0x40c81d ??__Frefill_stack@@YAXXZ
