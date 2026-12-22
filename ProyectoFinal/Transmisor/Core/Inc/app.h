// app.h - tareas del transmisor
// Created on: Dec 18, 2026
// Author: valen
//
// Paquete:
// EST,<seq>,TP=,TS=,HS=,TB=,HB=,PB=,GB=,TL=,PL=,VD=,VV=\n
//
// temperaturas (C), humedades (%), presiones (hPa) y viento (km/h) van x10
// GB en ohm, VD en grados (0 = norte)
// si un sensor no responde, sus campos no se mandan

#ifndef INC_APP_H_
#define INC_APP_H_

#define APP_PERIODO_MS        1000u
#define APP_LORA_POTENCIA_21DBM   0    // para probar en el banco

void App_Init(void);

#endif /* INC_APP_H_ */
