#include "bsp/keel_bsp.h"
#include "core/log.h"

#if defined(BOARD_DIAG_RTT)
#include "segger_rtt_sink.h"

keel_err_t keel_bsp_diag_init(void)
{
    bsp_rtt_init();
    keel_log_init(bsp_rtt_log_sink, NULL);
    return KEEL_OK;
}

void keel_bsp_emergency_write(const char *data, size_t len)
{
    bsp_rtt_emergency_write(data, len);
}

#elif defined(BOARD_DIAG_UART)
#include "mps2_an386.h"

#define BOARD_DIAG_BAUDRATE 115200u

static void board_uart_log_sink(const char *data, size_t len, const void *ctx)
{
    (void)ctx;
    demo_mps2_uart_write(data, len);
}

keel_err_t keel_bsp_diag_init(void)
{
    demo_mps2_uart_init(BOARD_DIAG_BAUDRATE);
    keel_log_init(board_uart_log_sink, NULL);
    return KEEL_OK;
}

void keel_bsp_emergency_write(const char *data, size_t len)
{
    demo_mps2_uart_write(data, len);
}

#else

keel_err_t keel_bsp_diag_init(void)
{
    return KEEL_OK;
}

void keel_bsp_emergency_write(const char *data, size_t len)
{
    (void)data;
    (void)len;
}

#endif
