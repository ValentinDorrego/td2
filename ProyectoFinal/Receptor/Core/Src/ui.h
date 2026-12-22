// ui.h - display, encoder y botones
// Created on: Dec 18, 2026
// Author: valen

#ifndef SRC_UI_H_
#define SRC_UI_H_

#include "main.h"
#include <stdint.h>
#include <stdbool.h>

// ------- config -------

#define UI_TIMEOUT_DATOS_MS     30000
#define UI_REFRESCO_MS          500     // parpadeos y timeout
#define UI_ANTIRREBOTE_MS       250
#define UI_PASOS_POR_DETENT     4       // cuentas por click
#define UI_ENCODER_INVERTIR     0       // 1 si gira al reves

// ------- datos -------
// lo que no esta en validos se muestra "--"
#define UI_HAY_TEMPERATURA      (1u << 0)
#define UI_HAY_HUMEDAD          (1u << 1)
#define UI_HAY_VIENTO_VEL       (1u << 2)
#define UI_HAY_VIENTO_DIR       (1u << 3)
#define UI_HAY_AIRE             (1u << 4)
#define UI_HAY_TODO             0x1Fu

typedef struct {
    uint8_t  validos;
    int16_t  temperatura_x10;   // C x10
    uint8_t  humedad;
    uint16_t viento_vel_x10;    // km/h x10
    uint16_t viento_dir;        // 0 = norte
    uint16_t calidad_aire;
} estacion_datos_t;

// ------- API -------

void UI_Init(void);

// no llamar desde una ISR
void UI_ActualizarDatos(const estacion_datos_t *d);

void UI_EncoderISR(void);

void UI_BotonISR(uint16_t GPIO_Pin);

bool UI_EstaEncendida(void);

#endif /* SRC_UI_H_ */
