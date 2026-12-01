#include "at32l021.h"
#include "core/osal_port.h"

uint32_t osal_port_irq_save(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

void osal_port_irq_restore(uint32_t state)
{
    __set_PRIMASK(state);
}

void osal_port_idle(void)
{
    __WFI();
}
