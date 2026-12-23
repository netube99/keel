#include "board_priv.h"
#include "core/port.h"

#include <string.h>

#define ADC_DMA_HALF_TRIPLETS 16u
#define ADC_DMA_TOTAL_TRIPLETS (ADC_DMA_HALF_TRIPLETS * 2u)
#define ADC_DMA_CAL_TIMEOUT_MS 50u
#define ADC_TMR6_DIV 28799u /* 288 MHz / 28800 = 10 kHz */
#define ADC_TMR6_PERIOD 49u /* 10 kHz / 50 = 200 Hz (16 triplets = 80 ms/batch) */

static board_adc_triplet_t g_dma_buf[ADC_DMA_TOTAL_TRIPLETS];
static keel_ringbuf_t *g_dst_rb = NULL;
static board_adc_batch_cb_t g_batch_cb = NULL;
static void *g_batch_ctx = NULL;

static void push_half_zero_copy(const board_adc_triplet_t *half)
{
    const size_t bytes = ADC_DMA_HALF_TRIPLETS * sizeof(board_adc_triplet_t);
    uint8_t *span = NULL;
    size_t avail = 0u;

    if (g_dst_rb == NULL)
    {
        return;
    }

    /* Prefer zero-copy linear write_span/commit; fall back to 2-segment write on wrap. */
    avail = keel_ringbuf_write_span(g_dst_rb, &span);
    if (avail >= bytes)
    {
        (void)memcpy(span, half, bytes);
        keel_ringbuf_write_commit(g_dst_rb, bytes);
    }
    else if (keel_ringbuf_free(g_dst_rb) >= bytes)
    {
        (void)keel_ringbuf_write(g_dst_rb, (const uint8_t *)half, bytes);
    }

    if (g_batch_cb != NULL)
    {
        g_batch_cb(g_batch_ctx);
    }
}

