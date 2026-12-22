/*
 * st7565.c
 *
 *  Driver para display grafico 128x64 ST7565 (Winstar) por SPI.
 *  Ver st7565.h para la descripcion de uso.
 *
 *  Created on: Sep 25, 2026
 *      Author: valen
 */

#include "st7565.h"
#include "st7565_font.h"   // solo se incluye aca: la fuente existe una sola vez en flash
#include <string.h>
#include <stdlib.h>

/* ========================================================================== */
/*  Buffer en RAM                                                              */
/* ========================================================================== */

/* Organizacion: igual que la RAM del ST7565.
 * buffer[x + pagina*128], cada byte = 8 pixeles verticales, bit0 = el de arriba. */
static uint8_t st7565_buffer[ST7565_BUFFER_SIZE];

/* ========================================================================== */
/*  Bajo nivel (SPI y pines)                                                   */
/* ========================================================================== */

static inline void cs_low(void)   { HAL_GPIO_WritePin(CS_GPIO_Port, CS_Pin, GPIO_PIN_RESET); }
static inline void cs_high(void)  { HAL_GPIO_WritePin(CS_GPIO_Port, CS_Pin, GPIO_PIN_SET);   }
static inline void dc_cmd(void)   { HAL_GPIO_WritePin(DC_GPIO_Port, DC_Pin, GPIO_PIN_RESET); }
static inline void dc_data(void)  { HAL_GPIO_WritePin(DC_GPIO_Port, DC_Pin, GPIO_PIN_SET);   }

static void write_cmd(uint8_t cmd)
{
    dc_cmd();
    cs_low();
    HAL_SPI_Transmit(&hspi1, &cmd, 1, HAL_MAX_DELAY);
    cs_high();
}

/* Envia un bloque de datos con una sola transaccion SPI (mucho mas rapido que byte a byte) */
static void write_data(const uint8_t *data, uint16_t len)
{
    dc_data();
    cs_low();
    HAL_SPI_Transmit(&hspi1, (uint8_t *)data, len, HAL_MAX_DELAY);
    cs_high();
}

static void set_page(uint8_t page)
{
    write_cmd(CMD_SET_PAGE | (page & 0x0F));
}

static void set_column(uint8_t col)
{
    col += ST7565_COL_OFFSET;
    write_cmd(CMD_SET_COL_HIGH | ((col >> 4) & 0x0F));
    write_cmd(CMD_SET_COL_LOW  | (col & 0x0F));
}

static void hw_reset(void)
{
    cs_high();
    HAL_GPIO_WritePin(RST_GPIO_Port, RST_Pin, GPIO_PIN_RESET);
    HAL_Delay(5);
    HAL_GPIO_WritePin(RST_GPIO_Port, RST_Pin, GPIO_PIN_SET);
    HAL_Delay(5);
}

/* ========================================================================== */
/*  Control del display                                                        */
/* ========================================================================== */

void ST7565_Init(void)
{
    hw_reset();

    /* Secuencia probada en este modulo (basada en Adafruit/mberntsen) */
    write_cmd(CMD_BIAS_7);                 // Bias 1/7
    write_cmd(CMD_ADC_REVERSE);            // probar CMD_ADC_NORMAL si se ve espejado horizontal
    write_cmd(CMD_COM_NORMAL);             // probar CMD_COM_REVERSE si se ve al reves vertical
    write_cmd(CMD_SET_START_LINE | 0x00);

    /* Encendido de la fuente interna por etapas (el charge pump necesita estabilizar) */
    write_cmd(CMD_POWER_CTRL | 0x04);      // booster
    HAL_Delay(50);
    write_cmd(CMD_POWER_CTRL | 0x06);      // + regulador
    HAL_Delay(50);
    write_cmd(CMD_POWER_CTRL | 0x07);      // + seguidor
    HAL_Delay(10);

    write_cmd(CMD_RESISTOR_RATIO | 0x06);

    write_cmd(CMD_DISPLAY_ON);
    write_cmd(CMD_ALLPTS_NORMAL);
    write_cmd(CMD_DISPLAY_NORMAL);

    ST7565_SetContrast(ST7565_CONTRAST_DEF);

    ST7565_Clear();
    ST7565_Display();
}

void ST7565_Display(void)
{
    for (uint8_t page = 0; page < ST7565_PAGES; page++) {
        set_page(page);
        set_column(0);
        write_data(&st7565_buffer[page * ST7565_WIDTH], ST7565_WIDTH);
    }
}

void ST7565_SetContrast(uint8_t value)
{
    write_cmd(CMD_SET_VOLUME);
    write_cmd(value & 0x3F);
}

void ST7565_Sleep(uint8_t dormir)
{
    if (dormir) {
        /* Secuencia de "power save" del ST7565: display OFF + all points ON */
        write_cmd(CMD_DISPLAY_OFF);
        write_cmd(CMD_ALLPTS_ON);
    } else {
        write_cmd(CMD_ALLPTS_NORMAL);
        write_cmd(CMD_DISPLAY_ON);
    }
}

/* ========================================================================== */
/*  Buffer                                                                     */
/* ========================================================================== */

void ST7565_Clear(void)
{
    memset(st7565_buffer, 0x00, ST7565_BUFFER_SIZE);
}

/* ========================================================================== */
/*  Primitivas graficas                                                        */
/* ========================================================================== */

void ST7565_SetPixel(int16_t x, int16_t y, uint8_t color)
{
    if (x < 0 || y < 0 || x >= ST7565_WIDTH || y >= ST7565_HEIGHT) return;

    uint16_t index = (uint16_t)x + (uint16_t)(y / 8) * ST7565_WIDTH;
    uint8_t  bit   = (uint8_t)(1u << (y % 8));

    if (color) st7565_buffer[index] |= bit;
    else       st7565_buffer[index] &= (uint8_t)~bit;
}

