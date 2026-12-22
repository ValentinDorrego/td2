/*
 * app.c
 *
 *  Tareas del transmisor (ver app.h para el formato del paquete).
 *
 *  Created on: Dec 18, 2026
 *      Author: valen
 */

#include "app.h"
#include "main.h"
#include "e22.h"
#include "log.h"
#include "sensores.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include <stdio.h>
#include <string.h>

extern UART_HandleTypeDef huart1;

#define STACK_SENSORES   768     // palabras (3 KB): float + vsnprintf
#define STACK_LORA       640     // palabras (2.5 KB)
#define PRIO_SENSORES    (tskIDLE_PRIORITY + 1)
#define PRIO_LORA        (tskIDLE_PRIORITY + 2)

#define PAQUETE_MAX      200     // el E22 manda hasta 240 bytes por sub-paquete

static QueueHandle_t q_mediciones = NULL;    // 1 lugar, siempre la ultima medicion
static TaskHandle_t  h_sensores   = NULL;

/* ========================================================================== */
/*  Paquete                                                                    */
/* ========================================================================== */

/* Agrega ",clave=valor" al paquete */
static int agregar(char *buf, int pos, int max, const char *clave, long valor)
{
    if (pos >= max) return pos;
    int n = snprintf(buf + pos, (size_t)(max - pos), ",%s=%ld", clave, valor);
    return (n > 0) ? pos + n : pos;
}

static int armar_paquete(char *buf, int max, uint16_t seq, const mediciones_t *m)
{
    int p = snprintf(buf, (size_t)max, "EST,%u", seq);

    if (m->validos & MED_PT1000) p = agregar(buf, p, max, "TP", m->pt_temp_x10);
    if (m->validos & MED_SHT31) {
        p = agregar(buf, p, max, "TS", m->sht_temp_x10);
        p = agregar(buf, p, max, "HS", m->sht_hum_x10);
    }
    if (m->validos & MED_BME680) {
        p = agregar(buf, p, max, "TB", m->bme_temp_x10);
        p = agregar(buf, p, max, "HB", m->bme_hum_x10);
        p = agregar(buf, p, max, "PB", m->bme_pres_x10);
        if (m->bme_gas_valido) p = agregar(buf, p, max, "GB", (long)m->bme_gas_ohm);
    }
    if (m->validos & MED_LPS22HB) {
        p = agregar(buf, p, max, "TL", m->lps_temp_x10);
        p = agregar(buf, p, max, "PL", m->lps_pres_x10);
    }
    if (m->validos & MED_VELETA) p = agregar(buf, p, max, "VD", m->viento_dir);
    if (m->validos & MED_ANEMO)  p = agregar(buf, p, max, "VV", m->viento_vel_x10);

    if (p < max - 1) buf[p++] = '\n';
    buf[p] = '\0';
    return p;
}

/* ========================================================================== */
/*  Tareas                                                                     */
/* ========================================================================== */

static void tarea_sensores(void *arg)
{
    (void)arg;
    mediciones_t m;

    /* Espera a que la tarea LoRa termine de configurar el E22
     * (asi los mensajes de inicio no se mezclan en la terminal) */
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));

    Sensores_Init();

    const TickType_t periodo = pdMS_TO_TICKS(APP_PERIODO_MS);
    for (;;) {
        TickType_t t0 = xTaskGetTickCount();

        Sensores_Leer(&m);
        Sensores_Imprimir(&m);
        xQueueOverwrite(q_mediciones, &m);

        /* Espera lo que falta para completar el periodo
         * (vTaskDelayUntil no esta habilitado en este FreeRTOSConfig) */
        TickType_t usado = xTaskGetTickCount() - t0;
        vTaskDelay((usado < periodo) ? (periodo - usado) : 1);
    }
}

static void tarea_lora(void *arg)
{
    (void)arg;
    mediciones_t m;
    char paquete[PAQUETE_MAX + 2];
    uint16_t seq = 0;

    Log("\r\n=== Transmisor estacion meteorologica ===\r\n");

    e22_init(&huart1);
    e22_config_t cfg;
    if (e22_read_config(&cfg)) {
        e22_print_config(&cfg);
#if APP_LORA_POTENCIA_21DBM
        cfg.reg1 = (cfg.reg1 & ~0x03) | 0x03;
        if (e22_write_config(&cfg, false)) Log("E22: potencia 21 dBm (temporal)\r\n");
#endif
    } else {
        Log("E22: ERROR, no responde en modo config.\r\n");
        Log("Revisar: TX/RX cruzados, M0/M1, AUX, alimentacion, GND comun.\r\n");
    }

    xTaskNotifyGive(h_sensores);   // ya puede arrancar la tarea de sensores

    while(1) {
        xQueueReceive(q_mediciones, &m, portMAX_DELAY);

        int len = armar_paquete(paquete, PAQUETE_MAX, seq, &m);
        if (e22_send((const uint8_t *)paquete, (uint16_t)len)) {
            Log("LoRa TX #%u (%d bytes): %s\r", seq, len, paquete);
        } else {
            Log("LoRa TX #%u fallo (AUX ocupado)\r\n", seq);
        }
        seq++;
    }
}

void App_Init(void)
{
    Log_Init();
    q_mediciones = xQueueCreate(1, sizeof(mediciones_t));
    xTaskCreate(tarea_sensores, "Sensores", STACK_SENSORES, NULL, PRIO_SENSORES, &h_sensores);
    xTaskCreate(tarea_lora,     "LoRa",     STACK_LORA,     NULL, PRIO_LORA,     NULL);
}
