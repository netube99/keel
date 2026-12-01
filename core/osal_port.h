#ifndef CORE_OSAL_PORT_H
#define CORE_OSAL_PORT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Low-level MCU/host runtime hooks implemented by bsp/mcu/<mcu>/.
 *        Not part of the public application/driver API; use core/osal.h instead.
 */
uint32_t osal_port_irq_save(void);
void osal_port_irq_restore(uint32_t state);
void osal_port_idle(void);
uint32_t osal_port_tick_ms(void);
void osal_port_delay_ms(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif /* CORE_OSAL_PORT_H */
