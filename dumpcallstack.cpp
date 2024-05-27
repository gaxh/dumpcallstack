#include "dumpcallstack.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <pthread.h>

#include <sys/types.h>
#include <unistd.h>
#include <execinfo.h>

#define WRITE(fd, st, sz) do { if(write(fd, st, sz)) {} } while(0)

namespace dumpcallstack {

struct StaticStringView {
    char *buffer = 0;
    size_t sz = 0;
    size_t cap = 0;
};

void StaticStringReset(StaticStringView *sv, size_t sz = 0) {
    sv->sz = sz;
}

void StaticStringAppendUnsignedLong(StaticStringView *sv, unsigned long v, unsigned base = 10u) {
    if(v == 0) {
        if(sv->sz < sv->cap) {
            sv->buffer[sv->sz] = '0';
            ++sv->sz;
        }
        return;
    }

    static constexpr char KeyNameMap[] = "0123456789abcdefghijklmnopqrstuvwxyz";

    if(base == 0 || base >= 36u) {
        return;
    }

    size_t begin = sv->sz;
    size_t end = sv->sz;

    while(v != 0 && end < sv->cap) {
        sv->buffer[end] = KeyNameMap[v % base];
        ++end;
        v /= base;
    }

    sv->sz = end;

    while((begin != end) && (begin != (--end))) {
        auto tmp = sv->buffer[begin];
        sv->buffer[begin] = sv->buffer[end];
        sv->buffer[end] = tmp;
        ++begin;
    }
}

void StaticStringAppendString(StaticStringView *sv, const char *v) {
    while(sv->sz < sv->cap && v[0] != '\0') {
        sv->buffer[sv->sz] = v[0];
        ++sv->sz;
        ++v;
    }
}

static SignalHandlerConfigs s_configs;

void InvokeDefaultHandler(int sig) {
    struct sigaction sig_action;
    memset(&sig_action, 0, sizeof(sig_action));
    sigemptyset(&sig_action.sa_mask);
    sig_action.sa_handler = SIG_DFL;

    SignalHandlerConfigs::SigactionFunction fn = s_configs.sigaction_fn ?
        s_configs.sigaction_fn : sigaction;

    fn(sig, &sig_action, 0);
    kill(getpid(), sig);
}

void DefaultDumpFn(const char *line, size_t sz) {
    char *line_rw = (char *)line;

    line_rw[sz++] = '\n';

    WRITE(STDERR_FILENO, line_rw, sz);
}

void AppendCallstackDebugInfo(StaticStringView *sv, void *address, pid_t pid) {
    size_t sz_restore = sv->sz;
    FILE *fp;

    // cmd: eu-addr2line '%p' --pid=%lu
    // param: address, pid
    StaticStringAppendString(sv, "eu-addr2line '0x");
    StaticStringAppendUnsignedLong(sv, (unsigned long)address, 16u);
    StaticStringAppendString(sv, "' --pid=");
    StaticStringAppendUnsignedLong(sv, (unsigned long)pid);
    sv->buffer[sv->sz] = '\0';

    fp = popen(sv->buffer + sz_restore, "r");
    if(!fp) {
        goto RESTORE;
    }

    StaticStringReset(sv, sz_restore);

    StaticStringAppendString(sv, " ");

    {
        ssize_t read_sz = fread(sv->buffer + sv->sz, 1, sv->cap - sv->sz, fp);

        if(read_sz > 0) {
            sv->sz += read_sz;

            while(sv->sz != 0 && sv->buffer[sv->sz - 1u] == '\n') {
                --sv->sz;
            }
        }
    }

    pclose(fp);
    return;

RESTORE:
    StaticStringReset(sv, sz_restore);
}

void DumpCallstack(int signal_number, const siginfo_t *signal_info) {
    char line_buffer[1024];
    StaticStringView sv;
    pid_t pid = getpid();

    SignalHandlerConfigs::CallstackDumpFunction dump_fn = s_configs.callstack_dump_fn ?
        s_configs.callstack_dump_fn : DefaultDumpFn;

    sv.buffer = line_buffer;
    sv.cap = sizeof(line_buffer) - 1u;

    StaticStringAppendString(&sv, "SIGNAL ");
    StaticStringAppendUnsignedLong(&sv, (unsigned long)signal_number);
    StaticStringAppendString(&sv, " (ADDR 0x");
    StaticStringAppendUnsignedLong(&sv, (unsigned long)signal_info->si_addr, 16u);
    StaticStringAppendString(&sv, ") received by PID ");
    StaticStringAppendUnsignedLong(&sv, (unsigned long)pid);
    StaticStringAppendString(&sv, " from PID ");
    StaticStringAppendUnsignedLong(&sv, (unsigned long)signal_info->si_pid);
    StaticStringAppendString(&sv, ", call stack:");

    dump_fn(sv.buffer, sv.sz);

    void *stack_buffer[128];
    memset(stack_buffer, 0, sizeof(stack_buffer));
    size_t stack_buffer_size = sizeof(stack_buffer) / sizeof(stack_buffer[0]);

    int depth = backtrace(stack_buffer, stack_buffer_size);
    char **symbols = backtrace_symbols(stack_buffer, stack_buffer_size);

    for(int i = 0; i < depth; ++i) {
        StaticStringReset(&sv);

        StaticStringAppendString(&sv, "@\t");
        StaticStringAppendString(&sv, symbols[i]);

        if(s_configs.dump_debug_info) {
            AppendCallstackDebugInfo(&sv, stack_buffer[i], pid);
        }

        dump_fn(sv.buffer, sv.sz);
    }
}

void SignalHandler(int signal_number, siginfo_t *signal_info, void *ucontext) {
    SignalHandlerConfigs::BeforeDumpFunction before_dump_fn = s_configs.before_dump_fn;

    if(before_dump_fn) {
        bool ok = before_dump_fn();

        if(!ok) {
            InvokeDefaultHandler(signal_number);
            return;
        }
    }

    DumpCallstack(signal_number, signal_info);

    SignalHandlerConfigs::AfterDumpFunction after_dump_fn = s_configs.after_dump_fn;

    if(after_dump_fn) {
        after_dump_fn();
    }

    InvokeDefaultHandler(signal_number);
}

void SetSignalHandlerConfigs(SignalHandlerConfigs cbs) {
    s_configs = cbs;
}

void InstallSignalHandler(int sig) {
    struct sigaction sig_action;
    memset(&sig_action, 0, sizeof(sig_action));
    sigemptyset(&sig_action.sa_mask);
    sig_action.sa_flags |= SA_SIGINFO;
    sig_action.sa_sigaction = &SignalHandler;

    SignalHandlerConfigs::SigactionFunction fn = s_configs.sigaction_fn ?
        s_configs.sigaction_fn : sigaction;

    fn(sig, &sig_action, 0);
}

} // namespace dumpcallstack {
