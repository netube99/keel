#ifndef BSP_BOARD_IRQ_H
#define BSP_BOARD_IRQ_H

#include <stdbool.h>
#include <stdint.h>
#include "bsp/bsp.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* Reason: fixed CMSIS interrupt vector names */
void NMI_Handler(void);       /* NOLINT(readability-identifier-naming) */
void HardFault_Handler(void); /* NOLINT(readability-identifier-naming) */
void SVC_Handler(void);       /* NOLINT(readability-identifier-naming) */
void PendSV_Handler(void);    /* NOLINT(readability-identifier-naming) */

void at32l021_save_fatal_fault(keel_err_t err, uint32_t lr);
bool at32l021_consume_last_fault(bsp_fault_info_t *out_info);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BOARD_IRQ_H */
