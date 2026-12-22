/*
 * sensores.c
 *
 *  Lectura de los sensores de la estacion (ver sensores.h).
 *  Basado en prueba_sensores (LPS22HB, SHT31, BME680, PT1000, Hall)
 *  y en el proyecto As5048a (encoder magnetico por SPI3 a 16 bits, modo 1).
 *
 *  Created on: Dec 18, 2026
 *      Author: valen
 */

#include "sensores.h"
#include "main.h"
#include "log.h"

#include "FreeRTOS.h"
#include "task.h"

#include <math.h>
#include <string.h>

extern I2C_HandleTypeDef hi2c1;
extern ADC_HandleTypeDef hadc1;
extern SPI_HandleTypeDef hspi3;

/* Direcciones de 7 bits corridas 1 bit, como las pide la HAL */
#define LPS22HB_ADDR  (0x5C << 1)
#define SHT31_ADDR    (0x44 << 1)
#define BME680_ADDR   (0x76 << 1)
#define I2C_TIMEOUT   100

#define DELAY_MS(ms)  vTaskDelay(pdMS_TO_TICKS(ms))

/* ========================================================================== */
/*  Utilidades                                                                 */
/* ========================================================================== */

static HAL_StatusTypeDef leer_reg(uint16_t addr, uint8_t reg, uint8_t *d, uint16_t n)
{
    return HAL_I2C_Mem_Read(&hi2c1, addr, reg, I2C_MEMADD_SIZE_8BIT, d, n, I2C_TIMEOUT);
}

static HAL_StatusTypeDef escribir_reg(uint16_t addr, uint8_t reg, uint8_t val)
{
    return HAL_I2C_Mem_Write(&hi2c1, addr, reg, I2C_MEMADD_SIZE_8BIT, &val, 1, I2C_TIMEOUT);
}

/* Libera el bus I2C si quedo colgado (un sensor sosteniendo SDA en bajo):
 * se mandan 9 pulsos de reloj a mano, una condicion de STOP y se reinicia
 * el periferico. */
static void i2c_recuperar(void)
{
    GPIO_InitTypeDef g = {0};

    HAL_I2C_DeInit(&hi2c1);

    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8 | GPIO_PIN_9, GPIO_PIN_SET);
    g.Pin   = GPIO_PIN_8 | GPIO_PIN_9;            // PB8 = SCL, PB9 = SDA
    g.Mode  = GPIO_MODE_OUTPUT_OD;
    g.Pull  = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOB, &g);
    DELAY_MS(1);

    for (int i = 0; i < 9; i++) {
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_RESET);
        DELAY_MS(1);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_SET);
        DELAY_MS(1);
    }
    /* STOP: SDA sube mientras SCL esta en alto */
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_9, GPIO_PIN_RESET);
    DELAY_MS(1);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_9, GPIO_PIN_SET);
    DELAY_MS(1);

    HAL_I2C_Init(&hi2c1);                         // vuelve a poner PB8/PB9 como I2C
}

/* float -> entero x10 con redondeo */
static int32_t x10(float v)
{
    return (int32_t)(v * 10.0f + (v >= 0.0f ? 0.5f : -0.5f));
}

static void escanear_i2c(void)
{
    uint8_t n = 0;
    Log("Escaneando I2C1...\r\n");
    for (uint8_t a = 0x08; a < 0x78; a++) {
        if (HAL_I2C_IsDeviceReady(&hi2c1, a << 1, 2, 5) == HAL_OK) {
            Log("  Dispositivo en 0x%02X\r\n", a);
            n++;
        }
    }
    Log("Encontrados: %u (se esperan 0x44, 0x5C, 0x76)\r\n", n);
}

/* ========================================================================== */
/*  LPS22HB - presion y temperatura                                            */
/* ========================================================================== */

static bool lps_ok = false;

