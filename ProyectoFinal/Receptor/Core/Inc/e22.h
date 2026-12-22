#ifndef E22_H
#define E22_H

#include "main.h"
#include <stdint.h>
#include <stdbool.h>

#include "FreeRTOS.h"
#include "task.h"

typedef enum {
    E22_MODE_NORMAL = 0,   // M1=0 M0=0  transmisión
    E22_MODE_WOR    = 1,   // M1=0 M0=1
    E22_MODE_CONFIG = 2,   // M1=1 M0=0  configuración (UART a 9600 8N1)
    E22_MODE_SLEEP  = 3    // M1=1 M0=1
} e22_mode_t;

typedef struct {
    uint8_t addh;     // 00h
    uint8_t addl;     // 01h
    uint8_t netid;    // 02h
    uint8_t reg0;     // 03h  baud UART | paridad | air data rate
    uint8_t reg1;     // 04h  sub-paquete | RSSI ruido | potencia
    uint8_t chan;     // 05h  canal  (f = 410.125 MHz + chan * 1 MHz)
    uint8_t reg3;     // 06h  RSSI byte | fijo | relay | LBT | WOR
    uint8_t crypt_h;  // 07h  (solo escritura, se lee 0)
    uint8_t crypt_l;  // 08h  (solo escritura, se lee 0)
} e22_config_t;

void     e22_init(UART_HandleTypeDef *huart);
bool     e22_set_mode(e22_mode_t mode);
bool     e22_wait_aux(uint32_t timeout_ms);
bool     e22_read_config(e22_config_t *cfg);
bool     e22_write_config(const e22_config_t *cfg, bool save);
void     e22_print_config(const e22_config_t *cfg);
bool     e22_send(const uint8_t *data, uint16_t len);
void     e22_start_rx(void);
void     e22_stop_rx(void);
uint16_t e22_available(void);
int      e22_read_byte(void);

/* Tarea a la que la interrupcion avisa (task notification) por cada byte recibido */
void     e22_avisar_a(TaskHandle_t tarea);

#endif
