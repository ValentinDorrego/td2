/*
 * ui.c
 *
 *  Interfaz de usuario de la estacion receptora (ver ui.h).
 *
 *  Pantallas (se recorren girando el encoder):
 *      0 Resumen       - todos los valores
 *      1 Temperatura   - valor grande + minima / maxima
 *      2 Humedad       - valor grande + barra
 *      3 Viento        - brujula + velocidad + direccion
 *      4 Calidad aire  - indice AQI + categoria + barra
 *
 *  Layout comun:
 *      y 0..8   encabezado invertido: titulo | senal LoRa | USB
 *      y 11..57 contenido
 *      y 60..62 puntos indicando la pantalla actual
 *
 *  Created on: Dec 18, 2026
 *      Author: valen
 */

#include "ui.h"
#include "st7565.h"
#include "Logo_Bitmap.h"
#include "enlace_pc.h"

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

extern TIM_HandleTypeDef htim3;

/* ====ig====================================================================== */
/*  Confuracion interna                                                      */
/* ========================================================================== */

#define UI_STACK_WORDS      512                     // 2 KB (snprintf usa bastante stack)
#define UI_PRIORIDAD        (tskIDLE_PRIORITY + 1)

#define EV_ENCODER          (1u << 0)
#define EV_SW               (1u << 1)
#define EV_POWER            (1u << 2)
#define EV_DATOS            (1u << 3)

#define Y_CONTENIDO         11
#define Y_PUNTOS            60

typedef enum {
    PANT_RESUMEN = 0,
    PANT_TEMPERATURA,
    PANT_HUMEDAD,
    PANT_VIENTO,
    PANT_AIRE,
    PANT_CANTIDAD
} ui_pantalla_t;

/* ========================================================================== */
/*  Estado                                                                     */
/* ========================================================================== */


static TaskHandle_t      ui_task   = NULL;   // handle de la tarea UI (para notificarla)
static SemaphoreHandle_t mtx_datos = NULL;

/* Datos protegidos por mtx_datos */
static estacion_datos_t  datos;
static bool              datos_validos = false;
static TickType_t        t_ultimo_dato = 0;
static bool              hay_min_max = false;    // ya llego alguna temperatura
static int16_t           temp_min_x10, temp_max_x10;

/* Estado de la interfaz (solo lo toca la tarea UI, salvo 'encendida' que se lee afuera) */
static ui_pantalla_t     pantalla  = PANT_RESUMEN;
static volatile bool     encendida = true;	//Para que se pueda l
static int16_t           enc_ultimo_detent = 0;

/* Antirrebote (lo usan las ISR) */
static TickType_t        t_ult_puls = 0;
static TickType_t        t_ult_sw   = 0;

/* Copia local de los datos para dibujar */
typedef struct {
    estacion_datos_t d;
    bool     validos;
    bool     fresco;       // llego algo hace menos de UI_TIMEOUT_DATOS_MS
    int16_t  tmin, tmax;
    bool     parpadeo;     // alterna cada UI_REFRESCO_MS
} ui_snapshot_t;

/* true si ya llego alguna medicion y trajo ese dato (UI_HAY_xx) */
static bool hay(const ui_snapshot_t *s, uint8_t dato)
{
    return s->validos && (s->d.validos & dato);
}

/* ========================================================================== */
/*  Utilidades de formato                                                      */
/* ========================================================================== */

/* Valor x10 -> "23.5" / "-1.5" */
static void fmt_x10(char *buf, size_t n, int32_t v)
{
    const char *signo = "";
    if (v < 0) { signo = "-"; v = -v; }
    snprintf(buf, n, "%s%ld.%ld", signo, (long)(v / 10), (long)(v % 10));
}

static const char *cardinal(uint16_t grados)
{
    static const char *pts[16] = {
        "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
        "S", "SSO", "SO", "OSO", "O", "ONO", "NO", "NNO"
    };
    uint32_t idx = (((uint32_t)(grados % 360) * 16u) + 180u) / 360u;
    return pts[idx % 16u];
}