static bool lps22hb_init(void)
{
    uint8_t id = 0;
    if (leer_reg(LPS22HB_ADDR, 0x0F, &id, 1) != HAL_OK || id != 0xB1) {
        Log("LPS22HB: ERROR (WHO_AM_I = 0x%02X, esperado 0xB1)\r\n", id);
        return false;
    }
    escribir_reg(LPS22HB_ADDR, 0x10, 0x12);   // 1 Hz, BDU
    escribir_reg(LPS22HB_ADDR, 0x12, 0x04);   // DRDY en el pin INT_DRDY
    Log("LPS22HB: OK\r\n");
    return true;
}

static bool lps22hb_leer(mediciones_t *m)
{
    uint8_t d[5];

    if (!lps_ok) lps_ok = lps22hb_init();
    if (!lps_ok) return false;

    /* STATUS (0x27): bit 0 = presion nueva, bit 1 = temperatura nueva.
     * Recien configurado todavia no midio nada. */
    uint8_t st = 0;
    if (leer_reg(LPS22HB_ADDR, 0x27, &st, 1) != HAL_OK) {
        lps_ok = false;
        return false;
    }
    if ((st & 0x03) != 0x03) return false;

    /* 0x28..0x2C: presion (3 bytes) y temperatura (2 bytes) */
    if (leer_reg(LPS22HB_ADDR, 0x28, d, 5) != HAL_OK) {
        lps_ok = false;
        return false;
    }
    int32_t p = (int32_t)((uint32_t)d[2] << 16 | (uint32_t)d[1] << 8 | d[0]);
    int16_t t = (int16_t)(d[4] << 8 | d[3]);

    m->lps_pres_x10 = (uint16_t)x10(p / 4096.0f);
    m->lps_temp_x10 = (int16_t)x10(t / 100.0f);
    return true;
}

/* ========================================================================== */
/*  SHT31 - temperatura y humedad                                              */
/* ========================================================================== */

