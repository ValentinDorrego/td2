/*
 * log.c
 *
 *  Created on: Dec 18, 2026
 *      Author: valen
 */

#include "log.h"
#include "main.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include <stdio.h>
#include <stdarg.h>

extern UART_HandleTypeDef huart2;

static SemaphoreHandle_t mtx_log = NULL;

/* printf() (lo usa e22.c) sale por USART2 */
int __io_putchar(int ch)
{
    HAL_UART_Transmit(&huart2, (uint8_t *)&ch, 1, HAL_MAX_DELAY);
    return ch;
}

void Log_Init(void)
{
    mtx_log = xSemaphoreCreateMutex();
}

void Log(const char *fmt, ...)
{
    char buf[160];
    va_list args;

    va_start(args, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    if (n < 0) return;
    if (n > (int)sizeof(buf) - 1) n = sizeof(buf) - 1;

    if (mtx_log != NULL && xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
        xSemaphoreTake(mtx_log, portMAX_DELAY);
        HAL_UART_Transmit(&huart2, (uint8_t *)buf, (uint16_t)n, 200);
        xSemaphoreGive(mtx_log);
    } else {
        HAL_UART_Transmit(&huart2, (uint8_t *)buf, (uint16_t)n, 200);
    }
}

void LogValor(const char *nombre, float v, const char *unidad)
{
    int32_t x = (int32_t)(v * 100.0f + (v >= 0 ? 0.5f : -0.5f));
    const char *signo = (x < 0) ? "-" : "";
    if (x < 0) x = -x;
    Log("  %s: %s%ld.%02ld %s\r\n", nombre, signo, (long)(x / 100), (long)(x % 100), unidad);
}
