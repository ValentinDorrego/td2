/*
 * E22.c
 *
 *  Created on: Dec 18, 2026
 *      Author: valen
 */


#include "e22.h"
#include <stdio.h>
#include <string.h>

#define E22_RX_BUF_SIZE 512     // entran dos paquetes completos

static UART_HandleTypeDef *e22_uart;
static e22_mode_t current_mode = E22_MODE_NORMAL;

static volatile uint8_t  rx_buf[E22_RX_BUF_SIZE];
static volatile uint16_t rx_head = 0, rx_tail = 0;
static uint8_t           rx_byte;
static volatile bool     rx_running = false;
static TaskHandle_t      tarea_rx = NULL;    // a quien avisar cuando llega un byte

/* ---------------- AUX / modos ---------------- */

bool e22_wait_aux(uint32_t timeout_ms)
{
    uint32_t t0 = HAL_GetTick();
    while (HAL_GPIO_ReadPin(E22_AUX_GPIO_Port, E22_AUX_Pin) == GPIO_PIN_RESET) {
        if (HAL_GetTick() - t0 > timeout_ms) return false;
        vTaskDelay(1);   // mientras espera deja correr a las otras tareas
    }
    vTaskDelay(pdMS_TO_TICKS(3));   // el datasheet pide ~2 ms después de que AUX sube
    return true;
}

