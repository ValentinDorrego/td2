/*
 * paquete.h
 *
 *  Interpreta la linea de texto que manda el Transmisor por LoRa:
 *
 *    EST,42,TP=231,TS=228,HS=615,TB=233,HB=598,PB=10131,GB=84210,TL=229,PL=10129,VD=45,VV=123
 *
 *  El significado de cada clave esta en enlace_pc.h. Si falta un campo es
 *  porque ese sensor no respondio en el transmisor.
 *
 *  No usa HAL ni FreeRTOS.
 */

#ifndef INC_PAQUETE_H_
#define INC_PAQUETE_H_

#include <stdbool.h>
#include <stdint.h>

/* Bits de paquete_t.campos: que claves vinieron */
#define PAQ_TP   (1u << 0)
#define PAQ_TS   (1u << 1)
#define PAQ_HS   (1u << 2)
#define PAQ_TB   (1u << 3)
#define PAQ_HB   (1u << 4)
#define PAQ_PB   (1u << 5)
#define PAQ_GB   (1u << 6)
#define PAQ_TL   (1u << 7)
#define PAQ_PL   (1u << 8)
#define PAQ_VD   (1u << 9)
#define PAQ_VV   (1u << 10)

typedef struct {
    uint16_t seq;               // numero de paquete
    uint32_t campos;            // PAQ_xx
    long     tp, ts, tb, tl;    // temperaturas, C x10
    long     hs, hb;            // humedades, % x10
    long     pb, pl;            // presiones, hPa x10
    long     gb;                // resistencia de gas, ohm
    long     vd;                // direccion del viento, grados
    long     vv;                // velocidad del viento, km/h x10
} paquete_t;

/* Devuelve false si la linea no es un paquete "EST,<seq>,..." bien formado */
bool Paquete_Parsear(const char *linea, paquete_t *p);

/* Valor principal: el primer sensor que haya respondido, en el mismo orden que
 * usa el programa de la PC. Devuelven false si no respondio ninguno. */
bool Paquete_Temperatura(const paquete_t *p, long *temp_x10);   // PT1000, SHT31, BME680, LPS22HB
bool Paquete_Humedad(const paquete_t *p, long *hum_x10);        // SHT31, BME680

/* Indice de calidad de aire (0-500) ESTIMADO con la resistencia de gas del BME680.
 * Es orientativo: un indice real necesita la libreria BSEC de Bosch. */
uint16_t Paquete_EstimarAqi(long gas_ohm);

#endif /* INC_PAQUETE_H_ */
