// paquete.h - parsea la linea que llega por LoRa (claves en enlace_pc.h)

#ifndef INC_PAQUETE_H_
#define INC_PAQUETE_H_

#include <stdbool.h>
#include <stdint.h>

// que claves vinieron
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
    uint16_t seq;
    uint32_t campos;
    long     tp, ts, tb, tl;    // C x10
    long     hs, hb;            // % x10
    long     pb, pl;            // hPa x10
    long     gb;                // ohm
    long     vd;                // grados
    long     vv;                // km/h x10
} paquete_t;

// false si la linea esta mal formada
bool Paquete_Parsear(const char *linea, paquete_t *p);

// primer sensor que haya respondido
bool Paquete_Temperatura(const paquete_t *p, long *temp_x10);
bool Paquete_Humedad(const paquete_t *p, long *hum_x10);

// AQI aproximado con el gas (el posta necesita BSEC)
uint16_t Paquete_EstimarAqi(long gas_ohm);

#endif /* INC_PAQUETE_H_ */
