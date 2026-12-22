/*
 * paquete.c
 *
 *  Interpreta los paquetes del Transmisor (ver paquete.h).
 */

#include "paquete.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* Guarda el valor en el campo que corresponde a la clave (2 letras).
 * Las claves desconocidas se ignoran, asi se pueden agregar sensores despues. */
static void guardar(paquete_t *p, const char *clave, long v)
{
    const struct { char clave[3]; uint32_t bit; long *destino; } tabla[] = {
        { "TP", PAQ_TP, &p->tp }, { "TS", PAQ_TS, &p->ts }, { "HS", PAQ_HS, &p->hs },
        { "TB", PAQ_TB, &p->tb }, { "HB", PAQ_HB, &p->hb }, { "PB", PAQ_PB, &p->pb },
        { "GB", PAQ_GB, &p->gb }, { "TL", PAQ_TL, &p->tl }, { "PL", PAQ_PL, &p->pl },
        { "VD", PAQ_VD, &p->vd }, { "VV", PAQ_VV, &p->vv },
    };

    for (size_t i = 0; i < sizeof(tabla) / sizeof(tabla[0]); i++) {
        if (strncmp(clave, tabla[i].clave, 2) == 0) {
            *tabla[i].destino = v;
            p->campos |= tabla[i].bit;
            return;
        }
    }
}

bool Paquete_Parsear(const char *linea, paquete_t *p)
{
    char *fin;

    memset(p, 0, sizeof(*p));
    if (strncmp(linea, "EST,", 4) != 0) return false;

    const char *c = linea + 4;
    if (*c < '0' || *c > '9') return false;
    p->seq = (uint16_t)strtoul(c, &fin, 10);
    c = fin;

    /* Resto: ",XX=numero" repetido hasta el final */
    while (*c != '\0') {
        if (*c != ',') return false;
        c++;

        const char *igual = strchr(c, '=');
        if (igual == NULL) return false;

        long v = strtol(igual + 1, &fin, 10);
        if (fin == igual + 1) return false;                 // no habia numero
        if (*fin != ',' && *fin != '\0') return false;      // basura despues del numero

        if (igual - c == 2) guardar(p, c, v);
        c = fin;
    }
    return true;
}

bool Paquete_Temperatura(const paquete_t *p, long *temp_x10)
{
    if      (p->campos & PAQ_TP) *temp_x10 = p->tp;
    else if (p->campos & PAQ_TS) *temp_x10 = p->ts;
    else if (p->campos & PAQ_TB) *temp_x10 = p->tb;
    else if (p->campos & PAQ_TL) *temp_x10 = p->tl;
    else return false;
    return true;
}

bool Paquete_Humedad(const paquete_t *p, long *hum_x10)
{
    if      (p->campos & PAQ_HS) *hum_x10 = p->hs;
    else if (p->campos & PAQ_HB) *hum_x10 = p->hb;
    else return false;
    return true;
}

uint16_t Paquete_EstimarAqi(long gas_ohm)
{
    /* A menor resistencia, peor aire. Se une con rectas entre estos puntos */
    static const struct { long ohm; long aqi; } t[] = {
        { 200000, 0 }, { 50000, 50 }, { 20000, 100 }, { 10000, 200 }, { 5000, 300 }, { 0, 500 }
    };
    const size_t n = sizeof(t) / sizeof(t[0]);

    if (gas_ohm >= t[0].ohm) return 0;
    if (gas_ohm <= 0) return 500;

    for (size_t i = 1; i < n; i++) {
        if (gas_ohm >= t[i].ohm) {
            return (uint16_t)(t[i].aqi - (t[i].aqi - t[i - 1].aqi) * (gas_ohm - t[i].ohm)
                                         / (t[i - 1].ohm - t[i].ohm));
        }
    }
    return 500;
}
