#ifndef __HELPER_H
#define __HELPER_H

#define LEDS 12

void leds_init();
void pll_init();
void usart2_send(uint8_t b);
uint8_t usart2_recv();

extern volatile uint8_t* sector[];

#endif

#ifdef HELPER_IMPLEMENTATION

// --- SYSTEM ---

void leds_init() {
	RCC->AHB1ENR |= RCC_AHB1ENR_GPIODEN;
	GPIOD->MODER &= ~((0xffU << (LEDS * 2))); // ~11'11'11'11
	GPIOD->MODER |= (0x55U << (LEDS * 2)); // 01'01'01'01
}

void led_on(int led) { GPIOD->ODR |=  (1U << LEDS + led); }
void led_off(int led) { GPIOD->ODR &= ~(1U << LEDS + led); }
void led_toggle(int led) { GPIOD->ODR ^= (1U << LEDS + led); }

void pll_init() {
	RCC->CR |= RCC_CR_HSEON;
	while (!(RCC->CR & RCC_CR_HSERDY));

	// Ensuring flash memory will properly work
	// ACR - Access Control Register
	FLASH->ACR = FLASH_ACR_LATENCY_2WS;

	// Optional performance optimizations:
	// - FLASH_ACR_ICEN - Instruction Cache
	// - FLASH_ACR_DCEN - Data Cache
	// - FLASH_ACR_PRFTEN - PReFetch

	// AHB - Advanced High-performance Bus
	// - CPU, SRAM, DMA, GPIO, etc.
	// APB - Advanced Peripheral Bus
	// - UART, SPI, I2C, ADC, etc.
	// AHB = 84 MHz, APB1 = 42 MHz, APB2 = 84 MHz
	RCC->CFGR =
		RCC_CFGR_HPRE_DIV1
		| RCC_CFGR_PPRE1_DIV2
		| RCC_CFGR_PPRE2_DIV1;

	// VCO - Voltage-Controlled Oscilator
	// VCO = (Clock Source / PLLM) * PLLN
	// - Clock Source is HSE
	// SYSCLK = VCO / PLLP
	// PLL48CLK = VCO / PLLQ
	// SYSCLK   = 8 MHz / 8 * 336 / 4 = 84 MHz
	// PLL48CLK = 8 MHz / 8 * 336 / 7 = 48 MHz
	// PLLQ - for peripherals like USB OTG FS, SDIO, RNG
	RCC->PLLCFGR =
		(8U   << RCC_PLLCFGR_PLLM_Pos)
		| (336U << RCC_PLLCFGR_PLLN_Pos)
		| (1U   << RCC_PLLCFGR_PLLP_Pos)
		| (7U   << RCC_PLLCFGR_PLLQ_Pos)
		| RCC_PLLCFGR_PLLSRC_HSE;

	RCC->CR |= RCC_CR_PLLON;
	while (!(RCC->CR & RCC_CR_PLLRDY));

	RCC->CFGR &= ~RCC_CFGR_SW;
	RCC->CFGR |= RCC_CFGR_SW_PLL;
	while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL);

	SystemCoreClockUpdate(); // Sets SystemCoreClock value

	RCC->CFGR &= ~(RCC_CFGR_MCO1 | RCC_CFGR_MCO1PRE);
	RCC->CFGR |=  (3U << RCC_CFGR_MCO1_Pos);
}

void mco_init() {
	// MCO1 - Microcontroller Clock Output 1
	// Port A, Pin 8 (PA8)
	RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
	RCC->CFGR &= ~(0x3 << RCC_CFGR_MCO1_Pos);
	RCC->CFGR |=  (0x0 << RCC_CFGR_MCO1_Pos); // HSI
	GPIOA->MODER   &= ~(0x3 << (8 * 2));
	GPIOA->MODER   |=  (0x2 << (8 * 2));
	GPIOA->PUPDR   &= ~(0x3 << (8 * 2));
	GPIOA->OSPEEDR &= ~(0x3 << (8 * 2));
	GPIOA->OSPEEDR |=  (0x3 << (8 * 2));
	GPIOA->AFR[1]  &= ~(0xF << ((8 - 8) * 4));
	// OSPEEDR - Output SPEED Register

	// Enable for PLL
	RCC->CFGR &= ~(RCC_CFGR_MCO1 | RCC_CFGR_MCO1PRE);
	RCC->CFGR |= (3U << RCC_CFGR_MCO1_Pos);  // PLL
}

