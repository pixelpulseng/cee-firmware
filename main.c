// Firmware for CEE
// http://nonolithlabs.com
// (C) 2012 Nonolith Labs
// Authors:
//	Kevin Mehall
//	Ian Daniher
// Licensed under the terms of the GNU GPLv3+

#include <Common.h>
#include <usb.h>
#include <avr/eeprom.h>
#include <usb_pipe.h>

#include "cee.h"
#include "hardware.h"
#include "failsafe.h"
#include "dac.c"

// 32 slots each: 32*64 + 32*32 = 3072 bytes of the 4K SRAM, leaving room
// for the stack (40 slots each left only ~9 bytes free).
USB_PIPE(ep_in,  0x81 | USB_EP_PP, USB_EP_TYPE_BULK_gc, 64, 32, 0);
USB_PIPE(ep_out, 0x02 | USB_EP_PP, USB_EP_TYPE_BULK_gc, 32, 32, 0);

unsigned char in_seqno = 0;

int main(void){
	init_hardware();
	failsafe_init();
	
	PMIC.CTRL = PMIC_LOLVLEN_bm | PMIC_MEDLVLEN_bm | PMIC_HILVLEN_bm;
	sei();	
	
	sampling = 0;
	havePacket = 0;
	
	for (;;){
		failsafe_poll();
		USB_Evt_Task();
		USB_Task(); // lower-priority USB polling, like control requests
		pollSamplingEndpoints();
	}
}

void EVENT_USB_Device_ConfigurationChanged(uint8_t configuration){
	usb_pipe_init(&ep_in);
	usb_pipe_init(&ep_out);
}

/* Read the voltage and current from the two channels, pulling the latest samples off "ADCA.CHx.RES" registers. */
inline void readADC(IN_sample* s){
	uint8_t A_Il = ADCA.CH0RESL, A_Ih = ADCA.CH0RESH; // low and high bytes for channel A stream I
	uint8_t A_Vl = ADCA.CH1RESL, A_Vh = ADCA.CH1RESH;

	uint8_t B_Vl = ADCA.CH2RESL, B_Vh = ADCA.CH2RESH;
	uint8_t B_Il = ADCA.CH3RESL, B_Ih = ADCA.CH3RESH;
	
	GCC_FORCE_POINTER_ACCESS(s);
	
	s->avl = A_Vl;
	s->ail = A_Il;
	s->aih_avh = (A_Ih << 4) | (A_Vh&0x0f);

	s->bvl = B_Vl;
	s->bil = B_Il;
	s->bih_bvh = (B_Ih << 4) | (B_Vh&0x0f);
}

uint8_t sampleIndex = 0; // sample index within packet to be written next
uint8_t sampleFlags = 0;
chan_mode modeA = DISABLED;
chan_mode modeB = DISABLED;
IN_packet *inPacket;
OUT_packet *outPacket;

IN_sample* inSample;
OUT_sample* outSample;

void configureSampling(uint16_t mode, uint16_t period){
	TCC0.INTCTRLA = TC_OVFINTLVL_OFF_gc;
	TCC0.CTRLA = 0;
	sampling = 0;
	sampleIndex = 0;
	havePacket = 0;
	sampleFlags = 0;
	modeA = DISABLED;
	modeB = DISABLED;

	enableOutA(DISABLED);
	enableOutB(DISABLED);
	configChannelA(DISABLED);
	configChannelB(DISABLED);
	
	if (mode == 1 /*&& period > 80*/){
		usb_pipe_reset(&ep_in);
		usb_pipe_reset(&ep_out);
		TCC0.CTRLA = TC_CLKSEL_DIV8_gc; // 4Mhz
		TCC0.INTCTRLA = TC_OVFINTLVL_LO_gc; // interrupt on timer overflow
		TCC0.PER = period;
		TCC0.CCB = period-20;
		TCC0.CNT = 0;
		sampling = 1;
		ledIdle(false); // green takes over while streaming
	}else{
		PORTE.OUTCLR = LED_GREEN; // LED off
		ledIdle(true);
	}
}

static inline void pollSamplingEndpoints(){
	if (sampling){
		usb_pipe_handle(&ep_in);
		usb_pipe_handle(&ep_out);
	}
}

