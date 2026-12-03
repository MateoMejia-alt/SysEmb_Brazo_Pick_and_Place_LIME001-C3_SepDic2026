#include "stm32f407g.h"

// ============================================================================
// 1. PUNTEROS A REGISTROS DE TIM3 (Canales 2, 3 y 4)
// ============================================================================
#define TIM3_CCMR2   ((volatile TIM_CCMR1_t*)(ADDR_TIM3_BASE + 0x1CUL))
#define TIM3_CCR2    ((volatile TIM_CCR1_t*)(ADDR_TIM3_BASE + 0x38UL))
#define TIM3_CCR3    ((volatile TIM_CCR1_t*)(ADDR_TIM3_BASE + 0x3CUL))
#define TIM3_CCR4    ((volatile TIM_CCR1_t*)(ADDR_TIM3_BASE + 0x40UL))

volatile TIM_CCR1_t* const CCR_SERVOS[4] = {
    ADDR_TIM3_CCR1, // [0] PA6 -> Garra
    TIM3_CCR2,      // [1] PA7 -> Muñeca
    TIM3_CCR3,      // [2] PB0 -> Antebrazo
    TIM3_CCR4       // [3] PB1 -> Codo
};

volatile uint16_t pulso_us[4] = {1500, 1500, 1500, 1500};

// ============================================================================
// 2. PROTOTIPOS DE FUNCIONES
// ============================================================================
void GPIO_Init(void);
void Timers_PWM_Init(void);
void Mover_Servo(uint8_t num_servo, int angulo);

// ============================================================================
// 3. PROGRAMA PRINCIPAL
// ============================================================================
int main(void) {
    // Reloj por defecto a 16 MHz (HSI)
    GPIO_Init();
    Timers_PWM_Init();

    // Posición fija inicial en 90 grados para probar los 4 canales de TIM3
    for (uint8_t i = 0; i < 4; i++) {
        Mover_Servo(i, 90);
    }

    while (1) {
        // Bucle principal en espera (aún sin recepción serial)
    }
}

// ============================================================================
// 4. CONFIGURACIÓN DE PINES (GPIO)
// ============================================================================
void GPIO_Init(void) {
    ADDR_RCC_AHB1ENR->gpioa_en = 1;
    ADDR_RCC_AHB1ENR->gpiob_en = 1;

    // Pines PWM TIM3: PA6, PA7, PB0 y PB1 en Función Alternativa 2
    ADDR_GPIOA_MODER->moder6 = 2;
    ADDR_GPIOA_MODER->moder7 = 2;
    ADDR_GPIOA_AFRL->AFRL6   = 2;
    ADDR_GPIOA_AFRL->AFRL7   = 2;

    ADDR_GPIOB_MODER->moder0 = 2;
    ADDR_GPIOB_MODER->moder1 = 2;
    ADDR_GPIOB_AFRL->AFRL0   = 2;
    ADDR_GPIOB_AFRL->AFRL1   = 2;
}

// ============================================================================
// 5. CONFIGURACIÓN DE PWM A 50 Hz (TIM3 A 16 MHz)
// ============================================================================
void Timers_PWM_Init(void) {
    ADDR_RCC_APB1ENR->tim3en = 1;
    ADDR_TIM3_PSC->psc   = 15;    // 16 MHz / (15 + 1) = 1 MHz (1 us por cuenta)
    ADDR_TIM3_ARR->arr_l = 19999; // 20,000 us = 20 ms (50 Hz)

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
}

void Mover_Servo(uint8_t num_servo, int angulo) {
    if (angulo < 0)   angulo = 0;
    if (angulo > 180) angulo = 180;

    uint16_t pulso = 500 + ((uint32_t)angulo * 2000) / 180;
    pulso_us[num_servo] = pulso;
    CCR_SERVOS[num_servo]->ccr1_l = pulso;
}
