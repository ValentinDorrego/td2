/*
 * enlace_pc.h
 *
 *  Envio de las mediciones a la PC por USB HID (Custom HID, "vendor defined").
 *  Lo lee la aplicacion ReceptorGUI (Qt). No necesita drivers ni puerto COM:
 *  la PC encuentra el receptor por VID 0x0483 / PID 0x5750.
 *
 *  Cada linea se parte en reports de 64 bytes:
 *    byte 0      cantidad de bytes utiles en este report (1..63)
 *    bytes 1..63 un pedazo de la linea (el resto en 0)
 *  La PC concatena los pedazos y separa las lineas por '\n'.
 *
 *  Formato: una linea de texto por medicion, terminada en '\n'
 *
 *    EST,<seq>,TP=..,TS=..,HS=..,TB=..,HB=..,PB=..,GB=..,TL=..,PL=..,VD=..,VV=..,AQ=..,RSSI=..\n
 *
 *    TP/TS/TB/TL  temperatura PT1000/SHT31/BME680/LPS22HB   C x10
 *    HS/HB        humedad SHT31/BME680                      % x10
 *    PB/PL        presion BME680/LPS22HB                    hPa x10
 *    GB           resistencia de gas BME680                 ohm
 *    VD           direccion del viento                      grados (0 = Norte)
 *    VV           velocidad del viento                      km/h x10
 *    AQ           indice de calidad de aire                 AQI 0-500
 *    RSSI         senal LoRa recibida                       dBm
 *
 *  Es el mismo formato que transmite el Transmisor por LoRa. El receptor
 *  (lora_rx.c) agrega AQ y RSSI y la manda con EnlacePC_EnviarLinea().
 *
 *  Created on: Dec 19, 2026
 *      Author: valen
 */

#ifndef INC_ENLACE_PC_H_
#define INC_ENLACE_PC_H_

#include <stdbool.h>
#include <stdint.h>

/* 1 = genera valores de prueba cada ENLACE_PERIODO_PRUEBA_MS y los manda a la
 *     PC y al display (para probar todo sin el transmisor).
 * 0 = funcionamiento normal: los datos llegan por LoRa (lora_rx.c). */
#define ENLACE_MODO_PRUEBA          0
#define ENLACE_PERIODO_PRUEBA_MS    2000u

/* Prepara el envio (y crea la tarea de prueba si corresponde). Llamar antes de osKernelStart(). */
void EnlacePC_Init(void);

/* Manda una linea a la PC (agrega '\n' si falta). Se puede llamar desde
 * cualquier tarea. Devuelve false si la PC no esta conectada o no hubo lugar. */
bool EnlacePC_EnviarLinea(const char *linea);

/* true si la PC reconocio el dispositivo USB (estado configurado) */
bool EnlacePC_Conectado(void);

#endif /* INC_ENLACE_PC_H_ */
