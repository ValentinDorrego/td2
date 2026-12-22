// log.h - debug por USART2, 115200
// Created on: Dec 18, 2026
// Author: valen

#ifndef INC_LOG_H_
#define INC_LOG_H_

#include <stdint.h>

void Log_Init(void);
void Log(const char *fmt, ...);                   // sin %f
void LogValor(const char *nombre, float v, const char *unidad);

#endif /* INC_LOG_H_ */
