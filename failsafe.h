// Enumeration failsafe: if the host has not configured the device within
// FAILSAFE_SECONDS of power-up, jump into the USB bootloader so a broken image
// can be reflashed without grounding PE3. Uses TCD1 (otherwise unused) as a
// 1 Hz tick; polled from the main loop, no interrupt.
#pragma once

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include "usb.h"

#ifndef FAILSAFE_SECONDS
#define FAILSAFE_SECONDS 60
#endif

// Bootloader entry stub (.boot-entry, BOOT_SECTION_START + 4096 - 8 = 0x8FF8
// bytes): sets the bootloader magic flag and issues a software reset.
#define FAILSAFE_BOOT_ENTRY_WORD 0x47FC

static uint8_t failsafe_secs;

static inline void failsafe_init(void){
	TCD1.CTRLA = 0;
	TCD1.CTRLB = 0;
	TCD1.INTCTRLA = 0;
	TCD1.PER = 31249; // 32 MHz / 1024 / 31250 = 1 Hz
	TCD1.CNT = 0;
	TCD1.INTFLAGS = TC1_OVFIF_bm;
	failsafe_secs = 0;
	TCD1.CTRLA = TC_CLKSEL_DIV1024_gc;
}

static inline void failsafe_poll(void){
	if (!TCD1.CTRLA) return; // disarmed
	if (USB_Device_ConfigurationNumber){
		TCD1.CTRLA = 0; // enumerated: disarm for good
		return;
	}
	if (TCD1.INTFLAGS & TC1_OVFIF_bm){
		TCD1.INTFLAGS = TC1_OVFIF_bm;
		if (++failsafe_secs >= FAILSAFE_SECONDS){
			cli();
			USB.CTRLB &= ~USB_ATTACH_bm; // detach so the host sees a clean disconnect
			_delay_ms(100);
			void (*enter_bootloader)(void) = (void*) FAILSAFE_BOOT_ENTRY_WORD;
			enter_bootloader();
		}
	}
}