// --- USART ---

void usart2_init(uint32_t baud) {
	RCC->AHB1ENR |= RCC_AHB1ENR_GPIODEN;
	RCC->APB1ENR |= RCC_APB1ENR_USART2EN;

	GPIOD->MODER &= ~((3U << (5 * 2)) | (3U << (6 * 2)));
	GPIOD->MODER |=  ((2U << (5 * 2)) | (2U << (6 * 2)));

	GPIOD->AFR[0] &= ~(0xFU << (5 * 4) | (0xFU << (6 * 4)));
	GPIOD->AFR[0] |=  (0x7U << (5 * 4) | (0x7U << (6 * 4)));

	// BRR - Baud Rate Register
	// TE - Transmitter Enable
	// UE - USART Enable
	// RXNEIE - Receive Not Empty Interrupt Enable
	// 42 MHz (APB1 spped) / 9600 baud rate
	// 9600, 19200, 38400, 57600, 115200
	USART2->BRR = 42000000 / baud;
	USART2->CR1 =
		USART_CR1_TE |
		USART_CR1_RE |
		USART_CR1_RXNEIE |
		USART_CR1_UE;

}

void usart2_send(uint8_t b) {
	while (!(USART2->SR & USART_SR_TXE));
	USART2->DR = b;
}

uint8_t usart2_recv() {
	while (!(USART2->SR & USART_SR_RXNE));
	return USART2->DR;
}

#ifndef HELPER_NO__WRITE
int _write(int file, char *ptr, int len) {
	for (int i = 0; i < len; i++) {
		usart2_send(ptr[i]);
	}
	return len;
}
#endif /* HELPER_NO__WRITE */

// --- FLASH ---

volatile uint8_t* sector[] = {
	(volatile uint8_t*)0x08000000UL,
	(volatile uint8_t*)0x08004000UL,
	(volatile uint8_t*)0x08008000UL,
	(volatile uint8_t*)0x0800C000UL,
	(volatile uint8_t*)0x08010000UL,
	(volatile uint8_t*)0x08020000UL,
	(volatile uint8_t*)0x08040000UL,
	(volatile uint8_t*)0x08060000UL
};

bool flash_unlock() {
	if (FLASH->CR & FLASH_CR_LOCK) {
		FLASH->KEYR = 0x45670123;
		FLASH->KEYR = 0xCDEF89AB;
	}
	return !(FLASH->CR & FLASH_CR_LOCK);
}

void flash_lock() {
	FLASH->CR |= FLASH_CR_LOCK;
}

void flash_set_word_x8() {
	FLASH->CR &= ~FLASH_CR_PSIZE;
}

void flash_begin() {
	FLASH->CR |= FLASH_CR_PG;
}

void flash_end() {
	FLASH->CR &= ~FLASH_CR_PG;
}

bool flash_busy() {
	return (FLASH->SR & FLASH_SR_BSY) > 0;
}

void flash_wait() {
	while (flash_busy());
}

void flash_sector_erase(size_t s) {
	// EOP - End of OPeration
	// CR - Control Register, AR - Address Register
	// SR - Status Register
	// SER - Sector ERase
	// SNB - Sector NumBer
	// PSIZE - Program SIZE
	//FLASH->CR &= ~(FLASH_CR_SNB | FLASH_CR_PSIZE);
	FLASH->CR &= ~(FLASH_CR_SNB | FLASH_CR_SER);
	flash_wait();
	FLASH->CR |= FLASH_CR_SER | (s << FLASH_CR_SNB_Pos);
	FLASH->CR |= FLASH_CR_STRT;
	flash_wait();
	FLASH->CR &= ~FLASH_CR_SER;

	//FLASH->CR |= FLASH_CR_SER | ((uint32_t)s << FLASH_CR_SNB_Pos);
	//FLASH->CR |= FLASH_CR_STRT;
}

#endif
