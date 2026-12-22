/*
 * log.h
 *
 *  Mensajes de depuracion por USART2 (ST-LINK Virtual COM, 115200 8N1).
 *  Log() se puede llamar desde cualquier tarea: usa un mutex para que
 *  los mensajes de distintas tareas no se mezclen.
 *
 *  Created on: Dec 18, 2026
 *      Author: valen
 */

#ifndef INC_LOG_H_
#define INC_LOG_H_

#include <stdint.h>

void Log_Init(void);                              // crear el mutex (antes del scheduler)
void Log(const char *fmt, ...);                   // como printf, sin soporte de %f
void LogValor(const char *nombre, float v, const char *unidad);   // "  nombre: 12.34 unidad"

#endif /* INC_LOG_H_ */
