// sensores.h
// Created on: Dec 18, 2026
// Author: valen
//
// LPS22HB  I2C1 0x5C
// SHT31    I2C1 0x44
// BME680   I2C1 0x76
// PT1000   PA7
// AS5048A  SPI3, CS en PA15 (veleta)
// KY-024   PB7 (anemometro)

#ifndef INC_SENSORES_H_
#define INC_SENSORES_H_

#include <stdint.h>
#include <stdbool.h>

// ------- calibracion -------

// 3V3 - R_REF - PA7 - PT1000 - GND
#define PT1000_R_REF              1000.0f

#define ANEMO_PULSOS_POR_VUELTA   1u
// tipico de cazoletas, falta calibrarlo
#define ANEMO_KMH_POR_HZ          2.4f

// angulo del AS5048A apuntando al norte
#define VELETA_OFFSET_GRADOS      0.0f
#define VELETA_MUESTRAS           8u

// ------- mediciones -------

#define MED_LPS22HB   (1u << 0)
#define MED_SHT31     (1u << 1)
#define MED_BME680    (1u << 2)
#define MED_PT1000    (1u << 3)
#define MED_VELETA    (1u << 4)
#define MED_ANEMO     (1u << 5)

// enteros escalados para mandar por LoRa
typedef struct {
    uint32_t validos;

    int16_t  lps_temp_x10;
    uint16_t lps_pres_x10;

    int16_t  sht_temp_x10;
    uint16_t sht_hum_x10;

    int16_t  bme_temp_x10;
    uint16_t bme_hum_x10;
    uint16_t bme_pres_x10;
    uint32_t bme_gas_ohm;
    bool     bme_gas_valido;

    int16_t  pt_temp_x10;

    uint16_t viento_dir;        // 0 = norte
    uint16_t viento_vel_x10;
    uint16_t anemo_pulsos;
} mediciones_t;

extern volatile uint32_t hall_pulsos;     // pulsos del anemometro

void Sensores_Init(void);
void Sensores_Leer(mediciones_t *m);      // tarda ~0,5 s
void Sensores_Imprimir(const mediciones_t *m);

#endif /* INC_SENSORES_H_ */