static uint8_t sht31_crc(const uint8_t *d)
{
    uint8_t crc = 0xFF;
    for (int i = 0; i < 2; i++) {
        crc ^= d[i];
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
    return crc;
}

static bool sht31_leer(mediciones_t *m)
{
    uint8_t cmd[2] = {0x24, 0x00};   // medicion unica, alta repetibilidad
    uint8_t d[6];

    if (HAL_I2C_Master_Transmit(&hi2c1, SHT31_ADDR, cmd, 2, I2C_TIMEOUT) != HAL_OK) return false;
    DELAY_MS(20);
    if (HAL_I2C_Master_Receive(&hi2c1, SHT31_ADDR, d, 6, I2C_TIMEOUT) != HAL_OK) return false;
    if (sht31_crc(&d[0]) != d[2] || sht31_crc(&d[3]) != d[5]) return false;

    uint16_t rt = (uint16_t)(d[0] << 8 | d[1]);
    uint16_t rh = (uint16_t)(d[3] << 8 | d[4]);

    m->sht_temp_x10 = (int16_t)x10(-45.0f + 175.0f * rt / 65535.0f);
    m->sht_hum_x10  = (uint16_t)x10(100.0f * rh / 65535.0f);
    return true;
}

/* ========================================================================== */
/*  BME680 - temperatura, humedad, presion y gas                               */
/* ========================================================================== */

typedef struct {
    uint16_t t1;  int16_t t2;  int8_t t3;
    uint16_t p1;  int16_t p2;  int8_t p3;  int16_t p4;  int16_t p5;
    int8_t   p6;  int8_t   p7; int16_t p8; int16_t p9;  uint8_t p10;
    uint16_t h1;  uint16_t h2; int8_t h3;  int8_t h4;   int8_t h5;
    uint8_t  h6;  int8_t   h7;
    int8_t   gh1; int16_t  gh2; int8_t gh3;
    uint8_t  res_heat_range;
    int8_t   res_heat_val;
    int8_t   range_sw_err;
} bme_calib_t;

static bme_calib_t bc;
static bool  bme_ok = false;
static float bme_temp_amb = 25.0f;   // ultima temperatura, para calcular el calentador

static const float k1_range[16] = {0, 0, 0, 0, 0, -1, 0, -0.8f, 0, 0, -0.2f, -0.5f, 0, -1, 0, 0};
static const float k2_range[16] = {0, 0, 0, 0.1f, 0.7f, 0, -0.8f, -0.1f, 0, 0, 0, 0, 0, 0, 0, 0};

static bool bme680_init(void)
{
    uint8_t id = 0, c[41], c3[5];

    escribir_reg(BME680_ADDR, 0xE0, 0xB6);   // soft reset
    DELAY_MS(10);

    if (leer_reg(BME680_ADDR, 0xD0, &id, 1) != HAL_OK || id != 0x61) {
        Log("BME680: ERROR (chip_id = 0x%02X, esperado 0x61)\r\n", id);
        return false;
    }

    /* coeficientes de calibracion: 25 bytes desde 0x89 y 16 desde 0xE1 */
    if (leer_reg(BME680_ADDR, 0x89, &c[0], 25) != HAL_OK ||
        leer_reg(BME680_ADDR, 0xE1, &c[25], 16) != HAL_OK ||
        leer_reg(BME680_ADDR, 0x00, c3, 5) != HAL_OK) {
        Log("BME680: ERROR leyendo calibracion\r\n");
        return false;
    }

    bc.t1  = (uint16_t)(c[34] << 8 | c[33]);
    bc.t2  = (int16_t)(c[2] << 8 | c[1]);
    bc.t3  = (int8_t)c[3];

    bc.p1  = (uint16_t)(c[6] << 8 | c[5]);
    bc.p2  = (int16_t)(c[8] << 8 | c[7]);
    bc.p3  = (int8_t)c[9];
    bc.p4  = (int16_t)(c[12] << 8 | c[11]);
    bc.p5  = (int16_t)(c[14] << 8 | c[13]);
    bc.p6  = (int8_t)c[16];
    bc.p7  = (int8_t)c[15];
    bc.p8  = (int16_t)(c[20] << 8 | c[19]);
    bc.p9  = (int16_t)(c[22] << 8 | c[21]);
    bc.p10 = c[23];

    bc.h1  = (uint16_t)((c[27] << 4) | (c[26] & 0x0F));
    bc.h2  = (uint16_t)((c[25] << 4) | (c[26] >> 4));
    bc.h3  = (int8_t)c[28];
    bc.h4  = (int8_t)c[29];
    bc.h5  = (int8_t)c[30];
    bc.h6  = c[31];
    bc.h7  = (int8_t)c[32];

    bc.gh1 = (int8_t)c[37];
    bc.gh2 = (int16_t)(c[36] << 8 | c[35]);
    bc.gh3 = (int8_t)c[38];

    bc.res_heat_val   = (int8_t)c3[0];
    bc.res_heat_range = (c3[2] & 0x30) >> 4;
    bc.range_sw_err   = ((int8_t)(c3[4] & 0xF0)) >> 4;

    Log("BME680: OK\r\n");
    return true;
}

static uint8_t bme680_res_heat(uint16_t temp_objetivo, float temp_amb)
{
    float v1 = (bc.gh1 / 16.0f) + 49.0f;
    float v2 = ((bc.gh2 / 32768.0f) * 0.0005f) + 0.00235f;
    float v3 = bc.gh3 / 1024.0f;
    float v4 = v1 * (1.0f + (v2 * temp_objetivo));
    float v5 = v4 + (v3 * temp_amb);
    return (uint8_t)(3.4f * ((v5 * (4.0f / (4.0f + bc.res_heat_range)) *
                              (1.0f / (1.0f + (bc.res_heat_val * 0.002f)))) - 25.0f));
}

static bool bme680_leer(mediciones_t *m)
{
    uint8_t d[15];

    if (!bme_ok) bme_ok = bme680_init();
    if (!bme_ok) return false;

    /* humedad x2, gas ON, calentador 300 C por 100 ms */
    escribir_reg(BME680_ADDR, 0x72, 0x02);
    escribir_reg(BME680_ADDR, 0x71, 0x10);
    escribir_reg(BME680_ADDR, 0x5A, bme680_res_heat(300, bme_temp_amb));
    escribir_reg(BME680_ADDR, 0x64, 0x59);
    /* temperatura x2, presion x4, modo forzado (dispara la medicion) */
    if (escribir_reg(BME680_ADDR, 0x74, 0x4D) != HAL_OK) {
        bme_ok = false;
        return false;
    }
    DELAY_MS(250);

    /* 0x1D..0x2B: estado, presion, temperatura, humedad y gas */
    if (leer_reg(BME680_ADDR, 0x1D, d, 15) != HAL_OK || !(d[0] & 0x80)) return false;

    uint32_t press_adc = (uint32_t)d[2] << 12 | (uint32_t)d[3] << 4 | d[4] >> 4;
    uint32_t temp_adc  = (uint32_t)d[5] << 12 | (uint32_t)d[6] << 4 | d[7] >> 4;
    uint16_t hum_adc   = (uint16_t)(d[8] << 8 | d[9]);
    uint16_t gas_adc   = (uint16_t)(d[13] << 2 | d[14] >> 6);
    uint8_t  gas_range = d[14] & 0x0F;
    uint8_t  gas_valid = d[14] & 0x20;
    uint8_t  heat_stab = d[14] & 0x10;

    /* temperatura */
    float v1 = (temp_adc / 16384.0f - bc.t1 / 1024.0f) * bc.t2;
    float x  = temp_adc / 131072.0f - bc.t1 / 8192.0f;
    float v2 = x * x * (bc.t3 * 16.0f);
    float t_fine = v1 + v2;
    float temp = t_fine / 5120.0f;

    /* presion */
    v1 = (t_fine / 2.0f) - 64000.0f;
    v2 = v1 * v1 * (bc.p6 / 131072.0f);
    v2 = v2 + v1 * bc.p5 * 2.0f;
    v2 = (v2 / 4.0f) + (bc.p4 * 65536.0f);
    v1 = (((bc.p3 * v1 * v1) / 16384.0f) + (bc.p2 * v1)) / 524288.0f;
    v1 = (1.0f + (v1 / 32768.0f)) * bc.p1;
    float pres = 1048576.0f - press_adc;
    if (v1 != 0.0f) {
        pres = ((pres - (v2 / 4096.0f)) * 6250.0f) / v1;
        v1 = (bc.p9 * pres * pres) / 2147483648.0f;
        v2 = pres * (bc.p8 / 32768.0f);
        float v3 = (pres / 256.0f) * (pres / 256.0f) * (pres / 256.0f) * (bc.p10 / 131072.0f);
        pres = pres + (v1 + v2 + v3 + (bc.p7 * 128.0f)) / 16.0f;
    } else {
        pres = 0.0f;
    }

    /* humedad */
    float hv1 = hum_adc - ((bc.h1 * 16.0f) + ((bc.h3 / 2.0f) * temp));
    float hv2 = hv1 * ((bc.h2 / 262144.0f) *
                (1.0f + ((bc.h4 / 16384.0f) * temp) + ((bc.h5 / 1048576.0f) * temp * temp)));
    float hv3 = bc.h6 / 16384.0f;
    float hv4 = bc.h7 / 2097152.0f;
    float hum = hv2 + ((hv3 + (hv4 * temp)) * hv2 * hv2);
    if (hum > 100.0f) hum = 100.0f;
    if (hum < 0.0f)   hum = 0.0f;

    /* resistencia de gas */
    float g1 = 1340.0f + (5.0f * bc.range_sw_err);
    float g2 = g1 * (1.0f + k1_range[gas_range] / 100.0f);
    float g3 = 1.0f + (k2_range[gas_range] / 100.0f);
    float gas = 1.0f / (g3 * 0.000000125f * (float)(1 << gas_range) *
                        (((((float)gas_adc) - 512.0f) / g2) + 1.0f));

    bme_temp_amb = temp;

    m->bme_temp_x10   = (int16_t)x10(temp);
    m->bme_hum_x10    = (uint16_t)x10(hum);
    m->bme_pres_x10   = (uint16_t)x10(pres / 100.0f);
    m->bme_gas_ohm    = (gas > 0.0f) ? (uint32_t)gas : 0u;
    m->bme_gas_valido = (gas_valid && heat_stab);
    return true;
}

/* ========================================================================== */
/*  PT1000 - temperatura por ADC                                               */
/* ========================================================================== */

static bool pt1000_leer(mediciones_t *m)
{
    uint32_t suma = 0;

    for (int i = 0; i < 16; i++) {
        HAL_ADC_Start(&hadc1);
        if (HAL_ADC_PollForConversion(&hadc1, 10) != HAL_OK) return false;
        suma += HAL_ADC_GetValue(&hadc1);
    }
    float raw = suma / 16.0f;
    if (raw < 20.0f || raw > 4075.0f) return false;   // corto o circuito abierto

    float r = PT1000_R_REF * raw / (4095.0f - raw);

    /* Callendar-Van Dusen (IEC 60751), rango T >= 0 C */
    const float A = 3.9083e-3f, B = -5.775e-7f;
    float t = (-A + sqrtf(A * A - 4.0f * B * (1.0f - r / 1000.0f))) / (2.0f * B);

    m->pt_temp_x10 = (int16_t)x10(t);
    return true;
}

/* ========================================================================== */
/*  AS5048A - veleta (SPI3 16 bits, modo 1, CS en PA15)                        */
/* ========================================================================== */

#define AS_CMD_ANGULO      0xFFFF   // leer 0x3FFF con bit de lectura y paridad

static uint16_t as_transfer(uint16_t cmd)
{
    uint16_t rx = 0;
    HAL_GPIO_WritePin(AS5048_CS_GPIO_Port, AS5048_CS_Pin, GPIO_PIN_RESET);
    HAL_SPI_TransmitReceive(&hspi3, (uint8_t *)&cmd, (uint8_t *)&rx, 1, 10);
    HAL_GPIO_WritePin(AS5048_CS_GPIO_Port, AS5048_CS_Pin, GPIO_PIN_SET);
    return rx;
}

static void as5048a_init(void)
{
    __HAL_SPI_ENABLE(&hspi3);   // SCK queda fijo en bajo ANTES de bajar CS
    HAL_GPIO_WritePin(AS5048_CS_GPIO_Port, AS5048_CS_Pin, GPIO_PIN_SET);
    DELAY_MS(10);
    as_transfer(AS_CMD_ANGULO);   // trama descartable
}

/* Lee el angulo en grados, sin verificar la trama */
static float as5048a_angulo(void)
{
    as_transfer(AS_CMD_ANGULO);                 // pide el angulo
    uint16_t r = as_transfer(AS_CMD_ANGULO);    // la respuesta llega en la trama siguiente
    return (float)(r & 0x3FFF) * 360.0f / 16384.0f;
}

/* Promedio vectorial (sirve aunque las muestras crucen 0/360) */
static void veleta_leer(mediciones_t *m)
{
    float s = 0.0f, c = 0.0f;

    for (uint32_t i = 0; i < VELETA_MUESTRAS; i++) {
        float rad = as5048a_angulo() * 3.14159265f / 180.0f;
        s += sinf(rad);
        c += cosf(rad);
        DELAY_MS(10);
    }

    float dir = atan2f(s, c) * 180.0f / 3.14159265f - VELETA_OFFSET_GRADOS;
    while (dir < 0.0f)    dir += 360.0f;
    while (dir >= 360.0f) dir -= 360.0f;

    uint16_t d = (uint16_t)(dir + 0.5f);
    m->viento_dir = (d >= 360u) ? 0u : d;
}

/* ========================================================================== */
/*  Anemometro - sensor Hall KY-024 en PB7 (EXTI)                              */
/* ========================================================================== */

static volatile uint32_t hall_pulsos  = 0;     // pulsos buenos
static volatile uint32_t hall_flancos = 0;     // todos los cambios de nivel, con ruido incluido
static volatile bool     hall_ruido   = false;  // se apago la interrupcion por exceso de flancos
static TickType_t        anemo_t_inicio = 0;

/* Se llama en cada flanco de PB7 (subida y bajada).
 *
 * En cada flanco se mide cuanto duro el nivel que acaba de terminar. Si duro
 * menos de ANEMO_NIVEL_MIN_US fue ruido y se ignora. Un pulso es el paso de un
 * nivel alto real a un nivel bajo real. */
void Sensores_HallISR(void)
{
    static uint32_t      ciclos_ant = 0, ms_ant = 0, ms_pulso = 0;
    static GPIO_PinState nivel      = GPIO_PIN_SET;    // nivel visto en el flanco anterior
    static GPIO_PinState nivel_real = GPIO_PIN_SET;    // ultimo nivel confirmado

    uint32_t ciclos = DWT->CYCCNT;
    uint32_t ms     = HAL_GetTick();
    GPIO_PinState nuevo = HAL_GPIO_ReadPin(HALL_GPIO_Port, HALL_Pin);

    if (++hall_flancos >= ANEMO_FLANCOS_MAX) {
        /* Tormenta de flancos: atenderla le roba la CPU al resto (y rompe las
         * lecturas I2C). Se apaga hasta la proxima lectura. */
        HAL_NVIC_DisableIRQ(HALL_EXTI_IRQn);
        hall_ruido = true;
        return;
    }
    if (nuevo == nivel) return;        // pico tan corto que el pin ya volvio a su nivel
    GPIO_PinState terminado = nivel;
    nivel = nuevo;

    /* El contador de ciclos da la vuelta cada ~24 s: para tiempos largos se usan los ms */
    bool estable = (ms - ms_ant) > (ANEMO_NIVEL_MIN_US / 1000u + 1u) ||
                   (ciclos - ciclos_ant) >= (SystemCoreClock / 1000000u) * ANEMO_NIVEL_MIN_US;
    ciclos_ant = ciclos;
    ms_ant     = ms;

    if (!estable || terminado == nivel_real) return;
    nivel_real = terminado;

    if (nivel_real == GPIO_PIN_RESET && (ms - ms_pulso) >= ANEMO_ANTIRREBOTE_MS) {
        ms_pulso = ms;
        hall_pulsos++;
    }
}

/* Velocidad promedio desde la lectura anterior */
static bool anemo_leer(mediciones_t *m)
{
    taskENTER_CRITICAL();          // enmascara la EXTI (prioridad 5)
    uint32_t pulsos  = hall_pulsos;
    uint32_t flancos = hall_flancos;
    bool     ruido   = hall_ruido;
    hall_pulsos  = 0;
    hall_flancos = 0;
    hall_ruido   = false;
    taskEXIT_CRITICAL();

    if (ruido) {                   // se vuelve a escuchar PB7 para la proxima ventana
        __HAL_GPIO_EXTI_CLEAR_IT(HALL_Pin);
        HAL_NVIC_EnableIRQ(HALL_EXTI_IRQn);
    }
    m->anemo_flancos = (flancos > 0xFFFFu) ? 0xFFFFu : (uint16_t)flancos;

    TickType_t ahora = xTaskGetTickCount();
    float dt_s = (float)(ahora - anemo_t_inicio) / (float)configTICK_RATE_HZ;
    anemo_t_inicio = ahora;
    if (dt_s <= 0.0f || ruido) return false;     // sin dato: no se manda la velocidad

    float hz  = ((float)pulsos / (float)ANEMO_PULSOS_POR_VUELTA) / dt_s;
    float kmh = hz * ANEMO_KMH_POR_HZ;

    m->anemo_pulsos   = (pulsos > 0xFFFFu) ? 0xFFFFu : (uint16_t)pulsos;
    m->viento_vel_x10 = (uint16_t)x10(kmh);
    return true;
}

/* ========================================================================== */
/*  API                                                                        */
/* ========================================================================== */

void Sensores_Init(void)
{
    /* nRESET del SHT31 es activo en bajo: dejarlo en alto */
    HAL_GPIO_WritePin(Rst_Sht31_GPIO_Port, Rst_Sht31_Pin, GPIO_PIN_SET);
    DELAY_MS(10);

    Log("\r\n=== Sensores ===\r\n");
    escanear_i2c();
    lps_ok = lps22hb_init();
    bme_ok = bme680_init();
    as5048a_init();

    /* Contador de ciclos de la CPU: lo usa el filtro del Hall para medir microsegundos */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    anemo_t_inicio = xTaskGetTickCount();
    hall_pulsos  = 0;
    hall_flancos = 0;
}

void Sensores_Leer(mediciones_t *m)
{
    memset(m, 0, sizeof(*m));

    if (lps22hb_leer(m)) m->validos |= MED_LPS22HB;
    if (sht31_leer(m))   m->validos |= MED_SHT31;
    if (bme680_leer(m))  m->validos |= MED_BME680;

    if ((m->validos & (MED_LPS22HB | MED_SHT31 | MED_BME680)) == 0) {
        Log("I2C: no responde ningun sensor (error HAL 0x%02lX), se reinicia el bus\r\n",
            (unsigned long)HAL_I2C_GetError(&hi2c1));
        i2c_recuperar();
        lps_ok = false;            // se vuelven a configurar en la proxima lectura
        bme_ok = false;
    }

    if (pt1000_leer(m))  m->validos |= MED_PT1000;
    veleta_leer(m);      m->validos |= MED_VELETA;
    if (anemo_leer(m))   m->validos |= MED_ANEMO;
}

void Sensores_Imprimir(const mediciones_t *m)
{
    Log("---- Mediciones ----\r\n");
    if (m->validos & MED_LPS22HB) {
        LogValor("LPS22HB temp", m->lps_temp_x10 / 10.0f, "C");
        LogValor("LPS22HB pres", m->lps_pres_x10 / 10.0f, "hPa");
    } else Log("  LPS22HB: sin respuesta\r\n");

    if (m->validos & MED_SHT31) {
        LogValor("SHT31 temp", m->sht_temp_x10 / 10.0f, "C");
        LogValor("SHT31 hum", m->sht_hum_x10 / 10.0f, "%");
    } else Log("  SHT31: sin respuesta\r\n");

    if (m->validos & MED_BME680) {
        LogValor("BME680 temp", m->bme_temp_x10 / 10.0f, "C");
        LogValor("BME680 hum", m->bme_hum_x10 / 10.0f, "%");
        LogValor("BME680 pres", m->bme_pres_x10 / 10.0f, "hPa");
        Log("  BME680 gas: %lu ohm (%s)\r\n", (unsigned long)m->bme_gas_ohm,
            m->bme_gas_valido ? "valido" : "calentando");
    } else Log("  BME680: sin respuesta\r\n");

    if (m->validos & MED_PT1000) LogValor("PT1000 temp", m->pt_temp_x10 / 10.0f, "C");
    else Log("  PT1000: corto o circuito abierto\r\n");

    Log("  Viento dir: %u grados\r\n", m->viento_dir);

    if (m->validos & MED_ANEMO) {
        LogValor("Viento vel", m->viento_vel_x10 / 10.0f, "km/h");
        Log("  Pulsos Hall: %u (flancos en PB7: %u)\r\n", m->anemo_pulsos, m->anemo_flancos);
    } else {
        Log("  Anemometro: RUIDO en PB7 (%u flancos), velocidad sin dato\r\n", m->anemo_flancos);
    }
}
