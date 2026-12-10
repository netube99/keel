#include "at32l021_ertc.h"
#include "bsp/keel_boot.h"
#include "mcu_port.h"

bool keel_boot_token_read(keel_boot_token_t *out_tok)
{
    uint32_t raw = 0u;
    uint32_t raw_inv = 0u;

    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    raw = ERTC->dt1;
    raw_inv = ERTC->dt2;
    return keel_boot_token_decode(raw, raw_inv, out_tok);
}

keel_err_t keel_boot_token_write(const keel_boot_token_t *tok)
{
    uint32_t raw = 0u;

    if (tok == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    raw = keel_boot_token_encode(tok);
    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    pwc_battery_powered_domain_access(TRUE);
    ERTC->dt1 = raw;
    ERTC->dt2 = ~raw;
    pwc_battery_powered_domain_access(FALSE);
    return KEEL_OK;
}

void keel_boot_token_clear(void)
{
    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    pwc_battery_powered_domain_access(TRUE);
    ERTC->dt1 = 0u;
    ERTC->dt2 = 0u;
    pwc_battery_powered_domain_access(FALSE);
}
