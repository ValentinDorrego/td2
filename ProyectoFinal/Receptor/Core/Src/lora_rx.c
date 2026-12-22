/*
 * lora_rx.c
 *
 *  Tarea que recibe las mediciones por LoRa (ver lora_rx.h).
 */

#include "lora_rx.h"
#include "main.h"
#include "e22.h"
#include "enlace_pc.h"
#include "log.h"
#include "paquete.h"
#include "ui.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stdio.h>
#include <string.h>

extern UART_HandleTypeDef huart1;

#define LORA_STACK_WORDS    768                       // 3 KB: snprintf + buffers de linea
#define LORA_PRIORIDAD      (tskIDLE_PRIORITY + 2)    // mas que la UI: solo corre cuando llegan bytes

#define LINEA_MAX           220     // el transmisor manda hasta 200 caracteres
#define ESPERA_RSSI_MS      100     // el byte de RSSI llega pegado al paquete
#define ESPERA_LINEA_MS     1000    // si un paquete queda por la mitad, se descarta

/* Estado del armado de lineas (solo lo usa la tarea) */

static char     linea[LINEA_MAX + 1];
static uint16_t largo          = 0;
static bool     desborde       = false;   // linea demasiado larga: se tira hasta el '\n'
static bool     esperando_rssi = false;
static bool     rssi_activo    = false;   // el E22 acepto agregar el byte de RSSI

/* Estadistica */
static uint32_t recibidos = 0;
static uint32_t perdidos  = 0;
static int32_t  ultimo_seq = -1;

/* ========================================================================== */
/*  Paquete completo                                                           */
/* ========================================================================== */

static void contar_perdidos(uint16_t seq)
{
    if (ultimo_seq >= 0) {
        uint16_t salto = (uint16_t)(seq - (uint16_t)ultimo_seq);
        if (salto > 1 && salto < 1000) perdidos += salto - 1u;   // mas que eso: se reinicio el transmisor
    }
    ultimo_seq = seq;
    recibidos++;
}

static void mostrar_en_display(const paquete_t *p)
{
    estacion_datos_t d = { 0 };
    long v;

    if (Paquete_Temperatura(p, &v)) {
        d.temperatura_x10 = (int16_t)v;
        d.validos |= UI_HAY_TEMPERATURA;
    }
    if (Paquete_Humedad(p, &v)) {
        d.humedad = (uint8_t)((v + 5) / 10);
        d.validos |= UI_HAY_HUMEDAD;
    }
    if (p->campos & PAQ_VV) {
        d.viento_vel_x10 = (uint16_t)p->vv;
        d.validos |= UI_HAY_VIENTO_VEL;
    }
    if (p->campos & PAQ_VD) {
        d.viento_dir = (uint16_t)p->vd;
        d.validos |= UI_HAY_VIENTO_DIR;
    }
    if (p->campos & PAQ_GB) {
        d.calidad_aire = Paquete_EstimarAqi(p->gb);
        d.validos |= UI_HAY_AIRE;
    }
    UI_ActualizarDatos(&d);
}

/* rssi_dbm = 0 significa "sin dato" */
static void procesar_linea(int rssi_dbm)
{
    /* Si quedo algun byte suelto adelante (ruido, un RSSI atrasado), se saltea */
    const char *inicio = strstr(linea, "EST,");
    paquete_t p;

    if (inicio == NULL || !Paquete_Parsear(inicio, &p)) {
        Log("LoRa RX: linea invalida, descartada\r\n");
        return;
    }

    contar_perdidos(p.seq);
    mostrar_en_display(&p);

    /* A la PC va la misma linea, mas lo que agrega el receptor */
    char salida[LINEA_MAX + 32];
    int n = snprintf(salida, sizeof(salida), "%s", inicio);
    if (p.campos & PAQ_GB) {
        n += snprintf(salida + n, sizeof(salida) - (size_t)n, ",AQ=%u", Paquete_EstimarAqi(p.gb));
    }
    if (rssi_dbm != 0) {
        snprintf(salida + n, sizeof(salida) - (size_t)n, ",RSSI=%d", rssi_dbm);
    }
    bool pc = EnlacePC_EnviarLinea(salida);

    Log("LoRa RX #%u RSSI %d dBm | OK %lu perdidos %lu | PC %s\r\n", p.seq, rssi_dbm,
        (unsigned long)recibidos, (unsigned long)perdidos, pc ? "si" : "no");
}

