#ifndef FSM_MONITOR_H_
#define FSM_MONITOR_H_

#include "app_types.h"

void        FSM_Monitor(void);
mon_state_t Monitor_GetState(void);
uint8_t     Monitor_GetThreshold(void);
uint8_t     Monitor_GetEdit(void);
uint8_t     Monitor_IsMuted(void);
int8_t      Monitor_SetThreshold(uint8_t th);
int8_t      Monitor_Mute(void);

#endif /* FSM_MONITOR_H_ */