/* Categorias del indice AQI (EPA) */
static const char *aire_categoria(uint16_t aqi)
{
    if (aqi <= 50)  return "Buena";
    if (aqi <= 100) return "Moderada";
    if (aqi <= 150) return "Regular";
    if (aqi <= 200) return "Mala";
    if (aqi <= 300) return "Muy mala";
    return "Peligrosa";
}

/* ========================================================================== */
/*  Elementos graficos reutilizables                                           */
/* ========================================================================== */

/* Barra horizontal de 0 a max */
static void barra(int16_t x, int16_t y, int16_t w, int16_t h, uint32_t valor, uint32_t max)
{
    if (valor > max) valor = max;
    ST7565_DrawRect(x, y, w, h, 1);
    int16_t lleno = (int16_t)(((uint32_t)(w - 4) * valor) / max);
    if (lleno > 0) ST7565_FillRect(x + 2, y + 2, lleno, h - 4, 1);
}

/* Numero grande (escala 3) + unidad, centrado. La unidad queda alineada abajo. */
static void valor_grande(int16_t y, const char *num, const char *unidad, uint8_t esc_unidad)
{
    int16_t w_num = ST7565_StringWidth(num, 3);
    int16_t w_uni = (unidad && unidad[0]) ? ST7565_StringWidth(unidad, esc_unidad) : 0;
    int16_t sep   = w_uni ? 4 : 0;
    int16_t x     = (ST7565_WIDTH - (w_num + sep + w_uni)) / 2;
    if (x < 0) x = 0;

    ST7565_DrawStringScaled(x, y, num, 3, 1);
    if (w_uni) {
        int16_t y_uni = y + 7 * 3 - 7 * esc_unidad;
        ST7565_DrawStringScaled(x + w_num + sep, y_uni, unidad, esc_unidad, 1);
    }
}

static void encabezado(const char *titulo, const ui_snapshot_t *s)
{
    ST7565_FillRect(0, 0, ST7565_WIDTH, 9, 1);
    ST7565_DrawString(2, 1, titulo, 0);

    /* Indicador de senal: 3 barras si hay datos recientes, 'x' parpadeando si no */
    if (s->fresco) {
        for (int16_t i = 0; i < 3; i++) {
            int16_t alto = (i + 1) * 2;
            ST7565_FillRect(98 + i * 3, 8 - alto, 2, alto, 0);
        }
    } else if (s->parpadeo) {
        ST7565_DrawChar(99, 1, 'x', 0);
    }

    /* "USB" si la PC tiene el puerto abierto */
    if (EnlacePC_Conectado()) ST7565_DrawString(108, 1, "USB", 0);
}

static void puntos_pantalla(void)
{
    const int16_t paso = 8;
    int16_t ancho = (PANT_CANTIDAD - 1) * paso + 3;
    int16_t x0 = (ST7565_WIDTH - ancho) / 2;

    for (int16_t i = 0; i < PANT_CANTIDAD; i++) {
        int16_t x = x0 + i * paso;
        if (i == (int16_t)pantalla) ST7565_FillRect(x, Y_PUNTOS, 3, 3, 1);
        else                        ST7565_SetPixel(x + 1, Y_PUNTOS + 1, 1);
    }
}

/* Fila "Etiqueta   valor" de la pantalla resumen */
static void fila(uint8_t n, const char *etiqueta, const char *valor)
{
    int16_t y = Y_CONTENIDO + n * ST7565_CHAR_H;
    ST7565_DrawString(2, y, etiqueta, 1);
    ST7565_DrawString(50, y, valor, 1);
}

/* ========================================================================== */
/*  Pantallas                                                                  */
/* ========================================================================== */

