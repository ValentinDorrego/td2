/*
 * sensores.h
 *
 *  Lectura de todos los sensores de la estacion:
 *    - LPS22HB  (I2C1, 0x5C): presion y temperatura
 *    - SHT31    (I2C1, 0x44): temperatura y humedad
 *    - BME680   (I2C1, 0x76): temperatura, humedad, presion y resistencia de gas
 *    - PT1000   (ADC1 IN7, PA7): temperatura
 *    - AS5048A  (SPI3 + CS en PA15): angulo de la veleta -> direccion del viento
 *    - Hall KY-024 (PB7, EXTI): pulsos del anemometro -> velocidad del viento
 *
 *  Las funciones bloquean (usan vTaskDelay): llamarlas solo desde una tarea.
 *
 *  Created on: Dec 18, 2026
 *      Author: valen
 */

#ifndef INC_SENSORES_H_
#define INC_SENSORES_H_

#include <stdint.h>
#include <stdbool.h>

/* ------------------------- Calibracion (AJUSTAR) ------------------------- */

/* PT1000: resistencia fija del divisor  3V3 -- R_REF -- PA7 -- PT1000 -- GND */
#define PT1000_R_REF              1000.0f

/* Anemometro: pulsos del sensor Hall por cada vuelta de las cazoletas */
#define ANEMO_PULSOS_POR_VUELTA   1u
/* Anemometro: km/h por cada vuelta por segundo. 2.4 es un valor tipico de
 * anemometros de cazoletas; hay que calibrarlo con el anemometro real. */
#define ANEMO_KMH_POR_HZ          2.4f
/* Filtro de ruido: un nivel (alto o bajo) tiene que durar al menos esto para
 * ser real. Los picos mas cortos no se cuentan. */
#define ANEMO_NIVEL_MIN_US        1000u
/* Antirrebote del sensor Hall: ignora pulsos mas juntos que esto
 * (10 ms -> hasta 100 vueltas por segundo) */
#define ANEMO_ANTIRREBOTE_MS      10u
/* Si PB7 cambia mas veces que esto en una lectura (10 s), es ruido: se apaga
 * la interrupcion hasta la lectura siguiente y no se manda la velocidad.
 * Girando a 100 vueltas por segundo serian 2000 flancos. */
#define ANEMO_FLANCOS_MAX         3000u

/* Veleta: angulo que marca el AS5048A cuando la veleta apunta al Norte */
#define VELETA_OFFSET_GRADOS      0.0f
/* Veleta: cantidad de lecturas promediadas (promedio vectorial) */
#define VELETA_MUESTRAS           8u

/* ------------------------- Mediciones ------------------------- */

/* Bits de 'validos': cuales sensores respondieron en esta lectura */
#define MED_LPS22HB   (1u << 0)
#define MED_SHT31     (1u << 1)
#define MED_BME680    (1u << 2)
#define MED_PT1000    (1u << 3)
#define MED_VELETA    (1u << 4)
#define MED_ANEMO     (1u << 5)

/* Enteros con escala fija (sin float) para mandarlos por LoRa */
typedef struct {
    uint32_t validos;           // mascara MED_*

    int16_t  lps_temp_x10;      // C x10
    uint16_t lps_pres_x10;      // hPa x10

    int16_t  sht_temp_x10;      // C x10
    uint16_t sht_hum_x10;       // % x10

    int16_t  bme_temp_x10;      // C x10
    uint16_t bme_hum_x10;       // % x10
    uint16_t bme_pres_x10;      // hPa x10
    uint32_t bme_gas_ohm;       // ohm
    bool     bme_gas_valido;    // gas valido y calentador estable

    int16_t  pt_temp_x10;       // C x10

    uint16_t viento_dir;        // grados 0-359 (0 = Norte)
    uint16_t viento_vel_x10;    // km/h x10
    uint16_t anemo_pulsos;      // pulsos contados en la ventana
    uint16_t anemo_flancos;     // cambios de nivel en PB7, con ruido incluido (diagnostico)
} mediciones_t;

void Sensores_Init(void);                 // una vez, desde la tarea de sensores
void Sensores_Leer(mediciones_t *m);      // lee todo (tarda ~0,5 s)
void Sensores_Imprimir(const mediciones_t *m);
void Sensores_HallISR(void);              // llamar desde HAL_GPIO_EXTI_Callback (HALL_Pin)

#endif /* INC_SENSORES_H_ */