void switchMode(void){
	TCC0.CTRLA = 0; // Stop the timer
	
	// Prevent glitch by disabling OPA567 when switching mode
	if (outPacket->mode_a != modeA){
		enableOutA(DISABLED);
	}

	if (outPacket->mode_b != modeB){
		enableOutB(DISABLED);
	}
	
	modeA = outPacket->mode_a;
	modeB = outPacket->mode_b;

	DAC_config(modeA, modeB);
	DAC_startWrite(outSample);

	configChannelA(modeA);
	configChannelB(modeB);

	DAC_wait();

	// Pulse LDAC to output values
	PORTC.OUTSET = LDAC;
	PORTC.OUTCLR = LDAC;

	enableOutA(modeA);
	enableOutB(modeB);
	
	// Restart normal sample timer
	TCC0.CTRLA = TC_CLKSEL_DIV8_gc;
	TCC0.CNT=1;
}

ISR(TCC0_OVF_vect){
	if (!havePacket){
		if (likely(pipe_can_write(&ep_in_pipe)>0 && pipe_can_read(&ep_out_pipe)>0)){
			PORTE.OUTSET = LED_GREEN; // LED on
			havePacket = 1;
			inPacket = (IN_packet *) pipe_write_ptr(&ep_in_pipe);
			inSample = inPacket->data;
			outPacket = (OUT_packet *) pipe_read_ptr(&ep_out_pipe);
			outSample = outPacket->data;
			sampleIndex = 0;

			if (unlikely(outPacket->mode_a != modeA || outPacket->mode_b != modeB)){
				return switchMode();
			}
		}else{
			// TODO: stop timer
			PORTE.OUTCLR = LED_GREEN; // LED off
			sampleFlags |= FLAG_PACKET_DROPPED;
			return;
		}
	}
	
	DAC_startWrite(outSample);	 // start SPI write
	readADC(inSample);
	
	if (sampleIndex < 9){
		sampleIndex++;
		outSample++;
		inSample++;
			
		if (sampleIndex == 5){
			// fill header when there's nothing else going on
			inPacket->mode_a = outPacket->mode_a;
			inPacket->mode_b = outPacket->mode_b;
			inPacket->flags = sampleFlags;
			sampleFlags = 0;
		}
		
	} else{
		sampleIndex = 0;
		havePacket = 0;
		pipe_done_read(&ep_out_pipe);
		pipe_done_write(&ep_in_pipe);
	}
}