static void pant_resumen(const ui_snapshot_t *s)
{
    char v[24], num[12];
    const estacion_datos_t *d = &s->d;

    encabezado("ESTACION METEO", s);

    strcpy(v, "--");
    if (hay(s, UI_HAY_TEMPERATURA)) {
        fmt_x10(num, sizeof(num), d->temperatura_x10);
        snprintf(v, sizeof(v), "%s" ST7565_DEG "C", num);
    }
    fila(0, "Temp", v);

    strcpy(v, "--");
    if (hay(s, UI_HAY_HUMEDAD)) snprintf(v, sizeof(v), "%d %%", d->humedad);
    fila(1, "Humedad", v);

    strcpy(v, "--");
    if (hay(s, UI_HAY_VIENTO_VEL)) {
        fmt_x10(num, sizeof(num), d->viento_vel_x10);
        snprintf(v, sizeof(v), "%s km/h", num);
    }
    fila(2, "Viento", v);

    strcpy(v, "--");
    if (hay(s, UI_HAY_VIENTO_DIR)) {
        snprintf(v, sizeof(v), "%s %d" ST7565_DEG, cardinal(d->viento_dir), d->viento_dir);
    }
    fila(3, "Direcc.", v);

    strcpy(v, "--");
    if (hay(s, UI_HAY_AIRE)) {
        snprintf(v, sizeof(v), "%d %s", d->calidad_aire, aire_categoria(d->calidad_aire));
    }
    fila(4, "Aire", v);
}

static void pant_temperatura(const ui_snapshot_t *s)
{
    char num[12], v[40], a[12], b[12];

    encabezado("TEMPERATURA", s);

    if (!hay(s, UI_HAY_TEMPERATURA)) {
        valor_grande(16, "--", ST7565_DEG "C", 2);
        return;
    }

    fmt_x10(num, sizeof(num), s->d.temperatura_x10);
    valor_grande(16, num, ST7565_DEG "C", 2);

    fmt_x10(a, sizeof(a), s->tmin);
    fmt_x10(b, sizeof(b), s->tmax);
    snprintf(v, sizeof(v), "Min %s  Max %s", a, b);
    ST7565_DrawStringAligned(46, v, 1, ST7565_ALIGN_CENTER, 1);
}

static void pant_humedad(const ui_snapshot_t *s)
{
    char num[8];

    encabezado("HUMEDAD", s);

    if (!hay(s, UI_HAY_HUMEDAD)) {
        valor_grande(14, "--", "%", 2);
        barra(10, 44, 108, 9, 0, 100);
        return;
    }

    snprintf(num, sizeof(num), "%d", s->d.humedad);
    valor_grande(14, num, "%", 2);
    barra(10, 44, 108, 9, s->d.humedad, 100);
}

static void pant_viento(const ui_snapshot_t *s)
{
    const int16_t cx = 24, cy = 37, r = 18;
    char num[12], v[12];

    encabezado("VIENTO", s);

    /* Brujula */
    ST7565_DrawCircle(cx, cy, r, 1);
    ST7565_DrawChar(cx - 2, cy - r - 7, 'N', 1);          // N arriba del circulo
    ST7565_DrawHLine(cx + r - 3, cy, 3, 1);                // marca E
    ST7565_DrawHLine(cx - r + 1, cy, 3, 1);                // marca O
    ST7565_DrawVLine(cx, cy + r - 3, 3, 1);                // marca S
    ST7565_FillCircle(cx, cy, 2, 1);

    /* Velocidad */
    strcpy(num, "--");
    if (hay(s, UI_HAY_VIENTO_VEL)) fmt_x10(num, sizeof(num), s->d.viento_vel_x10);
    ST7565_DrawStringScaled(52, 14, num, 2, 1);
    ST7565_DrawString(52, 31, "km/h", 1);

    if (!hay(s, UI_HAY_VIENTO_DIR)) {
        ST7565_DrawStringScaled(52, 42, "--", 2, 1);
        return;
    }

    /* Aguja: apunta hacia la direccion (0 = arriba/Norte, sentido horario) */
    float rad = (float)s->d.viento_dir * 3.14159265f / 180.0f;
    int16_t px = (int16_t)lroundf(cx + (r - 4) * sinf(rad));
    int16_t py = (int16_t)lroundf(cy - (r - 4) * cosf(rad));
    int16_t qx = (int16_t)lroundf(cx - 6 * sinf(rad));
    int16_t qy = (int16_t)lroundf(cy + 6 * cosf(rad));
    ST7565_DrawLine(qx, qy, px, py, 1);
    ST7565_FillCircle(px, py, 1, 1);

    /* Direccion */
    const char *card = cardinal(s->d.viento_dir);
    ST7565_DrawStringScaled(52, 42, card, 2, 1);
    snprintf(v, sizeof(v), "%d" ST7565_DEG, s->d.viento_dir);
    ST7565_DrawString(52 + ST7565_StringWidth(card, 2) + 4, 49, v, 1);
}

