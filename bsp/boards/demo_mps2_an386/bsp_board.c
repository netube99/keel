#include "bsp/keel_bsp.h"
#include "core/log.h"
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
