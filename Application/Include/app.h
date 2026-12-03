#ifndef APP_H_
#define APP_H_

#include "app_types.h"

void App_Init(void);
void Inputs_Update(void);
void PSM_Process(void);
void Outputs_Update(void);

/* FSM_Cmd lee aqui el estado publicado por ADC y DHT11. */
void App_GetEnv(env_data_t *out);
void App_SetEnv(const env_data_t *in);
void App_GetButtons(buttons_t *out);
/* Copia los eventos sin consumirlos: FSM_Monitor y FSM_Display ven el mismo S1. */
void App_PeekButtons(buttons_t *out);
void App_ConsumeS1(void);
void App_ConsumeS2S3(void);

#endif /* APP_H_ */