static void pant_aire(const ui_snapshot_t *s)
{
    char num[8];

    encabezado("CALIDAD DE AIRE", s);

    if (!hay(s, UI_HAY_AIRE)) {
        valor_grande(12, "--", "AQI", 1);
        return;
    }

    snprintf(num, sizeof(num), "%d", s->d.calidad_aire);
    valor_grande(12, num, "AQI", 1);
    ST7565_DrawStringAligned(36, aire_categoria(s->d.calidad_aire), 2, ST7565_ALIGN_CENTER, 1);
    barra(10, 52, 108, 6, s->d.calidad_aire, 300);
}

static void pantalla_inicio(void)
{
    ST7565_Clear();
    ST7565_DrawBitmap((ST7565_WIDTH - LOGO_WIDTH) / 2, 0, logo_bitmap, LOGO_WIDTH, LOGO_HEIGHT);
    ST7565_DrawStringAligned(40, "Tecnicas Digitales II", 1, ST7565_ALIGN_CENTER, 1);
    ST7565_DrawStringAligned(48, "2026", 1, ST7565_ALIGN_CENTER, 1);
    ST7565_DrawStringAligned(56, "Grupo N2", 1, ST7565_ALIGN_CENTER, 1);
    ST7565_Display();
}

/* ========================================================================== */
/*  Dibujo general                                                             */
/* ========================================================================== */

static void tomar_snapshot(ui_snapshot_t *s)
{
    TickType_t ahora = xTaskGetTickCount();

    xSemaphoreTake(mtx_datos, portMAX_DELAY);
    s->d       = datos;
    s->validos = datos_validos;
    s->fresco  = datos_validos && ((ahora - t_ultimo_dato) < pdMS_TO_TICKS(UI_TIMEOUT_DATOS_MS));
    s->tmin    = temp_min_x10;
    s->tmax    = temp_max_x10;
    xSemaphoreGive(mtx_datos);

    s->parpadeo = ((ahora / pdMS_TO_TICKS(UI_REFRESCO_MS)) & 1u) != 0;
}

static void dibujar(void)
{
    ui_snapshot_t s;
    tomar_snapshot(&s);

    ST7565_Clear();
    switch (pantalla) {
        case PANT_RESUMEN:     pant_resumen(&s);     break;
        case PANT_TEMPERATURA: pant_temperatura(&s); break;
        case PANT_HUMEDAD:     pant_humedad(&s);     break;
        case PANT_VIENTO:      pant_viento(&s);      break;
        case PANT_AIRE:        pant_aire(&s);        break;
        default:               pantalla = PANT_RESUMEN; pant_resumen(&s); break;
    }
    puntos_pantalla();
    ST7565_Display();
}

/* ========================================================================== */
/*  Entradas                                                                   */
/* ========================================================================== */

/* Posicion del encoder en "clicks" (redondeo hacia abajo, tambien con negativos) */
static int16_t leer_detent(void)
{
    int16_t cnt = (int16_t)__HAL_TIM_GET_COUNTER(&htim3);
    if (cnt >= 0) return cnt / UI_PASOS_POR_DETENT;
    return (int16_t)-((-cnt + UI_PASOS_POR_DETENT - 1) / UI_PASOS_POR_DETENT);
}

static void procesar_encoder(void)
{
    int16_t actual = leer_detent();
    int16_t delta  = (int16_t)(actual - enc_ultimo_detent);
    enc_ultimo_detent = actual;

#if UI_ENCODER_INVERTIR
    delta = -delta;
#endif
    if (delta == 0) return;

    int16_t p = ((int16_t)pantalla + delta) % PANT_CANTIDAD;
    if (p < 0) p += PANT_CANTIDAD;
    pantalla = (ui_pantalla_t)p;
}

