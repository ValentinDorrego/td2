/*
 * lora_rx.h
 *
 *  Recepcion de las mediciones del Transmisor por LoRa (modulo E22-400T30D).
 *
 *  Camino de los datos:
 *
 *    E22 --USART1--> interrupcion --> buffer (e22.c) --> tarea LoRaRX
 *                                                          |-> display (UI_ActualizarDatos)
 *                                                          '-> PC      (EnlacePC_EnviarLinea)
 *
 *  Conexion del modulo (la misma que en LORA_R):
 *    E22 TXD -> PA10 (USART1_RX)      E22 M0  -> PB8
 *    E22 RXD -> PA9  (USART1_TX)      E22 M1  -> PC7
 *    E22 AUX -> PA8                   GND comun y antena conectada
 *
 *  Los mensajes de estado salen por USART2 (puerto COM del ST-LINK, 115200 8N1).
 */

#ifndef INC_LORA_RX_H_
#define INC_LORA_RX_H_

/* Crea la tarea de recepcion. Llamar antes de osKernelStart(). */
void LoraRx_Init(void);

#endif /* INC_LORA_RX_H_ */
