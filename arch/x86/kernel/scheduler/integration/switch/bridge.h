#ifndef X86_SCHEDULER_SWITCH_BRIDGE_H
#define X86_SCHEDULER_SWITCH_BRIDGE_H
#include "../control.h"

// ====== switch_private ======

static int switch_private(X86_TASK_CONTEXT *save, const X86_TASK_CONTEXT *load, uint64_t tag)
{
    (void)tag;
    x86_scheduler_context_switch(save, load);
    return 1;
}

#endif
