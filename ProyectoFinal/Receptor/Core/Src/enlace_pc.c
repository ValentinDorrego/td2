/*
 * enlace_pc.c
 *
 *  Envio de mediciones a la PC por USB HID (ver enlace_pc.h).
 *
 *  Created on: Dec 19, 2026
 *      Author: valen
 */

#include "enlace_pc.h"
#include "ui.h"
#include "usb_device.h"
#include "usbd_customhid.h"

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define ENLACE_STACK_WORDS   512                       // 2 KB: snprintf
#define ENLACE_PRIORIDAD     (tskIDLE_PRIORITY + 1)
#define LINEA_MAX            256
#define TX_TIMEOUT_MS        50                        // espera maxima por cada report

/* Cada report HID mide 64 bytes: byte 0 = cantidad de bytes utiles (1..63),
 * bytes 1..63 = un pedazo de la linea. La PC junta los pedazos y corta en '\n'. */
#define REPORT_TAM           CUSTOM_HID_EPIN_SIZE      // 64
#define REPORT_DATOS         (REPORT_TAM - 1)          // 63

extern USBD_HandleTypeDef hUsbDeviceFS;                // usb_device.c

static SemaphoreHandle_t mtx_tx = NULL;
static uint8_t           report[REPORT_TAM];           // lo usa el USB hasta terminar de mandar

//  Envio
bool EnlacePC_Conectado(void)
{
    return hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED;
}

/* true si el endpoint IN termino de mandar el report anterior */
static bool hid_tx_libre(void)
{
    USBD_CUSTOM_HID_HandleTypeDef *hhid = (USBD_CUSTOM_HID_HandleTypeDef *)hUsbDeviceFS.pClassData;
    return (hhid != NULL) && (hhid->state == CUSTOM_HID_IDLE);
}

/* Espera a que se libere el endpoint (con timeout) y manda un report */
static bool hid_mandar_report(const uint8_t *datos, uint8_t n)
{
    TickType_t t0 = xTaskGetTickCount();
    while (!hid_tx_libre()) {
        if (!EnlacePC_Conectado()) return false;
        if ((xTaskGetTickCount() - t0) > pdMS_TO_TICKS(TX_TIMEOUT_MS)) return false;
        vTaskDelay(1);
    }

    /* 'report' sigue en uso por el USB hasta que termine: recien ahora se puede pisar */
    memset(report, 0, sizeof(report));
    report[0] = n;
    memcpy(&report[1], datos, n);
    return USBD_CUSTOM_HID_SendReport(&hUsbDeviceFS, report, REPORT_TAM) == USBD_OK;
}

bool EnlacePC_EnviarLinea(const char *linea)
{
    if (mtx_tx == NULL || linea == NULL || !EnlacePC_Conectado()) return false;

    char l[LINEA_MAX + 2];
    size_t n = strnlen(linea, LINEA_MAX);
    memcpy(l, linea, n);
    if (n == 0 || l[n - 1] != '\n') l[n++] = '\n';

    xSemaphoreTake(mtx_tx, portMAX_DELAY);   // una linea entera sin mezclarse con otra

    bool ok = true;
    for (size_t pos = 0; pos < n && ok; pos += REPORT_DATOS) {
        size_t trozo = n - pos;
        if (trozo > REPORT_DATOS) trozo = REPORT_DATOS;
        ok = hid_mandar_report((const uint8_t *)&l[pos], (uint8_t)trozo);
    }

    xSemaphoreGive(mtx_tx);
    return ok;
}

/*  Valores de prueba
 *
 */
#if ENLACE_MODO_PRUEBA

/* Agrega ",clave=valor" */
static int agregar(char *buf, int pos, const char *clave, long valor)
{
    if (pos >= LINEA_MAX) return pos;
    int n = snprintf(buf + pos, (size_t)(LINEA_MAX - pos), ",%s=%ld", clave, valor);
    return (n > 0) ? pos + n : pos;
}

/* Mismas curvas que usaba la demo del display, mas los sensores que el
 * display no muestra (el resto se arma con pequenas diferencias entre sensores) */
static void generar_y_enviar(uint32_t k)
{
    float t = (float)k * 0.15f;

    int32_t temp  = (int32_t)(215.0f + 60.0f * sinf(t));            // C x10
    int32_t hum   = (int32_t)(600.0f + 250.0f * sinf(t * 0.7f));    // % x10
    int32_t vel   = (int32_t)(120.0f + 80.0f * sinf(t * 1.3f));     // km/h x10
    int32_t dir   = (int32_t)((k * 15u) % 360u);                    // grados
    int32_t aqi   = (int32_t)(90.0f + 80.0f * sinf(t * 0.5f));      // AQI
    int32_t pres  = (int32_t)(10132.0f + 40.0f * sinf(t * 0.2f));   // hPa x10
    int32_t gas   = 160000 - aqi * 1000;                            // ohm: aire peor = menor R
    int32_t rssi  = -60 - (int32_t)(k % 15u);                       // dBm

    /* Display */
    estacion_datos_t d;
    d.temperatura_x10 = (int16_t)temp;
    d.humedad         = (uint8_t)(hum / 10);
    d.viento_vel_x10  = (uint16_t)vel;
    d.viento_dir      = (uint16_t)dir;
    d.calidad_aire    = (uint16_t)aqi;
    d.validos         = UI_HAY_TODO;
    UI_ActualizarDatos(&d);

    /* PC */
    char l[LINEA_MAX];
    int p = snprintf(l, sizeof(l), "EST,%lu", (unsigned long)(k & 0xFFFFu));
    p = agregar(l, p, "TP", temp);
    p = agregar(l, p, "TS", temp - 3);
    p = agregar(l, p, "HS", hum);
    p = agregar(l, p, "TB", temp + 4);
    p = agregar(l, p, "HB", hum - 20);
    p = agregar(l, p, "PB", pres);
    p = agregar(l, p, "GB", gas);
    p = agregar(l, p, "TL", temp + 6);
    p = agregar(l, p, "PL", pres + 3);
    p = agregar(l, p, "VD", dir);
    p = agregar(l, p, "VV", vel);
    p = agregar(l, p, "AQ", aqi);
    p = agregar(l, p, "RSSI", rssi);
    (void)p;

    EnlacePC_EnviarLinea(l);
}

static void enlace_tarea(void *arg)
{
    (void)arg;
    uint32_t k = 0;
    for (;;) {
        generar_y_enviar(k++);
        vTaskDelay(pdMS_TO_TICKS(ENLACE_PERIODO_PRUEBA_MS));
    }
}

#endif // ENLACE_MODO_PRUEBA

void EnlacePC_Init(void)
{
    mtx_tx = xSemaphoreCreateMutex();
#if ENLACE_MODO_PRUEBA
    xTaskCreate(enlace_tarea, "EnlacePC", ENLACE_STACK_WORDS, NULL, ENLACE_PRIORIDAD, NULL);
#endif
}