// Configures the board hardware and chip peripherals for the project's functionality.
void init_hardware(void){
	USB_ConfigureClock();
	// RGB LED: brief white flash at power-up
	PORTE.DIRSET = LED_ALL;
	PORTE.OUTSET = LED_ALL;
	_delay_ms(50);
	PORTE.OUTCLR = LED_ALL;
	ledIdleInit();
	ledIdle(true);

	// Enable the MCP6N11 current sense amplifier (EN/CAL high = enabled;
	// the rising edge also triggers its offset self-calibration).
	PORTD.OUTCLR = CSA_EN;
	PORTD.DIRSET = CSA_EN;
	_delay_us(10);
	PORTD.OUTSET = CSA_EN;
	
	// Map PORTC to VPORT0 for optimized access to DAC_CS
	PORTCFG.VPCTRLA = PORTCFG_VP02MAP_PORTC_gc;
	
	DAC_init();
	
	// Configure the ADC to 12b, differential w/ gain, signed mode with a 2.5VREF.
	ADCA.CTRLB = ADC_RESOLUTION_12BIT_gc | 1 << ADC_CONMODE_bp | 0 << ADC_IMPMODE_bp | ADC_CURRLIMIT_NO_gc;
	ADCA.REFCTRL = ADC_REFSEL_AREFA_gc; // use 2.5VREF at AREFA
	ADCA.PRESCALER = ADC_PRESCALER_DIV16_gc; // ADC CLK = 2MHz
	ADCA.EVCTRL = ADC_SWEEP_0123_gc | ADC_EVACT_SYNCSWEEP_gc | ADC_EVSEL_7_gc;
	EVSYS.CH7MUX = EVSYS_CHMUX_TCC0_CCB_gc;

	PORTA.PIN0CTRL = PORT_ISC_INPUT_DISABLE_gc;
	PORTA.PIN1CTRL = PORT_ISC_INPUT_DISABLE_gc;
	PORTA.PIN2CTRL = PORT_ISC_INPUT_DISABLE_gc;
	PORTA.PIN3CTRL = PORT_ISC_INPUT_DISABLE_gc;
	PORTA.PIN4CTRL = PORT_ISC_INPUT_DISABLE_gc;
	PORTA.PIN5CTRL = PORT_ISC_INPUT_DISABLE_gc;
	PORTA.PIN6CTRL = PORT_ISC_INPUT_DISABLE_gc;
	PORTA.PIN7CTRL = PORT_ISC_INPUT_DISABLE_gc;
	PORTB.PIN0CTRL = PORT_ISC_INPUT_DISABLE_gc;

	ADCA.CH0.CTRL = ADC_CH_INPUTMODE_DIFFWGAIN_gc | ADC_CH_GAIN_2X_gc; // channel A stream I
	ADCA.CH1.CTRL = ADC_CH_INPUTMODE_DIFFWGAIN_gc | ADC_CH_GAIN_1X_gc; // channel A stream V
	ADCA.CH2.CTRL = ADC_CH_INPUTMODE_DIFFWGAIN_gc | ADC_CH_GAIN_1X_gc; // channel B stream V
	ADCA.CH3.CTRL = ADC_CH_INPUTMODE_DIFFWGAIN_gc | ADC_CH_GAIN_2X_gc; // channel B stream I
	ADCA.CH0.MUXCTRL = ADC_CH_MUXNEG_PIN5_gc | ADC_CH_MUXPOS_PIN1_gc; // 1.25VREF vs VS-A
	ADCA.CH1.MUXCTRL = ADC_CH_MUXNEG_PIN4_gc |  ADC_CH_MUXPOS_PIN2_gc; // INTGND vs ADC-A
	ADCA.CH2.MUXCTRL = ADC_CH_MUXNEG_PIN4_gc | ADC_CH_MUXPOS_PIN6_gc; // INTGND vs ADC-B
	// v2b2 has no channel B current sense; read GND vs GND so the B current
	// slot in IN packets is ~0 rather than the floating MCP4922 VOUTB (ADCREF).
	ADCA.CH3.MUXCTRL = ADC_CH_MUXNEG_PIN4_gc | ADC_CH_MUXPOS_PIN4_gc;
	NVM.CMD  = NVM_CMD_READ_CALIB_ROW_gc; // apply the factory-programmed calibration values
	ADCA.CALL = pgm_read_byte(offsetof(NVM_PROD_SIGNATURES_t, ADCACAL0));
	NVM.CMD  = NVM_CMD_READ_CALIB_ROW_gc;
	ADCA.CALH = pgm_read_byte(offsetof(NVM_PROD_SIGNATURES_t, ADCACAL1));
	ADCA.CTRLA = ADC_ENABLE_bm;

	// Configure the pin modes for the switches and opamps.
	PORTC.OUTCLR = EN_OPA_A | SWMODE_A;
	PORTC.DIRSET = SWMODE_A | EN_OPA_A;
	PORTC.DIRCLR = TFLAG_A | IFLAG_A;
	PORTB.DIRSET = ISET_A | CSA_VREF;

	// Use the XMEGA's internal DAC to configure the hard current limit.
	DACB.CTRLA |= DAC_CH0EN_bm | DAC_CH1EN_bm | DAC_ENABLE_bm;
	DACB.CTRLB |= DAC_CHSEL_DUAL_gc; 
	DACB.CTRLC |= DAC_REFSEL_AREFA_gc; // 2.5VREF
	DACB.CH1DATA = CSA_VREF_DAC; // current sense amp reference, must stay at 1.25V
	DACB.CH0DATA = 0x6B7; // ISET: 0x6B7/0xFFF*2.5V = 1.05V -> ~0.23A OPA567 limit

	USB_Init();
	// USB_Init and the ADC calibration above leave NVM.CMD = READ_CALIB_ROW;
	// put it back so LPM/pgm_read_* read flash again.
	NVM.CMD = NVM_CMD_NO_OPERATION_gc;
	
	// Configure the timer to toggle LDAC
	TCC0.CTRLB = TC0_CCCEN_bm | TC_WGMODE_SINGLESLOPE_gc;
	TCC0.CCC = 1;
	PORTC.PIN2CTRL = PORT_INVEN_bm;
}

const char PROGMEM hwversion[] = STRINGIFY_EXPANDED(HW_VERSION);
const char PROGMEM fwversion[] = STRINGIFY_EXPANDED(FW_VERSION);
const char PROGMEM gitversion[] = STRINGIFY_EXPANDED(GIT_VERSION);

const CEE_version_descriptor PROGMEM versioninfo = {
	.version_major = 1,
	.version_minor = 2,
	.flags = 0,
	.per_ns = 250,
	.min_per = 50,
};

uint8_t usb_cmd = 0;
uint8_t cmd_data = 0;

