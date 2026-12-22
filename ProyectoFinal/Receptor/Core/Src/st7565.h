/*
 * st7565.h
 *
 *  Driver para display grafico 128x64 con controlador ST7565 (Winstar) por SPI.
 *
 *  Funcionamiento:
 *   - Todo se dibuja en un buffer en RAM (1024 bytes).
 *   - Nada aparece en pantalla hasta llamar a ST7565_Display().
 *   - Coordenadas en PIXELES: x = 0..127 (izq -> der), y = 0..63 (arriba -> abajo).
 *   - color: 1 = pixel prendido (negro), 0 = pixel apagado.
 *
 *  Uso tipico:
 *      ST7565_Init();
 *      ST7565_Clear();
 *      ST7565_DrawString(0, 0, "Hola", 1);
 *      ST7565_Display();
 *
 *  Pines usados (labels de CubeMX): CS, DC, RST  +  hspi1
 *
 *  Created on: Sep 25, 2026
 *      Author: valen
 */

#ifndef SRC_ST7565_H_
#define SRC_ST7565_H_

#include "main.h"
#include <stdint.h>

/* ---------------- Geometria ---------------- */
#define ST7565_WIDTH          128
#define ST7565_HEIGHT         64
#define ST7565_PAGES          (ST7565_HEIGHT / 8)                 // 8 paginas
#define ST7565_BUFFER_SIZE    (ST7565_WIDTH * ST7565_PAGES)       // 1024 bytes

/* Corrimiento de columna de este modulo (con ADC reverse la RAM arranca en col 4) */
#define ST7565_COL_OFFSET     4

/* Contraste por defecto (0x00-0x3F) */
#define ST7565_CONTRAST_DEF   0x1D

/* ---------------- Fuente ---------------- */
#define ST7565_FONT_W         5      // ancho del caracter
#define ST7565_FONT_H         7      // alto del caracter
#define ST7565_CHAR_W         6      // ancho + 1 px de separacion
#define ST7565_CHAR_H         8      // alto de una linea de texto

/* Simbolo de grado. Uso: "23.5" ST7565_DEG "C"  (concatenar literales) */
#define ST7565_DEG            "\x7F"

/* ---------------- Alineacion de texto ---------------- */
typedef enum {
    ST7565_ALIGN_LEFT = 0,
    ST7565_ALIGN_CENTER,
    ST7565_ALIGN_RIGHT
} ST7565_Align;

/* ---------------- Comandos ST7565 ---------------- */
#define CMD_DISPLAY_ON        0xAF
#define CMD_DISPLAY_OFF       0xAE
#define CMD_SET_START_LINE    0x40
#define CMD_SET_PAGE          0xB0
#define CMD_SET_COL_HIGH      0x10
#define CMD_SET_COL_LOW       0x00
#define CMD_ADC_NORMAL        0xA0
#define CMD_ADC_REVERSE       0xA1
#define CMD_DISPLAY_NORMAL    0xA6
#define CMD_DISPLAY_REVERSE   0xA7
#define CMD_ALLPTS_NORMAL     0xA4
#define CMD_ALLPTS_ON         0xA5
#define CMD_BIAS_9            0xA2
#define CMD_BIAS_7            0xA3
#define CMD_COM_NORMAL        0xC0
#define CMD_COM_REVERSE       0xC8
#define CMD_POWER_CTRL        0x28   // | VC(0x04) | VR(0x02) | VF(0x01)
#define CMD_RESISTOR_RATIO    0x20   // | 0..7
#define CMD_SET_VOLUME        0x81   // seguido del valor 0x00-0x3F

extern SPI_HandleTypeDef hspi1;

/* ---------------- Control del display ---------------- */
void ST7565_Init(void);
void ST7565_Display(void);                   // vuelca el buffer a la pantalla
void ST7565_SetContrast(uint8_t value);      // 0x00-0x3F
void ST7565_Sleep(uint8_t dormir);           // 1 = apaga el LCD (bajo consumo), 0 = lo prende

/* ---------------- Buffer ---------------- */
void ST7565_Clear(void);

/* ---------------- Primitivas graficas ---------------- */
void ST7565_SetPixel(int16_t x, int16_t y, uint8_t color);
void ST7565_DrawHLine(int16_t x, int16_t y, int16_t w, uint8_t color);
void ST7565_DrawVLine(int16_t x, int16_t y, int16_t h, uint8_t color);
void ST7565_DrawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color);
void ST7565_DrawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
void ST7565_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
void ST7565_DrawCircle(int16_t x0, int16_t y0, int16_t r, uint8_t color);
void ST7565_FillCircle(int16_t x0, int16_t y0, int16_t r, uint8_t color);
void ST7565_DrawBitmap(int16_t x, int16_t y, const uint8_t *bitmap, uint8_t w, uint8_t h);

/* ---------------- Texto ----------------
 * x, y en pixeles (esquina superior izquierda del texto).
 * scale: 1 = 5x7 normal, 2 = doble (10x14), 3 = triple (15x21)...
 */
void ST7565_DrawChar(int16_t x, int16_t y, char c, uint8_t color);
void ST7565_DrawString(int16_t x, int16_t y, const char *str, uint8_t color);
void ST7565_DrawCharScaled(int16_t x, int16_t y, char c, uint8_t scale, uint8_t color);
void ST7565_DrawStringScaled(int16_t x, int16_t y, const char *str, uint8_t scale, uint8_t color);
void ST7565_DrawStringAligned(int16_t y, const char *str, uint8_t scale, ST7565_Align align, uint8_t color);
int16_t ST7565_StringWidth(const char *str, uint8_t scale);

#endif /* SRC_ST7565_H_ */
