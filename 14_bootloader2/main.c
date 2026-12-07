#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include "stm32f4xx.h"

#define HELPER_NO__WRITE
#define HELPER_IMPLEMENTATION
#include "helper.h"
#undef  HELPER_IMPLEMENTATION

#define CRC_IMPLEMENTATION
#include "crc.h"
#undef  CRC_IMPLEMENTATION

#define BINSER_IMPLEMENTATION
#include "binser.h"
#undef  BINSER_IMPLEMENTATION

#include "codes.h"

#include "rb.h"

#define UART_RB_MAX_SIZE 8000

typedef struct dbg_rb {
	uint8_t buf[UART_RB_MAX_SIZE];
	volatile size_t h;
	volatile size_t t;
	size_t cap;
} dbg_rb;

dbg_rb drb = {.cap=UART_RB_MAX_SIZE};

int _write(int file, char *ptr, int len) {
	for (int i = 0; i < len; i++) {
		RB_PUSH(&drb, ptr[i]);
	}
	return len;
}

typedef struct page_reader {
	bool bufen;
	uint8_t* buf;
	size_t buftop;
	uint32_t len;
	uint32_t hash;
} page_reader;

page_reader pr = {0};

void bufadd(uint8_t b) {
	if (pr.bufen && pr.buftop < PACKET_BUF_SIZE) {
		pr.buf[pr.buftop] = b;
		pr.buftop++;
	}
}

int state_read_packet(uint8_t b) {
	enum { WAIT_SOH, READ_LEN, READ_PAYLOAD, READ_CRC };
	static int state = WAIT_SOH;
	static uint32_t pos;
	pos++;
	switch (state) {
	case WAIT_SOH:
		if (b != HOST_SOH) return 0;
		free(pr.buf);
		pr.buf = malloc(PACKET_BUF_SIZE);
		pr.buftop = 0;
		pos = 0;
		pr.bufen = true;
		state = READ_LEN;
		return 0;
	case READ_LEN:
		if (pos < 4) return 0;
		pos = 0;
		pr.len = bs_getu32l(pr.buf);
		if (pr.len > sizeof(pr.buf) - 8) {
			state = WAIT_SOH;
			pr.bufen = false;
			return 2;
		}
		if (pr.len == 0) { return 2; }
		state = READ_PAYLOAD;
		return 0;
	case READ_PAYLOAD:
		if (pos < pr.len) return 0;
		pos = 0;
		state = READ_CRC;
		return 0;
	case READ_CRC:
		if (pos < 4) return 0;
		pr.hash = bs_getu32l(pr.buf + pr.buftop - 4);
		pos = 0;
		state = WAIT_SOH;
		pr.bufen = false;
		return pr.hash == crc_32(pr.buf, 4 + pr.len) ? 1 : 2;
	}

	return 0;
}

typedef void (*pkt_recv_fn)(uint8_t*, size_t);

typedef struct uart_rb {
	uint8_t buf[UART_RB_MAX_SIZE];
	volatile size_t h;
	volatile size_t t;
	size_t cap;
} uart_rb;

uart_rb urb = {.cap=UART_RB_MAX_SIZE};

void handle(uint8_t b, pkt_recv_fn prf) {
	bufadd(b);
	int code = state_read_packet(b);
	if (code == 1) {
		usart2_send(CLIENT_ACK);
		prf(pr.buf + 4, pr.len);
	} else if (code == 2) {
		usart2_send(CLIENT_NAK);
	}
}

#define ADDR 0x08008000

uint32_t curr_page = 0;
uint32_t pages = 0;

void pkt_to_flash(uint8_t *d, size_t dsz) {
	static size_t curr_sec = 4;
	static size_t sec_pos = 0;
	// TODO: error return pkt recv only after flash (?)
	printf("flashing page.\r\n");
	if (curr_page * MAX_PAGE_SIZE > (uint32_t)sector[sec_pos]) {
		curr_sec++;
		sec_pos = 0;
	}
	if (sec_pos == 0) { flash_sector_erase(curr_sec); }
	flash_wait();
	flash_begin();
	for (size_t i = 0; i < MAX_PAGE_SIZE; i++) {
		sector[curr_sec][sec_pos + i] = d[i];
	}
	flash_wait();
	flash_end();
	printf("flashing done.\r\n");
}

void jump_to_app(uint32_t addr) {
	uint32_t sp = *(uint32_t *)addr;
	uint32_t reset = *(uint32_t *)(addr + 4);
	__disable_irq();
	SCB->VTOR = addr;
	__set_MSP(sp);
	((void (*)(void))reset)();
}

void pkt_recv(uint8_t *d, size_t dsz) {
	if (curr_page == 0) {
		if (dsz != 4) {
			printf("ERROR. First packet is not pages count.\r\n");
			return;
		}
		//for (int i = 0; i < 4; i++) printf("%02X ", d[i]);
		//printf("\r\n");
		pages = bs_getu32l(d);
	}
	if (pages == 0) { printf("ERROR!\r\n"); return; }
	led_on(0);
	pkt_to_flash(d, dsz);
	curr_page++;
	printf("page=%lu/%lu\r\n", curr_page, pages);
	if (curr_page == pages) {
		jump_to_app(sector[4]);
		printf("Got the last packet!\r\n");
		free(pr.buf);
	}
}

void USART2_IRQHandler(void) {
	uint8_t b = (uint8_t)USART2->DR;
	//urb.buf[urb.h] = b;
	//urb.h = (urb.h + 1) % UART_RB_MAX_SIZE;
	if (!RB_PUSH(&urb, b)) {
		printf("Buffer overflow!\r\n");
		assert(0);
	}
}

int main(void) {
	leds_init();
	pll_init();
	usart2_init(115200);
	NVIC_EnableIRQ(USART2_IRQn);
	led_on(2);
	printf("UART OK!\r\n");
	bool host_connected = false;
	while (1) {
		uint8_t b;
		if (RB_POP(&urb, &b)) {
			handle(b, pkt_recv);
			host_connected = true;
		}
		if (host_connected && RB_POP(&drb, &b)) {
			usart2_send(CLIENT_DEBUG_LOG);
			usart2_send(b);
		}
	}
}
