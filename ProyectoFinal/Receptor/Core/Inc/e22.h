#ifndef E22_H
#define E22_H

#include "main.h"
#include <stdint.h>
#include <stdbool.h>

#include "FreeRTOS.h"
#include "task.h"

typedef enum {
    E22_MODE_NORMAL = 0,   // transmision
    E22_MODE_WOR    = 1,
    E22_MODE_CONFIG = 2,   // config, uart a 9600
    E22_MODE_SLEEP  = 3
} e22_mode_t;

typedef struct {
    uint8_t addh;
    uint8_t addl;
    uint8_t netid;
    uint8_t reg0;     // baud, paridad, air rate
    uint8_t reg1;     // sub-paquete, potencia
    uint8_t chan;     // canal, f = 410.125 + chan MHz
    uint8_t reg3;     // rssi, fijo, relay, LBT, WOR
    uint8_t crypt_h;  // solo escritura
    uint8_t crypt_l;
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

// tarea a avisar por cada byte que llega
void     e22_avisar_a(TaskHandle_t tarea);

#endif
