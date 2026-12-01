#ifndef HAL_OSAL_PORT_H
#define HAL_OSAL_PORT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

uint32_t osal_port_irq_save(void);
void osal_port_irq_restore(uint32_t state);
void osal_port_idle(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_OSAL_PORT_H */