bool e22_set_mode(e22_mode_t mode)
{
    e22_wait_aux(1000);
    HAL_GPIO_WritePin(E22_M0_GPIO_Port, E22_M0_Pin, (mode & 0x01) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(E22_M1_GPIO_Port, E22_M1_Pin, (mode & 0x02) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    vTaskDelay(pdMS_TO_TICKS(10));
    current_mode = mode;
    return e22_wait_aux(1000);
}

void e22_init(UART_HandleTypeDef *huart)
{
    e22_uart = huart;
    // Al encender, AUX queda en bajo mientras el módulo se inicializa
    if (!e22_wait_aux(2000)) {
        printf("WARN: AUX no subio al iniciar (revisar conexion/alimentacion)\r\n");
    }
    e22_set_mode(E22_MODE_NORMAL);
}

/* ---------------- Recepción por interrupción ---------------- */

void e22_avisar_a(TaskHandle_t tarea)
{
    tarea_rx = tarea;
}

void e22_start_rx(void)
{
    rx_head = rx_tail = 0;
    __HAL_UART_CLEAR_OREFLAG(e22_uart);
    rx_running = true;
    HAL_UART_Receive_IT(e22_uart, &rx_byte, 1);
}

void e22_stop_rx(void)
{
    rx_running = false;
    HAL_UART_AbortReceive_IT(e22_uart);
}

uint16_t e22_available(void)
{
    return (uint16_t)((rx_head - rx_tail + E22_RX_BUF_SIZE) % E22_RX_BUF_SIZE);
}

int e22_read_byte(void)
{
    if (rx_head == rx_tail) return -1;
    uint8_t c = rx_buf[rx_tail];
    rx_tail = (rx_tail + 1) % E22_RX_BUF_SIZE;
    return c;
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == e22_uart) {
        uint16_t next = (rx_head + 1) % E22_RX_BUF_SIZE;
        if (next != rx_tail) {          // si se llena, descarta
            rx_buf[rx_head] = rx_byte;
            rx_head = next;
        }
        if (rx_running) HAL_UART_Receive_IT(e22_uart, &rx_byte, 1);

        if (tarea_rx != NULL) {
            BaseType_t woken = pdFALSE;
            vTaskNotifyGiveFromISR(tarea_rx, &woken);
            portYIELD_FROM_ISR(woken);
        }
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart == e22_uart && rx_running) {
        __HAL_UART_CLEAR_OREFLAG(huart);
        HAL_UART_Receive_IT(e22_uart, &rx_byte, 1);
    }
}

/* ---------------- Configuración ---------------- */

bool e22_read_config(e22_config_t *cfg)
{
    uint8_t cmd[3] = { 0xC1, 0x00, 0x09 };   // leer 9 registros desde 00h
    uint8_t resp[12] = { 0 };
    bool was_rx = rx_running;
    e22_mode_t prev = current_mode;

    if (was_rx) e22_stop_rx();
    e22_set_mode(E22_MODE_CONFIG);

    __HAL_UART_CLEAR_OREFLAG(e22_uart);
    HAL_UART_Transmit(e22_uart, cmd, sizeof(cmd), 100);
    HAL_StatusTypeDef st = HAL_UART_Receive(e22_uart, resp, sizeof(resp), 500);

    e22_set_mode(prev);
    if (was_rx) e22_start_rx();

    if (st != HAL_OK) {
        printf("e22_read_config: timeout (HAL st=%d)\r\n", st);
        return false;
    }
    if (resp[0] != 0xC1 || resp[1] != 0x00 || resp[2] != 0x09) {
        printf("e22_read_config: respuesta invalida %02X %02X %02X\r\n",
               resp[0], resp[1], resp[2]);
        return false;
    }
    memcpy(cfg, &resp[3], 9);
    return true;
}

bool e22_write_config(const e22_config_t *cfg, bool save)
{
    uint8_t cmd[12];
    uint8_t resp[12] = { 0 };
    bool was_rx = rx_running;
    e22_mode_t prev = current_mode;

    cmd[0] = save ? 0xC0 : 0xC2;   // C0 = guarda en flash, C2 = temporal
    cmd[1] = 0x00;
    cmd[2] = 0x09;
    memcpy(&cmd[3], cfg, 9);

    if (was_rx) e22_stop_rx();
    e22_set_mode(E22_MODE_CONFIG);

    __HAL_UART_CLEAR_OREFLAG(e22_uart);
    HAL_UART_Transmit(e22_uart, cmd, sizeof(cmd), 100);
    HAL_StatusTypeDef st = HAL_UART_Receive(e22_uart, resp, sizeof(resp), 500);

    e22_set_mode(prev);
    if (was_rx) e22_start_rx();

    return (st == HAL_OK && resp[0] == 0xC1);
}

void e22_print_config(const e22_config_t *c)
{
    static const uint32_t baud[8]  = { 1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200 };
    static const char    *par[4]   = { "8N1", "8O1", "8E1", "8N1" };
    static const char    *air[8]   = { "0.3k", "1.2k", "2.4k", "4.8k", "9.6k", "19.2k", "38.4k", "62.5k" };
    static const uint16_t pkt[4]   = { 240, 128, 64, 32 };
    static const uint8_t  pwr[4]   = { 30, 27, 24, 21 };

    uint32_t f_khz = 410125UL + (uint32_t)c->chan * 1000UL;

    printf("---- Configuracion E22 ----\r\n");
    printf("RAW: %02X %02X %02X %02X %02X %02X %02X\r\n",
           c->addh, c->addl, c->netid, c->reg0, c->reg1, c->chan, c->reg3);
    printf("Direccion : 0x%02X%02X\r\n", c->addh, c->addl);
    printf("NetID     : 0x%02X\r\n", c->netid);
    printf("UART      : %lu %s\r\n", baud[(c->reg0 >> 5) & 7], par[(c->reg0 >> 3) & 3]);
    printf("Air rate  : %s bps\r\n", air[c->reg0 & 7]);
    printf("Sub-paq.  : %u bytes\r\n", pkt[(c->reg1 >> 6) & 3]);
    printf("Potencia  : %u dBm\r\n", pwr[c->reg1 & 3]);
    printf("Canal     : %u -> %lu.%03lu MHz\r\n", c->chan, f_khz / 1000, f_khz % 1000);
    printf("RSSI byte : %s\r\n", (c->reg3 & 0x80) ? "ON" : "OFF");
    printf("Modo      : %s\r\n", (c->reg3 & 0x40) ? "FIJO" : "TRANSPARENTE");
    printf("Relay     : %s\r\n", (c->reg3 & 0x20) ? "ON" : "OFF");
    printf("LBT       : %s\r\n", (c->reg3 & 0x10) ? "ON" : "OFF");
    printf("WOR ciclo : %u ms\r\n", 500 * ((c->reg3 & 7) + 1));
    printf("---------------------------\r\n");
}

/* ---------------- Transmisión ---------------- */

bool e22_send(const uint8_t *data, uint16_t len)
{
    if (!e22_wait_aux(1000)) return false;   // módulo ocupado
    return HAL_UART_Transmit(e22_uart, (uint8_t *)data, len, 1000) == HAL_OK;
}
