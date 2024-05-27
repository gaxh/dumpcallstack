#ifndef __DUMPCALLSTACK_H__
#define __DUMPCALLSTACK_H__

#include <stddef.h>

extern "C" {

struct sigaction;

} // extern "C" {

namespace dumpcallstack {

struct SignalHandlerConfigs {

    typedef bool (*BeforeDumpFunction)();

    BeforeDumpFunction before_dump_fn = 0;

    typedef void (*CallstackDumpFunction)(const char *line, size_t sz);

    CallstackDumpFunction callstack_dump_fn = 0;

    typedef void (*AfterDumpFunction)();

    AfterDumpFunction after_dump_fn = 0;

    typedef int (*SigactionFunction)(int, const struct sigaction *act, struct sigaction *oldact);

    SigactionFunction sigaction_fn = 0;

    bool dump_debug_info = false;
};

void SetSignalHandlerConfigs(SignalHandlerConfigs cbs);

void InstallSignalHandler(int sig);


} // namespace dumpcallstack {

#endif // #ifndef __DUMPCALLSTACK_H__