keel_err_t board_adc_dma_start(keel_ringbuf_t *dst_rb, board_adc_batch_cb_t on_batch_isr, void *ctx)
{
    adc_common_config_type common_cfg;
    adc_base_config_type base_cfg;
    dma_init_type dma_cfg;
    uint32_t start_ms = keel_tick_ms();

    if (dst_rb == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    g_dst_rb = dst_rb;
    g_batch_cb = on_batch_isr;
    g_batch_ctx = ctx;

    crm_periph_clock_enable(CRM_DMA1_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_ADC1_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_TMR6_PERIPH_CLOCK, TRUE);

    dma_reset(DMA1_CHANNEL1);
    dma_default_para_init(&dma_cfg);
    dma_cfg.buffer_size = (uint16_t)(ADC_DMA_TOTAL_TRIPLETS * 3u);
    dma_cfg.direction = DMA_DIR_PERIPHERAL_TO_MEMORY;
    dma_cfg.memory_base_addr = (uint32_t)(uintptr_t)g_dma_buf;
    dma_cfg.memory_data_width = DMA_MEMORY_DATA_WIDTH_HALFWORD;
    dma_cfg.memory_inc_enable = TRUE;
    dma_cfg.peripheral_base_addr = (uint32_t)(uintptr_t)&(ADC1->odt);
    dma_cfg.peripheral_data_width = DMA_PERIPHERAL_DATA_WIDTH_HALFWORD;
    dma_cfg.peripheral_inc_enable = FALSE;
    dma_cfg.priority = DMA_PRIORITY_MEDIUM;
    dma_cfg.loop_mode_enable = TRUE;
    dma_init(DMA1_CHANNEL1, &dma_cfg);

    dmamux_enable(DMA1, TRUE);
    dmamux_init(DMA1MUX_CHANNEL1, DMAMUX_DMAREQ_ID_ADC1);
    dma_flag_clear(DMA1_HDT1_FLAG | DMA1_FDT1_FLAG);
    dma_interrupt_enable(DMA1_CHANNEL1, DMA_HDT_INT | DMA_FDT_INT, TRUE);
    nvic_irq_enable(DMA1_Channel1_IRQn, BOARD_IRQ_PRIO_ADC_DMA, 0u);
    dma_channel_enable(DMA1_CHANNEL1, TRUE);

    adc_reset();
    adc_common_default_para_init(&common_cfg);
    common_cfg.combine_mode = ADC_INDEPENDENT_MODE;
    common_cfg.div = ADC_HCLK_DIV_6; /* 288 MHz / 6 = 48 MHz (<= 80 MHz limit) */
    common_cfg.common_dma_mode = ADC_COMMON_DMAMODE_DISABLE;
    common_cfg.common_dma_request_repeat_state = FALSE;
    common_cfg.sampling_interval = ADC_SAMPLING_INTERVAL_5CYCLES;
    common_cfg.tempervintrv_state = TRUE;
    common_cfg.vbat_state = TRUE;
    adc_common_config(&common_cfg);

    adc_base_default_para_init(&base_cfg);
    base_cfg.sequence_mode = TRUE;
    base_cfg.repeat_mode = FALSE;
    base_cfg.data_align = ADC_RIGHT_ALIGNMENT;
    base_cfg.ordinary_channel_length = 3u;
    adc_base_config(ADC1, &base_cfg);
    adc_resolution_set(ADC1, ADC_RESOLUTION_12B);

    adc_ordinary_channel_set(ADC1, ADC_CHANNEL_17, 1u, ADC_SAMPLETIME_640_5);
    adc_ordinary_channel_set(ADC1, ADC_CHANNEL_16, 2u, ADC_SAMPLETIME_640_5);
    adc_ordinary_channel_set(ADC1, ADC_CHANNEL_18, 3u, ADC_SAMPLETIME_640_5);
    adc_ordinary_conversion_trigger_set(ADC1, ADC_ORDINARY_TRIG_TMR6TRGOUT,
                                        ADC_ORDINARY_TRIG_EDGE_RISING);
    adc_dma_mode_enable(ADC1, TRUE);
    adc_dma_request_repeat_enable(ADC1, TRUE);

    adc_enable(ADC1, TRUE);
    while (adc_flag_get(ADC1, ADC_RDY_FLAG) == RESET)
    {
        if (keel_tick_elapsed(start_ms, ADC_DMA_CAL_TIMEOUT_MS))
        {
            return KEEL_ERR_TIMEOUT;
        }
    }

    adc_calibration_init(ADC1);
    while (adc_calibration_init_status_get(ADC1) != RESET)
    {
        if (keel_tick_elapsed(start_ms, ADC_DMA_CAL_TIMEOUT_MS))
        {
            return KEEL_ERR_TIMEOUT;
        }
    }
    adc_calibration_start(ADC1);
    while (adc_calibration_status_get(ADC1) != RESET)
    {
        if (keel_tick_elapsed(start_ms, ADC_DMA_CAL_TIMEOUT_MS))
        {
            return KEEL_ERR_TIMEOUT;
        }
    }

    tmr_base_init(TMR6, ADC_TMR6_PERIOD, ADC_TMR6_DIV);
    tmr_primary_mode_select(TMR6, TMR_PRIMARY_SEL_OVERFLOW);
    tmr_counter_enable(TMR6, TRUE);
    return KEEL_OK;
}

/* Reason: fixed CMSIS Cortex-M4F IRQ vector name */
void DMA1_Channel1_IRQHandler(void)
{
    if (dma_interrupt_flag_get(DMA1_HDT1_FLAG) != RESET)
    {
        dma_flag_clear(DMA1_HDT1_FLAG);
        push_half_zero_copy(&g_dma_buf[0]);
    }
    if (dma_interrupt_flag_get(DMA1_FDT1_FLAG) != RESET)
    {
        dma_flag_clear(DMA1_FDT1_FLAG);
        push_half_zero_copy(&g_dma_buf[ADC_DMA_HALF_TRIPLETS]);
    }
}
