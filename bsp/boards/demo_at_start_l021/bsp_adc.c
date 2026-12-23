#include "board_priv.h"
#include "bsp/bsp_demo_io.h"
#include "core/port.h"

/*
 * AT32L021 internal ADC channels (per AT32L021 datasheet):
 *   CH16 = VSSA (0 V), CH17 = VINTRV (1.20 V nominal), CH18 = VDDA (supply rail).
 */
#define ADC_VINTRV_MV 1200u
#define ADC_FULL_SCALE 4095u
#define ADC_INIT_TIMEOUT_MS 50u

static keel_err_t adc_wait_flag(uint8_t flag, uint32_t timeout_ms)
{
    uint32_t start_ms = keel_tick_ms();

    while (adc_flag_get(ADC1, flag) == RESET)
    {
        if (keel_tick_elapsed(start_ms, timeout_ms))
        {
            return KEEL_ERR_TIMEOUT;
        }
    }
    return KEEL_OK;
}

static keel_err_t adc_calibrate(uint32_t timeout_ms)
{
    uint32_t start_ms = keel_tick_ms();

    adc_calibration_init(ADC1);
    while (adc_calibration_init_status_get(ADC1) != RESET)
    {
        if (keel_tick_elapsed(start_ms, timeout_ms))
        {
            return KEEL_ERR_TIMEOUT;
        }
    }
    adc_calibration_start(ADC1);
    while (adc_calibration_status_get(ADC1) != RESET)
    {
        if (keel_tick_elapsed(start_ms, timeout_ms))
        {
            return KEEL_ERR_TIMEOUT;
        }
    }
    return KEEL_OK;
}

static keel_err_t adc_read_channel(adc_channel_select_type ch, uint16_t *out_raw,
                                   uint32_t timeout_ms)
{
    keel_err_t err = KEEL_OK;

    adc_ordinary_channel_set(ADC1, ch, 1u, ADC_SAMPLETIME_239_5);
    adc_flag_clear(ADC1, ADC_CCE_FLAG);
    adc_ordinary_software_trigger_enable(ADC1, TRUE);
    err = adc_wait_flag(ADC_CCE_FLAG, timeout_ms);
    if (err != KEEL_OK)
    {
        return err;
    }
    *out_raw = adc_ordinary_conversion_data_get(ADC1);
    return KEEL_OK;
}

keel_err_t bsp_demo_adc_init(void)
{
    adc_base_config_type base_cfg;
    keel_err_t err = KEEL_OK;

    crm_periph_clock_enable(CRM_ADC1_PERIPH_CLOCK, TRUE);
    adc_reset(ADC1);
    crm_adc_clock_div_set(CRM_ADC_DIV_8); /* 80 MHz / 8 = 10 MHz (<= 14 MHz limit) */

    adc_base_default_para_init(&base_cfg);
    base_cfg.sequence_mode = FALSE;
    base_cfg.repeat_mode = FALSE;
    base_cfg.data_align = ADC_RIGHT_ALIGNMENT;
    base_cfg.ordinary_channel_length = 1u;
    adc_base_config(ADC1, &base_cfg);
    adc_resolution_set(ADC1, ADC_RESOLUTION_12B);
    adc_ordinary_conversion_trigger_set(ADC1, ADC12_ORDINARY_TRIG_SOFTWARE, TRUE);
    adc_tempersensor_vintrv_enable(TRUE);

    adc_enable(ADC1, TRUE);
    err = adc_wait_flag(ADC_RDY_FLAG, ADC_INIT_TIMEOUT_MS);
    if (err == KEEL_OK)
    {
        err = adc_calibrate(ADC_INIT_TIMEOUT_MS);
    }
    adc_precharge_enable(ADC1, TRUE);
    adc_enable(ADC1, FALSE); /* Keep ADC off between low-power sampling bursts. */
    return err;
}

keel_err_t bsp_demo_adc_sample(bsp_demo_adc_diag_t *out_diag, uint32_t timeout_ms)
{
    uint16_t raw_vssa = 0u;
    uint16_t raw_vref = 0u;
    uint16_t raw_vdda = 0u;
    keel_err_t err = KEEL_OK;

    if (out_diag == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    adc_enable(ADC1, TRUE);
    err = adc_wait_flag(ADC_RDY_FLAG, timeout_ms);
    if (err == KEEL_OK)
    {
        /* Re-calibrate after ADC power-up / DeepSleep so offset stays accurate. */
        err = adc_calibrate(timeout_ms);
    }
    if (err == KEEL_OK)
    {
        err = adc_read_channel(ADC_CHANNEL_16, &raw_vssa, timeout_ms);
    }
    if (err == KEEL_OK)
    {
        err = adc_read_channel(ADC_CHANNEL_17, &raw_vref, timeout_ms);
    }
    if (err == KEEL_OK)
    {
        err = adc_read_channel(ADC_CHANNEL_18, &raw_vdda, timeout_ms);
    }
    adc_enable(ADC1, FALSE);

    if (err != KEEL_OK)
    {
        return err;
    }
    if (raw_vref == 0u)
    {
        return KEEL_ERR_IO;
    }

    /* 32-bit fixed-point conversion: zero float and zero __aeabi_uldivmod on Cortex-M0+. */
    out_diag->vdd_mv = (uint16_t)((ADC_VINTRV_MV * ADC_FULL_SCALE) / (uint32_t)raw_vref);
    out_diag->vref_lsb = raw_vref;
    out_diag->vssa_lsb = raw_vssa;
    out_diag->vdda_lsb = raw_vdda;
    return KEEL_OK;
}
