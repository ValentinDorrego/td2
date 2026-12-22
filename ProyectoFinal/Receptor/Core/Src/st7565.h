// st7565.h - display 128x64 por SPI (CS, DC, RST)
// Created on: Sep 25, 2026
// Author: valen
//
// Se dibuja en un buffer y se muestra con ST7565_Display()
// x = 0..127, y = 0..63, color 1 = negro

#ifndef SRC_ST7565_H_
#define SRC_ST7565_H_

#include "main.h"
#include <stdint.h>

// ------- geometria -------
#define ST7565_WIDTH          128
#define ST7565_HEIGHT         64
#define ST7565_PAGES          (ST7565_HEIGHT / 8)
#define ST7565_BUFFER_SIZE    (ST7565_WIDTH * ST7565_PAGES)

// con ADC reverse arranca en la col 4
#define ST7565_COL_OFFSET     4

#define ST7565_CONTRAST_DEF   0x1D

// ------- fuente -------
#define ST7565_FONT_W         5
#define ST7565_FONT_H         7
#define ST7565_CHAR_W         6
#define ST7565_CHAR_H         8

// uso: "23.5" ST7565_DEG "C"
#define ST7565_DEG            "\x7F"

// ------- alineacion -------
typedef enum {
    ST7565_ALIGN_LEFT = 0,
    ST7565_ALIGN_CENTER,
    ST7565_ALIGN_RIGHT
} ST7565_Align;

// ------- comandos -------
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
#define CMD_POWER_CTRL        0x28
#define CMD_RESISTOR_RATIO    0x20
#define CMD_SET_VOLUME        0x81

extern SPI_HandleTypeDef hspi1;

// ------- control -------
void ST7565_Init(void);
void ST7565_Display(void);
void ST7565_SetContrast(uint8_t value);
void ST7565_Sleep(uint8_t dormir);           // 1 = apagar

// ------- buffer -------
void ST7565_Clear(void);

// ------- primitivas -------
void ST7565_SetPixel(int16_t x, int16_t y, uint8_t color);
void ST7565_DrawHLine(int16_t x, int16_t y, int16_t w, uint8_t color);
void ST7565_DrawVLine(int16_t x, int16_t y, int16_t h, uint8_t color);
void ST7565_DrawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color);
void ST7565_DrawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
void ST7565_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
void ST7565_DrawCircle(int16_t x0, int16_t y0, int16_t r, uint8_t color);
void ST7565_FillCircle(int16_t x0, int16_t y0, int16_t r, uint8_t color);
void ST7565_DrawBitmap(int16_t x, int16_t y, const uint8_t *bitmap, uint8_t w, uint8_t h);

// ------- texto -------
// scale 1 = 5x7, 2 = 10x14, etc
void ST7565_DrawChar(int16_t x, int16_t y, char c, uint8_t color);
void ST7565_DrawString(int16_t x, int16_t y, const char *str, uint8_t color);
void ST7565_DrawCharScaled(int16_t x, int16_t y, char c, uint8_t scale, uint8_t color);
void ST7565_DrawStringScaled(int16_t x, int16_t y, const char *str, uint8_t scale, uint8_t color);
void ST7565_DrawStringAligned(int16_t y, const char *str, uint8_t scale, ST7565_Align align, uint8_t color);
int16_t ST7565_StringWidth(const char *str, uint8_t scale);

#endif /* SRC_ST7565_H_ */
