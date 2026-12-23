#ifndef AT32F435_437_CONF_H
#define AT32F435_437_CONF_H

#ifdef __cplusplus
extern "C"
{
#endif

#if !defined(HEXT_VALUE)
#define HEXT_VALUE ((uint32_t)8000000)
#endif

#define HEXT_STARTUP_TIMEOUT ((uint16_t)0x3000)
#define HICK_VALUE ((uint32_t)8000000)
#define LEXT_VALUE ((uint32_t)32768)

#define ADC_MODULE_ENABLED
#define CRM_MODULE_ENABLED
#define DMA_MODULE_ENABLED
#define EXINT_MODULE_ENABLED
#define FLASH_MODULE_ENABLED
#define GPIO_MODULE_ENABLED
#define MISC_MODULE_ENABLED
#define PWC_MODULE_ENABLED
#define QSPI_MODULE_ENABLED
#define SCFG_MODULE_ENABLED
#define TMR_MODULE_ENABLED
#define WDT_MODULE_ENABLED

#include "at32f435_437_adc.h"
#include "at32f435_437_crm.h"
#include "at32f435_437_dma.h"
#include "at32f435_437_exint.h"
#include "at32f435_437_flash.h"
#include "at32f435_437_gpio.h"
#include "at32f435_437_misc.h"
#include "at32f435_437_pwc.h"
#include "at32f435_437_qspi.h"
#include "at32f435_437_scfg.h"
#include "at32f435_437_tmr.h"
#include "at32f435_437_wdt.h"

#ifdef __cplusplus
}
#endif

#endif /* AT32F435_437_CONF_H */
