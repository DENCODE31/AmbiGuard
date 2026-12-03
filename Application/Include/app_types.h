#ifndef APP_TYPES_H_
#define APP_TYPES_H_

#include <stdint.h>

typedef struct {
    int8_t  temp_c;
    uint8_t hum_pct;
    uint8_t light_pct;
    uint8_t sensor_ok;
} env_data_t;

typedef struct { uint8_t s1, s2, s3; } buttons_t;

typedef enum { MON_IDLE, MON_MONITOR, MON_ALARM, MON_CONFIG } mon_state_t;
typedef enum { DSP_ENV, DSP_LIGHT, DSP_STATUS, DSP_CONFIG, DSP_ALARM } dsp_state_t;
typedef enum { CMD_IDLE, CMD_COLLECT, CMD_EXEC, CMD_DISCARD } cmd_state_t;

#endif /* APP_TYPES_H_ */
