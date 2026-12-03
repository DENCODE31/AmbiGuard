#ifndef SHIELD_OUT_H_
#define SHIELD_OUT_H_

/* Salidas de la shield que mf_shield.c no controla bien o no implementa. */
void ShieldOut_Init(void);
void ShieldOut_D4On(void);
void ShieldOut_D4Off(void);
void ShieldOut_D4Toggle(void);

/* Buzzer de la shield en PB3, activo en bajo. */
void Buzzer_Init(void);
void Buzzer_On(void);
void Buzzer_Off(void);

#endif /* SHIELD_OUT_H_ */
