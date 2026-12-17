#ifndef TESTS_HOST_PORT_H
#define TESTS_HOST_PORT_H
#include <stdbool.h>
#include <stdint.h>
#include "core/types.h"
#ifdef __cplusplus
extern "C"
{
#endif
void host_time_set_fake_mode(bool enabled, uint32_t initial_ms);
void host_time_advance_ms(uint32_t delta_ms);
typedef void (*host_wfi_hook_t)(bool irq_was_masked, void *ctx);
void host_irq_set_wfi_hook(host_wfi_hook_t hook, void *ctx);
bool host_irq_is_masked(void);
typedef void (*host_assert_hook_t)(const char *file, uint32_t line, void *ctx);
void host_assert_set_hook(host_assert_hook_t hook, void *ctx);
#ifdef __cplusplus
}
#endif
#endif /* TESTS_HOST_PORT_H */
