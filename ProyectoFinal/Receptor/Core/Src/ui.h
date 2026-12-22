/*
 * ui.h
 *
 *  Interfaz de usuario de la estacion receptora:
 *   - Display ST7565 128x64
 *   - Encoder (TIM3): girar = cambiar de pantalla
 *   - SW del encoder: volver a la pantalla de resumen
 *   - PULS + LED_PULS: encender / apagar la interfaz
 *
 *  Para mostrar datos nuevos (por ejemplo desde la tarea de LoRa):
 *
 *      estacion_datos_t d;
 *      d.temperatura_x10 = 235;   // 23.5 C
 *      d.validos = UI_HAY_TEMPERATURA;
 *      ...
 *      UI_ActualizarDatos(&d);
 *
 *  Created on: Dec 18, 2026
 *      Author: valen
 */

#ifndef SRC_UI_H_
#define SRC_UI_H_

#include "main.h"
#include <stdint.h>
#include <stdbool.h>

/* ------------------------- Configuracion ------------------------- */

/* Los datos de prueba ahora los genera enlace_pc.c (ENLACE_MODO_PRUEBA),
 * que los muestra en el display y los manda a la PC por USB. */

#define UI_TIMEOUT_DATOS_MS     30000   // sin datos nuevos por este tiempo -> indicador de "sin senal"
#define UI_REFRESCO_MS          500     // refresco periodico de pantalla (parpadeos, timeout)
#define UI_ANTIRREBOTE_MS       250     // antirrebote de PULS y SW
#define UI_PASOS_POR_DETENT     4       // TIM_ENCODERMODE_TI12 -> 4 cuentas por click
#define UI_ENCODER_INVERTIR     0       // 1 si el giro cambia de pantalla al reves

/* ------------------------- Datos a mostrar ------------------------- */
/* Se usan enteros (sin float) para que printf funcione sin habilitar float. */
/* Bits de 'validos': un dato que falta se muestra como "--" */
#define UI_HAY_TEMPERATURA      (1u << 0)
#define UI_HAY_HUMEDAD          (1u << 1)
#define UI_HAY_VIENTO_VEL       (1u << 2)
#define UI_HAY_VIENTO_DIR       (1u << 3)
#define UI_HAY_AIRE             (1u << 4)
#define UI_HAY_TODO             0x1Fu

typedef struct {
    uint8_t  validos;           // UI_HAY_xx: que datos trajo esta medicion
    int16_t  temperatura_x10;   // grados C x 10   (235 = 23.5 C, -15 = -1.5 C)
    uint8_t  humedad;           // % relativa 0-100
    uint16_t viento_vel_x10;    // km/h x 10       (123 = 12.3 km/h)
    uint16_t viento_dir;        // grados 0-359 (0 = Norte, 90 = Este)
    uint16_t calidad_aire;      // indice AQI 0-500
} estacion_datos_t;

/* ------------------------- API ------------------------- */

/* Crea la tarea de la interfaz. Llamar antes de osKernelStart(). */
void UI_Init(void);

/* Carga datos nuevos y refresca la pantalla. Se puede llamar desde cualquier tarea
 * (NO desde una interrupcion). */
void UI_ActualizarDatos(const estacion_datos_t *d);

/* Llamar desde HAL_TIM_IC_CaptureCallback() cuando htim->Instance == TIM3 */
void UI_EncoderISR(void);

/* Llamar desde HAL_GPIO_EXTI_Callback() */
void UI_BotonISR(uint16_t GPIO_Pin);

/* true si la interfaz esta encendida */
bool UI_EstaEncendida(void);

#endif /* SRC_UI_H_ */
