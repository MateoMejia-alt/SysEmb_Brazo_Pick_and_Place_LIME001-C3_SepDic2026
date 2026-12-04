#include "stm32f407g.h"
#include <stdio.h>

/* Registros extra no incluidos como bitfield en stm32f407g.h */
#define REG_GPIOA_OTYPER  (*(volatile uint32_t*)(ADDR_GPIOA_BASE + GPIO_OFFSET_OTYPER))
#define REG_GPIOA_BSRR    (*(volatile uint32_t*)(ADDR_GPIOA_BASE + GPIO_OFFSET_BSRR))
#define REG_TIM3_CNT      (*(volatile uint32_t*)(ADDR_TIM3_BASE  + 0x24UL))
#define REG_USART2_CR2    (*(volatile uint32_t*)(ADDR_USART2_BASE + 0x10UL))

/* --- ESTADOS DE LA MÁQUINA DE ESTADOS DEL DHT11 --- */
typedef enum {
    DHT_IDLE = 0,
    DHT_START_LOW,
    DHT_CAPTURE_BITS,
    DHT_DATA_READY
} DHT_State_t;

/* --- VARIABLES GLOBALES (Visibles en Live Expressions) --- */
volatile DHT_State_t dht_state = DHT_IDLE;
volatile uint8_t  skip_presence_pulse = 1;
volatile uint8_t  bit_index = 0;
volatile uint16_t last_capture = 0;
volatile uint8_t  dht_bytes[5] = {0};

uint8_t temperatura = 0;
uint8_t humedad = 0;

/* --- PROTOTIPOS --- */
void TIM4_Init_2s(void);
void TIM3_IC_Init(void);
void USART2_Init(void);
void USART2_SendString(char *str);
static void DHT11_StartPulse_Begin(void);
static void DHT11_SwitchToInputCapture(void);

/* =========================================================================
 * INTERRUPCIÓN TIM4: CONTROLA EL PERIODO DE 2 SEGUNDOS Y LOS 20 ms DE START
 * ========================================================================= */
void TIM4_IRQHandler(void) {
    if (ADDR_TIM4_SR->uif == 1) {
        ADDR_TIM4_SR->uif = 0;

        if (dht_state == DHT_IDLE) {
            /* Cada 2.000 s inicia el pulso bajo de 20 ms sin bloquear */
            DHT11_StartPulse_Begin();
            dht_state = DHT_START_LOW;

            /* Reconfigurar TIM4 a 20 ms para terminar el pulso de inicio */
            ADDR_TIM4_CR1->cen = 0;
            ADDR_TIM4_ARR->arr_l = 20 - 1;
            ADDR_TIM4_EGR->ug = 1;
            ADDR_TIM4_SR->uif = 0;
            ADDR_TIM4_CR1->cen = 1;
        }
        else if (dht_state == DHT_START_LOW) {
            /* Terminaron los 20 ms: liberar línea y pasar a captura por TIM3 */
            bit_index = 0;
            for (uint8_t i = 0; i < 5; i++) dht_bytes[i] = 0;

            DHT11_SwitchToInputCapture();
            dht_state = DHT_CAPTURE_BITS;

            /* Regresar TIM4 al periodo normal de 2000 ms (2.000 segundos) */
            ADDR_TIM4_CR1->cen = 0;
            ADDR_TIM4_ARR->arr_l = 2000;
            ADDR_TIM4_EGR->ug = 1;
            ADDR_TIM4_SR->uif = 0;
            ADDR_TIM4_CR1->cen = 1;
        }
    }
}

/* =========================================================================
 * INTERRUPCIÓN TIM3 (INPUT CAPTURE CH1 EN PA6): MIDE CADA BIT POR HARDWARE
 * ========================================================================= */
void TIM3_IRQHandler(void) {
    if (ADDR_TIM3_SR->cc1if == 1) {
        uint16_t now = ADDR_TIM3_CCR1->ccr1_l; // Leer CCR1 limpia cc1if
        uint16_t pulse_width = now - last_capture;
        last_capture = now;

        if (dht_state == DHT_CAPTURE_BITS) {
            /* Evaluar solo en flanco de bajada (fin de pulso alto) */
            if (ADDR_GPIOA_IDR->idr6 == 0) {
                /* 1. El primer pulso alto (~80 us) es la respuesta del DHT11, NO un bit */
                if (skip_presence_pulse == 1) {
                    if (pulse_width > 60 && pulse_width < 110) {
                        skip_presence_pulse = 0; // Ya pasó el pulso de presencia
                    }
                    return;
                }

                /* 2. Ahora sí vienen los 40 bits reales (26-28 us = '0', 70 us = '1') */
                if (pulse_width > 15 && pulse_width < 95) {
                    dht_bytes[bit_index / 8] <<= 1;
                    if (pulse_width > 45) {
                        dht_bytes[bit_index / 8] |= 1;
                    }
                    bit_index++;

                    if (bit_index >= 40) {
                        ADDR_TIM3_CCER->cc1e = 0;
                        ADDR_TIM3_DIER->cc1ie = 0;
                        dht_state = DHT_DATA_READY;
                    }
                }
            }
        }
    }
}

