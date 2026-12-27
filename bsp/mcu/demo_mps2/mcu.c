#include "bsp/keel_bsp.h"
#include "bsp/mcu/common/cortex_m.h"
#include "mps2_an386.h"

#define MPS2_UART_STATE_TXFULL (1u << 0u)
#define MPS2_UART_CTRL_TXEN (1u << 0u)

keel_err_t keel_bsp_clock_init(void)
{
    NVIC_SetPriorityGrouping(0u);
    return cortex_m_systick_init();
}

uint32_t keel_bsp_cpu_clock_hz(void)
{
    return MPS2_CPU_CLOCK_HZ;
}

const char *keel_bsp_clock_desc(void)
{
    return "MPS2-AN386 25MHz";
}

uint32_t keel_bsp_reset_cause_bits(void)
{
    return KEEL_RESET_POR;
}

const char *keel_bsp_reset_reason(void)
{
    return keel_reset_cause_str(keel_bsp_reset_cause_bits(), NULL);
}

keel_err_t keel_bsp_watchdog_init(uint32_t timeout_ms)
{
    (void)timeout_ms;
    return KEEL_OK;
}

void keel_bsp_watchdog_kick(void)
{
}

void demo_mps2_uart_init(uint32_t baudrate)
{
    mps2_uart_t *uart = (mps2_uart_t *)(uintptr_t)MPS2_UART0_BASE;
    uint32_t div = (baudrate > 0u) ? (MPS2_CPU_CLOCK_HZ / baudrate) : 217u;

    uart->bauddiv = (div >= 16u) ? div : 16u;
    uart->ctrl = MPS2_UART_CTRL_TXEN;
}

void demo_mps2_uart_write(const char *data, size_t len)
{
    mps2_uart_t *uart = (mps2_uart_t *)(uintptr_t)MPS2_UART0_BASE;

    if ((data == NULL) || ((uart->ctrl & MPS2_UART_CTRL_TXEN) == 0u))
    {
        return;
    }
    for (size_t i = 0u; i < len; i++)
    {
        for (uint32_t spin = 0u; spin < 10000u; spin++)
        {
            if ((uart->state & MPS2_UART_STATE_TXFULL) == 0u)
            {
                break;
            }
        }
        if ((uart->state & MPS2_UART_STATE_TXFULL) != 0u)
        {
            return;
        }
        uart->data = (uint32_t)(uint8_t)data[i];
    }
}
