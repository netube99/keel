#ifndef HAL_UART_H
#define HAL_UART_H

#include <stddef.h>
#include <stdint.h>
#include "core/err.h"
#include "core/types.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief Opaque static UART device descriptor (defined by the MCU/host port).
 */
typedef struct hal_uart_dev hal_uart_dev_t;

/**
 * @brief Initialize a UART peripheral instance with the requested baudrate.
 * @param dev      Non-NULL pointer to a static const @ref hal_uart_dev_t instance.
 * @param baudrate Baudrate in bps (e.g., 115200).
 * @note  Concurrency: Not reentrant for the same UART instance; call during init.
 * @note  ISR safety: NOT ISR-safe.
 */
CORE_NODISCARD keel_err_t hal_uart_init(const hal_uart_dev_t *dev,
                                        uint32_t baudrate);

/**
 * @brief Synchronously transmit @p len bytes from @p data over @p dev.
 * @param dev        Non-NULL pointer to a static const @ref hal_uart_dev_t instance.
 * @param data       Non-NULL pointer to caller-owned transmit buffer.
 * @param len        Number of bytes to transmit.
 * @param timeout_ms Per-transfer timeout in milliseconds (0 = no wait; returns
 *                   KEEL_ERR_TIMEOUT immediately if TX register is not ready, and does
 *                   not wait for shift-out completion).
 * @note  Buffer lifetime: Caller retains ownership; buffer is only read during this call.
 * @note  Concurrency: Not reentrant on the same UART instance without external locking.
 * @note  ISR safety: Blocking polling TX; avoid in latency-sensitive ISRs.
 */
CORE_NODISCARD keel_err_t hal_uart_write(const hal_uart_dev_t *dev,
                                         const uint8_t *data, size_t len,
                                         uint32_t timeout_ms);

/**
 * @brief Receive up to @p len bytes from @p dev into @p data.
 * @param dev        Non-NULL pointer to a static const @ref hal_uart_dev_t instance.
 * @param data       Non-NULL destination buffer owned by caller.
 * @param len        Maximum number of bytes to read.
 * @param out_read   Non-NULL output for the number of bytes actually read.
 * @param timeout_ms Per-call timeout in milliseconds (0 = non-blocking poll).
 * @return KEEL_OK if @p len bytes (or >= 1 byte when @p timeout_ms == 0) were read,
 *         KEEL_ERR_TIMEOUT on timeout/no data, KEEL_ERR_NOT_SUPPORTED if RX is unconfigured.
 */
CORE_NODISCARD keel_err_t hal_uart_read(const hal_uart_dev_t *dev,
                                        uint8_t *data, size_t len,
                                        size_t *out_read, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* HAL_UART_H */
