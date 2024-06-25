#include "dumpcallstack.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <pthread.h>
#include <stdarg.h>

#include <sys/types.h>
#include <unistd.h>
#include <execinfo.h>

extern "C" {
#include "snprintfs.h"
}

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

void StaticStringAppendFormat(StaticStringView *sv, const char *format, ...) {
    va_list args;
    va_start(args, format);
    size_t written_sz = vsnprintfs(sv->buffer + sv->sz, sv->cap - sv->sz, format, args);
    va_end(args);
    sv->sz += written_sz;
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
    StaticStringAppendFormat(sv, "eu-addr2line '%p' --pid=%ld", address, (long)pid);

    fp = popen(sv->buffer + sz_restore, "r");
    if(!fp) {
        goto RESTORE;
    }

    StaticStringReset(sv, sz_restore);

    {
        StaticStringAppendFormat(sv, " ");

        ssize_t read_sz = fread(sv->buffer + sv->sz, 1, sv->cap - sv->sz, fp);

        if(read_sz > 0) {
            sv->sz += read_sz;
        }
        while(sv->sz != 0 && (sv->buffer[sv->sz - 1u] == '\n' || sv->buffer[sv->sz - 1u] == ' ')) {
            --sv->sz;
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

    StaticStringAppendFormat(&sv, "SIGNAL %d (ADDR %p) received by PID %ld from PID %ld, call stack:",
            signal_number, signal_info->si_addr, (long)pid, (long)signal_info->si_pid);

    dump_fn(sv.buffer, sv.sz);

    void *stack_buffer[128];
    memset(stack_buffer, 0, sizeof(stack_buffer));
    size_t stack_buffer_size = sizeof(stack_buffer) / sizeof(stack_buffer[0]);

    int depth = backtrace(stack_buffer, stack_buffer_size);
    char **symbols = backtrace_symbols(stack_buffer, stack_buffer_size);

    for(int i = 0; i < depth; ++i) {
        StaticStringReset(&sv);

        StaticStringAppendFormat(&sv, "@\t %s", symbols[i]);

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
