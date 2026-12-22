// enlace_pc.h - manda las mediciones a la PC por USB HID (VID 0x0483, PID 0x5750)
// Created on: Dec 19, 2026
// Author: valen
//
// Cada linea se parte en reports de 64 bytes:
//   byte 0      cantidad de bytes utiles
//   bytes 1..63 pedazo de la linea
//
// EST,<seq>,TP=..,TS=..,HS=..,TB=..,HB=..,PB=..,GB=..,TL=..,PL=..,VD=..,VV=..,AQ=..,RSSI=..\n
//
// temperaturas (C), humedades (%), presiones (hPa) y viento (km/h) van x10
// GB en ohm, VD en grados (0 = norte), AQ 0-500, RSSI en dBm

#ifndef INC_ENLACE_PC_H_
#define INC_ENLACE_PC_H_

#include <stdbool.h>
#include <stdint.h>

// 1 = manda datos de prueba (sin transmisor), 0 = datos reales por LoRa
#define ENLACE_MODO_PRUEBA          0
#define ENLACE_PERIODO_PRUEBA_MS    2000u

// llamar antes de osKernelStart()
void EnlacePC_Init(void);

// agrega el '\n' si falta, false si no se pudo
bool EnlacePC_EnviarLinea(const char *linea);

bool EnlacePC_Conectado(void);

#endif /* INC_ENLACE_PC_H_ */
