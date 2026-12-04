#include "stm32f407g.h"
#include <stdlib.h>

// ============================================================================
// 1. PUNTEROS A REGISTROS DE TIMERS (Canales 2, 3 y 4)
// ============================================================================
#define TIM3_CCMR2   ((volatile TIM_CCMR1_t*)(ADDR_TIM3_BASE + 0x1CUL))
#define TIM4_CCMR2   ((volatile TIM_CCMR1_t*)(ADDR_TIM4_BASE + 0x1CUL))

#define TIM3_CCR2    ((volatile TIM_CCR1_t*)(ADDR_TIM3_BASE + 0x38UL))
#define TIM3_CCR3    ((volatile TIM_CCR1_t*)(ADDR_TIM3_BASE + 0x3CUL))
#define TIM3_CCR4    ((volatile TIM_CCR1_t*)(ADDR_TIM3_BASE + 0x40UL))
#define TIM4_CCR2    ((volatile TIM_CCR1_t*)(ADDR_TIM4_BASE + 0x38UL))

volatile TIM_CCR1_t* const CCR_SERVOS[6] = {
    ADDR_TIM3_CCR1, // [0] PA6  -> Garra
    TIM3_CCR2,      // [1] PA7  -> Muñeca
    TIM3_CCR3,      // [2] PB0  -> Antebrazo
    TIM3_CCR4,      // [3] PB1  -> Codo
    ADDR_TIM4_CCR1, // [4] PD12 -> Hombro
    TIM4_CCR2       // [5] PD13 -> Base
};

// ============================================================================
// 2. VARIABLES GLOBALES (Visibles en Live Expressions)
// ============================================================================
volatile char     rx_buffer[16];
volatile uint8_t  rx_index  = 0;
volatile uint8_t  cmd_ready = 0;
volatile uint16_t pulso_us[6] = {1500, 1500, 1500, 1500, 1500, 1500};

// ============================================================================
// 3. PROTOTIPOS DE FUNCIONES
// ============================================================================
void GPIO_Init(void);
void Timers_PWM_Init(void);
void USART2_Init(void);
void Mover_Servo(uint8_t num_servo, int angulo);

// ============================================================================
// 4. PROGRAMA PRINCIPAL
// ============================================================================
int main(void) {
    GPIO_Init();
    Timers_PWM_Init();
    USART2_Init();

    // Colocar los 6 servos en 90 grados al encender
    for (uint8_t i = 0; i < 6; i++) {
        Mover_Servo(i, 90);
    }

    while (1) {
        // Verifica recepción de trama en Live Expressions antes de mover motores
        if (cmd_ready) {
            cmd_ready = 0;
        }
    }
}

// ============================================================================
// 5. CONFIGURACIÓN DE PINES (GPIO)
// ============================================================================
void GPIO_Init(void) {
    ADDR_RCC_AHB1ENR->gpioa_en = 1;
    ADDR_RCC_AHB1ENR->gpiob_en = 1;
    ADDR_RCC_AHB1ENR->gpiod_en = 1;

    // Pines UART2: PA2 (TX) y PA3 (RX) en Función Alternativa 7
    ADDR_GPIOA_MODER->moder2 = 2;
    ADDR_GPIOA_MODER->moder3 = 2;
    ADDR_GPIOA_AFRL->AFRL2   = 7;
    ADDR_GPIOA_AFRL->AFRL3   = 7;

    // Pines PWM TIM3: PA6, PA7, PB0 y PB1 en Función Alternativa 2
    ADDR_GPIOA_MODER->moder6 = 2;
    ADDR_GPIOA_MODER->moder7 = 2;
    ADDR_GPIOA_AFRL->AFRL6   = 2;
    ADDR_GPIOA_AFRL->AFRL7   = 2;

    ADDR_GPIOB_MODER->moder0 = 2;
    ADDR_GPIOB_MODER->moder1 = 2;
    ADDR_GPIOB_AFRL->AFRL0   = 2;
    ADDR_GPIOB_AFRL->AFRL1   = 2;

    // Pines PWM TIM4: PD12 y PD13 en Función Alternativa 2
    ADDR_GPIOD_MODER->moder12 = 2;
    ADDR_GPIOD_MODER->moder13 = 2;
    ADDR_GPIOD_AFRH->AFRH12   = 2;
    ADDR_GPIOD_AFRH->AFRH13   = 2;
}