int main(void) {
    char buffer[25];

    /* Habilitar reloj de GPIOA */
    ADDR_RCC_AHB1ENR->gpioa_en = 1;

    USART2_Init();     // UART PA2/PA3 a 9600 bps (Ejercicio #1)
    TIM3_IC_Init();    // TIM3 en modo Input Capture (1 tick = 1 us) en PA6
    TIM4_Init_2s();    // TIM4 disparando cada 2.000 segundos exactos

    while (1) {
        /* CERO DELAYS: el CPU solo procesa cuando los 40 bits ya fueron capturados */
        if (dht_state == DHT_DATA_READY) {
            uint8_t sum = (uint8_t)(dht_bytes[0] + dht_bytes[1] + dht_bytes[2] + dht_bytes[3]);
            if (sum == dht_bytes[4]) {
                humedad = dht_bytes[0];
                temperatura = dht_bytes[2];

                sprintf(buffer, "%d.0,%d.0\r\n", temperatura, humedad);
                USART2_SendString(buffer);
            }
            dht_state = DHT_IDLE;
        }
    }
}

/* =========================================================================
 * CONTROL DE PIN PA6 (TIM3_CH1) SIN BLOQUEOS
 * ========================================================================= */
static void DHT11_StartPulse_Begin(void) {
    ADDR_TIM3_CCER->cc1e = 0;
    ADDR_TIM3_DIER->cc1ie = 0;

    ADDR_GPIOA_MODER->moder6 = 1;      // PA6 como salida digital (01)
    REG_GPIOA_OTYPER |= (1U << 6);     // Open-Drain
    REG_GPIOA_BSRR = (1U << (6 + 16)); // PA6 = 0 (inicia pulso de 20 ms)
}

static void DHT11_SwitchToInputCapture(void) {
    REG_GPIOA_BSRR = (1U << 6);        // Liberar línea (Open-Drain en alto)

    ADDR_GPIOA_MODER->moder6 = 2;      // PA6 en Alternate Function (10)
    ADDR_GPIOA_PUPDR->pupdr6 = 1;      // Pull-up interno activo (01)
    ADDR_GPIOA_AFRL->AFRL6 = 2;        // AF2 = TIM3_CH1 en PA6

    skip_presence_pulse = 1;           // Armar filtro para descartar el pulso de 80 us
    REG_TIM3_CNT = 0;
    last_capture = 0;
    ADDR_TIM3_SR->cc1if = 0;
    ADDR_TIM3_CCER->cc1e = 1;
    ADDR_TIM3_DIER->cc1ie = 1;
}

/* =========================================================================
 * TIM3: INPUT CAPTURE EN AMBOS FLANCOS (1 tick = 1 us)
 * ========================================================================= */
void TIM3_IC_Init(void) {
    ADDR_RCC_APB1ENR->tim3en = 1;
    ADDR_TIM3_PSC->psc = 16 - 1;       // 16 MHz / 16 = 1 MHz (1 us)
    ADDR_TIM3_ARR->arr_l = 0xFFFF;

    /* CC1S = 01 (TI1 como entrada), sin filtro extra (ic1f = 0) para respuesta inmediata */
    ADDR_TIM3_CCMR1->cc1s = 1;
    ADDR_TIM3_CCMR1->ic1f = 0;

    /* Capturar en AMBOS flancos (subida y bajada) */
    ADDR_TIM3_CCER->cc1p = 1;
    ADDR_TIM3_CCER->cc1np = 1;

    ADDR_NVIC_ISER0->tim3 = 1;
    ADDR_TIM3_CR1->cen = 1;
}

/* =========================================================================
 * TIM4: BASE DE TIEMPO POR INTERRUPCIÓN (2000 ms)
 * ========================================================================= */
void TIM4_Init_2s(void) {
    ADDR_RCC_APB1ENR->tim4en = 1;
    ADDR_TIM4_PSC->psc = 16000 - 1 ;    // 1 ms por tick
    ADDR_TIM4_ARR->arr_l = 2000 - 1;   // 2.000 segundos exactos
    ADDR_TIM4_EGR->ug = 1;
    ADDR_TIM4_SR->uif = 0;
    ADDR_TIM4_DIER->uie = 1;
    ADDR_NVIC_ISER0->tim4 = 1;         // Habilitar IRQ 30 (TIM4) en NVIC
    ADDR_TIM4_CR1->cen = 1;
}

/* =========================================================================
 * CONFIGURACIÓN USART2: PA2 (TX), PA3 (RX) -> 9600 bps, 8N1
 * ========================================================================= */
void USART2_Init(void) {
    ADDR_RCC_APB1ENR->usart2en = 1;  // Habilitar reloj de USART2

    /* Configurar PA2 (TX) y PA3 (RX) en modo Alternate Function (2 = 10b) */
    ADDR_GPIOA_MODER->moder2 = 2;
    ADDR_GPIOA_MODER->moder3 = 2;

    /* Seleccionar AF7 (USART2) para PA2 y PA3 en AFRL */
    ADDR_GPIOA_AFRL->AFRL2 = 7;
    ADDR_GPIOA_AFRL->AFRL3 = 7;

    /* 115200 bps a 16 MHz */
        ADDR_USART2_BRR->DIV_Mantissa = 8;
        ADDR_USART2_BRR->DIV_Fraction = 11;

    /* 8 bits de datos + 1 bit de paridad = 9 bits totales (M = 1), Paridad Par (PCE = 1, PS = 0) */
    ADDR_USART2_CR1->M = 1;
    ADDR_USART2_CR1->PCE = 1;
    ADDR_USART2_CR1->PS = 0;

    /* 2 Stop bits (bits 13:12 = 10b en USART_CR2) */
    REG_USART2_CR2 &= ~(3U << 12);
    REG_USART2_CR2 |=  (2U << 12);

    /* Habilitar Transmisor, Receptor y USART2 */
    ADDR_USART2_CR1->TE = 1;
    ADDR_USART2_CR1->RE = 1;
    ADDR_USART2_CR1->UE = 1;
}

void USART2_SendString(char *str) {
    while (*str) {
        while (ADDR_USART2_SR->TXE == 0);
        ADDR_USART2_DR->DR = *str++;
    }
}