/** Event handler for the library USB Control Request reception event. */
bool EVENT_USB_Device_ControlRequest(USB_Request_Header_t* req){
	usb_cmd = 0;
	if ((req->bmRequestType & CONTROL_REQTYPE_TYPE) == REQTYPE_VENDOR){
		switch(req->bRequest){
			case 0x00: { // Info
				uint8_t* ptr = 0;
				uint8_t size = 0;

				switch(req->wIndex){
					case 0:
						ptr = (uint8_t*)hwversion;
						size = sizeof(hwversion);
						break;
					case 1:
						ptr = (uint8_t*)fwversion;
						size = sizeof(fwversion);
						break;
					case 2:
						ptr = (uint8_t*)gitversion;
						size = sizeof(gitversion);
						break;
					case 0xff:
						ptr = (uint8_t*)&versioninfo;
						size = sizeof(versioninfo);
						break;
				}

				if (size != 0 && (req->bmRequestType & CONTROL_REQTYPE_DIRECTION) == REQDIR_DEVICETOHOST){
					USB_ep0_send_progmem(ptr, MIN(req->wLength, size));
					return true;
				}else{
					return false;
				}
			}
			case 0x65: // set gains
				switch (req->wIndex){
					case 0x00:
				    	ADCA.CH0.CTRL = ADC_CH_INPUTMODE_DIFFWGAIN_gc | req->wValue; // VS-A
						break;
					case 0x01:
				    	ADCA.CH1.CTRL = ADC_CH_INPUTMODE_DIFFWGAIN_gc | req->wValue; // ADC-A
						break;
					case 0x02:
				    	ADCA.CH2.CTRL = ADC_CH_INPUTMODE_DIFFWGAIN_gc | req->wValue; // ADC-B
						break;
					case 0x03:
				    	ADCA.CH3.CTRL = ADC_CH_INPUTMODE_DIFFWGAIN_gc | req->wValue; // VS-B
						break;
				}
				USB_ep0_send(0);
				return true;
				
			case 0x15: // ISet: wValue = channel A limit DAC. wIndex (channel B
				// on v1) is ignored: on v2b2 DACB CH1 is the current-sense
				// reference, and hosts send 0 there for the 2A limit.
				DACB.CH0DATA = req->wValue & 0xFFF;
				USB_ep0_send(0);
				return true;

			case 0x21: //GPIO set and read (type 0xC0)
				// GPIO bits 0..3 = expansion header EXP1..EXP4 (PD2..PD5).
				// Other PORTD pins (DAC_SHDN, CSA_EN, USB) are untouched.
				PORTD.OUT = (PORTD.OUT & ~GPIO_MASK) | ((req->wValue << GPIO_SHIFT) & GPIO_MASK);
				PORTD.DIR = (PORTD.DIR & ~GPIO_MASK) | ((req->wIndex << GPIO_SHIFT) & GPIO_MASK);
				// fall through
			case 0x20: //GPIO read (type 0xC0)
				ep0_buf_in[0] = (PORTD.IN & GPIO_MASK) >> GPIO_SHIFT;
				ep0_buf_in[1] = (PORTD.DIR & GPIO_MASK) >> GPIO_SHIFT;
				ep0_buf_in[2] = (PORTD.OUT & GPIO_MASK) >> GPIO_SHIFT;
				USB_ep0_send(3);
				return true;

			case WEBUSB_VENDOR_CODE:
			case MSOS20_VENDOR_CODE: {
				const void* ptr;
				uint16_t size = CEE_GetVendorDescriptor(req->bRequest, req->wValue, req->wIndex, &ptr);
				if (size == NO_DESCRIPTOR || (req->bmRequestType & CONTROL_REQTYPE_DIRECTION) != REQDIR_DEVICETOHOST)
					return false;
				USB_ep0_send_progmem(ptr, MIN(req->wLength, size));
				return true;
			}
				
			case 0x80: // Configure sampling	
				configureSampling(req->wIndex /*mode*/ , req->wValue /*period*/);
				USB_ep0_send(0);
				return true;
				
			case 0xE0: // Read EEPROM
				eeprom_read_block(ep0_buf_in, (void*)(req->wIndex*64), 64);
				USB_ep0_send(64);
				return true;
				
			case 0xE1: // Write EEPROM
				usb_cmd = req->bRequest;
				cmd_data = req->wIndex;
				USB_ep0_send(0);
				return true; // Wait for OUT data (expecting an OUT transfer)
				
			case 0xBB: // disconnect from USB, jump to bootloader
				USB_enter_bootloader();
				return true;
		}
	}
	return false;
}

void EVENT_USB_Device_ControlOUT(uint8_t* buf, uint8_t count){
	switch (usb_cmd){
		case 0xE1: // Write EEPROM
			eeprom_update_block(buf, (void*)(cmd_data*64), count);
			break;
	}
}