// ============================================================================
// 6. CONFIGURACIÓN DE PWM A 50 Hz (TIM3 Y TIM4 A 16 MHz)
// ============================================================================
void Timers_PWM_Init(void) {
    // TIM3 (4 Canales)
    ADDR_RCC_APB1ENR->tim3en = 1;
    ADDR_TIM3_PSC->psc   = 15;
    ADDR_TIM3_ARR->arr_l = 19999;

    ADDR_TIM3_CCMR1->oc1m = 6; ADDR_TIM3_CCMR1->oc1pe = 1;
    ADDR_TIM3_CCMR1->oc2m = 6; ADDR_TIM3_CCMR1->oc2pe = 1;
    TIM3_CCMR2->oc1m      = 6; TIM3_CCMR2->oc1pe      = 1;
    TIM3_CCMR2->oc2m      = 6; TIM3_CCMR2->oc2pe      = 1;

    ADDR_TIM3_CCER->cc1e = 1;
    ADDR_TIM3_CCER->cc2e = 1;
    ADDR_TIM3_CCER->cc3e = 1;
    ADDR_TIM3_CCER->cc4e = 1;

    ADDR_TIM3_CR1->arpe = 1;
    ADDR_TIM3_CR1->cen  = 1;

    // TIM4 (2 Canales)
    ADDR_RCC_APB1ENR->tim4en = 1;
    ADDR_TIM4_PSC->psc   = 15;
    ADDR_TIM4_ARR->arr_l = 19999;

    ADDR_TIM4_CCMR1->oc1m = 6; ADDR_TIM4_CCMR1->oc1pe = 1;
    ADDR_TIM4_CCMR1->oc2m = 6; ADDR_TIM4_CCMR1->oc2pe = 1;

    ADDR_TIM4_CCER->cc1e = 1;
    ADDR_TIM4_CCER->cc2e = 1;

    ADDR_TIM4_CR1->arpe = 1;
    ADDR_TIM4_CR1->cen  = 1;
}

// ============================================================================
// 7. CONFIGURACIÓN DE COMUNICACIÓN SERIAL (USART2 A 9600 BAUDIOS)
// ============================================================================
void USART2_Init(void) {
    ADDR_RCC_APB1ENR->usart2en = 1;

    ADDR_USART2_BRR->DIV_Mantissa = 104;
    ADDR_USART2_BRR->DIV_Fraction = 3;

    ADDR_USART2_CR1->RE     = 1;
    ADDR_USART2_CR1->TE     = 1;
    ADDR_USART2_CR1->RXNEIE = 1;
    ADDR_NVIC_ISER1->usart2 = 1;
    ADDR_USART2_CR1->UE     = 1;
}

// ============================================================================
// 8. INTERRUPCIÓN SERIAL Y CÁLCULO DE ÁNGULO
// ============================================================================
void USART2_IRQHandler(void) {
    if (ADDR_USART2_SR->RXNE) {
        char dato = (char)(ADDR_USART2_DR->DR & 0xFF);

        if (dato == '\n' || dato == '\r') {
            if (rx_index > 0) {
                rx_buffer[rx_index] = '\0';
                rx_index  = 0;
                cmd_ready = 1;
            }
        } else if (rx_index < sizeof(rx_buffer) - 1) {
            rx_buffer[rx_index++] = dato;
        }
    }
}

void Mover_Servo(uint8_t num_servo, int angulo) {
    if (angulo < 0)   angulo = 0;
    if (angulo > 180) angulo = 180;

    uint16_t pulso = 500 + ((uint32_t)angulo * 2000) / 180;
    pulso_us[num_servo] = pulso;
    CCR_SERVOS[num_servo]->ccr1_l = pulso;
}
