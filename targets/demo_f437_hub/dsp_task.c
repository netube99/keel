#include "targets/demo_f437_hub/dsp_task.h"

#include "board.h"
#include "core/log.h"
#include "core/ringbuf.h"

#include "FreeRTOS.h"
#include "task.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define DSP_TAG "f437_dsp"
#define DSP_TASK_STACK_WORDS 320u
#define DSP_RB_BYTES 512u /* Power-of-two capacity holding > 80 triplets */
#define DSP_BATCH_TRIPLETS 16u
#define DSP_BATCH_BYTES (DSP_BATCH_TRIPLETS * sizeof(board_adc_triplet_t))
#define DSP_POST_PERIOD_BATCHES 6u /* ~480 ms telemetry rate */

#define DSP_VINTRV_V 1.20f
#define DSP_ADC_FULL_SCALE 4095.0f
#define DSP_TEMP_BASE_V 1.27f
#define DSP_TEMP_SLOPE_V_PER_C (-0.00413f)
#define DSP_IIR_ALPHA 0.25f

static demo_hub_svc_t *g_hub = NULL;
static keel_ringbuf_t g_adc_rb;
static uint8_t g_adc_rb_storage[DSP_RB_BYTES];
static StaticTask_t g_dsp_tcb;
static StackType_t g_dsp_stack[DSP_TASK_STACK_WORDS];
static TaskHandle_t g_dsp_task = NULL;

static void on_adc_batch_isr(void *ctx)
{
    BaseType_t woken = pdFALSE;

    KEEL_UNUSED(ctx);
    if (g_dsp_task != NULL)
    {
        vTaskNotifyGiveFromISR(g_dsp_task, &woken);
        portYIELD_FROM_ISR(woken);
    }
}

static bool pop_batch_zero_copy(board_adc_triplet_t *out_batch)
{
    const uint8_t *span = NULL;
    size_t avail = keel_ringbuf_read_span(&g_adc_rb, &span);

    if (avail >= DSP_BATCH_BYTES)
    {
        (void)memcpy(out_batch, span, DSP_BATCH_BYTES);
        keel_ringbuf_read_consume(&g_adc_rb, DSP_BATCH_BYTES);
        return true;
    }
    if (keel_ringbuf_avail(&g_adc_rb) >= DSP_BATCH_BYTES)
    {
        return keel_ringbuf_read(&g_adc_rb, (uint8_t *)out_batch, DSP_BATCH_BYTES) ==
               DSP_BATCH_BYTES;
    }
    return false;
}

static void dsp_task_entry(void *arg)
{
    board_adc_triplet_t batch[DSP_BATCH_TRIPLETS];
    float iir_temp_c = 25.0f;
    float iir_vdd_v = 3.30f;
    bool iir_primed = false;
    uint32_t batch_count = 0u;
    keel_err_t err = KEEL_OK;

    KEEL_UNUSED(arg);
    /* Start OS-aware DMA ISR only after FreeRTOS scheduler initializes PRIGROUP/BASEPRI. */
    err = board_adc_dma_start(&g_adc_rb, on_adc_batch_isr, NULL);
    if (err != KEEL_OK)
    {
        KEEL_LOG_E(DSP_TAG, "adc dma start err=%s", keel_err_str(err));
        vTaskSuspend(NULL);
    }

    for (;;)
    {
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500u));

        while (pop_batch_zero_copy(batch))
        {
            float sum_vref = 0.0f;
            float sum_temp = 0.0f;
            float mean_temp = 0.0f;
            float sum_sq = 0.0f;
            float vdd_v = 3.30f;
            float vtemp_v = 0.0f;
            float temp_c = 25.0f;
            float rms = 0.0f;
            float noise_db = -72.0f;

            for (size_t i = 0u; i < DSP_BATCH_TRIPLETS; i++)
            {
                sum_vref += (float)batch[i].raw_vref;
                sum_temp += (float)batch[i].raw_temp;
            }
            sum_vref /= (float)DSP_BATCH_TRIPLETS;
            mean_temp = sum_temp / (float)DSP_BATCH_TRIPLETS;

            for (size_t i = 0u; i < DSP_BATCH_TRIPLETS; i++)
            {
                float diff = (float)batch[i].raw_temp - mean_temp;
                sum_sq += diff * diff;
            }

            if (sum_vref > 1.0f)
            {
                vdd_v = (DSP_VINTRV_V * DSP_ADC_FULL_SCALE) / sum_vref;
            }
            vtemp_v = (mean_temp * vdd_v) / DSP_ADC_FULL_SCALE;
            temp_c = ((DSP_TEMP_BASE_V - vtemp_v) / DSP_TEMP_SLOPE_V_PER_C) + 25.0f;

            if (!iir_primed)
            {
                iir_temp_c = temp_c;
                iir_vdd_v = vdd_v;
                iir_primed = true;
            }
            else
            {
                iir_temp_c += DSP_IIR_ALPHA * (temp_c - iir_temp_c);
                iir_vdd_v += DSP_IIR_ALPHA * (vdd_v - iir_vdd_v);
            }

            /* Real transcendental log10f() from libm (verifies KEEL_TARGET_LIBS "m"). */
            rms = sqrtf((sum_sq / (float)DSP_BATCH_TRIPLETS) + 0.0001f);
            noise_db = 20.0f * log10f(rms / DSP_ADC_FULL_SCALE);

            batch_count++;
            if ((batch_count % DSP_POST_PERIOD_BATCHES) == 0u)
            {
                demo_hub_event_t ev = {
                    .type = DEMO_HUB_EVT_SAMPLE,
                    .temp_deci_c = (int16_t)(iir_temp_c * 10.0f),
                    .vdd_mv = (uint16_t)(iir_vdd_v * 1000.0f),
                    .noise_deci_db = (int16_t)(noise_db * 10.0f),
                };
                if (demo_hub_svc_post(g_hub, &ev, 20u) != KEEL_OK)
                {
                    KEEL_LOG_W(DSP_TAG, "hub queue full");
                }
            }
        }
    }
}

keel_err_t hub_dsp_start(demo_hub_svc_t *hub)
{
    keel_err_t err = KEEL_OK;

    if (hub == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    g_hub = hub;
    err = keel_ringbuf_init(&g_adc_rb, g_adc_rb_storage, sizeof(g_adc_rb_storage));
    if (err != KEEL_OK)
    {
        return err;
    }

    g_dsp_task = xTaskCreateStatic(dsp_task_entry, "dsp", DSP_TASK_STACK_WORDS, NULL,
                                   tskIDLE_PRIORITY + 3u, g_dsp_stack, &g_dsp_tcb);
    if (g_dsp_task == NULL)
    {
        return KEEL_ERR_NO_MEM;
    }
    return KEEL_OK;
}
