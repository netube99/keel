#ifndef BSP_BOARDS_DEMO_AT_START_F437_BOARD_H
#define BSP_BOARDS_DEMO_AT_START_F437_BOARD_H

#include <stdint.h>

#include "board_memmap.h"
#include "core/err.h"
#include "core/ringbuf.h"
#include "core/types.h"
#include "drivers/demo_nor_flash.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* Vendor-SDK-free board contracts for AT-START-F437 optional modules. */

#define BOARD_TAG "at_start_f437"

typedef struct
{
    uint16_t raw_vref;
    uint16_t raw_temp;
    uint16_t raw_vbat;
} board_adc_triplet_t;

typedef struct
{
    uint32_t isr_count;
    uint32_t max_jitter_cycles;
    uint32_t period_cycles;
} board_rt_irq_stats_t;

typedef void (*board_adc_batch_cb_t)(void *ctx);

/** @brief Initialize QSPI1 (EN25QH128A) and return injected Zone A NOR ops + bus context. */
KEEL_NODISCARD keel_err_t board_qspi_nor_init(const demo_nor_ops_t **out_ops, void **out_ctx);

/** @brief Start TMR6 -> ADC1 -> DMA1 circular capture feeding a zero-copy ringbuf. */
KEEL_NODISCARD keel_err_t board_adc_dma_start(keel_ringbuf_t *dst_rb,
                                              board_adc_batch_cb_t on_batch_isr, void *ctx);

/** @brief Start TMR7 above-syscall hard-RT ISR (Pri 2 < BASEPRI 5) + DWT cycle counter. */
KEEL_NODISCARD keel_err_t board_rt_irq_start(void);

/** @brief Snapshot hard-RT ISR count and worst-case cycle jitter. */
void board_rt_irq_get_stats(board_rt_irq_stats_t *out_stats);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BOARDS_DEMO_AT_START_F437_BOARD_H */
