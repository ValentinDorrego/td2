/*
 * app.h
 *
 *  Aplicacion del transmisor de la estacion meteorologica (FreeRTOS):
 *
 *    Tarea "Sensores" -- cada APP_PERIODO_MS lee todos los sensores
 *                        y deja la medicion en una cola de 1 lugar.
 *    Tarea "LoRa"     -- inicializa el E22, espera la medicion,
 *                        arma el paquete de texto y lo transmite.
 *
 *  ------------------------------------------------------------------
 *  Formato del paquete (una linea de texto, termina en '\n'):
 *
 *    EST,<seq>,TP=<>,TS=<>,HS=<>,TB=<>,HB=<>,PB=<>,GB=<>,TL=<>,PL=<>,VD=<>,VV=<>\n
 *
 *    seq  numero de paquete (0..65535, vuelve a 0)
 *    TP   temperatura PT1000      C   x10   (235 = 23.5 C)
 *    TS   temperatura SHT31       C   x10
 *    HS   humedad SHT31           %   x10
 *    TB   temperatura BME680      C   x10
 *    HB   humedad BME680          %   x10
 *    PB   presion BME680          hPa x10
 *    GB   resistencia gas BME680  ohm       (solo si el gas es valido)
 *    TL   temperatura LPS22HB     C   x10
 *    PL   presion LPS22HB         hPa x10
 *    VD   direccion del viento    grados 0-359 (0 = Norte)
 *    VV   velocidad del viento    km/h x10
 *
 *  Si un sensor no responde, sus campos NO se mandan.
 *  Ejemplo:
 *    EST,42,TP=231,TS=228,HS=615,TB=233,HB=598,PB=10131,GB=84210,TL=229,PL=10129,VD=45,VV=123
 *  ------------------------------------------------------------------
 *
 *  Created on: Dec 18, 2026
 *      Author: valen
 */

#ifndef INC_APP_H_
#define INC_APP_H_

#define APP_PERIODO_MS        1000u   // cada cuanto se mide y se transmite
#define APP_LORA_POTENCIA_21DBM   0    // 1 = baja la potencia a 21 dBm (pruebas de banco)

void App_Init(void);   // crea colas y tareas; llamar antes de osKernelStart()

#endif /* INC_APP_H_ */
