#ifndef BSP_BSP_DEMO_SENSOR_H
#define BSP_BSP_DEMO_SENSOR_H

#include "drivers/demo_sensor.h"

#ifdef __cplusplus
extern "C"
{
#endif

/** @brief Return the board-bound passive sensor ops for demo_sensor. */
const demo_sensor_ops_t *bsp_demo_sensor_ops(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_BSP_DEMO_SENSOR_H */
