#include "stm32f4xx.h"
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

#define HELPER_IMPLEMENTATION
#include "helper.h"
#undef  HELPER_IMPLEMENTATION

#include "stm32f4xx.h"

void flash_test(void) {
	const int sec_num = 4;
	uint8_t buf[5] = {0x12,0x34,0x56,0x78,0x9A};
	printf("flash_unlock()=%d\r\n", flash_unlock());
	flash_set_word_x8();
	printf("LOCK=%d\r\n", (int)((FLASH->CR >> 31) & 1));
	printf("OPTCR=%08lX\r\n", (unsigned long)FLASH->OPTCR);
	flash_sector_erase(sec_num);
	printf("SR after s %d erase = %08lX\r\n", sec_num, (unsigned long)FLASH->SR);
	printf("after erase:\r\n");
	for (size_t i = 0; i < 5; i++) {
		printf("sector[%d][%zu]=%02X\r\n", sec_num, i, sector[sec_num][i]);
	}
	//flash_wait();
	flash_begin();
	for (size_t i = 0; i < 5; i++) {
		sector[sec_num][i] = buf[i];
	}
	//flash_wait();
	flash_end();
	printf("after write:\r\n");
	for (size_t i = 0; i < 5; i++) {
		printf("sector[%d][%zu]=%02X\r\n", sec_num, i, sector[sec_num][i]);
	}
	flash_lock();
}

int main(void) {
	leds_init();
	led_on(0);
	pll_init();
	usart2_init(115200);
	printf("\033[2J\033[H");
	printf("hello!\r\n");
	flash_test();
	while (1) {
		__NOP();
	}
}