static void aplicar_encendido(bool on)
{
    encendida = on;
    HAL_GPIO_WritePin(LED_PULS_GPIO_Port, LED_PULS_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
	//HAL_GPIO_WritePin(LUZ_DISPLAY_GPIO_Port, LUZ_DISPLAY_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
    ST7565_Sleep(on ? 0 : 1);
    if (on) enc_ultimo_detent = leer_detent();   // ignorar lo que se giro estando apagado
}

static void notificar_desde_isr(uint32_t bits)
{
    if (ui_task == NULL) return;
    BaseType_t woken = pdFALSE;
    xTaskNotifyFromISR(ui_task, bits, eSetBits, &woken);
    portYIELD_FROM_ISR(woken);
}

void UI_EncoderISR(void)
{
    notificar_desde_isr(EV_ENCODER);
}

void UI_BotonISR(uint16_t GPIO_Pin)
{
    TickType_t ahora = xTaskGetTickCountFromISR();

    if (GPIO_Pin == PULS_Pin) {
        if ((ahora - t_ult_puls) < pdMS_TO_TICKS(UI_ANTIRREBOTE_MS)) return;
        t_ult_puls = ahora;
        notificar_desde_isr(EV_POWER);
    } else if (GPIO_Pin == SW_Pin) {
        if ((ahora - t_ult_sw) < pdMS_TO_TICKS(UI_ANTIRREBOTE_MS)) return;
        t_ult_sw = ahora;
        notificar_desde_isr(EV_SW);
    }
}

bool UI_EstaEncendida(void)
{
    return encendida;
}

/* ========================================================================== */
/*  Datos                                                                      */
/* ========================================================================== */

void UI_ActualizarDatos(const estacion_datos_t *d)
{
    if (mtx_datos == NULL || d == NULL) return;

    xSemaphoreTake(mtx_datos, portMAX_DELAY);
    datos = *d;
    if ((d->validos & UI_HAY_TEMPERATURA) == 0) {
        /* sin temperatura en esta medicion: minima y maxima quedan como estaban */
    } else if (!hay_min_max) {
        temp_min_x10 = temp_max_x10 = d->temperatura_x10;
        hay_min_max = true;
    } else {
        if (d->temperatura_x10 < temp_min_x10) temp_min_x10 = d->temperatura_x10;
        if (d->temperatura_x10 > temp_max_x10) temp_max_x10 = d->temper	atura_x10;
    }
    datos_validos = true;
    t_ultimo_dato = xTaskGetTickCount();
    xSemaphoreGive(mtx_datos);

    if (ui_task != NULL) xTaskNotify(ui_task, EV_DATOS, eSetBits);
}

//  Tarea

static void ui_tarea(void *arg)
{
    (void)arg;

    ST7565_Init();
    HAL_TIM_Encoder_Start_IT(&htim3, TIM_CHANNEL_ALL);
    aplicar_encendido(true);

    pantalla_inicio();
    vTaskDelay(pdMS_TO_TICKS(2000));

    pantalla = PANT_RESUMEN;
    dibujar();

    while(1) {
        uint32_t ev = 0;
        xTaskNotifyWait(0, 0xFFFFFFFFu, &ev, pdMS_TO_TICKS(UI_REFRESCO_MS));

        if (ev & EV_POWER) {
            aplicar_encendido(!encendida);
        }

        if (!encendida){


        	continue;   // apagada: no se dibuja ni se atiende el encoder
        }

        if (ev & EV_ENCODER) procesar_encoder();
        if (ev & EV_SW)      pantalla = PANT_RESUMEN;

        dibujar();
    }
}

void UI_Init(void)
{
    mtx_datos = xSemaphoreCreateMutex();
    xTaskCreate(ui_tarea, "UI", UI_STACK_WORDS, NULL, UI_PRIORIDAD, &ui_task);
}
