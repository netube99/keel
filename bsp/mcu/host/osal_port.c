#include "core/osal_port.h"

#include <sched.h>

uint32_t osal_port_irq_save(void)
{
    return 0u;
}

void osal_port_irq_restore(uint32_t state)
{
    (void)state;
}

void osal_port_idle(void)
{
    (void)sched_yield();
}
