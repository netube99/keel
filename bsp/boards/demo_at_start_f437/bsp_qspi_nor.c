#include "board_priv.h"
#include "core/port.h"

#include "FreeRTOS.h"
#include "semphr.h"

#define QSPI_FIFO_BYTES 128u

static StaticSemaphore_t g_qspi_mutex_buf;
static SemaphoreHandle_t g_qspi_mutex = NULL;

static void qspi_pin_mux(gpio_type *port, uint16_t pin, gpio_pins_source_type src,
                         gpio_mux_sel_type mux)
{
    gpio_init_type cfg;

    gpio_default_para_init(&cfg);
    cfg.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    cfg.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
    cfg.gpio_mode = GPIO_MODE_MUX;
    cfg.gpio_pins = pin;
    cfg.gpio_pull = GPIO_PULL_NONE;
    gpio_init(port, &cfg);
    gpio_pin_mux_config(port, src, mux);
}

static keel_err_t qspi_wait_flag(uint32_t flag, uint32_t start_ms, uint32_t timeout_ms)
{
    while (qspi_flag_get(QSPI1, flag) == RESET)
    {
        if (keel_tick_elapsed(start_ms, timeout_ms))
        {
            return KEEL_ERR_TIMEOUT;
        }
    }
    return KEEL_OK;
}

static keel_err_t qspi_nor_cmd_read(void *ctx, uint8_t opcode, uint32_t addr, uint8_t addr_bytes,
                                    uint8_t dummy_cycles, uint8_t *rx, size_t rx_len,
                                    uint32_t timeout_ms)
{
    qspi_cmd_type cmd;
    uint32_t start_ms = keel_tick_ms();
    size_t remaining = rx_len;
    size_t offset = 0u;
    keel_err_t err = KEEL_OK;

    KEEL_UNUSED(ctx);
    if ((rx == NULL) || (rx_len == 0u))
    {
        return KEEL_ERR_INVALID_ARG;
    }

    /* Physical bus serialization belongs in bsp/, never inside individual Zone A drivers. */
    if ((g_qspi_mutex != NULL) &&
        (xSemaphoreTake(g_qspi_mutex, pdMS_TO_TICKS(timeout_ms)) != pdTRUE))
    {
        return KEEL_ERR_TIMEOUT;
    }

    cmd.pe_mode_enable = FALSE;
    cmd.pe_mode_operate_code = 0u;
    cmd.instruction_code = opcode;
    cmd.instruction_length = QSPI_CMD_INSLEN_1_BYTE;
    cmd.address_code = addr;
    cmd.address_length =
        (addr_bytes == 3u) ? QSPI_CMD_ADRLEN_3_BYTE
                           : ((addr_bytes == 4u) ? QSPI_CMD_ADRLEN_4_BYTE : QSPI_CMD_ADRLEN_0_BYTE);
    cmd.data_counter = (uint32_t)rx_len;
    cmd.second_dummy_cycle_num = dummy_cycles;
    cmd.operation_mode = QSPI_OPERATE_MODE_111;
    cmd.read_status_config = QSPI_RSTSC_HW_AUTO;
    cmd.read_status_enable = FALSE;
    cmd.write_data_enable = FALSE;

    qspi_flag_clear(QSPI1, QSPI_CMDSTS_FLAG);
    qspi_cmd_operation_kick(QSPI1, &cmd);

    while (remaining > 0u)
    {
        size_t chunk = (remaining >= QSPI_FIFO_BYTES) ? QSPI_FIFO_BYTES : remaining;

        err = qspi_wait_flag(QSPI_RXFIFORDY_FLAG, start_ms, timeout_ms);
        if (err != KEEL_OK)
        {
            break;
        }
        for (size_t i = 0u; i < chunk; i++)
        {
            rx[offset + i] = qspi_byte_read(QSPI1);
        }
        offset += chunk;
        remaining -= chunk;
    }

    if (err == KEEL_OK)
    {
        err = qspi_wait_flag(QSPI_CMDSTS_FLAG, start_ms, timeout_ms);
        qspi_flag_clear(QSPI1, QSPI_CMDSTS_FLAG);
    }

    if (g_qspi_mutex != NULL)
    {
        (void)xSemaphoreGive(g_qspi_mutex);
    }
    return err;
}

static const demo_nor_ops_t g_qspi_nor_ops = {
    .cmd_read = qspi_nor_cmd_read,
};

keel_err_t board_qspi_nor_init(const demo_nor_ops_t **out_ops, void **out_ctx)
{
    if (out_ops == NULL)
    {
        return KEEL_ERR_INVALID_ARG;
    }

    /* AT-START-F437 soldered 16 MB EN25QH128A on QSPI1 (zero jumpers required). */
    crm_periph_clock_enable(CRM_QSPI1_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_GPIOF_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_GPIOG_PERIPH_CLOCK, TRUE);

    qspi_pin_mux(GPIOF, GPIO_PINS_8, GPIO_PINS_SOURCE8, GPIO_MUX_10);  /* IO0 */
    qspi_pin_mux(GPIOF, GPIO_PINS_9, GPIO_PINS_SOURCE9, GPIO_MUX_10);  /* IO1 */
    qspi_pin_mux(GPIOF, GPIO_PINS_7, GPIO_PINS_SOURCE7, GPIO_MUX_9);   /* IO2 */
    qspi_pin_mux(GPIOF, GPIO_PINS_6, GPIO_PINS_SOURCE6, GPIO_MUX_9);   /* IO3 */
    qspi_pin_mux(GPIOF, GPIO_PINS_10, GPIO_PINS_SOURCE10, GPIO_MUX_9); /* SCK */
    qspi_pin_mux(GPIOG, GPIO_PINS_6, GPIO_PINS_SOURCE6, GPIO_MUX_10);  /* CS  */

    qspi_xip_enable(QSPI1, FALSE);
    qspi_clk_division_set(QSPI1, QSPI_CLK_DIV_8); /* 288 MHz / 8 = 36 MHz safe 1-1-1 read clock */
    qspi_sck_mode_set(QSPI1, QSPI_SCK_MODE_0);
    qspi_busy_config(QSPI1, QSPI_BUSY_OFFSET_0);
    qspi_auto_ispc_enable(QSPI1);

    if (g_qspi_mutex == NULL)
    {
        g_qspi_mutex = xSemaphoreCreateMutexStatic(&g_qspi_mutex_buf);
        if (g_qspi_mutex == NULL)
        {
            return KEEL_ERR_NO_MEM;
        }
    }

    *out_ops = &g_qspi_nor_ops;
    if (out_ctx != NULL)
    {
        *out_ctx = NULL;
    }
    return KEEL_OK;
}