void ST7565_DrawHLine(int16_t x, int16_t y, int16_t w, uint8_t color)
{
    for (int16_t i = 0; i < w; i++) ST7565_SetPixel(x + i, y, color);
}

void ST7565_DrawVLine(int16_t x, int16_t y, int16_t h, uint8_t color)
{
    for (int16_t i = 0; i < h; i++) ST7565_SetPixel(x, y + i, color);
}

/* Bresenham */
void ST7565_DrawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color)
{
    int16_t dx = (int16_t)abs(x1 - x0), sx = (x0 < x1) ? 1 : -1;
    int16_t dy = (int16_t)-abs(y1 - y0), sy = (y0 < y1) ? 1 : -1;
    int16_t err = dx + dy;

    for (;;) {
        ST7565_SetPixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        int16_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void ST7565_DrawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color)
{
    if (w <= 0 || h <= 0) return;
    ST7565_DrawHLine(x, y, w, color);
    ST7565_DrawHLine(x, y + h - 1, w, color);
    ST7565_DrawVLine(x, y, h, color);
    ST7565_DrawVLine(x + w - 1, y, h, color);
}

void ST7565_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color)
{
    for (int16_t j = 0; j < h; j++) ST7565_DrawHLine(x, y + j, w, color);
}

/* Circulo por punto medio */
void ST7565_DrawCircle(int16_t x0, int16_t y0, int16_t r, uint8_t color)
{
    int16_t x = r, y = 0, err = 1 - r;
    while (x >= y) {
        ST7565_SetPixel(x0 + x, y0 + y, color);
        ST7565_SetPixel(x0 + y, y0 + x, color);
        ST7565_SetPixel(x0 - y, y0 + x, color);
        ST7565_SetPixel(x0 - x, y0 + y, color);
        ST7565_SetPixel(x0 - x, y0 - y, color);
        ST7565_SetPixel(x0 - y, y0 - x, color);
        ST7565_SetPixel(x0 + y, y0 - x, color);
        ST7565_SetPixel(x0 + x, y0 - y, color);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

void ST7565_FillCircle(int16_t x0, int16_t y0, int16_t r, uint8_t color)
{
    for (int16_t y = -r; y <= r; y++)
        for (int16_t x = -r; x <= r; x++)
            if (x * x + y * y <= r * r)
                ST7565_SetPixel(x0 + x, y0 + y, color);
}

/* Bitmap en formato pagina-columna (igual al buffer): h multiplo de 8.
 * Funciona en cualquier y (no hace falta que sea multiplo de 8). */
void ST7565_DrawBitmap(int16_t x, int16_t y, const uint8_t *bitmap, uint8_t w, uint8_t h)
{
    uint8_t pages = (h + 7) / 8;
    for (uint8_t page = 0; page < pages; page++) {
        for (uint8_t col = 0; col < w; col++) {
            uint8_t b = bitmap[col + page * w];
            for (uint8_t bit = 0; bit < 8; bit++) {
                int16_t py = y + page * 8 + bit;
                if (py - y >= h) break;
                ST7565_SetPixel(x + col, py, (b >> bit) & 0x01);
            }
        }
    }
}

/* ========================================================================== */
/*  Texto                                                                      */
/* ========================================================================== */

static const uint8_t *glyph(char c)
{
    uint8_t uc = (uint8_t)c;
    if (uc < 0x20 || uc > 0x7F) uc = ' ';
    return &font5x7[(uc - 0x20) * ST7565_FONT_W];
}

void ST7565_DrawChar(int16_t x, int16_t y, char c, uint8_t color)
{
    ST7565_DrawCharScaled(x, y, c, 1, color);
}

void ST7565_DrawCharScaled(int16_t x, int16_t y, char c, uint8_t scale, uint8_t color)
{
    if (scale == 0) scale = 1;
    const uint8_t *g = glyph(c);

    for (uint8_t col = 0; col < ST7565_FONT_W; col++) {
        uint8_t line = g[col];
        for (uint8_t row = 0; row < 8; row++) {
            if (line & (1u << row)) {
                if (scale == 1)
                    ST7565_SetPixel(x + col, y + row, color);
                else
                    ST7565_FillRect(x + col * scale, y + row * scale, scale, scale, color);
            }
        }
    }
}

void ST7565_DrawString(int16_t x, int16_t y, const char *str, uint8_t color)
{
    ST7565_DrawStringScaled(x, y, str, 1, color);
}

void ST7565_DrawStringScaled(int16_t x, int16_t y, const char *str, uint8_t scale, uint8_t color)
{
    if (scale == 0) scale = 1;
    while (*str) {
        if (x >= ST7565_WIDTH) break;          // no hay mas lugar en la linea
        ST7565_DrawCharScaled(x, y, *str, scale, color);
        x += ST7565_CHAR_W * scale;
        str++;
    }
}

int16_t ST7565_StringWidth(const char *str, uint8_t scale)
{
    if (scale == 0) scale = 1;
    int16_t n = (int16_t)strlen(str);
    if (n == 0) return 0;
    /* el ultimo caracter no lleva la columna de separacion */
    return (int16_t)(n * ST7565_CHAR_W * scale - scale);
}

void ST7565_DrawStringAligned(int16_t y, const char *str, uint8_t scale, ST7565_Align align, uint8_t color)
{
    int16_t w = ST7565_StringWidth(str, scale);
    int16_t x = 0;
    if (align == ST7565_ALIGN_CENTER)     x = (ST7565_WIDTH - w) / 2;
    else if (align == ST7565_ALIGN_RIGHT) x = ST7565_WIDTH - w;
    if (x < 0) x = 0;
    ST7565_DrawStringScaled(x, y, str, scale, color);
}
