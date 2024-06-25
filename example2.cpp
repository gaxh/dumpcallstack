#include "dumpcallstack.h"

#include <signal.h>
#include <unistd.h>
#include <string.h>
#include <sys/types.h>

#include <thread>

static void WriteError(const char *s) {
    if(write(2, s, strlen(s))) {}
}

void MainLoop() {
    for(;;) {
        sleep(1);
    }
}

bool BeforeDumpFunction() {
    WriteError("BEFORE DUMP\n");
    return true;
}

void AfterDumpFunction() {
    WriteError("AFTER DUMP\n"); }

int Sigaction(int sig, const struct sigaction *act, struct sigaction *oldact) {
    return sigaction(sig, act, oldact);
}

int main() {
    dumpcallstack::SignalHandlerConfigs configs;

    configs.before_dump_fn = BeforeDumpFunction;
    configs.after_dump_fn = AfterDumpFunction;
    configs.sigaction_fn = Sigaction;
    configs.dump_debug_info = true;

    dumpcallstack::SetSignalHandlerConfigs(configs);

    dumpcallstack::InstallSignalHandler(SIGSEGV);
    dumpcallstack::InstallSignalHandler(SIGABRT);

    std::thread t([]() {
                sleep(1);
                kill(getpid(), SIGABRT);
            });

    MainLoop();

    return 0;
}