/* ========================================================================== */
/*  Armado de lineas, byte a byte                                              */
/* ========================================================================== */

static void terminar_linea(int rssi_dbm)
{
    linea[largo] = '\0';
    if (largo > 0) procesar_linea(rssi_dbm);
    largo = 0;
    esperando_rssi = false;
}

static void procesar_byte(uint8_t c)
{
    if (esperando_rssi) {
        /* El E22 agrega este byte despues del paquete: dBm = -(256 - c). 0 = sin dato */
        terminar_linea(c != 0 ? -(256 - (int)c) : 0);
        return;
    }

    if (c == '\n') {
        if (desborde) {
            desborde = false;
            largo = 0;
        } else if (rssi_activo) {
            esperando_rssi = true;      // el proximo byte es el RSSI
        } else {
            terminar_linea(0);
        }
    } else if (c != '\r' && c != '\0') {
        if (largo < LINEA_MAX) linea[largo++] = (char)c;
        else                   desborde = true;
    }
}

/* No llegaron mas bytes por un rato */
static void procesar_silencio(void)
{
    if (esperando_rssi) {
        terminar_linea(0);              // el paquete esta bien, solo falto el RSSI
    } else {
        largo = 0;                      // paquete cortado
        desborde = false;
    }
}

/* ========================================================================== */
/*  Tarea                                                                      */
/* ========================================================================== */

static void configurar_modulo(void)
{
    e22_config_t cfg;

    e22_init(&huart1);
    for (int intento = 0; intento < 3; intento++) {
        if (e22_read_config(&cfg)) {
            e22_print_config(&cfg);     // canal, NetID y air rate deben ser iguales en el transmisor
            cfg.reg3 |= 0x80;           // agrega un byte de RSSI al final de cada paquete
            rssi_activo = e22_write_config(&cfg, false);   // false = temporal, no graba en flash
            Log("E22: RSSI por paquete %s\r\n", rssi_activo ? "activado" : "NO disponible");
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    Log("E22: ERROR, no responde en modo config. Se sigue escuchando igual.\r\n");
    Log("Revisar: TX/RX cruzados, M0/M1, AUX, alimentacion, GND comun.\r\n");
}

static void tarea_lora_rx(void *arg)
{
    (void)arg;

    Log("\r\n=== Receptor estacion meteorologica ===\r\n");
    configurar_modulo();

    e22_avisar_a(xTaskGetCurrentTaskHandle());
    e22_start_rx();
    Log("Esperando paquetes...\r\n");

    while(1) {
        /* Duerme hasta que la interrupcion de USART1 avise que llego un byte */
        TickType_t espera = portMAX_DELAY;
        if (esperando_rssi)             espera = pdMS_TO_TICKS(ESPERA_RSSI_MS);
        else if (largo > 0 || desborde) espera = pdMS_TO_TICKS(ESPERA_LINEA_MS);

        if (ulTaskNotifyTake(pdTRUE, espera) == 0) {
            procesar_silencio();
            continue;
        }

        int c;
        while ((c = e22_read_byte()) >= 0) procesar_byte((uint8_t)c);
    }
}

void LoraRx_Init(void)
{
    Log_Init();
    if (xTaskCreate(tarea_lora_rx, "LoRaRX", LORA_STACK_WORDS, NULL, LORA_PRIORIDAD, NULL) != pdPASS) {
        Error_Handler();                // no alcanzo el heap de FreeRTOS
    }
}
